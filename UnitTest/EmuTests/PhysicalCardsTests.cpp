#include "Pch.h"
#include "../EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "PartitionCard.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/Containers/TwoImgContainer.h"
#include "Devices/Disk/Inspector/Blocks/BlockImageFile.h"
#include "Devices/Disk/MemoryBlockStore.h"
#include "Devices/Disk/Partitions/CardVolumeEdit.h"
#include "Devices/Disk/Partitions/PhysicalCardFileIo.h"
#include "Devices/Disk/Partitions/PhysicalCards.h"
#include "Machines/Apple2/Common/HfsWriter.h"
#include "Seams/RawDevice/RawDeviceProtocol.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FakeCardHost
//
//  Drive 0 is fixed, and drive 2 is removable with a MicroDrive card in it.
//
////////////////////////////////////////////////////////////////////////////////

struct FakeCardHost : public IPhysicalCardHost
{
    std::vector<Byte>    card;
    MemoryBlockStore   * store = nullptr;
    int                  opens = 0;

    FakeCardHost()
    {
        card = PartitionCard::MakeCard();
        card.resize ((size_t) PartitionCard::kCardBlocks * PartitionCard::kBlock);
    }

    HRESULT ListDrives (std::vector<PhysicalDrive> & outDrives) override
    {
        outDrives = { MakeDrive (0, false), MakeDrive (2, true) };
        return S_OK;
    }

    HRESULT OpenDrive (int number, HWND, PhysicalDrive & outDrive, std::unique_ptr<IBlockStore> & outStore) override
    {
        auto  memory = std::make_unique<MemoryBlockStore> (card);

        opens++;
        store    = memory.get();
        outDrive = MakeDrive (number, true);
        outStore = std::move (memory);

        return S_OK;
    }

    HRESULT HasUnmountedPartition (int, bool & outHasUnmounted) override
    {
        outHasUnmounted = hasUnmounted;
        return S_OK;
    }

    HRESULT ListVolumes (int, std::vector<WindowsVolume> & outVolumes) override
    {
        outVolumes = volumes;
        return S_OK;
    }

    HRESULT FormatFirstPartition (int number, const WriteProgress &, bool & outDone) override
    {
        outDone = firstPartition;

        if (firstPartition)
        {
            formatted.push_back (number);
        }

        return S_OK;
    }

    bool              firstPartition = false;
    std::vector<int>  formatted;

    HRESULT InitializeDrive (int number, HWND, uint64_t, const WriteProgress & progress) override
    {
        initialized.push_back (number);

        if (onInitialize)
        {
            onInitialize (progress);
        }

        return S_OK;
    }

    std::function<void (const WriteProgress &)>  onInitialize;

    bool IsBrokerRunning() override { return brokerRunning; }

    bool  brokerRunning = false;

    HRESULT FindVolumeDrive (const std::wstring &, int & outNumber) override
    {
        outNumber = volumeDrive;
        return outNumber >= 0 ? S_OK : HRESULT_FROM_WIN32 (ERROR_NOT_FOUND);
    }

    int                         volumeDrive  = -1;
    bool                        hasUnmounted = true;
    std::vector<WindowsVolume>  volumes;
    std::vector<int>            initialized;

    static PhysicalDrive MakeDrive (int number, bool removable)
    {
        return PhysicalDrive { number, "Test Card", (uint64_t) PartitionCard::kCardBlocks * PartitionCard::kBlock, "USB", removable };
    }
};





TEST_CLASS (PhysicalCardsTests)
{
public:
    TEST_METHOD (ParsePath_ReturnsTheKindAndNumbers)
    {
        int  drive     = 0;
        int  partition = 0;

        Assert::IsTrue (PhysicalCards::ParsePath ("\\\\.\\PhysicalDrive2", drive, partition) == PhysicalCards::PathKind::Card);
        Assert::AreEqual (2, drive);
        Assert::IsTrue (PhysicalCards::ParsePath ("\\\\.\\PhysicalDrive12|#3.po", drive, partition) == PhysicalCards::PathKind::Partition);
        Assert::AreEqual (12, drive);
        Assert::AreEqual (3, partition);
        Assert::IsTrue (PhysicalCards::ParsePath ("\\\\.\\PhysicalDrive2|#3.po.casso-x.tmp", drive, partition) == PhysicalCards::PathKind::Other);
        Assert::IsTrue (PhysicalCards::ParsePath ("C:\\Disks\\card.po", drive, partition) == PhysicalCards::PathKind::None);
        Assert::IsTrue (PhysicalCards::ParsePath ("\\\\.\\PhysicalDrive", drive, partition) == PhysicalCards::PathKind::None);
    }


    TEST_METHOD (ListRemovableDrives_LeavesOutTheFixedDrive)
    {
        FakeCardHost                host;
        PhysicalCards               cards (host);
        std::vector<PhysicalDrive>  drives;

        AssertSucceeded (cards.ListRemovableDrives (drives));
        Assert::AreEqual ((size_t) 1, drives.size());
        Assert::AreEqual (2, drives[0].number);
    }


    TEST_METHOD (Open_FailsWithAccessDeniedForAFixedDrive)
    {
        FakeCardHost   host;
        PhysicalCards  cards (host);

        Assert::AreEqual (E_ACCESSDENIED, cards.Open (0, nullptr));
        Assert::AreEqual (0, host.opens);
    }


    TEST_METHOD (ReadPartition_FailsForACardThatIsNotOpen)
    {
        FakeCardHost       host;
        PhysicalCards      cards (host);
        std::vector<Byte>  bytes;

        HRESULT            hr = cards.ReadPartition (2, 2, bytes);

        Assert::IsTrue (FAILED (hr));
        Assert::AreEqual (0, host.opens);
    }


    TEST_METHOD (ReadPartition_ReturnsThePartitionOfAnOpenCard)
    {
        FakeCardHost                 host;
        PhysicalCards                cards (host);
        std::vector<Byte>            bytes;
        std::vector<PartitionEntry>  entries;
        PartitionLayoutKind          kind = PartitionLayoutKind::None;

        AssertSucceeded (cards.Open (2, nullptr));
        AssertSucceeded (cards.ListPartitions (2, kind, entries));
        Assert::IsTrue (entries.size() >= 2);

        AssertSucceeded (cards.ReadPartition (2, 2, bytes));
        Assert::IsTrue (bytes == PartitionCard::GetSecond (host.card));
    }


    TEST_METHOD (WritePartition_ChangesTheCard)
    {
        FakeCardHost       host;
        PhysicalCards      cards (host);
        std::vector<Byte>  bytes (PartitionCard::kSecondBytes, 0x77);
        std::vector<Byte>  readBack;

        AssertSucceeded (cards.Open (2, nullptr));
        AssertSucceeded (cards.WritePartition (2, 2, bytes));

        Assert::IsTrue (PartitionCard::GetSecond (host.store->GetBytes()) == bytes);

        AssertSucceeded (cards.ReadPartition (2, 2, readBack));
        Assert::IsTrue (readBack == bytes);
    }


    //  A file copied onto a volume of a card partition is written by the
    //  block, with no prompt, and the changed blocks are on the card after the
    //  commit.
    TEST_METHOD (CardVolumeEdit_CopiesAFileOntoAPartitionOfACard)
    {
        static constexpr const char *  kPath       = "\\\\.\\PhysicalDrive2|#1.po";
        static constexpr uint32_t  kCardBlocks  = 4096;
        static constexpr size_t    kFileBytes   = 40000;
        static constexpr Byte      kBinType     = 0x06;
        static constexpr Word      kLoadAddress = 0x2000;



        FakeCardHost        host;
        PhysicalCards       cards (host);
        FakeDiskFileIo      unused;
        CardVolumeEdit      card;
        BlockBuffer         edited;
        FilePayload         payload;
        FilePayload         readBack;
        std::string         refusal;
        std::vector<Byte>   onCard;

        host.card = PartitionCard::MakeProDos (kCardBlocks, "CARD1");
        payload.bytes.assign (kFileBytes, 0x5A);
        payload.type           = kBinType;
        payload.loadAddress    = kLoadAddress;
        payload.hasLoadAddress = true;

        AssertSucceeded (cards.Open (2, nullptr));

        {
            PhysicalCardFileIo  io (unused, cards);

            Assert::IsTrue  (card.TryOpen (io, kPath), L"the partition opens by the block");
            Assert::AreEqual (std::string ("Partition 1: CARD1"), card.GetLabel());
            AssertSucceeded (card.GetVolume().Write (FilePath::Parse ("FILE"), payload, edited));

            HRESULT  hr = card.Commit (edited, refusal);

            Assert::AreEqual (S_OK, hr, TextEncoding::NarrowToWide (refusal).c_str());
            AssertSucceeded  (io.FlushToStorage (kPath));
        }

        onCard = host.store->GetBytes();

        {
            ProDosVolume  volume (onCard);

            AssertSucceeded (volume.Read (FilePath::Parse ("FILE"), readBack));
            Assert::IsTrue  (readBack.bytes == payload.bytes, L"the file is on the card");
        }
    }


    //  A file over 32 MB is written by the block, so the locked flag is
    //  checked there too.
    TEST_METHOD (CardVolumeEdit_WritesA2ImgFileOver32MBUnlessItIsLocked)
    {
        static constexpr const char *  kPath   = "C:\\Disks\\big.2mg";
        static constexpr uint32_t      kBlocks = 65600;

        std::vector<Byte>  volume;
        FakeDiskFileIo     io;
        TwoImgHeader       header;



        AssertSucceeded (HfsWriter::Format (volume, kBlocks, "Big"));

        header.format     = TwoImgHeader::kFormatProDosOrder;
        header.blockCount = kBlocks;
        TwoImgContainer::Build (header, volume, io.files[kPath]);
        io.stamps[kPath] = FileStamp { io.files[kPath].size(), 100 };

        for (bool isLocked : { true, false })
        {
            CardVolumeEdit  edit;
            BlockBuffer     edited;
            std::string     refusal;
            HRESULT         hr      = S_OK;



            AssertSucceeded (TwoImgContainer::SetLocked (io.files[kPath], isLocked));

            Assert::IsTrue  (edit.TryOpen (io, kPath));
            AssertSucceeded (edit.GetVolume().Write (FilePath::Parse ("FILE"), PartitionCard::MakePayload (3000, 0x5A), edited));

            hr = edit.Commit (edited, refusal);

            Assert::AreEqual (isLocked ? HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT) : S_OK, hr);
            Assert::AreEqual (isLocked, refusal.find ("write-protected by the flag in its 2IMG header") != std::string::npos);
            Assert::AreEqual (isLocked, std::equal (volume.begin(), volume.end(), io.files[kPath].begin() + TwoImgContainer::kHeaderSize));
        }
    }


    //  The sentence for a failed card write includes the reason when one is known.
    TEST_METHOD (CardVolumeEdit_DescribeWriteFailure_IncludesTheReason)
    {
        std::string  denied  = CardVolumeEdit::DescribeWriteFailure (E_ACCESSDENIED);
        std::string  gone    = CardVolumeEdit::DescribeWriteFailure (HRESULT_FROM_WIN32 (ERROR_DEVICE_NOT_CONNECTED));
        std::string  other   = CardVolumeEdit::DescribeWriteFailure (E_FAIL);

        Assert::IsTrue   (denied.starts_with ("could not be written. The storage card broker"));
        Assert::IsTrue   (gone.starts_with ("could not be written. The card is no longer open"));
        Assert::AreEqual (std::string ("could not be written"), other);
    }


    TEST_METHOD (DescribePartition_TheRowsLabelOnTheCard)
    {
        FakeCardHost   host;
        PhysicalCards  cards (host);
        std::wstring   text;



        Assert::IsTrue (cards.DescribePartition (L"\\\\.\\PhysicalDrive2|#2.po").empty(), L"a card that isn't open");

        AssertSucceeded (cards.Open (2, nullptr));

        text = cards.DescribePartition (L"\\\\.\\PhysicalDrive2|#2.po");

        Assert::IsTrue (text.starts_with (L"Partition 2"), text.c_str());
        Assert::IsTrue (text.find (L" on Test Card") != std::wstring::npos, text.c_str());
        Assert::IsTrue (cards.DescribePartition (L"C:\\Disks\\vol.po").empty());
    }


    TEST_METHOD (FileIo_ReadsAPartitionPathFromTheCard)
    {
        FakeCardHost        host;
        PhysicalCards       cards (host);
        FakeDiskFileIo      unused;
        std::vector<Byte>   bytes;

        AssertSucceeded (cards.Open (2, nullptr));

        {
            PhysicalCardFileIo  io (unused, cards);

            AssertSucceeded (io.ReadAllBytes ("\\\\.\\PhysicalDrive2|#2.po", bytes));
            Assert::IsTrue (bytes == PartitionCard::GetSecond (host.card));
        }
    }


    //  A partition of a card in a reader opens in the disk inspector's block
    //  mode through the card's file access, its blocks read through the
    //  card's cache, and a block written there is on the card after a commit.
    TEST_METHOD (BlockImageFile_OpensAPartitionOfAnOpenCard)
    {
        static constexpr const char *  kPath = "\\\\.\\PhysicalDrive2|#2.po";



        FakeCardHost                     host;
        PhysicalCards                    cards (host);
        FakeDiskFileIo                   unused;
        std::unique_ptr<BlockImageFile>  file;
        std::wstring                     error;
        std::vector<Byte>                block (IBlockStore::kBlockBytes, 0);
        std::vector<Byte>                second;

        AssertSucceeded (cards.Open (2, nullptr));

        {
            PhysicalCardFileIo  io (unused, cards);

            Assert::IsTrue   (BlockImageFile::IsBlockImage (io, kPath), L"an 800K partition opens in block mode");
            AssertSucceeded  (BlockImageFile::Open (io, kPath, file, error));
            Assert::AreEqual (PartitionCard::kSecondBlocks, file->GetBlockCount());

            second = PartitionCard::GetSecond (host.card);

            AssertSucceeded (file->GetStore().ReadBlocks (2, 1, block));
            Assert::IsTrue  (std::equal (block.begin(), block.end(), second.begin() + 2 * IBlockStore::kBlockBytes), L"block 2 is the volume's directory");

            block.assign (IBlockStore::kBlockBytes, 0xA5);
            AssertSucceeded (file->GetStore().WriteBlocks (700, block));
            AssertSucceeded (file->GetStore().Commit());

            file.reset();
        }

        Assert::AreEqual ((Byte) 0xA5, host.store->GetBytes()[(size_t) (PartitionCard::kSecondStart + 700) * IBlockStore::kBlockBytes], L"the block is on the card");
    }


    TEST_METHOD (ListStorageCards_ListsRemovableDrivesWithTheirLayouts)
    {
        FakeCardHost                              host;
        PhysicalCards                             cards (host);
        std::vector<PhysicalCards::StorageCard>   found;

        host.hasUnmounted = false;

        AssertSucceeded (cards.ListStorageCards (found));
        Assert::AreEqual ((size_t) 1, found.size());
        Assert::AreEqual (2, found[0].drive.number);
        Assert::IsFalse (found[0].hasUnmounted);
        Assert::AreEqual (0, host.opens);
    }


    TEST_METHOD (FormatCardLabel_ReturnsTheModelAndSize)
    {
        PhysicalDrive  drive = FakeCardHost::MakeDrive (2, true);

        drive.bytes = 32ull * 1024 * 1024 * 1024;
        Assert::AreEqual (std::wstring (L"Storage card (Test Card, 32.0 GB)"), PhysicalCards::FormatCardLabel (drive));

        drive.model.clear();
        Assert::AreEqual (std::wstring (L"Storage card (32.0 GB)"), PhysicalCards::FormatCardLabel (drive));
    }


    //  An image of a partition gets its volume's name, or the card's model and
    //  the partition number when it has no volume name.
    TEST_METHOD (MakePartitionImageName_TheVolumeOrTheCardAndPartition)
    {
        PhysicalDrive  drive = FakeCardHost::MakeDrive (5, true);

        Assert::AreEqual (std::wstring (L"GAMES.po"),                PhysicalCards::MakePartitionImageName (L"Partition 2: GAMES", drive, 2));
        Assert::AreEqual (std::wstring (L"Test Card partition 3.po"), PhysicalCards::MakePartitionImageName (L"Partition 3", drive, 3));
        Assert::AreEqual (std::wstring (L"DOS _1.po"),               PhysicalCards::MakePartitionImageName (L"Partition 1: DOS *1", drive, 1), L"a file name can't have *");

        drive.model.clear();
        Assert::AreEqual (std::wstring (L"Card 5 partition 4.po"),   PhysicalCards::MakePartitionImageName (L"", drive, 4));
    }


    TEST_METHOD (Initialize_FailsForAFixedDriveAndClosesAnOpenCard)
    {
        FakeCardHost   host;
        PhysicalCards  cards (host);

        Assert::AreEqual (E_ACCESSDENIED, cards.Initialize (0, nullptr, 4));
        Assert::IsTrue (host.initialized.empty());

        AssertSucceeded (cards.Open (2, nullptr));
        AssertSucceeded (cards.Initialize (2, nullptr, 4));

        Assert::IsFalse (cards.IsOpen (2));
        Assert::AreEqual ((size_t) 1, host.initialized.size());
    }


    TEST_METHOD (Initialize_Fat32OverAFirstPartitionSkipsTheBroker)
    {
        FakeCardHost   host;
        PhysicalCards  cards (host);

        host.firstPartition = true;
        AssertSucceeded (cards.Initialize (2, nullptr, RawDeviceProtocol::kLayoutFat32));
        Assert::AreEqual ((size_t) 1, host.formatted.size());
        Assert::IsTrue (host.initialized.empty());

        host.firstPartition = false;
        AssertSucceeded (cards.Initialize (2, nullptr, RawDeviceProtocol::kLayoutFat32));
        Assert::AreEqual ((size_t) 1, host.initialized.size());
    }


    TEST_METHOD (Initialize_ReportsProgressAndIsBusyUntilDone)
    {
        FakeCardHost   host;
        PhysicalCards  cards (host);
        uint64_t       done      = 0;
        uint64_t       total     = 0;
        uint64_t       reported  = 0;
        bool           wasBusy   = false;
        HRESULT        openWhile = S_OK;

        host.onInitialize = [&] (const WriteProgress & progress)
        {
            progress (64, 256);
            wasBusy   = cards.TryGetWork (2, done, total);
            openWhile = cards.Open (2, nullptr);
        };

        AssertSucceeded (cards.Initialize (2, nullptr, 4, [&] (uint64_t doneBytes, uint64_t) { reported = doneBytes; }));

        Assert::IsTrue (wasBusy);
        Assert::AreEqual ((uint64_t) 64,  done);
        Assert::AreEqual ((uint64_t) 256, total);
        Assert::AreEqual ((uint64_t) 64,  reported);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_BUSY), openWhile);
        Assert::IsFalse (cards.TryGetWork (2, done, total));
        AssertSucceeded (cards.Open (2, nullptr));
    }


    TEST_METHOD (Open_ConfirmsBeforeStartingTheBrokerAndCancelsWhenDeclined)
    {
        FakeCardHost   host;
        PhysicalCards  cards (host);
        int            calls  = 0;
        bool           accept = false;

        cards.SetConfirmElevation ([&] (const PhysicalDrive &) { calls++; return accept; });

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_CANCELLED), cards.Open (2, nullptr));
        Assert::AreEqual (1, calls);

        accept = true;
        AssertSucceeded (cards.Open (2, nullptr));
        Assert::AreEqual (2, calls);

        host.brokerRunning = true;
        AssertSucceeded (cards.Open (2, nullptr));
        Assert::AreEqual (2, calls);
    }


    TEST_METHOD (FormatDrive_ReturnsTheModelAndSize)
    {
        PhysicalDrive  drive = FakeCardHost::MakeDrive (2, true);
        std::wstring   text  = PhysicalCards::FormatDrive (drive);

        Assert::IsTrue (text.find (L"Test Card") != std::wstring::npos);
    }
};