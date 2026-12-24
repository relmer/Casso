#include "Pch.h"

#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/Disk/ISavedImageDrive.h"
#include "Devices/Disk/PackedImage.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "EmuTests/FakeDiskFileIo.h"
#include "EmuTests/TestMachine.h"
#include "EmuTests/Woz35Builder.h"
#include "EhmTestHelper.h"
#include "Floppy35Tests/Sony35TestDrive.h"
#include "HResultAssert.h"
#include "Shell/MachineStateFile.h"
#include "Shell/MachineStorage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace Sony35TestDrive;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateImageTests
//
//  The hard disks and 3.5-inch disks of a whole machine's state, saved from
//  one machine and loaded into another.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MachineStateImageTests)
{
public:

    static constexpr int           kUniDiskSlot = 2;
    static constexpr int           kProFileSlot = 4;
    static constexpr int           kApple35Slot = 5;
    static constexpr int           kSiderSlot   = 6;
    static constexpr int           kScsiSlot    = 7;
    static constexpr int           kScsiDrive   = 1;
    static constexpr uint32_t      kBlocks      = 4096;
    static constexpr uint32_t      kMarkBlock   = 9;
    static constexpr size_t        kBlock       = BlockDeviceMedia::kBlockBytes;
    static constexpr const char  * kScsiPath    = "C:\\Disks\\Scsi.hdv";
    static constexpr const char  * kProFilePath = "C:\\Disks\\ProFile.hdv";
    static constexpr const char  * kSiderPath   = "C:\\Disks\\Sider.img";


    //  The state has the only copy of each disk.
    TEST_METHOD (EveryCardsDisksComeBackWithTheirFilesGone)
    {
        FakeDiskFileIo              io;
        FakeDiskFileIo              empty;
        std::vector<Byte>           bytes;
        std::vector<RestoredImage>  restored;



        AddHardDisk (io, kScsiPath,    kBlocks);
        AddHardDisk (io, kProFilePath, kBlocks);
        AddHardDisk (io, kSiderPath,   BlockDeviceMedia::kSider10MbBlocks);
        AddFile     (io, kOldPath, kOldMark);
        AddWoz      (io, kWozPath, kNewMark);

        {
            TestMachine  source ("Apple2eEnhanced", TestMachine::Slots::Empty, MakeCards (true), io);

            Assert::AreEqual ((size_t) 0, source.GetStorage().GetBlockMediaProblems().size());

            WriteMark (source, kScsiSlot,    kScsiDrive, 0x11);
            WriteMark (source, kProFileSlot, 0,          0x22);
            WriteMark (source, kSiderSlot,   0,          0x33);
            WriteTrack (*source.GetStorage().FindFloppy35 (kUniDiskSlot, 0), kWriteMark);

            source.GetStorage().VisitImageDrives ([] (ISavedImageDrive & drive, bool, int, int) { AssertSucceeded (drive.Flush(), L"Flush"); });

            bytes = Build (source);
        }

        TestMachine  target ("Apple2eEnhanced", TestMachine::Slots::Empty, MakeCards (false), empty);

        AssertSucceeded (Load (target, bytes, restored), L"Load");

        Assert::AreEqual ((size_t) 5, restored.size());
        Assert::AreEqual<int> (0x11, ReadMark (target, kScsiSlot,    kScsiDrive));
        Assert::AreEqual<int> (0x22, ReadMark (target, kProFileSlot, 0));
        Assert::AreEqual<int> (0x33, ReadMark (target, kSiderSlot,   0));
        Assert::AreEqual (kWriteMark, Sony35TestDrive::ReadMark (*target.GetStorage().FindFloppy35 (kUniDiskSlot, 0)));
        Assert::AreEqual (kNewMark,   Sony35TestDrive::ReadMark (*target.GetStorage().FindFloppy35 (kApple35Slot, 1)));
        Assert::AreEqual (std::string (kScsiPath), FindPort (target, kScsiSlot, kScsiDrive).image, L"the configuration has the disk's path");

        for (const RestoredImage & image : restored)
        {
            Assert::IsTrue (image.file == RestoredImageFile::Unavailable);
            Assert::IsTrue (image.isInMemory);
        }
    }


    TEST_METHOD (ADiskGoesBackOnAnUntouchedFile)
    {
        FakeDiskFileIo              io;
        std::vector<Byte>           bytes;
        std::vector<RestoredImage>  restored;



        AddHardDisk (io, kScsiPath, kBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeScsiCard (kScsiPath) }, io);

        WriteMark (machine, kScsiSlot, kScsiDrive, 0x11);
        AssertSucceeded (GetDisk (machine, kScsiSlot, kScsiDrive).Flush(), L"Flush");
        bytes = Build (machine);

        AssertSucceeded (Load (machine, bytes, restored), L"Load");

        Assert::AreEqual ((size_t) 1, restored.size());
        Assert::IsTrue   (restored[0].file == RestoredImageFile::Same);
        Assert::IsFalse  (restored[0].isInMemory);
        Assert::IsFalse  (GetDisk (machine, kScsiSlot, kScsiDrive).IsInMemoryCopy());
        Assert::AreEqual<int> (0x11, ReadMark (machine, kScsiSlot, kScsiDrive));
    }


    //  The drive has the state's disk while the prompt is up.
    TEST_METHOD (AChangedFileIsOnlyUsedWhenPicked)
    {
        FakeDiskFileIo              io;
        std::vector<Byte>           bytes;
        std::vector<RestoredImage>  restored;



        AddHardDisk (io, kScsiPath, kBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeScsiCard (kScsiPath) }, io);

        bytes = Build (machine);
        ChangeOutside (io, kScsiPath);

        AssertSucceeded (Load (machine, bytes, restored), L"Load");

        Assert::IsTrue   (restored.at (0).file == RestoredImageFile::Changed);
        Assert::IsTrue   (restored[0].isInMemory);
        Assert::IsTrue   (restored[0].newPath.empty());
        Assert::AreEqual<int> (0, ReadMark (machine, kScsiSlot, kScsiDrive));

        //  The answer that uses the file.
        std::wstring  error;

        AssertSucceeded (machine.GetStorage().ReloadImage (true, kScsiSlot, kScsiDrive, kScsiPath, error), L"ReloadImage");
        Assert::AreEqual<int> (0xCC, ReadMark (machine, kScsiSlot, kScsiDrive));
        Assert::IsFalse  (GetDisk (machine, kScsiSlot, kScsiDrive).IsInMemoryCopy());
    }


    //  A file that isn't a hard disk any more is offered as any changed file is.
    TEST_METHOD (AChangedFileThatDoesNotAttachIsChanged)
    {
        constexpr uint32_t          kFloppyBlocks = 1600;
        FakeDiskFileIo              io;
        std::vector<Byte>           bytes;
        std::vector<RestoredImage>  restored;



        AddHardDisk (io, kScsiPath, kBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeScsiCard (kScsiPath) }, io);

        WriteMark (machine, kScsiSlot, kScsiDrive, 0x11);
        AssertSucceeded (GetDisk (machine, kScsiSlot, kScsiDrive).Flush(), L"Flush");
        bytes = Build (machine);

        AddHardDisk (io, kScsiPath, kFloppyBlocks);

        AssertSucceeded (Load (machine, bytes, restored), L"Load");

        Assert::IsTrue (restored.at (0).file == RestoredImageFile::Changed);
        Assert::IsTrue (restored[0].isInMemory);
        Assert::AreEqual<int> (0x11, ReadMark (machine, kScsiSlot, kScsiDrive));
    }


    TEST_METHOD (UnflushedWritesGoToANewFileBesideAChangedOne)
    {
        FakeDiskFileIo              io;
        std::vector<Byte>           bytes;
        std::vector<RestoredImage>  restored;



        AddHardDisk (io, kScsiPath, kBlocks);

        TestMachine  source ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeScsiCard (kScsiPath) }, io);

        WriteMark (source, kScsiSlot, kScsiDrive, 0x11);
        bytes = Build (source);
        AssertSucceeded (GetDisk (source, kScsiSlot, kScsiDrive).Detach(), L"Detach");

        ChangeOutside (io, kScsiPath);

        TestMachine  target ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeScsiCard ("") }, io);

        AssertSucceeded (Load (target, bytes, restored), L"Load");

        Assert::IsTrue   (restored.at (0).file == RestoredImageFile::Changed);
        Assert::IsFalse  (restored[0].isInMemory);
        Assert::IsFalse  (restored[0].newPath.empty());
        Assert::AreEqual<int> (0x11, ReadMark (target, kScsiSlot, kScsiDrive));
        Assert::AreEqual<int> (0x11, io.files[restored[0].newPath][kMarkBlock * kBlock]);
        Assert::AreEqual<int> (0xCC, io.files[kScsiPath][kMarkBlock * kBlock]);
        Assert::AreEqual (restored[0].newPath, FindPort (target, kScsiSlot, kScsiDrive).image, L"the next build attaches the new file");
    }


    TEST_METHOD (AFailedLoadLeavesEachDisk)
    {
        FakeDiskFileIo              io;
        std::vector<Byte>           bytes;
        std::vector<Byte>           before;
        std::vector<RestoredImage>  restored;
        MachineStateContents        contents;
        MachineStateError           error;
        HRESULT                     hr       = S_OK;



        AddHardDisk (io, kScsiPath, kBlocks);
        AddFile     (io, kOldPath, kOldMark);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeScsiCard (kScsiPath), MakeUniDiskCard (kOldPath) }, io);

        bytes = Build (machine);

        AssertSucceeded (MachineStateFile::Parse (bytes, contents, error), L"Parse");
        contents.machineState.resize (contents.machineState.size() / 2);

        WriteMark  (machine, kScsiSlot, kScsiDrive, 0x11);
        WriteTrack (*machine.GetStorage().FindFloppy35 (kUniDiskSlot, 0), kWriteMark);

        hr = MachineStateFile::Apply (machine, contents, restored, error);
        Assert::IsTrue   (FAILED (hr));
        Assert::IsTrue   (restored.empty());

        Assert::AreEqual<int> (0x11, ReadMark (machine, kScsiSlot, kScsiDrive));
        Assert::AreEqual (kWriteMark, Sony35TestDrive::ReadMark (*machine.GetStorage().FindFloppy35 (kUniDiskSlot, 0)));
        Assert::IsFalse  (GetDisk (machine, kScsiSlot, kScsiDrive).IsInMemoryCopy());

        WriteMark (machine, kScsiSlot, kScsiDrive, 0x44);
        AssertSucceeded (GetDisk (machine, kScsiSlot, kScsiDrive).Flush(), L"Flush");
        Assert::AreEqual<int> (0x44, io.files[kScsiPath][kMarkBlock * kBlock], L"and it is on its file");
    }


    TEST_METHOD (ALoadThatWouldLoseWritesLoadsNothing)
    {
        FakeDiskFileIo              io;
        std::vector<Byte>           bytes;
        std::vector<RestoredImage>  restored;
        MachineStateContents        contents;
        MachineStateError           error;
        HRESULT                     hr       = S_OK;



        AddHardDisk (io, kScsiPath, kBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeScsiCard (kScsiPath) }, io);

        bytes = Build (machine);
        AssertSucceeded (MachineStateFile::Parse (bytes, contents, error), L"Parse");

        WriteMark     (machine, kScsiSlot, kScsiDrive, 0x11);
        ChangeOutside (io, kScsiPath);
        io.failNextWrite = true;

        hr = MachineStateFile::Apply (machine, contents, restored, error);
        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual (std::string ("\"Scsi.hdv\" has changes that couldn't be saved, so nothing was loaded."), error.detail);
        Assert::AreEqual<int> (0x11, ReadMark (machine, kScsiSlot, kScsiDrive));

        //  With room for the new file, the load goes on and the file has them.
        std::string  saved;

        machine.GetStorage().SetImageListener ([&saved] (const RestoredImage & image) { saved = image.newPath; });
        AssertSucceeded (MachineStateFile::Apply (machine, contents, restored, error), L"Apply");
        Assert::AreEqual<int> (0x11, io.files.at (saved)[kMarkBlock * kBlock]);
        Assert::AreEqual<int> (0xCC, io.files[kScsiPath][kMarkBlock * kBlock]);
    }


    TEST_METHOD (AnImageThatDoesNotUnpackIsADamagedFile)
    {
        FakeDiskFileIo        io;
        MachineStateContents  contents;



        AddHardDisk (io, kScsiPath, kBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeScsiCard (kScsiPath) }, io);

        contents                 = BuildContents (machine);
        contents.images[0].image = MakeImage (kBlocks * kBlock, false);

        CheckDamagedFile (machine, contents);
    }


    //  An image that is part of a block long.
    TEST_METHOD (AnImageOfPartOfABlockIsADamagedFile)
    {
        FakeDiskFileIo        io;
        MachineStateContents  contents;



        AddHardDisk (io, kScsiPath, kBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeScsiCard (kScsiPath) }, io);

        contents                 = BuildContents (machine);
        contents.images[0].image = MakeImage (kBlock + 1, true);

        CheckDamagedFile (machine, contents);
    }


    //  Casso doesn't write either state, so each load asserts too.
    TEST_METHOD (AnImageThatDoesNotFitItsDriveIsADamagedFile)
    {
        FakeDiskFileIo        io;
        MachineStateContents  contents;



        AddFile (io, kOldPath, kOldMark);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty,
                              { { kUniDiskSlot, kpszLironCardDevice, { PortConfig { .device = kpszUniDisk35Device, .image = kOldPath } } } }, io);

        contents                 = BuildContents (machine);
        contents.images[0].image = MakeImage (kBlock, true);

        {
            UnitTestHelpers::ExpectedEhmAssert  expect;

            CheckDamagedFile (machine, contents);
        }

        contents                = BuildContents (machine);
        contents.images[0].slot = kScsiSlot;

        {
            UnitTestHelpers::ExpectedEhmAssert  expect;

            CheckDamagedFile (machine, contents);
        }

        Assert::AreEqual (kOldMark, Sony35TestDrive::ReadMark (*machine.GetStorage().FindFloppy35 (kUniDiskSlot, 0)));
    }


    //  The whole disk is read when it is attached, so a state is saved with
    //  the file gone. A disk with a block that couldn't be read isn't whole.
    TEST_METHOD (AStateIsSavedWithoutTheFile)
    {
        FakeDiskFileIo     io;
        std::vector<Byte>  bytes;
        MachineStateError  error;
        HRESULT            hr    = S_OK;



        AddHardDisk (io, kScsiPath, kBlocks);
        io.badOffset = (kBlocks / 2) * BlockDeviceMedia::kBlockBytes;

        {
            TestMachine  unreadable ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeScsiCard (kScsiPath) }, io);

            hr = MachineStateFile::Build (unreadable, bytes, error);
            Assert::IsTrue   (FAILED (hr));
            Assert::AreEqual (std::string ("\"Scsi.hdv\" couldn't be read, so the state was not saved."), error.detail);
        }

        io.badOffset.reset();

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeScsiCard (kScsiPath) }, io);

        io.files.clear();
        io.stamps.clear();
        AssertSucceeded (MachineStateFile::Build (machine, bytes, error), L"the state is saved from memory");
    }


    //  The state has the disk, so a notice about its file isn't displayed.
    TEST_METHOD (AMissingImageThatTheStateHasIsNotAProblem)
    {
        FakeDiskFileIo              io;
        FakeDiskFileIo              empty;
        std::vector<Byte>           bytes;
        std::vector<RestoredImage>  restored;



        AddHardDisk (io, kScsiPath, kBlocks);

        {
            TestMachine  source ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeScsiCard (kScsiPath) }, io);

            bytes = Build (source);
        }

        TestMachine  target ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeScsiCard (kScsiPath) }, empty);

        Assert::AreEqual ((size_t) 1, target.GetStorage().GetImageProblems().size());
        Assert::AreEqual ((size_t) 1, target.GetStorage().GetBlockMediaProblems().size());

        AssertSucceeded  (Load (target, bytes, restored), L"Load");
        Assert::AreEqual ((size_t) 0, target.GetStorage().GetImageProblems().size());
    }


    //  The machine's configuration doesn't get a 3.5-inch disk inserted while
    //  the machine runs, so a machine built from it has an empty drive.
    TEST_METHOD (AThreePointFiveInchDiskInsertedWhileRunningComesBack)
    {
        FakeDiskFileIo              io;
        std::vector<Byte>           bytes;
        std::vector<RestoredImage>  restored;
        MountDiagnosis              diagnosis;
        std::wstring                error;



        AddFile (io, kOldPath, kOldMark);

        {
            TestMachine  source ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeUniDiskCard ("") }, io);

            AssertSucceeded (source.GetStorage().InsertFloppy (FloppyMedium::ThreePointFiveInch, kUniDiskSlot, 0, kOldPath, diagnosis, error), L"InsertFloppy");
            Assert::IsTrue  (FindPort (source, kUniDiskSlot, 0).image.empty(), L"the configuration doesn't have the disk");

            bytes = Build (source);
        }

        TestMachine  target ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeUniDiskCard ("") }, io);

        AssertSucceeded (Load (target, bytes, restored), L"Load");
        Assert::AreEqual (std::string (kOldPath), target.GetStorage().FindFloppy35 (kUniDiskSlot, 0)->GetImagePath());
        Assert::IsTrue   (restored.at (0).file == RestoredImageFile::Same);
    }


    TEST_METHOD (TheDiskInTheTwoCPlussInternalDriveComesBack)
    {
        FakeDiskFileIo              io;
        std::vector<Byte>           bytes;
        std::vector<RestoredImage>  restored;
        MountDiagnosis              diagnosis;
        std::wstring                error;



        AddFile (io, kOldPath, kOldMark);

        TestMachine  machine ("Apple2cPlus", std::vector<PortConfig>(), io);

        AssertSucceeded (machine.GetStorage().InsertFloppy (FloppyMedium::ThreePointFiveInch, 0, 0, kOldPath, diagnosis, error), L"InsertFloppy");
        bytes = Build (machine);
        AssertSucceeded (machine.GetStorage().EjectFloppy35 (0, 0), L"EjectFloppy35");

        AssertSucceeded (Load (machine, bytes, restored), L"Load");
        Assert::AreEqual (std::string (kOldPath), machine.GetStorage().FindFloppy35 (0, 0)->GetImagePath());
    }


    //  As with a 5.25-inch drive.
    TEST_METHOD (ADriveTheStateHasNoDiskForIsEmptied)
    {
        FakeDiskFileIo              io;
        std::vector<Byte>           bytes;
        std::vector<RestoredImage>  restored;
        MountDiagnosis              diagnosis;
        std::wstring                error;



        AddFile (io, kOldPath, kOldMark);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeUniDiskCard ("") }, io);

        bytes = Build (machine);
        AssertSucceeded (machine.GetStorage().InsertFloppy (FloppyMedium::ThreePointFiveInch, kUniDiskSlot, 0, kOldPath, diagnosis, error), L"InsertFloppy");

        AssertSucceeded (Load (machine, bytes, restored), L"Load");
        Assert::IsFalse  (machine.GetStorage().FindFloppy35 (kUniDiskSlot, 0)->HasDisk());
    }


    //  A state from before states had the images loads over the disks in the
    //  drives.
    TEST_METHOD (AStateWithNoImagesUsesTheFiles)
    {
        FakeDiskFileIo              io;
        std::vector<Byte>           bytes;
        std::vector<RestoredImage>  restored;
        MachineStateContents        contents;
        MachineStateError           error;



        AddHardDisk (io, kScsiPath, kBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeScsiCard (kScsiPath) }, io);

        WriteMark (machine, kScsiSlot, kScsiDrive, 0x11);
        bytes = Build (machine);
        WriteMark (machine, kScsiSlot, kScsiDrive, 0x22);

        AssertSucceeded (MachineStateFile::Parse (bytes, contents, error), L"Parse");
        contents.hasImages = false;
        contents.images.clear();

        AssertSucceeded (MachineStateFile::Apply (machine, contents, restored, error), L"Apply");
        Assert::IsTrue   (restored.empty());
        Assert::AreEqual<int> (0x11, ReadMark (machine, kScsiSlot, kScsiDrive));
    }


    //  Another Casso can have the files in its drives. They aren't opened, and
    //  a disk the guest writes to is saved to a new file on eject and at exit.
    TEST_METHOD (ATemporaryMachineHasAStatesDisksOnlyInMemory)
    {
        FakeDiskFileIo                                      io;
        std::unordered_map<std::string, std::vector<Byte>>  before;
        std::vector<Byte>                                   bytes;
        std::vector<RestoredImage>                          restored;
        std::vector<RestoredImage>                          reports;
        std::vector<MachineStorage::ClosingImage>           closing;
        std::vector<MachineStorage::UnsavedImage>           unsaved;



        AddHardDisk (io, kScsiPath,    kBlocks);
        AddHardDisk (io, kProFilePath, kBlocks);
        AddFile     (io, kOldPath, kOldMark);
        AddWoz      (io, kWozPath, kNewMark);

        {
            TestMachine  source ("Apple2eEnhanced", TestMachine::Slots::Empty, MakeCardsButSider (true), io);

            WriteMark (source, kScsiSlot, kScsiDrive, 0x11);
            bytes = Build (source);
        }

        before = io.files;

        TestMachine  target ("Apple2eEnhanced", TestMachine::Slots::Empty, MakeCardsButSider (false), io);

        target.GetConfig().isTemporary = true;
        target.GetStorage().SetImageListener ([&reports] (const RestoredImage & image) { reports.push_back (image); });

        AssertSucceeded  (Load (target, bytes, restored), L"Load");
        Assert::AreEqual ((size_t) 4, restored.size());

        for (const RestoredImage & image : restored)
        {
            Assert::IsTrue  (image.file == RestoredImageFile::Same && image.isInMemory);
            Assert::IsFalse (BlockDeviceMedia::IsPathAttached (io, image.path), L"another drive can have the file");
        }

        target.GetStorage().ReturnImagesToFiles();
        target.GetStorage().VisitImageDrives ([] (ISavedImageDrive & drive, bool, int, int) { Assert::IsTrue (!drive.HasImage() || drive.IsInMemory()); });

        Assert::AreEqual<int> (0x11, ReadMark (target, kScsiSlot, kScsiDrive));
        Assert::AreEqual (kOldMark, Sony35TestDrive::ReadMark (*target.GetStorage().FindFloppy35 (kUniDiskSlot, 0)));
        Assert::AreEqual (std::string(), FindPort (target, kScsiSlot, kScsiDrive).image, L"a rebuild doesn't attach the file");

        //  The guest wrote nothing, so the state file has all of each disk.
        target.GetStorage().FlushImagesForClose (false, closing);
        Assert::IsTrue   (closing.empty());

        WriteMark  (target, kScsiSlot, kScsiDrive, 0x22);
        WriteTrack (*target.GetStorage().FindFloppy35 (kUniDiskSlot, 0), kWriteMark);
        Assert::IsTrue   (io.files == before);

        target.GetStorage().FlushImagesForClose (false, closing);
        Assert::AreEqual ((size_t) 2, closing.size(), L"a close with no new files");
        Assert::IsTrue   (io.files == before);

        AssertSucceeded  (target.GetStorage().EjectFloppy35 (kUniDiskSlot, 0), L"EjectFloppy35");
        AssertSucceeded  (target.GetStorage().FlushImages (ImageFlush::Whole, unsaved), L"FlushImages");
        Assert::AreEqual ((size_t) 2, reports.size());

        for (const RestoredImage & image : reports)
        {
            Assert::IsTrue (image.file == RestoredImageFile::OnlyInMemory);
            Assert::IsTrue (io.files.contains (image.newPath));
        }

        Assert::AreEqual<int> (0x22, io.files.at (reports[1].newPath)[kMarkBlock * kBlock]);

        for (const auto & [path, content] : before)
        {
            Assert::IsTrue (io.files.at (path) == content, L"the state's files");
        }
    }


    //  The image given at launch is on its file, and a state's other disk is
    //  only in memory.
    TEST_METHOD (ATemporaryMachinesLaunchImageStaysOnItsFile)
    {
        FakeDiskFileIo              io;
        std::vector<Byte>           bytes;
        std::vector<RestoredImage>  restored;



        AddHardDisk (io, kScsiPath, kBlocks);
        AddFile     (io, kOldPath, kOldMark);

        {
            TestMachine  source ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeScsiCard (kScsiPath), MakeUniDiskCard (kOldPath) }, io);

            bytes = Build (source);
        }

        TestMachine  target ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeScsiCard (""), MakeUniDiskCard (kOldPath) }, io);

        target.GetConfig().isTemporary = true;

        AssertSucceeded (Load (target, bytes, restored), L"Load");
        Assert::IsFalse (target.GetStorage().FindFloppy35 (kUniDiskSlot, 0)->IsInMemory());
        Assert::IsTrue  (GetDisk (target, kScsiSlot, kScsiDrive).IsInMemory());
    }


    //  Going back in history to before another disk went in the drive.
    TEST_METHOD (ATemporaryMachinesDiskFromHistoryStaysInMemory)
    {
        const std::string           other = "C:\\Disks\\Other.hdv";
        FakeDiskFileIo              io;
        std::vector<Byte>           bytes;
        std::vector<RestoredImage>  restored;
        WriteProtectInfo            protect;
        std::wstring                error;



        AddHardDisk (io, kScsiPath, kBlocks);
        AddHardDisk (io, other,     kBlocks);

        {
            TestMachine  source ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeScsiCard (kScsiPath) }, io);

            bytes = Build (source);
        }

        TestMachine  target ("Apple2eEnhanced", TestMachine::Slots::Empty, { MakeScsiCard ("") }, io);

        target.GetConfig().isTemporary = true;
        AssertSucceeded (Load (target, bytes, restored), L"Load");

        BlockDeviceMedia  & media = GetDisk (target, kScsiSlot, kScsiDrive);

        AssertSucceeded  (media.Retain (1), L"Retain");
        AssertSucceeded  (media.Attach (io, other, kBlocks, protect, error), L"Attach");
        AssertSucceeded  (media.CommitRetain(), L"CommitRetain");
        AssertSucceeded  (media.SeatRetained (kScsiPath), L"SeatRetained");
        target.GetStorage().ReturnImagesToFiles();

        Assert::AreEqual (std::string (kScsiPath), media.GetPath());
        Assert::IsTrue   (media.IsInMemory());
        Assert::IsFalse  (BlockDeviceMedia::IsPathAttached (io, kScsiPath));
    }


private:

    static void AddHardDisk (FakeDiskFileIo & io, const std::string & path, uint32_t blocks)
    {
        io.files[path]  = std::vector<Byte> (blocks * kBlock, 0);
        io.stamps[path] = FileStamp { io.files[path].size(), 1 };
    }


    static void AddWoz (FakeDiskFileIo & io, const std::string & path, Byte mark)
    {
        io.files[path]  = Woz35Builder::Build (std::vector<Byte> (kDiskBytes, mark));
        io.stamps[path] = FileStamp { io.files[path].size(), 1 };
    }


    static void ChangeOutside (FakeDiskFileIo & io, const std::string & path)
    {
        io.files[path][kMarkBlock * kBlock] = 0xCC;
        io.stamps[path].modifiedUnix        = 50;
    }


    static TestMachine::BlockCard MakeCard (int slot, const char * device, const std::vector<PortConfig> & ports)
    {
        TestMachine::BlockCard  card;



        card.slot   = slot;
        card.device = device;
        card.ports  = ports;

        return card;
    }


    static PortConfig MakePort (const char * device, const std::string & image)
    {
        PortConfig  port;



        port.device = device;
        port.image  = image;

        return port;
    }


    static TestMachine::BlockCard MakeScsiCard (const std::string & image)
    {
        return MakeCard (kScsiSlot, kpszAppleScsiCardDevice, { MakePort (kpszHd20scDevice, ""), MakePort (kpszHd20scDevice, image) });
    }


    static TestMachine::BlockCard MakeUniDiskCard (const std::string & image)
    {
        return MakeCard (kUniDiskSlot, kpszLironCardDevice, { MakePort (kpszUniDisk35Device, image) });
    }


    static std::vector<TestMachine::BlockCard> MakeCards (bool hasDisks)
    {
        return
        {
            MakeScsiCard    (hasDisks ? kScsiPath : ""),
            MakeUniDiskCard (hasDisks ? kOldPath  : ""),
            MakeCard (kProFileSlot, kpszProFileCardDevice, { MakePort (kpszProFile5Device, hasDisks ? kProFilePath : "") }),
            MakeCard (kSiderSlot,   kpszSiderCardDevice,   { MakePort (kpszSider10Device,  hasDisks ? kSiderPath   : "") }),
            MakeCard (kApple35Slot, kpszApple35CardDevice, { MakePort (kpszApple35DriveDevice, ""), MakePort (kpszApple35DriveDevice, hasDisks ? kWozPath : "") }),
        };
    }


    //  The Sider's 10 MB disk takes most of a second in a debug build.
    static std::vector<TestMachine::BlockCard> MakeCardsButSider (bool hasDisks)
    {
        std::vector<TestMachine::BlockCard>  cards = MakeCards (hasDisks);



        std::erase_if (cards, [] (const TestMachine::BlockCard & card) { return card.slot == kSiderSlot; });

        return cards;
    }


    static const PortConfig & FindPort (TestMachine & machine, int slot, int drive)
    {
        for (const SlotConfig & entry : machine.GetConfig().slots)
        {
            if (entry.slot == slot)
            {
                return entry.ports.at ((size_t) drive);
            }
        }

        Assert::Fail (L"the machine has no card in the slot");
    }


    static BlockDeviceMedia & GetDisk (TestMachine & machine, int slot, int drive)
    {
        BlockDeviceMedia  * media = dynamic_cast<BlockDeviceMedia *> (machine.GetStorage().FindImageDrive (true, slot, drive));



        Assert::IsNotNull (media);
        return *media;
    }


    static void WriteMark (TestMachine & machine, int slot, int drive, Byte value)
    {
        std::vector<Byte>  bytes (kBlock, value);
        HRESULT            hr     = GetDisk (machine, slot, drive).WriteBlock (kMarkBlock, bytes);



        AssertSucceeded (hr, L"WriteBlock");
    }


    static Byte ReadMark (TestMachine & machine, int slot, int drive)
    {
        std::vector<Byte>  bytes (kBlock, 0);
        HRESULT            hr     = GetDisk (machine, slot, drive).ReadBlock (kMarkBlock, bytes);



        AssertSucceeded (hr, L"ReadBlock");
        return bytes[0];
    }


    static std::vector<Byte> Build (TestMachine & machine)
    {
        std::vector<Byte>  bytes;
        MachineStateError  error;
        HRESULT            hr = MachineStateFile::Build (machine, bytes, error);



        AssertSucceeded (hr, L"Build");
        return bytes;
    }


    static MachineStateContents BuildContents (TestMachine & machine)
    {
        std::vector<Byte>     bytes    = Build (machine);
        MachineStateContents  contents;
        MachineStateError     error;



        AssertSucceeded (MachineStateFile::Parse (bytes, contents, error), L"Parse");
        return contents;
    }


    //  An image of `bytes` zeros, or one whose packed bytes don't unpack.
    static std::shared_ptr<const PackedImage> MakeImage (size_t bytes, bool isGood)
    {
        std::shared_ptr<const PackedImage>  packed;
        std::shared_ptr<PackedImage>        damaged;



        AssertSucceeded (PackedImage::Pack (std::vector<Byte> (bytes, 0), packed), L"Pack");

        if (!isGood)
        {
            damaged         = std::make_shared<PackedImage> (*packed);
            damaged->packed = std::vector<Byte> (kBlock, 0x5A);
            packed          = damaged;
        }

        return packed;
    }


    static void CheckDamagedFile (TestMachine & machine, const MachineStateContents & contents)
    {
        std::vector<RestoredImage>  restored;
        MachineStateError           error;
        HRESULT                     hr       = S_OK;



        hr = MachineStateFile::Apply (machine, contents, restored, error);
        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual (std::string ("damaged state file"), error.label);
        Assert::AreEqual (std::string ("The state file is incomplete or was modified."), error.detail);
        Assert::IsTrue   (restored.empty());
        machine.GetStorage().VisitImageDrives ([] (ISavedImageDrive & drive, bool, int, int) { Assert::IsTrue (!drive.HasImage() || !drive.IsInMemory()); });
    }


    static HRESULT Load (TestMachine & machine, const std::vector<Byte> & bytes, std::vector<RestoredImage> & outRestored)
    {
        MachineStateContents  contents;
        MachineStateError     error;
        HRESULT               hr = MachineStateFile::Parse (bytes, contents, error);



        AssertSucceeded (hr, L"Parse");
        return MachineStateFile::Apply (machine, contents, outRestored, error);
    }
};
