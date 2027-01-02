#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/FileMapTestImages.h"
#include "CassoExplorer/Model/DiskThumbnailWorker.h"
#include "Devices/Disk/FilePath.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskThumbnailTests
//
//  The preview's small platter and chips (FR-072, SC-009): the rings and
//  chips of an image, no thumbnail for one that does not open, the note for
//  a 3.5" WOZ, the block map and chips of an image of blocks, only the
//  newest selection's thumbnail taken, and a 140 KB image's thumbnail built
//  within 300 ms in Release.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskThumbnailTests)
{
public:

    static constexpr int  kWaitMs = 5000;



    //  A builder that blocks on the request for `heldPath` until LetGo, and
    //  counts the notifications.
    struct HeldBuilder
    {
        std::mutex               lock;
        std::condition_variable  changed;
        std::wstring             heldPath;
        bool                     isHeld    = false;
        bool                     isLetGo   = false;
        int                      notified  = 0;

        DiskThumbnailResult Build (const std::wstring & path)
        {
            DiskThumbnailResult           result;
            std::unique_lock<std::mutex>  guard (lock);

            if (path == heldPath)
            {
                isHeld = true;
                changed.notify_all();
                changed.wait_for (guard, std::chrono::milliseconds (kWaitMs), [this] () { return isLetGo; });
            }

            result.path     = path;
            result.isOpened = true;
            return result;
        }

        void Notify()
        {
            std::lock_guard<std::mutex>  guard (lock);

            notified++;
            changed.notify_all();
        }

        //  True once `test` is true, false after kWaitMs.
        bool WaitFor (const std::function<bool()> & test)
        {
            std::unique_lock<std::mutex>  guard (lock);

            return changed.wait_for (guard, std::chrono::milliseconds (kWaitMs), test);
        }

        void LetGo()
        {
            std::lock_guard<std::mutex>  guard (lock);

            isLetGo = true;
            changed.notify_all();
        }
    };



    TEST_METHOD (ADiskImageGivesItsRingsAndChips)
    {
        DiskThumbnailResult  result = DiskThumbnailWorker::BuildFromBytes (FileMapTestImages::MakeDos33(), L"C:\\Disks\\master.dsk");



        Assert::IsTrue  (result.isOpened);
        Assert::IsFalse (result.is35);
        Assert::IsNotNull (result.analysis.get());
        Assert::IsFalse (result.chips.empty());
        Assert::AreEqual (static_cast<int> (SummaryChipKind::FileSystemName), static_cast<int> (result.chips[0].kind), L"the file system chip first, as in the status band");
        Assert::AreEqual (std::wstring (L"DOS 3.3"), result.chips[0].text);
        Assert::IsTrue  (std::any_of (result.levels.begin(), result.levels.end(), [] (const auto & levels) { return levels != nullptr; }), L"each record's ring levels");
    }



    //  The kind of the first sector's boot code is read from the image.
    TEST_METHOD (AnAppleIIIDiskGivesItsChip)
    {
        const Byte           kSos[]      = { 0x4C, 0x6E, 0xA0, 'S', 'O', 'S', ' ', 'B', 'O', 'O', 'T' };
        const Byte           kRegister[] = { 0x78, 0xD8, 0xA9, 0x77, 0x8D, 0xDF, 0xFF };
        vector<Byte>         sos         = FileMapTestImages::MakeProDos();
        vector<Byte>         machine     (sos.size());
        DiskThumbnailResult  result;



        std::copy (std::begin (kSos),      std::end (kSos),      sos.begin());
        std::copy (std::begin (kRegister), std::end (kRegister), machine.begin());

        result = DiskThumbnailWorker::BuildFromBytes (sos, L"C:\\Disks\\basic.po");
        Assert::IsFalse  (result.chips.empty());
        Assert::AreEqual (std::wstring (L"SOS"), result.chips[0].text);

        result = DiskThumbnailWorker::BuildFromBytes (machine, L"C:\\Disks\\confidence.dsk");
        Assert::IsFalse  (result.chips.empty());
        Assert::AreEqual (std::wstring (L"Apple ///"), result.chips[0].text);
    }



    TEST_METHOD (AnImageThatDoesNotOpenGetsNoThumbnail)
    {
        DiskThumbnailResult  result = DiskThumbnailWorker::BuildFromBytes (vector<Byte> (300, 0x42), L"C:\\Disks\\junk.woz");



        Assert::IsFalse (result.isOpened, L"only the error is in the preview");
        Assert::IsTrue  (result.chips.empty());
    }



    TEST_METHOD (A35InchWozGetsTheNote)
    {
        static constexpr size_t  kBitCount = 51200;

        vector<Byte>         image;
        WozSyntheticTrack    track;
        DiskThumbnailResult  result;
        size_t               info  = 0;



        track.data.assign ((kBitCount + 7) / 8, 0xFF);
        track.bitCount      = kBitCount;
        track.quarterTracks = { 0 };
        AssertSucceeded (WozLoader::BuildSyntheticV21 ({ track }, image));

        info = WozLoader::kHeaderSize;

        while (info + 4 <= image.size() && memcmp (image.data() + info, "INFO", 4) != 0)
        {
            info++;
        }

        image[info + 8 + WozLoader::kInfoOffsetDiskType] = WozLoader::kDiskType35;
        std::fill (image.begin() + 8, image.begin() + 12, Byte (0));
        result = DiskThumbnailWorker::BuildFromBytes (image, L"C:\\Disks\\mac.woz");

        Assert::IsTrue (result.isOpened);
        Assert::IsTrue (result.is35, L"the note in place of the platter and chips");
        Assert::IsTrue (result.chips.empty());
    }



    TEST_METHOD (AnImageOfBlocksGivesItsMapAndChips)
    {
        static constexpr size_t   kBlocks      = 1600;
        static constexpr size_t   kSeedBytes   = 300;
        static constexpr Byte     kFill        = 0x5A;
        static constexpr Word     kLoadAddress = 0x2000;
        static constexpr int64_t  kTime        = 1'700'000'000;

        FakeDiskFileIo       io;
        vector<Byte>         volume (kBlocks * BlockImageFile::kBlockBytes, 0);
        vector<Byte>         written;
        FilePayload          payload;
        DiskThumbnailResult  result;



        AssertSucceeded (ProDosSkeleton::Write (volume, "CARDVOL"));

        payload.bytes.assign (kSeedBytes, kFill);
        payload.type           = ProDosVolume::kTypeBinary;
        payload.loadAddress    = kLoadAddress;
        payload.hasLoadAddress = true;
        AssertSucceeded (ProDosVolume (volume).Write (FilePath::Parse ("SEED"), payload, written));

        io.files["card.po"]  = written;
        io.stamps["card.po"] = { written.size(), kTime };

        result = DiskThumbnailWorker::BuildBlocks (io, L"card.po");

        Assert::IsTrue    (result.isOpened);
        Assert::IsNotNull (result.blocks.get(), L"the block map is drawn from the model");
        Assert::AreEqual  ((uint32_t) kBlocks, result.blocks->GetBlockCount());
        Assert::IsTrue    (result.chips.size() >= 4);
        Assert::AreEqual  (std::wstring (L"ProDOS"),       result.chips[0].text);
        Assert::AreEqual  (std::wstring (L"1,600 blocks"), result.chips[1].text, L"the volume name is above the catalog, not a chip");
        Assert::AreEqual  (static_cast<int> (SummaryChipKind::BlocksUsed), static_cast<int> (result.chips[2].kind));
        Assert::AreEqual  (static_cast<int> (SummaryChipKind::Files),      static_cast<int> (result.chips[3].kind));
        Assert::AreEqual  (std::wstring (L"1 file"),        result.chips[3].text);
        Assert::IsFalse   (result.chips[2].isBad);
    }



    TEST_METHOD (ASmallVolumeInALargeImageIsCountedAtItsSize)
    {
        static constexpr size_t   kVolumeBlocks = 1600;
        static constexpr size_t   kImageBlocks  = 3200;
        static constexpr int64_t  kTime         = 1'700'000'000;

        FakeDiskFileIo       io;
        vector<Byte>         volume (kVolumeBlocks * BlockImageFile::kBlockBytes, 0);
        vector<Byte>         image  (kImageBlocks * BlockImageFile::kBlockBytes, 0);
        DiskThumbnailResult  result;



        AssertSucceeded (ProDosSkeleton::Write (volume, "SMALL"));
        std::copy (volume.begin(), volume.end(), image.begin());

        io.files["part.po"]  = image;
        io.stamps["part.po"] = { image.size(), kTime };

        result = DiskThumbnailWorker::BuildBlocks (io, L"part.po");

        Assert::IsTrue   (result.isOpened);
        Assert::IsTrue   (result.chips.size() >= 2);
        Assert::AreEqual (std::wstring (L"1,600 blocks"), result.chips[1].text);
    }



    TEST_METHOD (AnImageOfBlocksThatDoesNotOpenGetsNoBlockMap)
    {
        FakeDiskFileIo       io;
        DiskThumbnailResult  result;



        result = DiskThumbnailWorker::BuildBlocks (io, L"missing.po");

        Assert::IsFalse  (result.isOpened);
        Assert::IsNull   (result.blocks.get());
        Assert::IsTrue   (result.chips.empty());
    }



    TEST_METHOD (OnlyTheNewestSelectionsThumbnailIsTaken)
    {
        HeldBuilder          builder;
        DiskThumbnailResult  result;



        builder.heldPath = L"A.dsk";

        {
            DiskThumbnailWorker  worker ([&builder] () { builder.Notify(); }, [&builder] (const std::wstring & path) { return builder.Build (path); });

            (void) worker.Request (L"A.dsk");
            Assert::IsTrue (builder.WaitFor ([&builder] () { return builder.isHeld; }), L"A is being built");

            (void) worker.Request (L"B.dsk");
            builder.LetGo();
            Assert::IsTrue (builder.WaitFor ([&builder] () { return builder.notified > 0; }));

            Assert::IsTrue  (worker.TakeResult (result));
            Assert::AreEqual (std::wstring (L"B.dsk"), result.path, L"A's thumbnail was dropped when it finished");
            Assert::AreEqual (1, builder.notified);
            Assert::IsFalse (worker.TakeResult (result), L"each result is taken once");
        }
    }



    TEST_METHOD (ASelectionThatLeavesTheImagesDropsItsThumbnail)
    {
        HeldBuilder          builder;
        DiskThumbnailResult  result;



        builder.heldPath = L"A.dsk";

        {
            DiskThumbnailWorker  worker ([&builder] () { builder.Notify(); }, [&builder] (const std::wstring & path) { return builder.Build (path); });

            (void) worker.Request (L"A.dsk");
            Assert::IsTrue (builder.WaitFor ([&builder] () { return builder.isHeld; }));

            worker.Cancel();
            builder.LetGo();
        }

        Assert::AreEqual (0, builder.notified);
    }



    //  SC-009: the thumbnail of a 140 KB image is built within 300 ms. A
    //  wall-clock limit fails on a busy machine, so the OnDemand_ prefix
    //  excludes it from the suite; run it by name to measure SC-009.
    TEST_METHOD (OnDemand_A140KbThumbnailIsBuiltWithin300Ms)
    {
#ifdef _DEBUG
        Logger::WriteMessage (L"SC-009 is measured in Release only");
#else
        vector<Byte>         image     = FileMapTestImages::MakeDos33();
        LARGE_INTEGER        frequency = {};
        LARGE_INTEGER        start     = {};
        LARGE_INTEGER        end       = {};
        double               ms        = 0;
        DiskThumbnailResult  result;



        QueryPerformanceFrequency (&frequency);
        QueryPerformanceCounter   (&start);
        result = DiskThumbnailWorker::BuildFromBytes (image, L"C:\\Disks\\master.dsk");
        QueryPerformanceCounter   (&end);
        ms = 1000.0 * static_cast<double> (end.QuadPart - start.QuadPart) / static_cast<double> (frequency.QuadPart);

        Logger::WriteMessage (std::format (L"140 KB thumbnail took {:.1f} ms", ms).c_str());
        Assert::IsTrue (result.isOpened);
        Assert::IsTrue (ms < 300.0);
#endif
    }
};
