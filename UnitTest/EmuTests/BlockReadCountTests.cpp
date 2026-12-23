#include "Pch.h"

#include "../EhmTestHelper.h"
#include "BlockCountRig.h"
#include "FakeDiskFileIo.h"
#include "PartitionCard.h"
#include "CassoExplorer/Model/DiskOperations.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/BlockImage.h"
#include "Devices/Disk/FilePath.h"
#include "Devices/Disk/Partitions/PhysicalCardFileIo.h"
#include "Devices/Disk/Partitions/PhysicalCards.h"
#include "Machines/Apple2/Common/HfsVolume.h"
#include "Machines/Apple2/Common/HfsWriter.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "SparseBlockStore.h"
#include "SparseHfsDisk.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockReadCountTests
//
//  The blocks a listing and a copy read and write on a full ProDOS volume,
//  on a 1 GB HFS volume, and on a ProDOS and an HFS partition of a card
//  through Casso Explorer's DiskOperations. The blocks are counted by
//  BlockCountRig.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockReadCountTests)
{
public:

    static constexpr uint32_t  kPartitionBlocks = 2048;
    static constexpr uint32_t  kFirstStart      = 8;
    static constexpr uint32_t  kSecondStart     = kFirstStart + kPartitionBlocks;
    static constexpr uint32_t  kCardBlocks      = kSecondStart + PartitionCard::kSecondBlocks;
    static constexpr size_t    kFillFiles       = 4;
    static constexpr size_t    kFreeBlocks      = 200;
    static constexpr size_t    kIndexBlocks     = 8;                       // a file's master and index blocks, and room to spare
    static constexpr size_t    kCardReadLimit   = kPartitionBlocks / 4;    // each file's index blocks are read for the allocation check, 16 blocks at a time



    //  A ProDOS volume with files in its root, filled to within a few
    //  hundred blocks of its end.
    static std::vector<Byte> MakeFullVolume()
    {
        std::vector<Byte>  image     = PartitionCard::MakeProDos (kPartitionBlocks, "FULL");
        std::vector<Byte>  next;
        size_t             fileBytes = ((kPartitionBlocks - kFreeBlocks) / kFillFiles - kIndexBlocks) * IBlockStore::kBlockBytes;



        for (size_t i = 0; i < kFillFiles; i++)
        {
            AssertSucceeded (ProDosVolume (image).Write (FilePath::Parse (std::format ("FILE{}", i)), PartitionCard::MakePayload (fileBytes, (Byte) (i + 1)), next));
            image = std::move (next);
        }

        return image;
    }



    //  An HFS volume with files in its root.
    static std::vector<Byte> MakeHfsVolume()
    {
        constexpr size_t  kFiles = 8;

        std::vector<Byte>  image;



        AssertSucceeded (HfsWriter::Format (image, kPartitionBlocks, "First"));

        for (size_t i = 0; i < kFiles; i++)
        {
            AssertSucceeded (HfsWriter::Write (image, FilePath::Parse (std::format ("File {}", i)), BlockCountRig::MakeFile (BlockCountRig::kFileBytes * (i + 1), (Byte) i)));
        }

        return image;
    }



    //  A MicroDrive card with `first` in its first partition and a small
    //  ProDOS volume in its second.
    static std::vector<Byte> MakeCard (const std::vector<Byte> & first)
    {
        std::vector<Byte>  card ((size_t) kCardBlocks * IBlockStore::kBlockBytes, 0);



        card[0]    = 0xCA;
        card[1]    = 0xCC;
        card[0x0C] = 2;

        PartitionCard::WriteLong (card, 0x20, kFirstStart);
        PartitionCard::WriteLong (card, 0x40, kPartitionBlocks);
        PartitionCard::WriteLong (card, 0x24, kSecondStart);
        PartitionCard::WriteLong (card, 0x44, PartitionCard::kSecondBlocks);

        PartitionCard::Place (card, kFirstStart,  first);
        PartitionCard::Place (card, kSecondStart, PartitionCard::MakeSecondVolume());

        return card;
    }



    //  A copy of a 10 KB file onto the card's first partition, as a drop in
    //  Casso Explorer writes it, and the file read back.
    static void CheckCopyOntoCard (const std::vector<Byte> & first, const char * newFile)
    {
        BlockCountRig::CardHost      host (MakeCard (first));
        PhysicalCards                cards (host);
        std::vector<PartitionEntry>  entries;
        PartitionLayoutKind          kind      = PartitionLayoutKind::None;
        FakeDiskFileIo               unused;
        FilePayload                  file      = BlockCountRig::MakeFile (BlockCountRig::kFileBytes, 9);
        FilePayload                  back;
        std::string                  partition;
        DiskOperations::Result       result;



        AssertSucceeded  (cards.Open (2, nullptr));
        AssertSucceeded  (cards.ListPartitions (2, kind, entries));
        Assert::AreEqual ((size_t) 2, entries.size());

        partition = PhysicalCards::MakeCardPath (2) + "|" + entries[0].step;

        PhysicalCardFileIo  io (unused, cards);
        DiskOperations      ops (io);

        host.store.blocksRead    = 0;
        host.store.blocksWritten = 0;

        result = ops.WritePayload (partition, newFile, file);
        Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (result.message).c_str());

        Logger::WriteMessage (std::format ("The copy read {} blocks of the card and wrote {}\n", host.store.blocksRead, host.store.blocksWritten).c_str());

        Assert::IsTrue (host.store.blocksRead < kCardReadLimit, L"the copy reads the blocks it touches, not the partition");
        Assert::IsTrue (host.store.blocksWritten > 0);
        Assert::IsTrue (host.store.blocksWritten < BlockCountRig::kBlockLimit, L"and writes fewer than 64");

        result = ops.Read (partition, newFile, back, 0);
        Assert::IsTrue (result.Succeeded(), TextEncoding::NarrowToWide (result.message).c_str());
        Assert::IsTrue (back.bytes == file.bytes, L"the file reads back");
    }



    TEST_METHOD (FullProDos_ListsAndCopiesInFewerThan64Blocks)
    {
        BlockCountRig::CountOnCard (MakeFullVolume(), "ProDOS", "NEW.FILE", [] (const BlockImage & blocks) { return std::make_unique<ProDosVolume> (blocks); });
    }



    TEST_METHOD (CopyOntoAFullCardPartition_ReadsOnlyTheBlocksItTouches)
    {
        CheckCopyOntoCard (MakeFullVolume(), "NEW.FILE");
    }



    //  The catalog and extents files are read whole, and the rest of the
    //  partition isn't read.
    TEST_METHOD (CopyOntoAnHfsCardPartition_ReadsOnlyTheBlocksItTouches)
    {
        CheckCopyOntoCard (MakeHfsVolume(), "New File");
    }


    //  The builder's volume is the one HfsWriter::Format makes, at a size
    //  that takes little memory. Only the time it was last modified can differ.
    TEST_METHOD (SparseHfsVolume_MatchesAFormattedOne)
    {
        constexpr size_t  kModifiedAt    = 6;
        constexpr size_t  kModifiedBytes = 4;

        std::vector<Byte>                  formatted;
        std::vector<Byte>                  sparse;
        std::unique_ptr<SparseBlockStore>  store;
        size_t                             copy      = ((size_t) kPartitionBlocks - 2) * IBlockStore::kBlockBytes;



        AssertSucceeded (HfsWriter::Format (formatted, kPartitionBlocks, "Big"));

        store = SparseHfsDisk::Make (kPartitionBlocks, "Big", HfsBTree::GetLong (formatted, SparseHfsDisk::kMdbOffset + 2));

        sparse.resize (formatted.size());
        AssertSucceeded (store->ReadBlocks (0, kPartitionBlocks, sparse));

        for (size_t mdb : { SparseHfsDisk::kMdbOffset, copy })
        {
            std::fill_n (formatted.begin() + (ptrdiff_t) (mdb + kModifiedAt), kModifiedBytes, (Byte) 0);
            std::fill_n (sparse.begin()    + (ptrdiff_t) (mdb + kModifiedAt), kModifiedBytes, (Byte) 0);
        }

        Assert::IsTrue (formatted == sparse);
    }



    //  A 1 GB volume, whose catalog and extents files are 8 MB each.
    TEST_METHOD (OneGigabyteHfs_ListsAndCopiesInFewerThan64Blocks)
    {
        constexpr uint32_t  kGigabyteBlocks = 1024 * 1024 * 1024 / (uint32_t) IBlockStore::kBlockBytes;
        constexpr uint32_t  kCreated        = 3000000000;
        constexpr size_t    kFiles          = 3;

        std::vector<std::pair<std::string, FilePayload>>  files;
        std::unique_ptr<SparseBlockStore>                 store = SparseHfsDisk::Make (kGigabyteBlocks, "Big", kCreated);



        for (size_t i = 0; i < kFiles; i++)
        {
            files.emplace_back (std::format ("File {}", i), BlockCountRig::MakeFile (BlockCountRig::kFileBytes * (i + 1), (Byte) i));
        }

        SparseHfsDisk::AddFiles (*store, files);

        BlockCountRig::CountOnCard (std::move (store), "1 GB HFS", "New File", [] (const BlockImage & blocks) { return std::make_unique<HfsVolume> (blocks); });
    }
};
