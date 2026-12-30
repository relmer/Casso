#include "Pch.h"

#include "HResultAssert.h"
#include "../EmuTests/TestMachine.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "Debugger/Project/ProgramStartMonitor.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/ProFileDrive.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple3/Apple3ProFileCard.h"
#include "Machines/Apple3/Apple3System.h"
#include "Shell/DebugEventLogs.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3ProgramStartTests
//
//  The disk last booted and the program last started on an Apple ///, from
//  SOS calls placed in its memory. Apple3SosTests has a real boot.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3ProgramStartTests)
{
public:

    static constexpr int           kSlot         = 6;
    static constexpr int           kProFileSlot  = 4;
    static constexpr Byte          kNativeRam    = 0x74;     // the environment: RAM at $F000, writable, primary stack
    static constexpr Byte          kUserZeroPage = 0x1A;
    static constexpr Word          kRomJump      = 0xF6C0;
    static constexpr Word          kBootBlock    = 0xA000;
    static constexpr Word          kLoaderJump   = 0x1EB0;
    static constexpr Word          kInterpreter  = 0x5000;
    static constexpr Word          kCode         = 0xA100;
    static constexpr Word          kList         = 0xA200;
    static constexpr Word          kPath         = 0xA300;
    static constexpr Byte          kPrefixCall   = 0xC6;
    static constexpr Byte          kOpenCall     = 0xC8;
    static constexpr Byte          kFile         = 3;        // OPEN's number for the file
    static constexpr const char *  kpszBootDisk  = "C:\\disks\\boot.dsk";
    static constexpr const char *  kpszThirdDisk = "C:\\disks\\third.dsk";


    //  Three external drives, and a ProFile in slot 4.
    static void Configure (MachineConfig & config)
    {
        config.externalDrives = 3;

        for (SlotConfig & slot : config.slots)
        {
            if (slot.slot == kProFileSlot)
            {
                slot.ports.at (0).device = kpszProFile5Device;
            }
        }
    }


    struct Rig
    {
        Rig() : machine ("Apple3", Configure), logs (machine)
        {
            logs.Start (nullptr);

            Mount (0, kpszBootDisk);
            Mount (2, kpszThirdDisk);

            machine.GetApple3()->GetMmu().SetEnvironment (kNativeRam);
            machine.GetApple3()->GetMmu().SetZeroPage    (kUserZeroPage);
        }

        ProgramStartMonitor &  Monitor() { return machine.GetStartMonitor(); }
        const ProgramStarts &  Starts()  { return machine.GetStartMonitor().GetStarts(); }

        void  Mount (int drive, const char * path)
        {
            AssertSucceeded (machine.GetDiskStore().MountFromBytes (kSlot, drive, path, DiskFormat::Dsk, std::vector<Byte> (NibbleFormat::kImageByteSize)));
        }

        void  Put (Word address, std::initializer_list<Byte> bytes)
        {
            for (Byte value : bytes)
            {
                machine.GetCpu()->WriteByte (address++, value);
            }
        }

        void  Boot()
        {
            Monitor().OnJump     (kRomJump, kBootBlock);
            Monitor().OnDiskRead (kSlot, 0);
        }

        //  Runs the call's BRK, and an LDA of the error it returns with.
        void  Call (Byte call, const std::string & path, Byte error = 0)
        {
            Word  returnPc = kCode + 4;



            Put (kPath, { (Byte) path.size() });

            for (size_t i = 0; i < path.size(); i++)
            {
                Put ((Word) (kPath + 1 + i), { (Byte) path[i] });
            }

            Put (kList, { 4, (Byte) kPath, (Byte) (kPath >> 8), kFile, 0, 0, 0 });
            Put (kCode, { 0x00, call, (Byte) kList, (Byte) (kList >> 8), 0xA9, error });

            machine.GetCpu()->SetPC (kCode);
            machine.GetCpu()->StepOne();
            Assert::AreEqual (call == kPrefixCall || call == kOpenCall, Monitor().IsPending(), L"the CPU reports the BRK");

            machine.GetCpu()->SetPC (returnPc);
            machine.GetCpu()->StepOne();
            Monitor().OnReturn (returnPc);
            Assert::IsFalse (Monitor().IsPending());
        }

        void  JumpToInterpreter()
        {
            Put (0x0002,      { (Byte) kInterpreter, (Byte) (kInterpreter >> 8) });
            Put (kLoaderJump, { 0x6C, 0x02, 0x00 });

            machine.GetCpu()->SetPC (kLoaderJump);
            machine.GetCpu()->StepOne();
            Assert::AreEqual (kInterpreter, machine.GetCpu()->GetPC());
        }

        TestMachine     machine;
        DebugEventLogs  logs;
    };


    TEST_METHOD (RomJumpToTheBootBlock_IsABootOfTheBuiltInDrive)
    {
        Rig  rig;



        rig.Boot();

        Assert::AreEqual (std::string (kpszBootDisk), rig.Starts().bootDisk);
        Assert::AreEqual (kSlot, rig.Starts().bootSlot);
        Assert::AreEqual (0,     rig.Starts().bootDrive);
        Assert::IsTrue   (rig.Starts().program == ProgramStarts::Program::None);

        rig.Monitor().OnJump (0x5000, kBootBlock);
        rig.machine.GetDiskStore().Eject (kSlot, 0);
        rig.Monitor().OnJump (kCode, kBootBlock);

        Assert::AreEqual (std::string (kpszBootDisk), rig.Starts().bootDisk, L"a jump from RAM isn't a boot");
    }


    TEST_METHOD (Interpreter_StartsAtTheLoadersJump)
    {
        Rig  rig;



        rig.Boot();
        rig.Call (kOpenCall, ".D1/SOS.INTERP");
        Assert::IsTrue (rig.Starts().program == ProgramStarts::Program::None, L"opened, and not started yet");

        rig.JumpToInterpreter();

        Assert::IsTrue   (rig.Starts().program == ProgramStarts::Program::DiskFile);
        Assert::AreEqual (std::string (kpszBootDisk), rig.Starts().programPath);
        Assert::AreEqual (std::string ("SOS.INTERP"), rig.Starts().programFile);
    }


    TEST_METHOD (SosCall_IsLoggedWithTheHandlerOfTheBrkVector)
    {
        constexpr Word                                kBrkVector = 0xFFFE;
        constexpr Word                                kSosEntry  = 0xEE00;
        constexpr Word                                kPageThree = 0x03F0;
        Rig                                           rig;
        const DebugEventCache<IoEvent>              & cache      = rig.logs.GetIoCache (IoLogKind::Interrupt);
        std::vector<DebugEventCache<IoEvent>::Entry>  entries;
        size_t                                        count      = 0;



        rig.Put (kBrkVector, { (Byte) kSosEntry, (Byte) (kSosEntry >> 8) });
        rig.Put (kPageThree, { 0x34, 0x12 });
        rig.Call (kOpenCall, ".D1/SOS.INTERP");

        cache.CopySpan (0, UINT64_MAX, entries);

        for (const DebugEventCache<IoEvent>::Entry & entry : entries)
        {
            if (entry.event.kind == IoEventKind::InterruptBreak)
            {
                count++;
                Assert::AreEqual (kSosEntry, entry.event.turnedOn);
                Assert::AreEqual (Word (0),  entry.event.turnedOff, L"an Apple II's vector on page $03 isn't one here");
            }
        }

        Assert::AreEqual (size_t (1), count);
    }


    TEST_METHOD (Interpreter_NotFound_DoesNotStart)
    {
        constexpr Byte  kFileNotFound = 0x46;
        Rig             rig;



        rig.Boot();
        rig.Call (kOpenCall, ".D1/SOS.INTERP", kFileNotFound);
        rig.JumpToInterpreter();

        Assert::IsTrue (rig.Starts().program == ProgramStarts::Program::None);
    }


    //  A volume, a device and no device in a path, and the drive of an
    //  external disk.
    TEST_METHOD (Paths_AreWithoutTheirVolumeOrDevice)
    {
        Rig  rig;



        rig.Call (kPrefixCall, "/work/tools/");
        Assert::AreEqual (std::string ("TOOLS"), rig.Monitor().GetPrefix());

        rig.Call (kPrefixCall, ".d3/games");
        Assert::AreEqual (std::string ("GAMES"), rig.Monitor().GetPrefix());

        rig.Call (kPrefixCall, "old");
        Assert::AreEqual (std::string ("GAMES/OLD"), rig.Monitor().GetPrefix());

        rig.Call (kPrefixCall, "/WORK", 0x40);
        Assert::AreEqual (std::string ("GAMES/OLD"), rig.Monitor().GetPrefix(), L"a call that fails");

        rig.Call (0xCC, "");
    }


    TEST_METHOD (FilesDisk_IsTheOneLastRead)
    {
        Rig  rig;



        rig.Boot();
        rig.Monitor().OnDiskRead (kSlot, 2);
        rig.Call (kOpenCall, "/THIRD/SOS.INTERP");
        rig.JumpToInterpreter();

        Assert::AreEqual (std::string (kpszThirdDisk), rig.Starts().programPath);
    }


    TEST_METHOD (ProFilesFile_IsOnItsImage)
    {
        constexpr uint32_t      kBlocks    = 9728;
        constexpr size_t        kBlockSize = 512;
        constexpr const char  * kpszImage  = "profile.po";
        FakeDiskFileIo          io;
        Rig                     rig;
        std::wstring            error;
        ProFileDrive          & drive      = rig.machine.GetApple3()->GetProFileCard (kProFileSlot)->GetDrive();
        HRESULT                 hr         = S_OK;



        io.files[kpszImage].resize (kBlocks * kBlockSize);
        io.stamps[kpszImage] = FileStamp { kBlocks * kBlockSize, 1 };

        hr = drive.GetMedia().Attach (io, kpszImage, drive.GetCapacity(), {}, error);
        AssertSucceeded (hr, error.c_str());

        rig.Boot();
        rig.Monitor().OnDiskRead (kProFileSlot, 0);
        rig.Call (kOpenCall, ".PROFILE/SOS.INTERP");
        rig.JumpToInterpreter();

        Assert::AreEqual (std::string (kpszImage),    rig.Starts().programPath);
        Assert::AreEqual (std::string ("SOS.INTERP"), rig.Starts().programFile);
        Assert::AreEqual (std::string (kpszBootDisk), rig.Starts().bootDisk);
    }


    //  In Apple II mode a BRK is a BRK, and a disk boots as on an Apple II.
    TEST_METHOD (Apple2Mode_BootsAsAnAppleII)
    {
        Rig  rig;



        //  VIA E's port A bit 6, driven low.
        rig.Put (0xFFEF, { 0x00 });
        rig.Put (0xFFE3, { 0x40 });
        Assert::IsTrue (rig.machine.GetApple3()->GetVideo().IsEmulationMode());

        rig.Monitor().OnJump (0xC6F8, 0x0801);
        Assert::AreEqual (std::string (kpszBootDisk), rig.Starts().bootDisk);

        rig.Monitor().OnBreak (kCode);
        Assert::IsFalse (rig.Monitor().IsPending());
    }
};
