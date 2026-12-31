#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../Inspector/RepairFixtures.h"
#include "CassoLink/Session/CassoLinkBlockDevices.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "VirtualTimeRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSessionDriveTests
//
//  The session's file and whole-disk operations on each emulated Apple II
//  with a serial port, on one virtual clock (VirtualTimeRig): DOS 3.3 disks in
//  the two 5.25-inch drives, and 800K ProDOS disks in a //c Plus's two
//  3.5-inch ones, which are block devices.
//
//  The tests of a machine share a rig, started in the class's setup. The files
//  are on the second drive, which is also the one read whole, and compared
//  with the disk as it is in the drive. The first drive is the one written.
//  A 5.25-inch disk is read and written whole. An 800K one is read from block
//  kReadFrom, as a read cut short continues, and gets an image of its first
//  kWriteBytes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkSessionDriveTests)
{
public:

    static constexpr size_t        kBlocks     = 1600;
    static constexpr uint32_t      kReadFrom   = 1540;
    static constexpr size_t        kWriteBytes = 64 * 512;
    static constexpr const char *  kRead       = "C:\\Box\\read.dsk";
    static constexpr const char *  kWritten    = "C:\\Box\\written.dsk";
    static constexpr const char *  kIIc        = "Apple2c";
    static constexpr const char *  kIIcPlus    = "Apple2cPlus";
    static constexpr const char *  kIIe        = "Apple2eEnhanced";
    static constexpr const char *  kMachines[] = { "Apple2", "Apple2Plus", "Apple2e", kIIe, kIIc, kIIcPlus };

    static FilePayload  MakeBinary (size_t size, Byte type)
    {
        FilePayload  payload;



        payload.bytes.resize (size);

        for (size_t i = 0; i < size; i++)
        {
            payload.bytes[i] = (Byte) (5 + i * 13);
        }

        payload.type           = type;
        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;

        return payload;
    }

    using Rigs = std::map<std::string, std::unique_ptr<VirtualTimeRig>>;

    static Rigs &  GetRigs()
    {
        static Rigs  s_rigs;



        return s_rigs;
    }

    static bool  IsBlocks (const VirtualTimeRig & rig) { return rig.options.machineId == kIIcPlus; }

    //  The machine's shared rig, started the first time and after a failure.
    static VirtualTimeRig &  GetRig (const char * machineId)
    {
        std::unique_ptr<VirtualTimeRig>  & rig = GetRigs()[machineId];
        VirtualTimeRig::Options            options;



        if (rig == nullptr)
        {
            options.machineId = machineId;

            if (options.machineId == kIIcPlus)
            {
                options.volumes  = { VirtualTimeRig::MakeVolume ("DRIVEONE", kBlocks), VirtualTimeRig::MakeVolume ("DRIVETWO", kBlocks) };
                options.device35 = kpszApple35DriveDevice;
            }
            else
            {
                options.disk  = RepairFixtures::MakeDos33();
                options.disk2 = VirtualTimeRig::ReadDos33Fixture();
            }

            rig = std::make_unique<VirtualTimeRig> (std::move (options));
            AssertThat (*rig, rig->isReady, "the link is ready");

            if (IsBlocks (*rig))
            {
                Finish (*rig, rig->session->ListBlockDevices(), "the block devices are listed");
                AssertThat (*rig, rig->session->GetBlockDevices().size() == rig->options.volumes.size(), "each 3.5-inch drive is a block device");
            }
        }

        return *rig;
    }

    //  A test's use of a shared rig, which is dropped when the test failed.
    struct Use
    {
        std::string       key;
        VirtualTimeRig  & rig;
        bool              isDone = false;

        explicit Use (const char * machineId) : key (machineId), rig (GetRig (machineId)) { rig.FillOverlay(); }

        ~Use()
        {
            if (!isDone)
            {
                GetRigs().erase (key);
            }
        }

        void  End()
        {
            AssertThat (rig, rig.IsOverlayFilled(), "nothing is written to the overlay area");
            isDone = true;
        }
    };

    static void  AssertThat (const VirtualTimeRig & rig, bool condition, const std::string & what)
    {
        Assert::IsTrue (condition, TextEncoding::NarrowToWide (condition ? what : rig.options.machineId + ": " + what + rig.Describe (rig.sink.lines.size())).c_str());
    }

    static std::shared_ptr<LinkOperation>  Finish (VirtualTimeRig & rig, const std::shared_ptr<LinkOperation> & operation, const std::string & what)
    {
        bool  isDone = rig.Await (operation);



        AssertThat (rig, isDone, std::format ("{}: {:08X} {} at {}%", what, (uint32_t) operation->result, operation->message, operation->progress.load()));
        return operation;
    }

    //  The session's number for the machine's first or second drive.
    static int  GetDrive (const VirtualTimeRig & rig, int drive) { return IsBlocks (rig) ? CassoLinkBlockDevices::kFirstDrive + drive - 1 : drive; }

    //  The disk in the machine's first or second drive.
    static std::vector<Byte>  GetDisk (VirtualTimeRig & rig, int drive) { return IsBlocks (rig) ? rig.ReadMachineVolume ((size_t) drive - 1) : rig.ReadMachineDisk (drive); }

    static bool  HasFile (VirtualTimeRig & rig, const char * name)
    {
        auto  catalog = Finish (rig, rig.session->Enumerate (GetDrive (rig, 2), FilePath()), "drive 2's catalog");



        return std::ranges::any_of (catalog->listing.entries, [name] (const FileEntry & entry) { return entry.name == name; });
    }

    //  A file on drive 2 is copied from the Apple, and a binary file is copied
    //  to it, read back, renamed, and deleted.
    static void  RunFileOperations (const char * machineId)
    {
        Use                             use     (machineId);
        VirtualTimeRig                & rig    = use.rig;
        int                             drive  = GetDrive (rig, 2);
        FilePayload                     copied = MakeBinary (700, IsBlocks (rig) ? ProDosVolume::kTypeBinary : Dos33Volume::kTypeBinary);
        std::shared_ptr<LinkOperation>  read;



        AssertThat (rig, HasFile (rig, "HELLO"), "drive 2's catalog has HELLO");

        read = Finish (rig, rig.session->ReadFile (drive, FilePath::Parse ("HELLO")), "HELLO is read");
        AssertThat (rig, !read->file.bytes.empty(), "HELLO has bytes");

        Finish (rig, rig.session->WriteFile (drive, FilePath::Parse ("COPIED"), copied), "a file is written");

        read = Finish (rig, rig.session->ReadFile (drive, FilePath::Parse ("COPIED")), "the file is read back");
        AssertThat (rig, read->file.bytes == copied.bytes, "the file read back is the one written");

        Finish (rig, rig.session->Rename (drive, FilePath::Parse ("COPIED"), "RENAMED"), "the file is renamed");
        AssertThat (rig, HasFile (rig, "RENAMED") && !HasFile (rig, "COPIED"), "the catalog has the new name");

        Finish (rig, rig.session->Delete (drive, FilePath::Parse ("RENAMED")), "the file is deleted");
        AssertThat (rig, !HasFile (rig, "RENAMED"), "the catalog doesn't have the deleted file");
        use.End();
    }

    static std::shared_ptr<LinkOperation>  StartRead (VirtualTimeRig & rig)
    {
        int  drive = GetDrive (rig, 2);



        rig.fileIo.files.erase (kRead);

        if (IsBlocks (rig))
        {
            rig.AddPartialRead (rig.session->GetBlockDevices().at (1), kRead, GetDisk (rig, 2), kReadFrom);
            return rig.session->ReadBlockDevice (drive, kRead, true);
        }

        return rig.session->ReadDisk (drive, kRead, false);
    }

    static std::shared_ptr<LinkOperation>  StartWrite (VirtualTimeRig & rig, const std::vector<Byte> & image)
    {
        int  drive = GetDrive (rig, 1);



        rig.fileIo.files[kWritten]  = image;
        rig.fileIo.stamps[kWritten] = FileStamp { image.size(), 1 };

        return IsBlocks (rig) ? rig.session->WriteBlockDevice (drive, kWritten, false) : rig.session->WriteDisk (drive, kWritten);
    }

    static std::vector<Byte>  MakeImageToWrite (const VirtualTimeRig & rig)
    {
        std::vector<Byte>  image (NibbleFormat::kImageByteSize, 0);



        if (IsBlocks (rig))
        {
            image = VirtualTimeRig::MakeVolume ("WRITTEN", kBlocks);
            image.resize (kWriteBytes);
            return image;
        }

        AssertSucceeded (Dos33Skeleton::Write (image, 200));
        return image;
    }

    static void  RunReadDisk (const char * machineId)
    {
        Use  use (machineId);



        Finish (use.rig, StartRead (use.rig), "drive 2 is read");
        AssertThat (use.rig, use.rig.fileIo.files[kRead] == GetDisk (use.rig, 2), "the image is drive 2's disk");
        use.End();
    }

    static void  RunWriteDisk (const char * machineId)
    {
        Use                use      (machineId);
        std::vector<Byte>  image    = MakeImageToWrite (use.rig);
        std::vector<Byte>  expected = GetDisk (use.rig, 1);



        std::ranges::copy (image, expected.begin());
        Finish (use.rig, StartWrite (use.rig, image), "drive 1 is written");
        AssertThat (use.rig, GetDisk (use.rig, 1) == expected, "drive 1's disk has the image");
        use.End();
    }

    //  A //c Plus's 3.5-inch disk is read while a file is written on an enhanced
    //  //e, by two sessions in one process.
    static void  RunTwoApples()
    {
        Use                             plus    (kIIcPlus);
        Use                             iie     (kIIe);
        FilePayload                     payload = MakeBinary (3000, Dos33Volume::kTypeBinary);
        std::shared_ptr<LinkOperation>  read;
        std::shared_ptr<LinkOperation>  write;
        std::shared_ptr<LinkOperation>  back;
        bool                            isDone  = false;



        iie.rig.fileIo.files.erase (kRead);

        read   = StartRead (plus.rig);
        write  = iie.rig.session->WriteFile (GetDrive (iie.rig, 2), FilePath::Parse ("BOTH"), payload);
        isDone = VirtualTimeRig::AwaitBoth (plus.rig, read, iie.rig, write);

        AssertThat (plus.rig, isDone, std::format ("the read and the write end: {:08X} {:08X}", (uint32_t) read->result, (uint32_t) write->result));
        AssertThat (plus.rig, plus.rig.fileIo.files[kRead] == GetDisk (plus.rig, 2), "the image is the //c Plus's disk");
        AssertThat (iie.rig,  !iie.rig.fileIo.files.contains (kRead), "the //c Plus's image is only in its folder");

        back = Finish (iie.rig, iie.rig.session->ReadFile (GetDrive (iie.rig, 2), FilePath::Parse ("BOTH")), "the //e's file is read back");
        AssertThat (iie.rig, back->file.bytes == payload.bytes, "the file read back is the one written");

        plus.End();
        iie.End();
    }


    //  The rigs are started here, so no test's time has a start in it.
    TEST_CLASS_INITIALIZE (StartRigs)
    {
        for (const char * machineId : kMachines)
        {
            GetRig (machineId);
        }
    }

    TEST_CLASS_CLEANUP (StopRigs) { GetRigs().clear(); }



#define ON_EACH_MACHINE(test, run)                                         \
    TEST_METHOD (test##_OnAnApple2)         { run ("Apple2"); }            \
    TEST_METHOD (test##_OnAnApple2Plus)     { run ("Apple2Plus"); }        \
    TEST_METHOD (test##_OnAnApple2e)        { run ("Apple2e"); }           \
    TEST_METHOD (test##_OnAnApple2eEnhanced) { run (kIIe); }               \
    TEST_METHOD (test##_OnAnApple2c)        { run (kIIc); }                \
    TEST_METHOD (test##_OnAnApple2cPlus)    { run (kIIcPlus); }

    ON_EACH_MACHINE (FileOperations, RunFileOperations)
    ON_EACH_MACHINE (ADisk_IsRead, RunReadDisk)
    ON_EACH_MACHINE (ADisk_IsWritten, RunWriteDisk)

#undef ON_EACH_MACHINE

    TEST_METHOD (TwoApples_TransferAtOnce) { RunTwoApples(); }
};
