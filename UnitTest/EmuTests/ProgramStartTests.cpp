#include "Pch.h"

#include "GuestProgramRig.h"
#include "Debugger/Project/ProgramStartMonitor.h"
#include "Shell/DebugEventLogs.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramStartTests
//
//  The disk last booted and the program last started, found on the running
//  machine with the debugger closed. The boots here are real DOS 3.3 and
//  ProDOS boots off a disk in memory.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ProgramStartTests)
{
public:

    static constexpr Word          kLoadAddress = 0x6000;
    static constexpr Word          kDiskRom     = 0xC6F8;
    static constexpr Word          kCardRom     = 0xC5F0;
    static constexpr Word          kBootAt      = 0x0801;
    static constexpr const char *  kFirstDisk   = "C:\\disks\\first.dsk";
    static constexpr const char *  kSecondDisk  = "C:\\disks\\second.dsk";
    static constexpr const char *  kHostFile    = "C:\\work\\prog.bin";

    using Program = ProgramStarts::Program;


    //  A machine whose starts are found as Casso finds them, with a list of
    //  each change and the program counter at it.
    struct Followed
    {
        explicit Followed (MachineHost & machine) : machine (machine), logs (machine)
        {
            logs.Start (nullptr);

            machine.GetStartMonitor().SetListener ([this]
            {
                changes.push_back (this->machine.GetStartMonitor().GetStarts());
                addresses.push_back (this->machine.GetCpu()->GetPC());
            });
        }

        ~Followed()
        {
            machine.GetStartMonitor().SetListener (nullptr);
        }

        Followed             (const Followed &) = delete;
        Followed & operator= (const Followed &) = delete;

        ProgramStartMonitor &  Monitor() { return machine.GetStartMonitor(); }
        const ProgramStarts &  Starts() { return machine.GetStartMonitor().GetStarts(); }

        void  Boot (Word romAddress)
        {
            machine.GetStartMonitor().OnJump (romAddress, kBootAt);
        }

        MachineHost                 & machine;
        DebugEventLogs                logs;
        std::vector<ProgramStarts>    changes;
        std::vector<Word>             addresses;
    };


    //  The greeting loads PROG and calls it, which is no start, then runs it
    //  with BRUN.
    TEST_METHOD (Dos33_BootGreetingAndBrun_AreFound_AndBloadIsNot)
    {
        TestMachine        machine ("Apple2e", TestMachine::Slots::DiskOnly);
        Followed           followed (machine);
        std::vector<Byte>  image    = GuestProgramRig::MakeDos33Disk();



        GuestProgramRig::WriteDos33Basic (image, "HELLO", MakeGreeting());
        PutProgram (image, "B");

        GuestSession::Mount (machine, image);
        GuestProgramRig::RunUntilSigned (machine, L"the greeting ends");

        Assert::AreEqual ((size_t) 3, followed.changes.size(), Describe (followed).c_str());
        AssertBoot (followed.changes[0], 6);
        AssertFile (followed.changes[1], "HELLO");
        AssertFile (followed.changes[2], "PROG");
        Assert::AreEqual (kBootAt,      followed.addresses[0], L"before the boot sector's first instruction");
        Assert::AreEqual (kLoadAddress, followed.addresses[2], L"before the program's first instruction");
    }


    TEST_METHOD (ProDos_BootSystemProgramStartupAndBrun_AreFound_AndBloadIsNot)
    {
        std::vector<Byte>  image = GuestProgramRig::MakeProDosDisk();



        GuestProgramRig::WriteProDosBasic (image, "STARTUP", MakeGreeting());
        PutProgram (image, "BIN");

        GuestHardDisk  disk     (image);
        Followed       followed (disk.GetMachine());

        GuestProgramRig::RunUntilSigned (disk.GetMachine(), L"the startup program ends");

        Assert::AreEqual ((size_t) 4, followed.changes.size(), Describe (followed).c_str());
        AssertBoot (followed.changes[0], 7);
        AssertFile (followed.changes[1], "BASIC.SYSTEM");
        AssertFile (followed.changes[2], "STARTUP");
        AssertFile (followed.changes[3], "PROG");
        Assert::AreEqual ((Word) 0x2000, followed.addresses[1], L"before the system program's first instruction");
        Assert::AreEqual (kLoadAddress,  followed.addresses[3], L"before the program's first instruction");
    }


    //  PR#6 after a start from a hard disk.
    TEST_METHOD (LastBoot_IsTheDiskOfTheSlotThatBooted)
    {
        FakeDiskFileIo           io;
        std::vector<PortConfig>  ports (1);

        ports[0].device = kpszProFile5Device;
        ports[0].image  = "C:\\disks\\hard.hdv";

        io.files[ports[0].image]  = std::vector<Byte> (400 * BlockDeviceMedia::kBlockBytes);
        io.stamps[ports[0].image] = FileStamp { io.files[ports[0].image].size(), 1 };

        TestMachine  machine  ("Apple2e", TestMachine::Slots::DiskOnly, { { 5, kpszProFileCardDevice, ports } }, io);
        Followed     followed (machine);



        Mount (machine, 0, kFirstDisk);

        followed.Boot (kCardRom);
        Assert::AreEqual (ports[0].image, followed.Starts().bootDisk, L"the hard disk");
        Assert::AreEqual (5, followed.Starts().bootSlot);

        followed.Boot (kDiskRom);
        Assert::AreEqual (std::string (kFirstDisk), followed.Starts().bootDisk, L"the floppy disk");
        Assert::AreEqual (6, followed.Starts().bootSlot);
    }


    TEST_METHOD (DiskChange_WithNoBoot_LeavesTheDiskLastBooted)
    {
        TestMachine  machine  ("Apple2e", TestMachine::Slots::DiskOnly);
        Followed     followed (machine);



        Mount (machine, 0, kFirstDisk);
        followed.Boot (kDiskRom);
        Mount (machine, 0, kSecondDisk);

        Assert::AreEqual (std::string (kFirstDisk), followed.Starts().bootDisk, L"until the new disk boots");

        followed.Boot (kDiskRom);
        Assert::AreEqual (std::string (kSecondDisk), followed.Starts().bootDisk);
    }


    TEST_METHOD (PowerCycle_KeepsADiskInItsDrive_AndEndsAProgram)
    {
        TestMachine  machine  ("Apple2e", TestMachine::Slots::DiskOnly);
        Followed     followed (machine);



        Mount (machine, 0, kFirstDisk);
        followed.Boot (kDiskRom);
        followed.Monitor().NoteHostFile (kHostFile);
        machine.PowerCycle();

        Assert::AreEqual (std::string (kFirstDisk), followed.Starts().bootDisk, L"the disk is in its drive");
        Assert::IsTrue   (followed.Starts().program == Program::None, L"the program isn't in memory");

        Mount (machine, 0, kSecondDisk);
        machine.PowerCycle();

        Assert::IsTrue (followed.Starts() == ProgramStarts(), L"the disk isn't in its drive");
    }


    TEST_METHOD (HostFile_IsTheProgram_UntilABoot)
    {
        TestMachine  machine  ("Apple2e", TestMachine::Slots::DiskOnly);
        Followed     followed (machine);



        Mount (machine, 0, kFirstDisk);
        followed.Boot (kDiskRom);
        followed.Monitor().NoteHostFile (kHostFile);

        Assert::IsTrue   (followed.Starts().program == Program::HostFile);
        Assert::AreEqual (std::string (kHostFile),  followed.Starts().programPath);
        Assert::AreEqual (std::string (kFirstDisk), followed.Starts().bootDisk, L"with the disk's level around it");

        followed.Boot (kDiskRom);
        Assert::IsTrue (followed.Starts().program == Program::None, L"a boot ends it");
    }


    //  The machine ran past two boots, went back to between them and ran on
    //  from there.
    TEST_METHOD (HistoryCut_GoesBackToTheDiskOfThatPoint)
    {
        TestMachine  machine  ("Apple2e", TestMachine::Slots::DiskOnly);
        Followed     followed (machine);



        Mount (machine, 0, kFirstDisk);
        machine.GetRunner().SetPosition (1000);
        followed.Boot (kDiskRom);

        Mount (machine, 0, kSecondDisk);
        machine.GetRunner().SetPosition (3000);
        followed.Boot (kDiskRom);

        machine.GetRunner().SetPosition (2000);
        Assert::AreEqual (std::string (kFirstDisk), followed.Starts().bootDisk);
    }


    TEST_METHOD (Replay_ChangesNothing)
    {
        TestMachine  machine  ("Apple2e", TestMachine::Slots::DiskOnly);
        Followed     followed (machine);
        bool         isLive   = false;



        Mount (machine, 0, kFirstDisk);
        followed.Monitor().Follow (&isLive);
        followed.Boot (kDiskRom);

        Assert::IsTrue (followed.Starts() == ProgramStarts(), L"a replay of history boots nothing");

        followed.Monitor().Follow (nullptr);
    }


private:
    static std::string  MakeGreeting()
    {
        return std::format ("10 PRINT CHR$(4)\"BLOAD PROG\"\n"
                            "20 CALL {}\n"
                            "30 PRINT CHR$(4)\"BRUN PROG\"\n"
                            "40 {}\n", kLoadAddress, GuestProgramRig::kSign);
    }


    //  An RTS and enough bytes to be a program.
    static void  PutProgram (std::vector<Byte> & ioImage, const char * typeName)
    {
        CommandLineOptions::DiskOptions  binary;



        binary.path           = "PROG";
        binary.typeName       = typeName;
        binary.loadAddress    = kLoadAddress;
        binary.hasLoadAddress = true;

        GuestProgramRig::Put (ioImage, { 0xEA, 0xEA, 0xEA, 0x60 }, binary);
    }


    static void  Mount (MachineHost & machine, int drive, const char * path)
    {
        constexpr int  kSlot = 6;



        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kSlot, drive, path, DiskFormat::Dsk, std::vector<Byte> (NibbleFormat::kImageByteSize)));
    }


    static void  AssertBoot (const ProgramStarts & starts, int slot)
    {
        Assert::IsFalse  (starts.bootDisk.empty(), L"the disk booted");
        Assert::AreEqual (slot, starts.bootSlot);
        Assert::IsTrue   (starts.program == Program::None, L"with no program yet");
    }


    static void  AssertFile (const ProgramStarts & starts, const char * file)
    {
        Assert::IsTrue   (starts.program == Program::DiskFile, L"a file on the disk");
        Assert::AreEqual (std::string (file), starts.programFile);
        Assert::AreEqual (starts.bootDisk, starts.programPath, L"by the disk's path");
    }


    static std::wstring  Describe (const Followed & followed)
    {
        std::string  text = "changes:";



        for (const ProgramStarts & each : followed.changes)
        {
            text += std::format (" [{} {}]", each.bootDisk, each.programFile);
        }

        return TextEncoding::NarrowToWide (text);
    }
};
