#include "Pch.h"

#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/Disk/ISavedImageDrive.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "EmuTests/FakeDiskFileIo.h"
#include "EmuTests/ReverseSessionRig.h"
#include "EmuTests/TestMachine.h"
#include "EmuTests/Woz35Builder.h"
#include "Floppy35Tests/Sony35TestDrive.h"
#include "HResultAssert.h"
#include "Shell/MachineStorage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace Sony35TestDrive;





////////////////////////////////////////////////////////////////////////////////
//
//  RewoundDiskTests
//
//  A hard disk or 3.5-inch disk with a write in its file, and the machine
//  moved back to before the write. DiskHistoryTests has the same for a
//  5.25-inch disk.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RewoundDiskTests)
{
public:

    TEST_METHOD (ARewoundScsiDiskDoesNotWriteItsFile)    { CheckBehindLive (Disk::Scsi);    }
    TEST_METHOD (ARewoundProFileDoesNotWriteItsFile)     { CheckBehindLive (Disk::ProFile); }
    TEST_METHOD (ARewoundSiderDiskDoesNotWriteItsFile)   { CheckBehindLive (Disk::Sider);   }
    TEST_METHOD (ARewoundUniDiskDoesNotWriteItsFile)     { CheckBehindLive (Disk::UniDisk); }
    TEST_METHOD (ARewoundWozDiskDoesNotWriteItsFile)     { CheckBehindLive (Disk::Woz);     }

    TEST_METHOD (RunningOnFromThePastLeavesTheScsiDisk)  { CheckRunOn (Disk::Scsi);    }
    TEST_METHOD (RunningOnFromThePastLeavesTheProFile)   { CheckRunOn (Disk::ProFile); }
    TEST_METHOD (RunningOnFromThePastLeavesTheSiderDisk) { CheckRunOn (Disk::Sider);   }
    TEST_METHOD (RunningOnFromThePastLeavesTheUniDisk)   { CheckRunOn (Disk::UniDisk); }
    TEST_METHOD (RunningOnFromThePastLeavesTheWozDisk)   { CheckRunOn (Disk::Woz);     }


private:

    static constexpr uint64_t      kRunCycles = 60'000;
    static constexpr uint32_t      kBlocks    = 4096;
    static constexpr const char  * kPath      = "C:\\Disks\\Disk.img";


    enum class Disk
    {
        Scsi,
        ProFile,
        Sider,
        UniDisk,
        Woz,
    };


    static bool IsFloppy (Disk disk) { return disk == Disk::UniDisk || disk == Disk::Woz; }


    //  An Enhanced //e with one disk, recording history.
    struct Session
    {
        static constexpr int                  kSlot      = 5;
        Disk                                  disk;
        FakeDiskFileIo                      & io;
        std::unique_ptr<TestMachine>          machine;
        std::unique_ptr<ReverseController>    controller;
        uint64_t                              before     = 0;
        uint64_t                              end        = 0;
        std::vector<Byte>                     newer;



        Session (Disk theDisk, FakeDiskFileIo & theIo) : disk (theDisk), io (theIo)
        {
            HRESULT  hr = S_OK;



            AddFile();

            machine    = std::make_unique<TestMachine> ("Apple2eEnhanced", TestMachine::Slots::Empty, std::vector<TestMachine::BlockCard> { MakeCard() }, io);
            controller = std::make_unique<ReverseController> (*machine);

            hr = controller->Start (ReverseSessionRig::MakeSettings (KeyframeSettings::kDefaultFrames));
            AssertSucceeded (hr, L"Start");
        }


        void AddFile()
        {
            uint32_t           blocks = (disk == Disk::Sider) ? BlockDeviceMedia::kSider10MbBlocks : kBlocks;
            size_t             size   = (disk == Disk::Woz) ? kDiskBytes / 2 : IsFloppy (disk) ? kDiskBytes : (size_t) blocks * BlockDeviceMedia::kBlockBytes;
            std::vector<Byte>  bytes  (size, kOldMark);



            io.files[kPath]  = (disk == Disk::Woz) ? Woz35Builder::Build (bytes) : bytes;
            io.stamps[kPath] = FileStamp { io.files[kPath].size(), 1 };
        }


        TestMachine::BlockCard MakeCard()
        {
            static constexpr const char  * s_kCards[]  = { kpszAppleScsiCardDevice, kpszProFileCardDevice, kpszSiderCardDevice, kpszLironCardDevice, kpszApple35CardDevice };
            static constexpr const char  * s_kDrives[] = { kpszHd20scDevice, kpszProFile5Device, kpszSider10Device, kpszUniDisk35Device, kpszApple35DriveDevice };
            TestMachine::BlockCard         card;
            PortConfig                     port;



            port.device = s_kDrives[(size_t) disk];
            port.image  = kPath;
            card.slot   = kSlot;
            card.device = s_kCards[(size_t) disk];
            card.ports  = { port };

            return card;
        }


        ISavedImageDrive & GetDrive()
        {
            ISavedImageDrive  * drive = machine->GetStorage().FindImageDrive (!IsFloppy (disk), kSlot, 0);



            Assert::IsNotNull (drive);
            return *drive;
        }


        //  The guest's write, not in the file until a flush.
        void Write (Byte mark)
        {
            std::vector<Byte>  block (BlockDeviceMedia::kBlockBytes, mark);



            if (IsFloppy (disk))
            {
                WriteTrack (*machine->GetStorage().FindFloppy35 (kSlot, 0), mark, false);
            }
            else
            {
                AssertSucceeded (dynamic_cast<BlockDeviceMedia &> (GetDrive()).WriteBlock (0, block), L"WriteBlock");
            }
        }


        Byte Read()
        {
            std::vector<Byte>  block (BlockDeviceMedia::kBlockBytes, 0);



            if (IsFloppy (disk))
            {
                return ReadMark (*machine->GetStorage().FindFloppy35 (kSlot, 0));
            }

            AssertSucceeded (dynamic_cast<BlockDeviceMedia &> (GetDrive()).ReadBlock (0, block), L"ReadBlock");
            return block[0];
        }


        //  The mark on a disk made from the file.
        Byte ReadFile()
        {
            Sony35Drive     reader (0);
            FakeDiskFileIo  copy;
            std::wstring    error;



            if (!IsFloppy (disk))
            {
                return io.files.at (kPath)[0];
            }

            copy.files[kPath]  = io.files.at (kPath);
            copy.stamps[kPath] = io.stamps.at (kPath);

            AssertSucceeded (reader.Insert (copy, kPath, {}, error), L"Insert");
            return ReadMark (reader);
        }


        //  The flush when a drive's motor stops or a command ends, and the one
        //  of every drive.
        void Flush()
        {
            std::vector<MachineStorage::UnsavedImage>  unsaved;



            AssertSucceeded (GetDrive().Flush(), L"Flush");
            AssertSucceeded (machine->GetStorage().FlushImages (ImageFlush::Whole, unsaved), L"FlushImages");
        }


        void Seek (uint64_t position)
        {
            ReverseResult  result;



            AssertSucceeded  (controller->GetSeeker().SeekToPosition (position, result), L"SeekToPosition");
            Assert::AreEqual (position, machine->GetRunner().GetPosition());
        }


        void WriteAndRewind()
        {
            machine->GetRunner().RunCycles (kRunCycles);
            before = machine->GetRunner().GetPosition();
            machine->GetRunner().StepOne();

            newer = io.files.at (kPath);
            Write (kNewMark);
            Flush();
            Assert::IsFalse (io.files.at (kPath) == newer, L"the write is in the file");
            newer = io.files.at (kPath);

            controller->OnMachineEdited (*machine);
            machine->GetRunner().RunCycles (kRunCycles);
            end = machine->GetRunner().GetPosition();

            Seek (before);
            Assert::IsTrue   (controller->GetSpan().IsInHistory());
            Assert::AreEqual (kOldMark, Read(), L"the disk from before the write");
        }
    };


    //  No flush behind live writes the file. Live again, the machine and the
    //  file have the write, and a later one is saved.
    static void CheckBehindLive (Disk disk)
    {
        FakeDiskFileIo     io;
        Session            session (disk, io);
        std::vector<Byte>  file;



        session.WriteAndRewind();
        session.Flush();
        Assert::IsTrue (io.files.at (kPath) == session.newer, L"the file has the later write");

        session.Seek (session.end);
        Assert::IsFalse  (session.controller->GetSpan().IsInHistory());
        Assert::AreEqual (kNewMark, session.Read(), L"the machine has the write");

        session.Flush();
        Assert::AreEqual (kNewMark, session.ReadFile(), L"the file has the write at live");

        file = io.files.at (kPath);
        session.Write (kWriteMark);
        session.Flush();
        Assert::IsFalse (io.files.at (kPath) == file, L"a write made at live is saved");
    }


    //  The disk from before the write is the live one. The file has the write, so
    //  no flush writes the disk over it.
    static void CheckRunOn (Disk disk)
    {
        FakeDiskFileIo     io;
        Session            session (disk, io);
        std::vector<Byte>  file;
        std::string        newPath;



        session.WriteAndRewind();
        AssertSucceeded (session.controller->GetSeeker().OnMachineChanged(), L"OnMachineChanged");
        Assert::IsFalse (session.controller->GetSpan().IsInHistory());

        file = io.files.at (kPath);
        Assert::AreEqual (kOldMark, session.Read());
        Assert::IsTrue   (session.GetDrive().IsInMemory());

        session.Write (kWriteMark);
        AssertSucceeded  (session.GetDrive().Flush(), L"Flush");
        AssertSucceeded  (session.GetDrive().SaveBesideFile (io, newPath), L"SaveBesideFile");
        Assert::IsTrue   (io.files.at (kPath) == file, L"the file has the write");
        Assert::IsTrue   (io.files.contains (newPath), L"the disk is in a new file");
    }
};
