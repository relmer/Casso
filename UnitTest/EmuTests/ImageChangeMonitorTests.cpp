#include "Pch.h"

#include "Debugger/Reverse/DiskFileChange.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/ISavedImageDrive.h"
#include "Devices/Disk/SavedImage.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "EmuTests/FakeDiskFileIo.h"
#include "EmuTests/TestMachine.h"
#include "EmuTests/Woz35Builder.h"
#include "Floppy35Tests/Sony35TestDrive.h"
#include "HResultAssert.h"
#include "Shell/ImageChangeMonitor.h"
#include "Shell/MachineStorage.h"
#include "Shell/SavedImageLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace Sony35TestDrive;





////////////////////////////////////////////////////////////////////////////////
//
//  ImageChangeMonitorTests
//
//  A hard disk's or 3.5-inch disk's file changed by another program while the
//  machine runs.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ImageChangeMonitorTests)
{
public:

    static constexpr int           kSlot      = 5;
    static constexpr uint32_t      kBlocks    = 4096;
    static constexpr uint32_t      kMarkBlock = 9;
    static constexpr size_t        kBlock     = BlockDeviceMedia::kBlockBytes;
    static constexpr Byte          kOutside   = 0xCC;
    static constexpr Byte          kGuest     = 0x11;
    static constexpr const char  * kPath      = "C:\\Disks\\Work.hdv";


    //  A machine with one storage card, whose changes the monitor reports.
    struct Rig
    {
        FakeDiskFileIo                       io;
        std::unique_ptr<TestMachine>         machine;
        std::unique_ptr<ImageChangeMonitor>  monitor;
        std::vector<RestoredImage>           reports;
        std::vector<DiskFileChange>          changes;     // for the disk log
        int64_t                              nowMs   = 0;



        Rig (const char * card, const char * device, const std::string & path, std::optional<uint64_t> badOffset = std::nullopt)
        {
            TestMachine::BlockCard  config;
            PortConfig              port;



            port.device   = device;
            port.image    = path;
            config.slot   = kSlot;
            config.device = card;
            config.ports  = { port };

            io.files[kPath]     = std::vector<Byte> (kBlocks * kBlock, 0);
            io.stamps[kPath]    = FileStamp { io.files[kPath].size(), 1 };
            io.files[kOldPath]  = std::vector<Byte> (kDiskBytes, kOldMark);
            io.stamps[kOldPath] = FileStamp { kDiskBytes, 1 };

            if (path == kWozPath)
            {
                io.files[kWozPath]  = Woz35Builder::Build (std::vector<Byte> (kDiskBytes, kOldMark));
                io.stamps[kWozPath] = FileStamp { io.files[kWozPath].size(), 1 };
            }

            if (std::string_view (device) == kpszSider10Device)
            {
                io.files[kPath]  = std::vector<Byte> (BlockDeviceMedia::kSider10MbBlocks * kBlock, 0);
                io.stamps[kPath] = FileStamp { io.files[kPath].size(), 1 };
            }

            io.badOffset = badOffset;

            machine = std::make_unique<TestMachine> ("Apple2eEnhanced", TestMachine::Slots::Empty, std::vector<TestMachine::BlockCard> { config }, io);
            monitor = std::make_unique<ImageChangeMonitor> (machine->GetStorage());

            machine->GetStorage().SetImageListener      ([this] (const RestoredImage & image)   { reports.push_back (image); });
            machine->GetStorage().SetFileChangeListener ([this] (const DiskFileChange & change) { changes.push_back (change); });
        }


        void CheckChanges (std::initializer_list<ChangeAction> actions)
        {
            Assert::IsTrue (std::ranges::equal (changes, actions, {}, &DiskFileChange::action), L"the disk log's rows");
        }


        BlockDeviceMedia & GetHardDisk()
        {
            BlockDeviceMedia  * media = dynamic_cast<BlockDeviceMedia *> (machine->GetStorage().FindImageDrive (true, kSlot, 0));



            Assert::IsNotNull (media);
            Assert::IsTrue    (media->IsAttached());

            return *media;
        }


        Sony35Drive & GetFloppy()
        {
            Sony35Drive  * drive = machine->GetStorage().FindFloppy35 (kSlot, 0);



            Assert::IsNotNull (drive);
            Assert::IsTrue    (drive->HasDisk());

            return *drive;
        }


        void Write (Byte value)
        {
            AssertSucceeded (GetHardDisk().WriteBlock (kMarkBlock, std::vector<Byte> (kBlock, value)), L"WriteBlock");
        }


        Byte Read()
        {
            std::vector<Byte>  block (kBlock, 0);



            AssertSucceeded (GetHardDisk().ReadBlock (kMarkBlock, block), L"ReadBlock");

            return block[0];
        }


        void ChangeOutside (const std::string & path, size_t offset)
        {
            io.files[path][offset] = kOutside;
            io.stamps[path].modifiedUnix += 50;
        }


        //  Long enough for a change to be found and to settle.
        void Wait()
        {
            for (int i = 0; i < 4; i++)
            {
                nowMs += ImageChangeMonitor::kPollMs;
                monitor->Check (nowMs);
            }
        }
    };


    TEST_METHOD (AChangedScsiDiskIsAskedAbout)
    {
        CheckChangedHardDisk (kpszAppleScsiCardDevice, kpszHd20scDevice, DiskLoad::Drive::Scsi);
    }


    TEST_METHOD (AChangedProFileIsAskedAbout)
    {
        CheckChangedHardDisk (kpszProFileCardDevice, kpszProFile5Device, DiskLoad::Drive::ProFile);
    }


    TEST_METHOD (AChangedSiderIsAskedAbout)
    {
        CheckChangedHardDisk (kpszSiderCardDevice, kpszSider10Device, DiskLoad::Drive::Sider);
    }


    static void CheckChangedHardDisk (const char * card, const char * device, DiskLoad::Drive type)
    {
        Rig           rig   (card, device, kPath);
        std::wstring  error;



        Assert::AreEqual<int> (0, rig.Read());
        rig.ChangeOutside (kPath, kMarkBlock * kBlock);
        rig.Wait();

        Assert::AreEqual ((size_t) 1, rig.reports.size(), L"one prompt");
        Assert::IsTrue   (rig.reports[0].file == RestoredImageFile::Changed);
        Assert::IsTrue   (rig.reports[0].found == ChangeFound::WhileRunning);
        Assert::IsTrue   (rig.reports[0].isInMemory && rig.reports[0].isInDrive && rig.reports[0].isHardDisk);
        Assert::IsTrue   (rig.reports[0].newPath.empty());
        Assert::AreEqual (kSlot, rig.reports[0].slot);
        Assert::AreEqual<int> (0, rig.Read(), L"the guest's disk until the answer");
        rig.CheckChanges ({ ChangeAction::Ask });
        Assert::IsTrue   (rig.changes[0].type == type);
        Assert::AreEqual (kSlot, rig.changes[0].slot);
        Assert::AreEqual (std::string (kPath), rig.changes[0].path);
        Assert::AreEqual ((uint64_t) rig.io.stamps[kPath].modifiedUnix, rig.changes[0].modified);

        //  The guest writes while the prompt is up.
        rig.Write (kGuest);
        AssertSucceeded (rig.GetHardDisk().Flush(), L"Flush");
        rig.Wait();
        Assert::AreEqual ((size_t) 1, rig.reports.size());
        Assert::AreEqual<int> (kOutside, rig.io.files[kPath][kMarkBlock * kBlock]);

        //  "Insert the modified disk". The guest's writes are in no file, so
        //  its disk goes to a new one.
        AssertSucceeded (rig.machine->GetStorage().ReloadImage (true, kSlot, 0, kPath, error), L"ReloadImage");
        Assert::AreEqual<int> (kOutside, rig.Read());
        rig.Wait();
        CheckSavedCopy   (rig, 2);
        rig.CheckChanges ({ ChangeAction::Ask, ChangeAction::PreserveCopy, ChangeAction::Restart });
    }


    //  The last of `count` reports is the guest's hard disk, saved to a new
    //  file as it left the drive.
    static void CheckSavedCopy (Rig & rig, size_t count)
    {
        Assert::AreEqual (count, rig.reports.size());
        Assert::IsTrue   (rig.reports.back().file == RestoredImageFile::Changed);
        Assert::IsFalse  (rig.reports.back().isInDrive);
        Assert::AreEqual (std::string (kPath), rig.reports.back().path);
        Assert::AreEqual<int> (kGuest, rig.io.files.at (rig.reports.back().newPath)[kMarkBlock * kBlock]);
    }


    static std::vector<Byte> GetLastCopy (Rig & rig)
    {
        return rig.io.files.at (rig.reports.at (rig.reports.size() - 1).newPath);
    }


    //  The user picks the changed file, and the guest wrote nothing.
    TEST_METHOD (AChangedFileThatReplacesADiskWithoutWritesHasNoCopy)
    {
        Rig           rig   (kpszAppleScsiCardDevice, kpszHd20scDevice, kPath);
        size_t        files = 0;
        std::wstring  error;



        rig.ChangeOutside (kPath, kMarkBlock * kBlock);
        rig.Wait();
        files = rig.io.files.size();

        AssertSucceeded (rig.machine->GetStorage().ReloadImage (true, kSlot, 0, kPath, error), L"ReloadImage");
        Assert::AreEqual ((size_t) 1, rig.reports.size());
        Assert::AreEqual (files, rig.io.files.size());
    }


    TEST_METHOD (AHardDiskStaysWhenItsWritesCanNotBeSavedBeforeTheReload)
    {
        Rig           rig   (kpszAppleScsiCardDevice, kpszHd20scDevice, kPath);
        std::wstring  error;
        HRESULT       hr    = S_OK;



        rig.ChangeOutside (kPath, 0);
        rig.Wait();
        rig.Write (kGuest);

        rig.io.failNextWrite = true;
        hr = rig.machine->GetStorage().ReloadImage (true, kSlot, 0, kPath, error);

        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual (std::wstring (L"\"Work.hdv\" has changes that couldn't be saved, so the disk wasn't changed."), error);
        Assert::AreEqual<int> (kGuest, rig.Read());
        Assert::AreEqual ((size_t) 1, rig.reports.size());

        AssertSucceeded  (rig.machine->GetStorage().ReloadImage (true, kSlot, 0, kPath, error), L"ReloadImage");
        CheckSavedCopy (rig, 2);
    }


    //  The changed file is no disk, so the drive has the guest's disk, which
    //  is on its new file.
    TEST_METHOD (AHardDiskSavedBeforeAFailedReloadIsOnItsNewFile)
    {
        Rig           rig   (kpszAppleScsiCardDevice, kpszHd20scDevice, kPath);
        std::wstring  error;
        HRESULT       hr    = S_OK;



        rig.io.files[kPath].resize (kBlock + 1);
        rig.io.stamps[kPath] = FileStamp { kBlock + 1, 60 };
        rig.Wait();
        rig.Write (kGuest);

        hr = rig.machine->GetStorage().ReloadImage (true, kSlot, 0, kPath, error);

        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual ((size_t) 2, rig.reports.size());
        Assert::IsTrue   (rig.reports[1].isInDrive);
        Assert::AreEqual (rig.reports[1].newPath, rig.GetHardDisk().GetPath());
        Assert::AreEqual<int> (kGuest, rig.Read());
    }


    //  A disk that is only in memory is lost when another one replaces it.
    TEST_METHOD (AHardDiskInMemoryIsSavedBeforeAnotherOneIsAttached)
    {
        const std::string  other = "C:\\Disks\\Other.hdv";
        Rig                rig   (kpszAppleScsiCardDevice, kpszHd20scDevice, kPath);
        std::vector<Byte>  before;
        std::wstring       error;



        before               = rig.io.files[kPath];
        rig.io.files[other]  = std::vector<Byte> (kBlocks * kBlock, 0);
        rig.io.stamps[other] = FileStamp { kBlocks * kBlock, 1 };

        rig.ChangeOutside (kPath, 0);
        rig.Wait();
        AssertSucceeded  (rig.machine->GetStorage().AttachHardDisk (kSlot, 0, other, error), L"AttachHardDisk");

        Assert::AreEqual ((size_t) 2, rig.reports.size());
        Assert::IsTrue   (GetLastCopy (rig) == before);
    }


    //  A machine switch or exit, after a state with the disk was saved, or
    //  with no state.
    TEST_METHOD (ADiskInMemoryIsSavedWhenNoStateHasIt)
    {
        Rig                                        rig     (kpszAppleScsiCardDevice, kpszHd20scDevice, kPath);
        std::vector<MachineStorage::UnsavedImage>  unsaved;
        HRESULT                                    hr      = S_OK;



        rig.ChangeOutside (kPath, 0);
        rig.Wait();
        rig.Write (kGuest);

        AssertSucceeded  (rig.machine->GetStorage().FlushImages (ImageFlush::File, unsaved), L"FlushImages");
        Assert::AreEqual ((size_t) 1, rig.reports.size());

        rig.io.failNextWrite = true;
        hr = rig.machine->GetStorage().FlushImages (ImageFlush::Whole, unsaved);
        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual ((size_t) 1, unsaved.size());
        Assert::IsTrue   (unsaved[0].isHardDisk && unsaved[0].slot == kSlot && unsaved[0].drive == 0);
        Assert::AreEqual (std::string (kPath), unsaved[0].path);

        AssertSucceeded  (rig.machine->GetStorage().FlushImages (ImageFlush::Whole, unsaved), L"FlushImages");
        Assert::IsTrue   (unsaved.empty());
        CheckSavedCopy (rig, 2);

        //  On its new file now.
        AssertSucceeded  (rig.machine->GetStorage().FlushImages (ImageFlush::Whole, unsaved), L"FlushImages");
        Assert::AreEqual ((size_t) 2, rig.reports.size());
    }


    TEST_METHOD (AnEjectedFloppyInMemoryIsSaved)
    {
        CheckEjectFromMemory (kOldPath);
    }


    TEST_METHOD (AnEjectedWozFloppyInMemoryIsSaved)
    {
        CheckEjectFromMemory (kWozPath);
    }


    //  Another program's version of the floppy at `path`. For a WOZ it is the
    //  same image with one byte of track 0 changed and no checksum, which is a
    //  valid file and much quicker to make than a new one.
    static std::vector<Byte> MakeChangedFloppy (Rig & rig, const std::string & path)
    {
        constexpr size_t   kCrcOffset = 8;
        constexpr size_t   kCrcBytes  = 4;
        constexpr size_t   kTrack0    = 1536;
        std::vector<Byte>  changed (kDiskBytes, kNewMark);



        if (path == kWozPath)
        {
            changed = rig.io.files.at (path);
            std::fill_n (changed.begin() + kCrcOffset, kCrcBytes, (Byte) 0);
            changed[kTrack0 + kBlock] ^= 0xFF;
        }

        return changed;
    }


    static void CheckEjectFromMemory (const char * path)
    {
        Rig                rig     (kpszLironCardDevice, kpszUniDisk35Device, path);
        std::vector<Byte>  changed = MakeChangedFloppy (rig, path);
        HRESULT            hr      = S_OK;



        rig.io.files[path]  = changed;
        rig.io.stamps[path] = FileStamp { changed.size(), 60 };
        rig.Wait();
        Assert::IsTrue (rig.GetFloppy().IsInMemory());
        WriteTrack (rig.GetFloppy(), kWriteMark, false);

        rig.io.failNextWrite = true;
        hr = rig.machine->GetStorage().EjectFloppy35 (kSlot, 0);
        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual (kWriteMark, Sony35TestDrive::ReadMark (rig.GetFloppy()), L"the disk is in the drive");
        CheckNotEjected  (rig, 2, path);

        //  The guest's eject.
        rig.io.failNextWrite = true;
        Sony35TestDrive::Command (rig.GetFloppy(), Sony35TestDrive::kCmdEject);
        rig.GetFloppy().Advance  (1'000'000'000);
        CheckNotEjected  (rig, 3, path);

        AssertSucceeded  (rig.machine->GetStorage().EjectFloppy35 (kSlot, 0), L"EjectFloppy35");
        CheckFloppyCopy  (rig, 4);
    }


    static void CheckNotEjected (Rig & rig, size_t reportCount, const char * path)
    {
        Assert::AreEqual (reportCount, rig.reports.size());
        Assert::IsTrue   (rig.reports.back().file == RestoredImageFile::NotEjected);
        Assert::IsTrue   (rig.reports.back().isInMemory);
        Assert::AreEqual (std::string (path), rig.reports.back().path);
        Assert::IsTrue   (rig.GetFloppy().HasDisk());
    }


    //  The last report is the guest's floppy, saved to a new file as it left
    //  the drive.
    static void CheckFloppyCopy (Rig & rig, size_t reportCount)
    {
        Sony35Drive       other   (0);
        WriteProtectInfo  protect;
        std::wstring      error;



        Assert::AreEqual (reportCount, rig.reports.size());
        Assert::IsFalse  (rig.reports.back().isInDrive);
        AssertSucceeded  (other.Insert (rig.io, rig.reports.back().newPath, protect, error), L"Insert");
        Assert::AreEqual (kWriteMark, Sony35TestDrive::ReadMark (other));
    }


    //  The file couldn't be written, and no program changed it.
    TEST_METHOD (AHardDiskMovedAfterAFailedWriteIsNotReportedAsChanged)
    {
        const std::string  other = "C:\\Disks\\Other.hdv";
        Rig                rig   (kpszAppleScsiCardDevice, kpszHd20scDevice, kPath);
        std::wstring       error;



        rig.io.files[other]  = std::vector<Byte> (kBlocks * kBlock, 0);
        rig.io.stamps[other] = FileStamp { kBlocks * kBlock, 1 };

        rig.Write (kGuest);
        rig.io.failNextWrite = true;
        AssertSucceeded  (rig.machine->GetStorage().AttachHardDisk (kSlot, 0, other, error), L"AttachHardDisk");
        CheckSavedBeside (rig, kPath);
        Assert::AreEqual<int> (kGuest, GetLastCopy (rig)[kMarkBlock * kBlock]);
    }


    TEST_METHOD (AFloppyMovedAfterAFailedWriteIsNotReportedAsChanged)
    {
        for (const char * path : { kOldPath, kWozPath })
        {
            Rig  rig (kpszLironCardDevice, kpszUniDisk35Device, path);



            WriteTrack (rig.GetFloppy(), kWriteMark, false);
            rig.io.failNextWrite = true;
            AssertSucceeded  (rig.machine->GetStorage().EjectFloppy35 (kSlot, 0), L"EjectFloppy35");
            CheckSavedBeside (rig, path);
            CheckFloppyCopy  (rig, 1);
        }
    }


    static void CheckSavedBeside (Rig & rig, const char * path)
    {
        Assert::AreEqual ((size_t) 1, rig.reports.size());
        Assert::IsTrue   (rig.reports[0].file == RestoredImageFile::SavedBeside);
        Assert::IsFalse  (rig.reports[0].isInDrive);
        Assert::AreEqual (std::string (path), rig.reports[0].path);
        Assert::IsTrue   (rig.io.files.contains (rig.reports[0].newPath));
    }


    //  The file was gone, so the disk is in memory. The file is there again,
    //  with other contents, when the disk is ejected.
    TEST_METHOD (ADiskWhoseFileDidNotOpenIsNotReportedAsChangedLater)
    {
        Rig               rig     (kpszLironCardDevice, kpszUniDisk35Device, kOldPath);
        WriteProtectInfo  protect;
        HRESULT           hr      = S_OK;



        AssertSucceeded (rig.GetFloppy().MoveToMemory (rig.io), L"MoveToMemory");

        rig.io.files.erase (kOldPath);
        hr = rig.GetFloppy().ReturnSavedToFile (rig.io, protect, true);
        Assert::IsTrue (FAILED (hr));

        rig.io.files[kOldPath] = std::vector<Byte> (kDiskBytes, kNewMark);
        AssertSucceeded  (rig.machine->GetStorage().EjectFloppy35 (kSlot, 0), L"EjectFloppy35");
        Assert::AreEqual ((size_t) 1, rig.reports.size());
        Assert::IsTrue   (rig.reports[0].file == RestoredImageFile::Unavailable);
    }


    TEST_METHOD (AFailedWriteToAHardDiskIsReportedOnce)
    {
        CheckFailedFlush (kpszAppleScsiCardDevice, kpszHd20scDevice, kPath);
    }


    TEST_METHOD (AFailedWriteToAFloppyIsReportedOnce)
    {
        CheckFailedFlush (kpszLironCardDevice, kpszUniDisk35Device, kOldPath);
    }


    TEST_METHOD (AFailedWriteToAWozFloppyIsReportedOnce)
    {
        CheckFailedFlush (kpszLironCardDevice, kpszUniDisk35Device, kWozPath);
    }


    //  Every write fails for a few checks, and then one works. The next
    //  failure is reported again.
    static void CheckFailedFlush (const char * card, const char * device, const char * path)
    {
        Rig                 rig        (card, device, path);
        bool                isHardDisk = path == std::string_view (kPath);
        ISavedImageDrive  * drive      = rig.machine->GetStorage().FindImageDrive (isHardDisk, kSlot, 0);
        HRESULT             hr         = S_OK;



        Assert::IsNotNull (drive);

        for (size_t failures = 1; failures <= 2; failures++)
        {
            if (isHardDisk)
            {
                rig.Write (kGuest);
            }
            else
            {
                WriteTrack (rig.GetFloppy(), kWriteMark, false);
            }

            rig.io.failNextWrite = true;
            hr                   = drive->Flush();
            Assert::IsTrue (FAILED (hr));
            Assert::IsTrue (drive->HasFlushFailed());

            for (int i = 0; i < 4; i++)
            {
                rig.io.failNextWrite = true;
                rig.nowMs           += ImageChangeMonitor::kPollMs;
                rig.monitor->Check (rig.nowMs);
            }

            Assert::AreEqual (failures, rig.reports.size());
            Assert::IsTrue   (rig.reports.back().file == RestoredImageFile::NotWritten);
            Assert::AreEqual (std::string (path), rig.reports.back().path);

            rig.io.failNextWrite = false;
            AssertSucceeded (drive->Flush(), L"Flush");
            Assert::IsFalse (drive->HasFlushFailed());
            rig.Wait();
        }
    }


    //  The file was busy for a moment, and the monitor's flush writes it.
    TEST_METHOD (AFailedWriteThatWorksASecondLaterIsNotReported)
    {
        Rig      rig (kpszAppleScsiCardDevice, kpszHd20scDevice, kPath);
        HRESULT  hr  = S_OK;



        rig.Write (kGuest);
        rig.io.failNextWrite = true;
        hr                   = rig.GetHardDisk().Flush();
        Assert::IsTrue (FAILED (hr));

        rig.Wait();

        Assert::IsTrue (rig.reports.empty());
        Assert::AreEqual<int> (kGuest, rig.io.files.at (kPath)[kMarkBlock * kBlock]);
    }


    TEST_METHOD (AFloppyStaysWhenItsWritesCanNotBeSavedBeforeTheReload)
    {
        Rig           rig   (kpszLironCardDevice, kpszUniDisk35Device, kOldPath);
        std::wstring  error;
        HRESULT       hr    = S_OK;



        rig.ChangeOutside (kOldPath, kDiskBytes - 1);
        rig.Wait();
        WriteTrack (rig.GetFloppy(), kWriteMark);

        rig.io.failNextWrite = true;
        hr = rig.machine->GetStorage().ReloadImage (false, kSlot, 0, kOldPath, error);

        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual (std::wstring (L"\"old.po\" has changes that couldn't be saved, so the disk wasn't changed."), error);
        Assert::AreEqual (kWriteMark, Sony35TestDrive::ReadMark (rig.GetFloppy()));
    }


    //  The guest read one block before another program changed the others.
    TEST_METHOD (AKeptHardDiskHasNoBlockOfTheChangedFile)
    {
        Rig                rig      (kpszAppleScsiCardDevice, kpszHd20scDevice, kPath);
        std::vector<Byte>  original = rig.io.files[kPath];
        std::string        kept;



        Assert::AreEqual<int> (0, rig.Read());

        std::fill (rig.io.files[kPath].begin() + (ptrdiff_t) (kMarkBlock + 1) * kBlock, rig.io.files[kPath].end(), kOutside);
        rig.io.stamps[kPath].modifiedUnix += 50;
        rig.Wait();

        Assert::AreEqual ((size_t) 1, rig.reports.size());
        Assert::IsFalse  (rig.reports[0].isMixed);

        AssertSucceeded  (rig.GetHardDisk().SaveBesideFile (rig.io, kept), L"SaveBesideFile");
        Assert::IsTrue   (rig.io.files.at (kept) == original, L"the new file is the disk from before the change");
    }


    TEST_METHOD (AHardDiskWithABadBlockIsReportedAsMixed)
    {
        Rig  rig (kpszAppleScsiCardDevice, kpszHd20scDevice, kPath, (uint64_t) kMarkBlock * kBlock);



        rig.ChangeOutside (kPath, 0);
        rig.Wait();

        Assert::AreEqual ((size_t) 1, rig.reports.size());
        Assert::IsTrue   (rig.reports[0].isMixed);
    }


    TEST_METHOD (AHardDisksUnsavedWritesGoToANewFile)
    {
        Rig  rig (kpszAppleScsiCardDevice, kpszHd20scDevice, kPath);
        HRESULT  hr = S_OK;



        rig.Write (kGuest);
        rig.ChangeOutside (kPath, 0);
        hr = rig.GetHardDisk().Flush();
        Assert::IsTrue   (FAILED (hr), L"the changed file isn't written");

        rig.Wait();
        rig.CheckChanges ({ ChangeAction::PreserveCopy });

        Assert::AreEqual ((size_t) 1, rig.reports.size());
        Assert::IsTrue   (rig.reports[0].file == RestoredImageFile::Changed && !rig.reports[0].isInMemory);
        Assert::AreEqual<int> (kGuest,   rig.io.files.at (rig.reports[0].newPath)[kMarkBlock * kBlock]);
        Assert::AreEqual<int> (0,        rig.io.files[kPath][kMarkBlock * kBlock]);
        Assert::AreEqual<int> (kOutside, rig.io.files[kPath][0]);
        Assert::AreEqual (rig.reports[0].newPath, rig.GetHardDisk().GetPath());

        rig.Write (0x22);
        AssertSucceeded (rig.GetHardDisk().Flush(), L"Flush");
        Assert::AreEqual<int> (0x22, rig.io.files.at (rig.reports[0].newPath)[kMarkBlock * kBlock], L"later writes go to the new file");
    }


    //  The disk and its writes are in memory, for "Save as...".
    TEST_METHOD (UnsavedWritesStayInMemoryWhenNoNewFileCanBeWritten)
    {
        Rig  rig (kpszAppleScsiCardDevice, kpszHd20scDevice, kPath);



        rig.Write (kGuest);
        rig.ChangeOutside (kPath, 0);
        rig.io.failNextWrite = true;
        rig.Wait();

        Assert::AreEqual ((size_t) 1, rig.reports.size());
        Assert::IsTrue   (rig.reports[0].isInMemory && rig.reports[0].newPath.empty());
        Assert::AreEqual<int> (kGuest, rig.Read());
        Assert::AreEqual<int> (0,      rig.io.files[kPath][kMarkBlock * kBlock]);
    }


    TEST_METHOD (AFileSavedAgainWithTheSameContentsHasNoPrompt)
    {
        Rig  rig (kpszAppleScsiCardDevice, kpszHd20scDevice, kPath);



        rig.io.stamps[kPath].modifiedUnix = 90;
        rig.Wait();

        Assert::AreEqual ((size_t) 0, rig.reports.size());
        rig.CheckChanges ({});
        Assert::IsFalse  (rig.GetHardDisk().IsInMemoryCopy());

        rig.Write (kGuest);
        AssertSucceeded (rig.GetHardDisk().Flush(), L"Flush");
        Assert::AreEqual<int> (kGuest, rig.io.files[kPath][kMarkBlock * kBlock]);
    }


    //  A flush that fails, such as on a full host drive.
    TEST_METHOD (AFailedFlushIsTriedAgainWithItsWrites)
    {
        Rig  rig (kpszAppleScsiCardDevice, kpszHd20scDevice, kPath);
        HRESULT  hr = S_OK;



        rig.Write (kGuest);
        rig.io.failNextWrite = true;
        hr = rig.GetHardDisk().Flush();
        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual<int> (0, rig.io.files[kPath][kMarkBlock * kBlock]);

        AssertSucceeded (rig.GetHardDisk().Flush(), L"Flush");
        Assert::AreEqual<int> (kGuest, rig.io.files[kPath][kMarkBlock * kBlock]);
    }


    TEST_METHOD (AFileThatIsBeingWrittenIsLeftUntilItIsDone)
    {
        Rig  rig (kpszAppleScsiCardDevice, kpszHd20scDevice, kPath);



        for (int i = 0; i < 5; i++)
        {
            rig.ChangeOutside (kPath, (size_t) i);
            rig.nowMs += ImageChangeMonitor::kPollMs;
            rig.monitor->Check (rig.nowMs);
        }

        Assert::AreEqual ((size_t) 0, rig.reports.size(), L"a different file each time");

        rig.io.reportHeldByOther = true;
        rig.Wait();
        Assert::AreEqual ((size_t) 0, rig.reports.size(), L"open in the other program");

        rig.io.reportHeldByOther = false;
        rig.Wait();
        Assert::AreEqual ((size_t) 1, rig.reports.size());
    }


    //  The disk goes on from its file when the file comes back.
    TEST_METHOD (ARemovedFileIsReportedOnceAndPickedUpAgain)
    {
        Rig                rig   (kpszAppleScsiCardDevice, kpszHd20scDevice, kPath);
        std::vector<Byte>  bytes = rig.io.files[kPath];
        FileStamp          stamp = rig.io.stamps[kPath];



        rig.Write (kGuest);
        rig.io.files.erase  (kPath);
        rig.io.stamps.erase (kPath);
        rig.Wait();

        Assert::AreEqual ((size_t) 1, rig.reports.size());
        Assert::IsTrue   (rig.reports[0].file == RestoredImageFile::Unavailable && rig.reports[0].isInMemory);
        Assert::AreEqual<int> (kGuest, rig.Read());
        rig.CheckChanges ({ ChangeAction::Deleted });
        Assert::AreEqual ((uint64_t) 0, rig.changes[0].modified);

        rig.io.files[kPath]  = bytes;
        rig.io.stamps[kPath] = stamp;
        rig.Wait();
        AssertSucceeded  (rig.GetHardDisk().Flush(), L"Flush");
        Assert::AreEqual ((size_t) 1, rig.reports.size());
        Assert::AreEqual<int> (kGuest, rig.io.files[kPath][kMarkBlock * kBlock]);
    }


    //  With --no-image-watch, a change matters only to a disk with writes.
    TEST_METHOD (WithoutTheWatchOnlyUnsavedWritesAreChecked)
    {
        Rig  rig (kpszAppleScsiCardDevice, kpszHd20scDevice, kPath);



        rig.monitor->SetPendingOnly (true);
        rig.ChangeOutside (kPath, 0);
        rig.Wait();
        Assert::AreEqual ((size_t) 0, rig.reports.size());

        rig.Write (kGuest);
        rig.Wait();
        Assert::AreEqual ((size_t) 1, rig.reports.size());
    }


    TEST_METHOD (AChangedFloppyIsAskedAbout)
    {
        CheckChangedFloppy (kOldPath);
    }


    TEST_METHOD (AChangedWozFloppyIsAskedAbout)
    {
        CheckChangedFloppy (kWozPath);
    }


    static void CheckChangedFloppy (const char * path)
    {
        Rig                rig     (kpszLironCardDevice, kpszUniDisk35Device, path);
        std::wstring       error;
        std::vector<Byte>  changed = MakeChangedFloppy (rig, path);



        rig.io.files[path]  = changed;
        rig.io.stamps[path] = FileStamp { changed.size(), 60 };
        rig.Wait();

        Assert::AreEqual ((size_t) 1, rig.reports.size());
        Assert::IsTrue   (rig.reports[0].file == RestoredImageFile::Changed && !rig.reports[0].isHardDisk);
        rig.CheckChanges ({ ChangeAction::Ask });
        Assert::IsTrue   (rig.changes[0].type == DiskLoad::Drive::Floppy35);

        //  The motor's stop flushes the disk, and going live in the past
        //  or the end of history doesn't put it on the changed file.
        WriteTrack (rig.GetFloppy(), kWriteMark);
        rig.machine->GetStorage().StopImageHistory();
        rig.Wait();
        Assert::AreEqual ((size_t) 1, rig.reports.size(), L"one prompt");
        Assert::IsTrue   (rig.GetFloppy().IsInMemory());
        Assert::AreEqual (kWriteMark, Sony35TestDrive::ReadMark (rig.GetFloppy()));
        Assert::IsTrue   (rig.io.files[path] == changed);

        AssertSucceeded  (rig.machine->GetStorage().ReloadImage (false, kSlot, 0, path, error), L"ReloadImage");
        Assert::IsFalse  (rig.GetFloppy().IsInMemory());
        CheckFloppyCopy  (rig, 2);

        if (path == std::string (kOldPath))
        {
            Assert::AreEqual (kNewMark, Sony35TestDrive::ReadMark (rig.GetFloppy()));
        }
    }


    //  The flush finds the change before the monitor does.
    TEST_METHOD (AWriteToAFloppyWhoseFileChangedIsAskedAboutOnce)
    {
        Rig  rig (kpszLironCardDevice, kpszUniDisk35Device, kOldPath);



        rig.ChangeOutside (kOldPath, kDiskBytes - 1);
        WriteTrack (rig.GetFloppy(), kWriteMark);
        rig.Wait();
        rig.CheckChanges ({ ChangeAction::PreserveCopy });

        Assert::AreEqual ((size_t) 1, rig.reports.size());
        Assert::IsTrue   (rig.reports[0].file == RestoredImageFile::Changed && rig.reports[0].isInDrive && !rig.reports[0].isInMemory);
        Assert::AreEqual (kWriteMark, rig.io.files.at (rig.reports[0].newPath)[0]);
        Assert::AreEqual (kOldMark,   rig.io.files[kOldPath][0]);
    }


    TEST_METHOD (AFloppyInMemoryIsSavedToAPickedFile)
    {
        CheckSaveToPickedFile (kOldPath);
    }


    TEST_METHOD (AWozFloppyInMemoryIsSavedToAPickedFile)
    {
        CheckSaveToPickedFile (kWozPath);
    }


    static void CheckSaveToPickedFile (const std::string & path)
    {
        const std::string  picked = (path == kWozPath) ? "D:\\picked.woz" : "D:\\picked.po";
        Rig                rig    (kpszLironCardDevice, kpszUniDisk35Device, path);
        std::wstring       error;
        Sony35Drive        other  (0);
        WriteProtectInfo   protect;



        rig.io.files.erase  (path);
        rig.io.stamps.erase (path);
        rig.Wait();
        Assert::IsTrue   (rig.reports.at (0).file == RestoredImageFile::Unavailable);

        WriteTrack (rig.GetFloppy(), kWriteMark, false);
        AssertSucceeded  (rig.machine->GetStorage().SaveImageAs (false, kSlot, 0, picked, error), L"SaveImageAs");
        Assert::AreEqual (picked, rig.GetFloppy().GetImagePath());

        AssertSucceeded  (rig.machine->GetStorage().EjectFloppy35 (kSlot, 0), L"EjectFloppy35");
        AssertSucceeded  (other.Insert (rig.io, picked, protect, error), L"Insert");
        Assert::AreEqual (kWriteMark, Sony35TestDrive::ReadMark (other));
    }


    //  The disk is as it was earlier in the history. A file picked at exit is
    //  written unless it's the disk's file, which can have later changes.
    TEST_METHOD (ARewoundDiskIsNotSavedToAPickedFile)
    {
        const std::string  picked = "D:\\picked.po";
        Rig                rig    (kpszLironCardDevice, kpszUniDisk35Device, kOldPath);
        MachineStorage   & storage = rig.machine->GetStorage();
        std::wstring       error;
        HRESULT            hr      = S_OK;



        rig.machine->GetDiskStore().GetFlusher().NoteBehindLive();

        hr = storage.SaveImageAs (false, kSlot, 0, picked, error);

        Assert::IsTrue   (FAILED (hr));
        Assert::IsFalse  (error.empty());
        Assert::IsFalse  (rig.io.files.contains (picked));
        Assert::AreEqual (std::string (kOldPath), rig.GetFloppy().GetImagePath());

        hr = storage.SaveImageAtExit (false, kSlot, 0, kOldPath, error);
        Assert::IsTrue   (FAILED (hr));

        AssertSucceeded  (storage.SaveImageAtExit (false, kSlot, 0, picked, error), L"SaveImageAtExit");
        Assert::IsTrue   (rig.io.files.contains (picked));

        rig.machine->GetDiskStore().GetFlusher().ReturnToLive();
    }


    //  Before a machine switch, a state load or exit.
    TEST_METHOD (ADiskThatIsReplacedIsSavedWithoutAPrompt)
    {
        Rig                                        rig     (kpszAppleScsiCardDevice, kpszHd20scDevice, kPath);
        std::vector<MachineStorage::UnsavedImage>  unsaved;



        rig.Write (kGuest);
        rig.ChangeOutside (kPath, 0);
        AssertSucceeded (rig.machine->GetStorage().FlushImages (ImageFlush::File, unsaved), L"FlushImages");

        Assert::AreEqual ((size_t) 1, rig.reports.size());
        Assert::IsFalse  (rig.reports[0].isInDrive);
        Assert::AreEqual<int> (kGuest, rig.io.files.at (rig.reports[0].newPath)[kMarkBlock * kBlock]);
        Assert::IsTrue   (unsaved.empty());
    }


    //  Before a debugger client closes Casso, with and without new files.
    TEST_METHOD (AClientsCloseSavesAChangedDiskOnlyWhenCopiesAreAllowed)
    {
        Rig                                        rig   (kpszAppleScsiCardDevice, kpszHd20scDevice, kPath);
        std::vector<MachineStorage::ClosingImage>  disks;
        size_t                                     files = 0;



        rig.Write (kGuest);
        rig.ChangeOutside (kPath, 0);
        files = rig.io.files.size();

        rig.machine->GetStorage().FlushImagesForClose (false, disks);
        Assert::AreEqual ((size_t) 1, disks.size());
        Assert::AreEqual (std::string (kPath), disks[0].path);
        Assert::IsTrue   (disks[0].newPath.empty());
        Assert::AreEqual (files, rig.io.files.size(), L"no new file");
        Assert::AreEqual<int> (kGuest, rig.Read());

        disks.clear();
        rig.machine->GetStorage().FlushImagesForClose (true, disks);
        Assert::AreEqual ((size_t) 1, disks.size());
        Assert::AreEqual<int> (kGuest, rig.io.files.at (disks[0].newPath)[kMarkBlock * kBlock]);
        Assert::IsTrue   (rig.reports.empty(), L"no notice");

        disks.clear();
        rig.machine->GetStorage().FlushImagesForClose (false, disks);
        Assert::IsTrue   (disks.empty(), L"on its new file now");
    }


    TEST_METHOD (AClientsCloseListsAFloppyOnlyInMemory)
    {
        Rig                                        rig   (kpszLironCardDevice, kpszUniDisk35Device, kOldPath);
        std::vector<MachineStorage::ClosingImage>  disks;



        rig.ChangeOutside (kOldPath, kDiskBytes - 1);
        rig.Wait();

        rig.machine->GetStorage().FlushImagesForClose (false, disks);
        Assert::AreEqual ((size_t) 1, disks.size());
        Assert::IsFalse  (disks[0].isHardDisk);
        Assert::IsTrue   (disks[0].newPath.empty());

        disks.clear();
        rig.machine->GetStorage().FlushImagesForClose (true, disks);
        Assert::AreEqual ((size_t) 1, disks.size());
        Assert::AreEqual ((size_t) 1, rig.io.files.count (disks[0].newPath));
    }


    TEST_METHOD (ADiskThatCanNotBeSavedStaysAttached)
    {
        std::vector<MachineStorage::UnsavedImage>  unsaved;
        std::wstring                               error;
        Rig                                        rig     (kpszAppleScsiCardDevice, kpszHd20scDevice, kPath);
        HRESULT                                    hr      = S_OK;



        rig.io.files["C:\\Disks\\Other.hdv"]  = std::vector<Byte> (kBlocks * kBlock, 0);
        rig.io.stamps["C:\\Disks\\Other.hdv"] = FileStamp { kBlocks * kBlock, 1 };

        rig.Write (kGuest);
        rig.ChangeOutside (kPath, 0);

        rig.io.failNextWrite = true;
        hr = rig.machine->GetStorage().FlushImages (ImageFlush::File, unsaved);
        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual ((size_t) 1, unsaved.size());
        Assert::AreEqual (std::string (kPath), unsaved[0].path);

        rig.io.failNextWrite = true;
        hr = rig.machine->GetStorage().AttachHardDisk (kSlot, 0, "C:\\Disks\\Other.hdv", error);
        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual (std::wstring (L"\"Work.hdv\" has changes that couldn't be saved, so the disk wasn't changed."), error);
        Assert::AreEqual<int> (kGuest, rig.Read());

        AssertSucceeded  (rig.machine->GetStorage().AttachHardDisk (kSlot, 0, "C:\\Disks\\Other.hdv", error), L"AttachHardDisk");
        Assert::AreEqual ((size_t) 1, rig.reports.size());
        Assert::AreEqual<int> (kGuest, rig.io.files.at (rig.reports[0].newPath)[kMarkBlock * kBlock]);
    }
};
