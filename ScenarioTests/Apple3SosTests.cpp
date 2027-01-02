#include "Pch.h"

#include "Apple3Guest.h"
#include "Apple3Tests/Apple3SyncPair.h"

#include "EmuTests/GuestSession.h"
#include "EmuTests/TestMachine.h"
#include "HResultAssert.h"
#include "UiTests/InMemoryFileSystem.h"
#include "Video/MachineFrameRenderer.h"
#include "Machines/Apple3/Apple2EmulationImage.h"
#include "Machines/Apple3/Apple3Screen.h"
#include "Machines/Apple3/Apple3System.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Debugger/Basic/BusinessBasicRelease.h"
#include "Debugger/Basic/BusinessBasicTokenizer.h"
#include "Debugger/Basic/BasicProgramFactory.h"
#include "Debugger/Basic/BasicStopMonitor.h"
#include "Debugger/BreakpointTable.h"
#include "Debugger/DebugSession.h"
#include "Debugger/Handlers/MemoryHandlers.h"
#include "Debugger/IDebugNotificationSink.h"
#include "Debugger/MachineDebugTarget.h"
#include "Debugger/Project/ProgramStartMonitor.h"
#include "Core/MachineConfig.h"
#include "Shell/DebugEventLogs.h"
#include "Shell/MachineConnectors.h"
#include "Shell/MachineGamePortSink.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3SosTests
//
//  The Apple /// booting real disks headless: the ROM's screen with an
//  empty drive, SOS and Business BASIC to their prompt on 128K and 256K,
//  and BASIC evaluating a typed expression. The disks are fetched by
//  scripts/FetchStockDisks.ps1; a missing disk or ROM fails the test.
//
//  Business BASIC boots once with 128K and once with 256K, and each test
//  after that loads the state at its prompt.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3SosTests)
{
public:

    using Guest = Apple3Guest;

    static constexpr uint64_t      kTicksPerSecond  = Guest::kTicksPerSecond;
    static constexpr size_t        kMixedFirstLine  = 160;
    static constexpr const char *  kpszPrompt       = "\n)";
    static constexpr const char *  kpszBanner       = "Apple Business BASIC v1.23";


    static void Configure128K (MachineConfig & config) { config.memoryK = 128; config.externalDrives = 3; }
    static void Configure256K (MachineConfig & config) { config.memoryK = 256; config.externalDrives = 1; }


    //  Business BASIC on 128K with three external drives, after the disk's
    //  startup program.
    static const Guest::Boot & Get128KBoot()
    {
        static const Guest::Boot  boot = Guest::MakeBoot (Configure128K, GuestSession::RequireRepoImage (Guest::kpszBusinessBasic), "BLOCKS FREE");



        return boot;
    }


    //  Business BASIC on 256K with one external drive, from the disk without
    //  its startup program.
    static const Guest::Boot & Get256KBoot()
    {
        static const Guest::Boot  boot = Guest::MakeBoot (Configure256K, Guest::MakeBasicWithNoStartup(), kpszPrompt);



        return boot;
    }


    struct Basic128K
    {
        TestMachine  machine { "Apple3", TestMachine::Video::Timed, Configure128K };

        Basic128K() { Guest::LoadBoot (machine, Get128KBoot()); }
    };


    struct Basic256K
    {
        TestMachine  machine { "Apple3", TestMachine::Video::Timed, Configure256K };

        Basic256K() { Guest::LoadBoot (machine, Get256KBoot()); }
    };


    static void CheckScreenHas (TestMachine & machine, const std::string & text)
    {
        Assert::IsTrue (Guest::GetScreenText (machine).find (text) != std::string::npos, Guest::GetScreenLine (machine).c_str());
    }


    static void CheckScreenLacks (TestMachine & machine, const std::string & text)
    {
        Assert::IsTrue (Guest::GetScreenText (machine).find (text) == std::string::npos, Guest::GetScreenLine (machine).c_str());
    }


    TEST_METHOD (NoDisk_RetryIsOnTheScreen)
    {
        TestMachine  machine ("Apple3");



        Guest::RequireScreen (machine, "RETRY");
    }


    //  SOS on 128K loads Business BASIC, and the disk's startup program runs to
    //  its end.
    TEST_METHOD (BusinessBasic_RunsTheStartupProgram_128K)
    {
        Basic128K  basic;



        CheckScreenHas (basic.machine, "BLOCKS FREE");
        Guest::RunCommand (basic.machine, "PRINT 6*7");
        CheckScreenHas    (basic.machine, "\n42 ");
    }


    //  SOS on 256K loads Business BASIC, and a typed program runs.
    TEST_METHOD (BusinessBasic_RunsAProgram_256K)
    {
        Basic256K  basic;



        CheckScreenHas    (basic.machine, kpszBanner);
        Guest::RunCommand (basic.machine, "10 PRINT 6*7");
        Guest::RunCommand (basic.machine, "RUN");
        CheckScreenHas    (basic.machine, "\n42 ");
    }


    TEST_METHOD (Plus_BootsBusinessBasic)
    {
        TestMachine  machine ("Apple3Plus");



        Guest::MountBytes    (machine, Guest::kDrive1, "basic.dsk", DiskFormat::Dsk, Guest::MakeBasicWithNoStartup());
        Guest::RequireScreen (machine, kpszPrompt);
        CheckScreenHas       (machine, kpszBanner);

        Guest::RunCommand (machine, "PRINT 6*7");
        CheckScreenHas    (machine, "\n42 ");
    }


    //  The heat map puts every page on the bus's reported path, the disk's
    //  registers and the ROM that polls them included.
    TEST_METHOD (HeatMapOn_BootsBusinessBasic)
    {
        TestMachine         machine ("Apple3");
        MachineDebugTarget  target  (machine);



        target.SetHeatMapOn  (true);
        Guest::MountBytes    (machine, Guest::kDrive1, "basic.dsk", DiskFormat::Dsk, Guest::MakeBasicWithNoStartup());
        Guest::RequireScreen (machine, kpszPrompt);
    }


    //  A SOS error is on the screen whatever the memory size. The stock
    //  SOS.DRIVER files have no .D4, so CATALOG .D4 is an error.
    static void CheckErrorIsReported (TestMachine & machine)
    {
        Guest::Type          (machine, "CATALOG .D4\r");
        Guest::RequireScreen (machine, "?FILE NOT FOUND ERROR", 10);
    }


    //  SOS uses the timers, the keyboard and vertical blank interrupts and
    //  reads the disk, so a boot that syncs its devices only when one is due
    //  goes through the same states as one that syncs them after each
    //  instruction.
    TEST_METHOD (DeferredSyncs_BootThroughTheSameStates)
    {
        static constexpr int  kSeconds = 45;
        TestMachine           deferred ("Apple3", TestMachine::Video::Timed, Configure128K);
        TestMachine           stepped  ("Apple3", TestMachine::Video::Timed, Configure128K);
        Apple3SyncPair        pair     { deferred, stepped };



        pair.PinClocks();
        pair.ForEach ([] (TestMachine & machine)
        {
            Guest::MountBytes (machine, Guest::kDrive1, "boot.dsk", DiskFormat::Dsk, GuestSession::RequireRepoImage (Guest::kpszBusinessBasic));
        });

        for (int i = 0; i < kSeconds; i++)
        {
            pair.RunSlice (kTicksPerSecond + (uint64_t) i);
            pair.CheckStates (std::format (L"second {}", i + 1));
        }

        CheckScreenHas (deferred, "BLOCKS FREE");
    }


    TEST_METHOD (BusinessBasic_ReportsAnError_128K)
    {
        Basic128K  basic;



        CheckErrorIsReported (basic.machine);
    }


    TEST_METHOD (BusinessBasic_ReportsAnError_256K)
    {
        Basic256K  basic;



        CheckErrorIsReported (basic.machine);
    }


    //  SOS reads the date from the clock chip, which starts at the host's
    //  local time.
    TEST_METHOD (BusinessBasic_DateIsTheHostsDate)
    {
        Basic128K    basic;
        SYSTEMTIME   local = {};
        std::string  date;



        GetLocalTime (&local);
        date = std::format ("\n{:02}/{:02}/{:02}", local.wYear % 100, local.wMonth, local.wDay);

        Guest::RunCommand (basic.machine, "PRINT DATE$");
        CheckScreenHas    (basic.machine, date);
    }


    //  A line written to .RS232 comes back through the loopback plug on the
    //  serial port.
    TEST_METHOD (Rs232_ALineComesBackThroughTheLoopbackPlug)
    {
        Basic128K  basic;
        HRESULT    hr = basic.machine.GetConnectors().ConnectSerialPort (1, kpszSerialLoopback);



        AssertSucceeded (hr);

        Guest::RunCommand (basic.machine, "10 OPEN#1,\".RS232\"");
        Guest::RunCommand (basic.machine, "20 PRINT#1;\"CASSO\"");
        Guest::RunCommand (basic.machine, "30 INPUT#1;A$");
        Guest::RunCommand (basic.machine, "40 PRINT \"READ \";A$");
        Guest::RunCommand (basic.machine, "50 CLOSE");
        Guest::RunCommand (basic.machine, "RUN");

        CheckScreenHas (basic.machine, "\nREAD CASSO");
    }


    //  Business BASIC in .D1, and blank volumes TWO, THREE and FOUR in .D2 to
    //  .D4. The SOS.DRIVER files on the stock disks define .D1 to .D3, so
    //  SOS accesses .D4 only with a driver configured for it.
    struct FourDriveMachine : Basic128K
    {
        FourDriveMachine()
        {
            Guest::MountBytes (machine, Guest::kDrive2, "two.dsk",   DiskFormat::Dsk, Guest::MakeBlankVolume ("TWO"));
            Guest::MountBytes (machine, Guest::kDrive3, "three.dsk", DiskFormat::Dsk, Guest::MakeBlankVolume ("THREE"));
            Guest::MountBytes (machine, Guest::kDrive4, "four.dsk",  DiskFormat::Dsk, Guest::MakeBlankVolume ("FOUR"));
        }
    };


    TEST_METHOD (FourDrives_EachVolumeIsListed)
    {
        FourDriveMachine  rig;



        Guest::Type          (rig.machine, "CATALOG .D2\r");
        Guest::RequireScreen (rig.machine, "TWO ", 10);

        Guest::Type          (rig.machine, "CATALOG .D3\r");
        Guest::RequireScreen (rig.machine, "THREE ", 10);
    }


    //  A program saved to .D2 and to .D3 is on each disk, byte for byte the
    //  same, when Casso's disk tools read the disks.
    TEST_METHOD (FourDrives_ASavedProgramReadsBackFromEachDisk)
    {
        FourDriveMachine   rig;
        std::vector<Byte>  two;
        std::vector<Byte>  three;
        Byte               fileType = 0;
        Word               auxType  = 0;



        Guest::RunCommand (rig.machine, "10 PRINT \"FOUR DRIVES\"");
        Guest::RunCommand (rig.machine, "SAVE .D2/HELLO");
        Guest::RunCommand (rig.machine, "SAVE .D3/HELLO");
        Guest::RunCommand (rig.machine, "CATALOG .D3");
        CheckScreenHas    (rig.machine, "HELLO");

        AssertSucceeded (ProDosReader::ExtractFile (Guest::GetDiskBytes (rig.machine, Guest::kDrive2), "HELLO", two,   fileType, auxType), L"HELLO is on .D2");
        AssertSucceeded (ProDosReader::ExtractFile (Guest::GetDiskBytes (rig.machine, Guest::kDrive3), "HELLO", three, fileType, auxType), L"HELLO is on .D3");

        Assert::IsFalse (two.empty());
        Assert::IsTrue  (two == three, L"the two copies are the same bytes");
    }


    static void  AssertProgram (const ProgramStarts & starts, const char * disk, const char * file)
    {
        Assert::IsTrue   (starts.program == ProgramStarts::Program::DiskFile, L"a file on a disk");
        Assert::AreEqual (std::string (disk), starts.programPath);
        Assert::AreEqual (std::string (file), starts.programFile);
    }


    //  The debugger's project for a program is found from the starts: the boot,
    //  the interpreter, and the startup program.
    TEST_METHOD (Boot_InterpreterAndStartupProgram_AreFound)
    {
        TestMachine                 machine ("Apple3", TestMachine::Video::Timed, Configure128K);
        DebugEventLogs              logs    (machine);
        std::vector<ProgramStarts>  changes;



        logs.Start (nullptr);
        machine.GetStartMonitor().SetListener ([&] { changes.push_back (machine.GetStartMonitor().GetStarts()); });

        Guest::MountBytes    (machine, Guest::kDrive1, "boot.dsk", DiskFormat::Dsk, GuestSession::RequireRepoImage (Guest::kpszBusinessBasic));
        Guest::RequireScreen (machine, "BLOCKS FREE");
        machine.GetStartMonitor().SetListener (nullptr);

        Assert::AreEqual ((size_t) 3, changes.size());
        Assert::AreEqual (std::string ("boot.dsk"), changes[0].bootDisk);
        Assert::IsTrue   (changes[0].program == ProgramStarts::Program::None);
        AssertProgram    (changes[1], "boot.dsk", "SOS.INTERP");
        AssertProgram    (changes[2], "boot.dsk", "HELLO");
        Assert::AreEqual (std::string ("boot.dsk"), changes[2].bootDisk);
    }


    //  By a device, a volume, and the prefix, with the drive in none of the
    //  last two.
    TEST_METHOD (FourDrives_AProgramsDiskIsFound)
    {
        FourDriveMachine       rig;
        DebugEventLogs         logs    (rig.machine);
        ProgramStartMonitor  & monitor = rig.machine.GetStartMonitor();



        logs.Start (nullptr);

        Guest::RunCommand (rig.machine, "10 PRINT \"FOUR DRIVES\"");
        Guest::RunCommand (rig.machine, "SAVE .D2/SECOND");
        Guest::RunCommand (rig.machine, "SAVE .D3/THIRD");
        Assert::IsTrue    (monitor.GetStarts().program == ProgramStarts::Program::None, L"a SAVE isn't a start");

        Guest::RunCommand (rig.machine, "RUN .D3/THIRD");
        AssertProgram     (monitor.GetStarts(), "three.dsk", "THIRD");

        Guest::RunCommand (rig.machine, "RUN /TWO/SECOND");
        AssertProgram     (monitor.GetStarts(), "two.dsk", "SECOND");

        Guest::RunCommand (rig.machine, "PREFIX$=\"/THREE\"");
        Guest::RunCommand (rig.machine, "RUN THIRD");
        AssertProgram     (monitor.GetStarts(), "three.dsk", "THIRD");
    }


    TEST_METHOD (FourDrives_AWriteProtectedDiskTakesNoSave)
    {
        FourDriveMachine  rig;



        rig.machine.GetDiskStore().GetImage (Guest::kDiskSlot, Guest::kDrive3)->SetWriteProtected (true);

        Guest::RunCommand (rig.machine, "10 PRINT 1");
        Guest::RunCommand (rig.machine, "SAVE .D3/HELLO");

        CheckScreenHas (rig.machine, "?WRITE PROTECT ERROR");
    }


    //  With one external drive plugged in, .D3 has no drive behind it, so no
    //  volume is found there.
    TEST_METHOD (OneExternalDrive_D3IsNotThere)
    {
        Basic256K  basic;



        Guest::RunCommand (basic.machine, "CATALOG .D3");
        CheckScreenHas    (basic.machine, "?VOLUME NOT FOUND ERROR");
    }


    //  Types the commands into both machines, then compares the top 20 text
    //  rows' worth of the two frames, the area that is graphics on a mixed
    //  screen. The text rows differ, since the Apple ///'s text comes from
    //  its character generator.
    static void CheckGraphicsMatch (TestMachine & apple3, TestMachine & apple2, const std::vector<std::string> & commands, const wchar_t * what)
    {
        std::vector<uint32_t>  apple3Frame;
        std::vector<uint32_t>  apple2Frame;
        size_t                 graphicsPixels = (size_t) MachineFrameRenderer::kWidth * kMixedFirstLine * 2;
        size_t                 lit            = 0;
        HRESULT                hr             = S_OK;



        for (const std::string & command : commands)
        {
            Guest::Type (apple3, command + "\r");
            apple3.GetRunner().RunCycles (kTicksPerSecond);
            GuestSession::TypeAndCollect (apple2, command);
        }

        hr = MachineFrameRenderer::Render (apple3, apple3.GetBuilder(), true, apple3Frame);
        AssertSucceeded (hr, what);
        hr = MachineFrameRenderer::Render (apple2, apple2.GetBuilder(), true, apple2Frame);
        AssertSucceeded (hr, what);

        for (size_t i = 0; i < graphicsPixels; i++)
        {
            Assert::AreEqual (apple2Frame[i], apple3Frame[i], std::format (L"{}: pixel {}, {}", what, i % MachineFrameRenderer::kWidth, i / MachineFrameRenderer::kWidth).c_str());
            lit += (apple3Frame[i] & 0x00FFFFFF) != 0 ? 1 : 0;
        }

        Assert::IsTrue (lit > 0, what);
    }


    //  The game port state `state`, written to the joystick ports as the
    //  controller mixer writes it.
    static void WriteGamePort (TestMachine & machine, const GamePortState & state)
    {
        std::shared_mutex    lifetime;
        GamePortTargets      targets;
        MachineGamePortSink  sink (lifetime, [&targets] { return targets; });



        targets.apple3 = &machine.GetApple3()->GetAnalogInputs();
        Assert::IsTrue (sink.TryApply (state, nullptr));
    }


    //  The first whole number in `text` at or after `offset`, which moves
    //  past it, or -1 when there is none.
    static int ReadNumber (const std::string & text, size_t & offset)
    {
        int  value = -1;



        offset = text.find_first_of ("0123456789", offset);

        if (offset != std::string::npos)
        {
            value  = std::atoi (text.c_str() + offset);
            offset = text.find_first_not_of ("0123456789", offset);
        }

        return value;
    }


    //  PDL(0) to PDL(3) as BASIC prints them, against the player paddles the
    //  owner's guides list for them. The timing loops differ by a few steps
    //  between modes.
    static void CheckPaddles (TestMachine & machine, const std::string & clear, const Byte (& expected)[4])
    {
        constexpr int  kTolerance = 8;
        std::string    screen;
        size_t         offset     = 0;



        Guest::RunCommand (machine, clear);
        Guest::RunCommand (machine, "PRINT \"P=\";PDL(0);\" \";PDL(1);\" \";PDL(2);\" \";PDL(3)");

        screen = Guest::GetScreenText (machine);
        offset = screen.rfind ("P=");
        Assert::AreNotEqual (std::string::npos, offset);

        // The typed line has no number right after its P=.
        for (Byte paddle : expected)
        {
            int  read = ReadNumber (screen, offset);

            Assert::IsTrue (std::abs (read - paddle) <= kTolerance,
                            TextEncoding::NarrowToWide (std::format ("read {}, expected {}: {}", read, paddle, screen)).c_str());
        }
    }


    //  Business BASIC reads port B as PDL(0), PDL(1), BUTTON(0) and
    //  BUTTON(1), and port A as 2 and 3 of each. Player 1 is in port A.
    TEST_METHOD (BusinessBasic_ReadsBothPlayersPaddlesAndButtons)
    {
        constexpr Byte  kPorts[]   = { 150, 220, 10, 80 };
        const char    * kPressed[] = { "0 0 255 0", "0 0 0 255", "255 0 0 0", "0 255 0 0" };
        Basic256K       basic;
        GamePortState   state;



        state.paddle = { 10, 80, 150, 220 };
        WriteGamePort (basic.machine, state);
        CheckPaddles  (basic.machine, "HOME", kPorts);

        for (size_t button = 0; button < std::size (kPressed); button++)
        {
            state.buttons.reset();
            state.buttons.set (button);
            WriteGamePort     (basic.machine, state);
            Guest::RunCommand (basic.machine, "PRINT BUTTON(0);\" \";BUTTON(1);\" \";BUTTON(2);\" \";BUTTON(3)");
            CheckScreenHas    (basic.machine, kPressed[button]);
        }
    }


    //  Boots the Apple II Emulation disk to its menu, picks the language and
    //  runs to the lockout. Integer BASIC is picked on the configuration
    //  screen, which Escape opens.
    static void BootEmulationDisk (TestMachine & machine, const std::vector<Byte> & disk, Apple2EmulationLanguage language)
    {
        constexpr Byte  kEscape     = 0x1B;
        constexpr Byte  kRightArrow = 0x15;
        constexpr int   kMostSteps  = 2000000;
        constexpr int   kStepTicks  = 20;

        int  steps = 0;



        Guest::MountBytes    (machine, Guest::kDrive1, "apple3-apple2-emulation.dsk", DiskFormat::Dsk, disk);
        Guest::RequireScreen (machine, "EMULATION MODE");

        if (language == Apple2EmulationLanguage::IntegerBasic)
        {
            machine.GetApple3()->GetKeyboard().PressKey (kEscape);
            Guest::RequireScreen (machine, "LANGUAGE");
            machine.GetApple3()->GetKeyboard().PressKey (kRightArrow);
            machine.GetRunner().RunCycles (kTicksPerSecond);
        }

        machine.GetApple3()->GetKeyboard().PressKey ('\r');

        while (!machine.GetApple3()->GetMmu().IsLockedOut() && steps < kMostSteps)
        {
            machine.GetRunner().RunCycles (kStepTicks);
            steps++;
        }

        Assert::IsTrue (machine.GetApple3()->GetMmu().IsLockedOut(), L"the disk sets the lockout");
    }


    //  A machine turned on in emulation matches one that booted the disk:
    //  the firmware, the ROM, the character set and the registers.
    static void CheckDirectMatchesBoot (Apple2EmulationLanguage language)
    {
        constexpr Word  kFirmwareFirst = 0xC500;
        constexpr Word  kFirmwareLast  = 0xC7FF;
        constexpr int   kRomFirst      = 0xD000;
        constexpr int   kRomLast       = 0xFFFF;
        constexpr int   kGlyphCodes    = 128;
        constexpr int   kGlyphRows     = 8;

        TestMachine           booted ("Apple3");
        TestMachine           direct ("Apple3");
        std::vector<Byte>     disk   = GuestSession::RequireRepoImage ("Disks/Apple/apple3-apple2-emulation.dsk");
        Apple2EmulationImage  image;
        Apple3System        & a      = *booted.GetApple3();
        Apple3System        & b      = *direct.GetApple3();
        int                   wrong  = 0;



        BootEmulationDisk (booted, disk, language);

        Assert::AreEqual (S_OK, image.Load (disk, language));
        direct.SetApple2EmulationImage (std::move (image));
        direct.PowerCycle();

        for (int address = kFirmwareFirst; address <= kRomLast; address++)
        {
            bool  isCompared = address <= kFirmwareLast || address >= kRomFirst;

            wrong += (isCompared && a.GetMmu().PeekSystem ((Word) address) != b.GetMmu().PeekSystem ((Word) address)) ? 1 : 0;
        }

        Assert::AreEqual (0, wrong, L"the firmware and the ROM match");

        for (int code = 0; code < kGlyphCodes; code++)
        {
            for (int row = 0; row < kGlyphRows; row++)
            {
                wrong += (a.GetCharacterSet().GetGlyphRow ((Byte) code, row) != b.GetCharacterSet().GetGlyphRow ((Byte) code, row)) ? 1 : 0;
            }
        }

        Assert::AreEqual (0, wrong, L"the character set matches");

        Assert::IsTrue   (b.GetMmu().IsLockedOut());
        Assert::AreEqual (a.GetMmu().GetEnvironment(), b.GetMmu().GetEnvironment());
        Assert::AreEqual (a.GetMmu().GetZeroPage(),    b.GetMmu().GetZeroPage());
        Assert::AreEqual (a.GetMmu().GetBank(),        b.GetMmu().GetBank());

        for (Via6522 * via : { &a.GetVias().GetD(), &a.GetVias().GetE() })
        {
            Via6522  & other = (via == &a.GetVias().GetD()) ? b.GetVias().GetD() : b.GetVias().GetE();

            Assert::AreEqual (via->GetOra(),  other.GetOra());
            Assert::AreEqual (via->GetOrb(),  other.GetOrb());
            Assert::AreEqual (via->GetDdra(), other.GetDdra());
            Assert::AreEqual (via->GetDdrb(), other.GetDdrb());
        }
    }


    TEST_METHOD (Emulation_TurnedOnWithApplesoft_MatchesABootOfTheDisk)     { CheckDirectMatchesBoot (Apple2EmulationLanguage::Applesoft);    }
    TEST_METHOD (Emulation_TurnedOnWithIntegerBasic_MatchesABootOfTheDisk)  { CheckDirectMatchesBoot (Apple2EmulationLanguage::IntegerBasic); }


    //  No boot of the emulation disk: the DOS 3.3 master is in the drive
    //  when the power is turned on.
    TEST_METHOD (Emulation_TurnedOnWithApplesoft_BootsDos33)
    {
        TestMachine           machine ("Apple3");
        std::vector<Byte>     disk   = GuestSession::RequireRepoImage ("Disks/Apple/apple3-apple2-emulation.dsk");
        std::vector<Byte>     master = GuestSession::RequireDos33Master();
        Apple2EmulationImage  image;



        Assert::AreEqual (S_OK, image.Load (disk, Apple2EmulationLanguage::Applesoft));
        machine.SetApple2EmulationImage (std::move (image));

        Guest::MountBytes    (machine, Guest::kDrive1, "master.dsk", DiskFormat::Dsk, master);
        machine.PowerCycle();
        Guest::RequireScreen (machine, "SYSTEM MASTER");
        machine.GetRunner().RunCycles (kTicksPerSecond * 2);

        Guest::RunCommand (machine, "PRINT 6*7");
        CheckScreenHas    (machine, "\n42 ");
    }



    //  The Apple II Emulation disk's menu, then Return: the machine is locked
    //  into emulation, with INSERT APPLE II DISK on the screen. The DOS 3.3
    //  System Master boots to Applesoft, and lo-res and hi-res drawings match
    //  a ][+ given the same commands.
    TEST_METHOD (Emulation_BootsDos33_AndDrawsAsAnApple2Plus)
    {
        constexpr Byte     kEmulatedPaddles[] = { 10, 150, 80, 220 };
        const char       * kEmulatedButtons[] = { "100", "001", "010" };
        TestMachine        apple3 ("Apple3");
        TestMachine        apple2 ("Apple2Plus");
        GamePortState      gamePort;
        std::vector<Byte>  emulation = GuestSession::RequireRepoImage ("Disks/Apple/apple3-apple2-emulation.dsk");
        std::vector<Byte>  master    = GuestSession::RequireDos33Master();



        Guest::MountBytes    (apple3, Guest::kDrive1, "apple3-apple2-emulation.dsk", DiskFormat::Dsk, emulation);
        Guest::RequireScreen (apple3, "EMULATION MODE");
        Assert::IsFalse (apple3.GetApple3()->GetMmu().IsLockedOut(), L"the menu runs before the lockout");

        apple3.GetApple3()->GetKeyboard().PressKey ('\r');
        Guest::RequireScreen (apple3, "INSERT APPLE II DISK");
        Assert::IsTrue (apple3.GetApple3()->GetMmu().IsLockedOut(), L"and the machine is locked into emulation");
        Assert::IsTrue (apple3.GetApple3()->IsResetKeyEnabled(), L"the reset key is on under the lockout");

        Guest::MountBytes    (apple3, Guest::kDrive1, "master.dsk", DiskFormat::Dsk, master);
        Guest::RequireScreen (apple3, "SYSTEM MASTER");
        apple3.GetRunner().RunCycles (kTicksPerSecond * 2);

        Guest::RunCommand (apple3, "PRINT 6*7");
        CheckScreenHas    (apple3, "\n42 ");

        // The emulation disk's PREAD: PDL(0) and PDL(1) are the two ports'
        // X axes, and PDL(2) and PDL(3) their Y axes.
        gamePort.paddle = { 10, 80, 150, 220 };
        WriteGamePort (apple3, gamePort);
        CheckPaddles  (apple3, "HOME", kEmulatedPaddles);

        // $C061 is the first button of port A, and $C062 that of port B.
        for (size_t button = 0; button < std::size (kEmulatedButtons); button++)
        {
            gamePort.buttons.reset();
            gamePort.buttons.set (button);
            WriteGamePort     (apple3, gamePort);
            Guest::RunCommand (apple3, "PRINT PEEK(49249)>127;PEEK(49250)>127;PEEK(49251)>127");
            CheckScreenHas    (apple3, kEmulatedButtons[button]);
        }

        GuestSession::BootToPrompt (apple2, master);

        CheckGraphicsMatch (apple3, apple2, { "GR", "COLOR=13", "PLOT 10,10", "HLIN 0,39 AT 20", "COLOR=6", "VLIN 0,39 AT 30" }, L"lo-res");
        CheckGraphicsMatch (apple3, apple2, { "HGR", "HCOLOR=3", "HPLOT 0,0 TO 279,159", "HCOLOR=5", "HPLOT 0,159 TO 279,0" }, L"hi-res");

        //  Control-Reset is a system reset: the Apple /// boots from its ROM,
        //  and the Apple II session is gone (SVC 8.5).
        apple3.SoftReset();
        Assert::IsFalse (apple3.GetApple3()->GetMmu().IsLockedOut(), L"Control-Reset ends the lockout");
        Assert::IsTrue  (apple3.GetCpu()->GetPC() >= Apple3System::kRomStart, L"and the CPU starts in the ROM");
    }




    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Business BASIC debugging (User Story 14)
    //
    //  The release in memory is identified, a ten-line program with a GOSUB,
    //  a FOR loop, a string, an integer, a long integer and an array runs to
    //  a breakpoint on line 40, its variables and stack are read, and a
    //  statement step moves the text pointer. BasicStopMonitor is polled
    //  before each instruction, as the debugger does, within a fixed count.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class Apple3BasicContext : public IDebugExpressionContext
    {
    public:
        explicit Apple3BasicContext (TestMachine & machine) : m_machine (machine) {}

        bool TryGetRegister (const std::string & name, Word & value) const override
        {
            value = (name == "X") ? m_machine.GetCpu()->GetX() : 0;
            return name == "X";
        }

        //  The 64K view: the switched bank at $2000-$9FFF, the system bank elsewhere.
        bool TryPeek (Word address, Byte & value) const override
        {
            Apple3Mmu  & mmu = m_machine.GetApple3()->GetMmu();



            value = (address >= 0x2000 && address < 0xA000) ? mmu.PeekPhysical (mmu.GetBank(), (Word) (address - 0x2000)) : mmu.PeekSystem (address);
            return true;
        }

        bool TryPeekBank (Byte bank, Word address, Byte & value) const override
        {
            Apple3Mmu  & mmu = m_machine.GetApple3()->GetMmu();



            if (bank == kSystemBank)
            {
                value = mmu.PeekSystem (address);
                return true;
            }

            value = (bank < mmu.GetBankCount()) ? mmu.PeekPhysical (bank, address) : 0;
            return bank < mmu.GetBankCount();
        }

        bool TryResolveSymbol (const std::string & name, Word & address) const override
        {
            (void) name;
            address = 0;
            return false;
        }

    private:
        TestMachine  & m_machine;
    };


    //  Steps the CPU, polling the monitor before each instruction, until a
    //  stop or the instruction count runs out.
    static bool RunToBasicStop (TestMachine & machine, BasicStopMonitor & monitor, const IDebugExpressionContext & context)
    {
        static constexpr int  kMaxInstructions = 20'000'000;
        bool                  isStopped        = false;



        for (int i = 0; i < kMaxInstructions && !isStopped; i++)
        {
            isStopped = monitor.Poll (machine.GetCpu()->GetPC(), context);

            if (!isStopped)
            {
                machine.GetCpu()->StepOne();
            }
        }

        return isStopped;
    }


    //  A release's disk at the prompt, without its startup program.
    static void BootRelease (TestMachine & machine, const char * disk)
    {
        Guest::MountBytes    (machine, Guest::kDrive1, "boot.dsk", DiskFormat::Dsk, Guest::RemoveFile (GuestSession::RequireRepoImage (disk), "HELLO"));
        Guest::RequireScreen (machine, kpszPrompt);
    }


    //  The debugger's error messages against the interpreter's, with the
    //  interpreter in view as at an error. ERROR points $35 at its table with
    //  LDA #high, STA $36, LDA #low, STA $35. The last character of each
    //  message has its high bit set.
    static void CheckErrorMessages (const Apple3BasicContext & context, const BusinessBasicProgram & program)
    {
        static constexpr Byte                kLdaImmediate = 0xA9;
        static constexpr Byte                kStaZeroPage  = 0x85;
        static constexpr Byte                kPointer      = 0x35;
        static constexpr Byte                kLowBits      = 0x7F;
        static constexpr int                 kSearched     = 0x80;
        static constexpr Byte                kLastCode     = 40;
        static const std::map<Byte, std::string>  s_kRelease10 = { { 13, "REDIM" }, { 26, "A " }, { 37, "DEVICE DISCONECTED" } };

        const BusinessBasicRelease  & release = program.GetRelease();
        Word                          at      = release.GetErrorSaveAddress();
        Word                          end     = (Word) (at + kSearched);
        auto                          peek    = [&context] (int address) { Byte value = 0; context.TryPeek ((Word) address, value); return value; };



        while (at < end && !(peek (at)     == kLdaImmediate && peek (at + 2) == kStaZeroPage && peek (at + 3) == kPointer + 1 &&
                             peek (at + 4) == kLdaImmediate && peek (at + 6) == kStaZeroPage && peek (at + 7) == kPointer))
        {
            at++;
        }

        Assert::IsTrue (at < end, L"ERROR's pointer to its messages");
        at = (Word) ((peek (at + 1) << 8) | peek (at + 5));

        for (Byte code = 1; code <= kLastCode; code++)
        {
            std::string  text;
            Byte         ch    = 0;
            auto         found = s_kRelease10.find (code);



            while (!(ch & ~kLowBits))
            {
                ch    = peek (at++);
                text += (char) (ch & kLowBits);
            }

            if (release.GetVersion() == BusinessBasicRelease::Version::Basic10 && found != s_kRelease10.end())
            {
                Assert::AreEqual (found->second, text);
                continue;
            }

            Assert::AreEqual (text, program.GetErrorMessage (code));
        }
    }


    //  The tokenizer against a release's interpreter. The bytes Business
    //  BASIC stores for typed lines are the tokenizer's for the same lines,
    //  and a listing the load writes put in memory lists and runs.
    static void CheckTokenizer (TestMachine & machine, BusinessBasicRelease::Version version)
    {
        static constexpr const char * kLines[] =
        {
            "10 A=1.5:B%=7", "20 PRINT \"A B\";TAB(5);A:REM A B", "30 FOR I=1 TO 3 STEP 1:NEXT I", "40 DATA A B, PRINT:END",
            "50 IF A THEN PRINT A$+TIME$", "60 PRINTA:FORI=1TO3", "70 DEF FN A(X)=X*2:Y=FN A(2):Z=FNA(3)", "80 ? LEN(D$):! note",
            "90 ON A GOTO 10,20:SAVE X1:PRINT", "100 x=1:print x", "110 OPEN#1,ABC:GOSUB 40", "120 A=B AND C OR NOT D:E=F MOD 2",
            "130 PRINT USING\"##\";A:INPUT\"X\";B$", "140 G O T O 10", "150PRINT 1", "160   NEXT",
            "170 A.TO=1:BYE", "180 DATAX,TO:OUTREC=9", "190 X=EXFN.A:PRINT PROGPREFIX$", "200 X=BUTTON(1):INDENT=2", "210 DATA FOR A, B:! TO C",
        };
        static constexpr const char * kLoaded = "10 A$=\"LOADED\":B=6*7\n20 DIM C(5):C(2)=B\n30 PRINT A$;\" \";C(2)\n";

        Apple3BasicContext                        context (machine);
        int                                       nextId  = 0;
        BreakpointTable                           table   (nextId);
        BasicStopMonitor                          monitor (table);
        std::unique_ptr<BusinessBasicProgram>     program;
        std::string                               listing;
        std::vector<Byte>                         tokenized;
        std::vector<Byte>                         stored;
        std::vector<BusinessBasicProgram::Write>  writes;
        ApplesoftListingError                     error;
        size_t                                    same    = 0;
        HRESULT                                   hr      = S_OK;



        for (const char * line : kLines)
        {
            Guest::RunCommand (machine, line);
            listing += std::string (line) + "\n";
        }

        program = BasicProgramFactory::CreateBusinessBasic (context);
        Assert::IsNotNull (program.get(), L"a release is identified");
        Assert::IsTrue    (program->GetRelease().GetVersion() == version, L"and it is the disk's");
        hr = BusinessBasicTokenizer::Tokenize (listing, program->GetRelease(), tokenized, error);
        Assert::IsTrue (SUCCEEDED (hr), TextEncoding::Utf8ToWide (error.reason).c_str());

        stored = program->GetProgramBytes();

        while (same < std::min (stored.size(), tokenized.size()) && stored[same] == tokenized[same])
        {
            same++;
        }

        Assert::IsTrue (stored == tokenized, std::format (L"{} stored and {} tokenized bytes, the same for the first {}", stored.size(), tokenized.size(), same).c_str());

        hr = BusinessBasicTokenizer::Tokenize (kLoaded, program->GetRelease(), tokenized, error);
        Assert::IsTrue (SUCCEEDED (hr), TextEncoding::Utf8ToWide (error.reason).c_str());
        Assert::IsTrue (program->TryMakeLoadWrites (tokenized, writes));

        for (const BusinessBasicProgram::Write & write : writes)
        {
            Byte  * cell = machine.GetApple3()->GetMmu().GetDebugCell (write.at);



            Assert::IsNotNull (cell);
            *cell = write.value;
        }

        Guest::RunCommand (machine, "LIST");
        CheckScreenHas    (machine, "C(2)=B");
        Guest::RunCommand (machine, "RUN");
        CheckScreenHas    (machine, "LOADED 42");

        table.AddBasicError();
        Guest::Type (machine, "PRINT 1/0\r");
        Assert::IsTrue   (RunToBasicStop (machine, monitor, context), L"the error stops");
        Assert::AreEqual (std::string ("DIVISION BY ZERO"), monitor.GetStop().report.error);
        CheckErrorMessages (context, *program);
    }


    static void CheckDebugging (TestMachine & machine)
    {
        static constexpr const char * kLines[] =
        {
            "10 A=1.5:B%=7", "20 C&=123456789012:D$=\"HELLO\"", "30 DIM E(3):GOTO 60", "40 E(I)=I*2:PRINT E(I)", "50 RETURN",
            "60 FOR I=1 TO 3", "70 GOSUB 40", "80 NEXT I", "90 PRINT \"DONE\"", "100 END",
        };

        Apple3BasicContext              context (machine);
        int                             nextId  = 0;
        BreakpointTable                 table (nextId);
        BasicStopMonitor                monitor (table);
        std::string                     reason;
        std::unique_ptr<IBasicProgram>  program;
        std::vector<BasicVariable>      variables;
        std::vector<BasicArray>         arrays;
        std::vector<BasicFrame>         frames;
        std::vector<BasicLine>          lines;
        Word                            text    = 0;
        BasicReference                  element;
        auto                            find    = [&variables] (const char * name)
        {
            auto  found = std::ranges::find_if (variables, [name] (const BasicVariable & variable) { return variable.name == name; });



            return (found != variables.end()) ? found->value : std::string ("(missing)");
        };



        for (const char * line : kLines)
        {
            Guest::RunCommand (machine, line);
        }

        program = BasicProgramFactory::Create (context, reason);
        Assert::IsNotNull (program.get(), TextEncoding::Utf8ToWide (reason).c_str());
        Assert::AreEqual (std::string ("Business BASIC"), std::string (program->GetDialectName()));
        Assert::IsTrue   (program->TryGetListing (lines));
        Assert::AreEqual ((size_t) 10, lines.size());

        table.AddBasicLine (40);
        Guest::Type (machine, "RUN\r");
        Assert::IsTrue (RunToBasicStop (machine, monitor, context), L"the program stops");
        Assert::AreEqual (40, (int) monitor.GetStop().report.line.value_or (0), L"on line 40");

        program = BasicProgramFactory::Create (context, reason);
        program->GetVariables (variables);
        program->GetArrays    (arrays);
        program->GetFrames    (frames);
        text = program->GetTextPointer (true);

        Assert::AreEqual (std::string ("1.5"),          find ("A"));
        Assert::AreEqual (std::string ("7"),            find ("B%"));
        Assert::AreEqual (std::string ("123456789012"), find ("C&"));
        Assert::AreEqual (std::string ("HELLO"),        find ("D$"));
        Assert::AreEqual (std::string ("1"),            find ("I"));
        Assert::AreEqual ((size_t) 1, arrays.size(), L"E is the only array");
        Assert::AreEqual (4, arrays[0].sizes[0]);

        Assert::AreEqual ((size_t) 2, frames.size(), L"a GOSUB inside a FOR");
        Assert::IsTrue   (frames[0].kind == BasicFrameKind::Gosub);
        Assert::AreEqual (70, (int) frames[0].line);
        Assert::IsTrue   (frames[1].kind == BasicFrameKind::For);
        Assert::AreEqual (std::string ("I"), frames[1].variable);
        Assert::AreEqual (std::string ("3"), frames[1].limit);

        monitor.ClearStop();
        table.ClearKind (BreakpointKind::BasicLine);
        Assert::IsTrue (monitor.TryBeginStep (BasicStepKind::Statement, context, reason));
        machine.GetCpu()->StepOne();
        Assert::IsTrue (RunToBasicStop (machine, monitor, context), L"the step stops");
        Assert::IsTrue (monitor.GetStop().reason == StopReason::BasicStep);

        program = BasicProgramFactory::Create (context, reason);
        Assert::AreEqual (40, (int) program->GetCurrentLine().value_or (0), L"PRINT E(I) is on line 40");
        Assert::IsTrue   (program->GetTextPointer (true) > text, L"the mark moves to the second statement");
        Assert::IsFalse  (program->IsAtLineStart (40));

        Assert::IsTrue   (program->ParseReference ("E(1)", element));
        Assert::AreEqual (std::string ("2"), program->GetValueText (element), L"E(1) was set by the first statement");
    }


    //  BASICLOAD replaces a typed program with a listing that runs, and
    //  BASICCLEAR deletes the program and the variables. A line typed after
    //  each one runs, so the interpreter's pointers are good.
    static void CheckCommands (TestMachine & machine)
    {
        MachineDebugTarget         target   (machine);
        NullDebugNotificationSink  sink;
        DebugSession               session  (target, sink, RunState::Paused);
        MemoryHandlers             handlers;
        InMemoryFileSystem         files;
        Reply                      reply;



        session.AddHandler (&handlers);
        session.GetHostFiles().SetFileSystem (&files);
        AssertSucceeded (files.WriteAllText (L"C:\\Work\\prog.bas", "10 A$=\"BY COMMAND\":B=6*7\n20 PRINT A$;\" \";B\n"));

        Guest::RunCommand (machine, "10 PRINT \"TYPED\"");
        reply = session.ExecuteLine ("BASICLOAD \"C:\\Work\\prog.bas\"");
        Assert::IsTrue    (reply.status == CommandStatus::Ok, TextEncoding::Utf8ToWide (reply.error.detail).c_str());

        Guest::RunCommand (machine, "HOME");
        Guest::RunCommand (machine, "LIST");
        CheckScreenHas    (machine, "20 ");
        CheckScreenLacks  (machine, "TYPED");
        Guest::RunCommand (machine, "RUN");
        CheckScreenHas    (machine, "BY COMMAND 42");

        Guest::RunCommand (machine, "30 PRINT \"ADDED\"");
        Guest::RunCommand (machine, "RUN");
        CheckScreenHas    (machine, "ADDED");

        reply = session.ExecuteLine ("BASICCLEAR");
        Assert::IsTrue    (reply.status == CommandStatus::Ok, TextEncoding::Utf8ToWide (reply.error.detail).c_str());

        Guest::RunCommand (machine, "HOME");
        Guest::RunCommand (machine, "LIST");
        CheckScreenLacks  (machine, "COMMAND");
        Guest::RunCommand (machine, "PRINT \"B IS \";B");
        CheckScreenHas    (machine, "B IS 0");
        Guest::RunCommand (machine, "10 PRINT 3*5;\" AFTER\"");
        Guest::RunCommand (machine, "RUN");
        CheckScreenHas    (machine, "15 AFTER");
    }


    TEST_METHOD (BusinessBasic_LoadsAndClearsByCommand)
    {
        Basic128K  basic;



        CheckCommands (basic.machine);
    }


    TEST_METHOD (BusinessBasic_StoresLinesAsTheTokenizerDoes)
    {
        Basic128K  basic;



        CheckTokenizer (basic.machine, BusinessBasicRelease::Version::Basic123);
    }


    //  SOS displays a message in the top four rows and turns the screen off
    //  below them on every frame. Two changes of the Alpha Lock key end the
    //  message, once the volume is back.
    TEST_METHOD (Sos_AsksForAVolume_OnTheTopRowsOnly)
    {
        constexpr int                  kMessageLines = 32;
        Basic128K                      basic;
        std::vector<Byte>              volume = Guest::MakeBlankVolume ("ONE");
        std::unique_ptr<Apple3Screen>  screen = std::make_unique<Apple3Screen>();
        std::set<Byte>                 above;
        std::set<Byte>                 below;



        Guest::MountBytes    (basic.machine, Guest::kDrive2, "one.dsk", DiskFormat::Dsk, volume);
        Guest::RunCommand    (basic.machine, "OPEN#1,\"/ONE/F\"");
        Guest::MountBytes    (basic.machine, Guest::kDrive2, "two.dsk", DiskFormat::Dsk, Guest::MakeBlankVolume ("TWO"));
        Guest::Type          (basic.machine, "PRINT#1;\"HELLO\":CLOSE#1\r");
        Guest::RequireScreen (basic.machine, "Insert volume: ONE");

        basic.machine.GetRunner().RunCycles (Guest::kTicksPerSecond);
        basic.machine.GetApple3()->GetVideo().Render (*screen);

        for (int y = 0; y < Apple3Screen::kHeight; y++)
        {
            for (int x = 0; x < Apple3Screen::kWidth; x++)
            {
                ((y < kMessageLines) ? above : below).insert (screen->Get (x, y));
            }
        }

        Assert::AreEqual ((size_t) 2, above.size(), L"the message is lit");
        Assert::AreEqual ((size_t) 1, below.size(), L"the screen is off below it");

        Guest::MountBytes (basic.machine, Guest::kDrive2, "one.dsk", DiskFormat::Dsk, volume);

        for (bool isDown : { true, false })
        {
            basic.machine.GetRunner().RunCycles (Guest::kTicksPerSecond);
            basic.machine.GetApple3()->GetKeyboard().SetAlphaLock (isDown);
        }

        Guest::RequireScreen (basic.machine, "CLOSE#1");
    }


    TEST_METHOD (BusinessBasic_DebugsAProgramAtSourceLevel)
    {
        Basic128K  basic;



        CheckDebugging (basic.machine);
    }


    //  The same checks on the disks of the other releases. NEW clears the
    //  program of the check before.
    static void CheckRelease (const char * disk, BusinessBasicRelease::Version version)
    {
        TestMachine  machine ("Apple3", TestMachine::Video::Timed, Configure128K);



        BootRelease       (machine, disk);
        CheckDebugging    (machine);
        Guest::RunCommand (machine, "");
        Guest::RunCommand (machine, "NEW");
        CheckCommands     (machine);
        Guest::RunCommand (machine, "NEW");
        CheckTokenizer    (machine, version);
    }


    TEST_METHOD (BusinessBasic_IsDebugged_Release10) { CheckRelease ("Disks/Apple/apple3-business-basic-1.0.dsk", BusinessBasicRelease::Version::Basic10); }
    TEST_METHOD (BusinessBasic_IsDebugged_Release11) { CheckRelease ("Disks/Apple/apple3-business-basic-1.1.dsk", BusinessBasicRelease::Version::Basic11); }
    TEST_METHOD (BusinessBasic_IsDebugged_Release12) { CheckRelease ("Disks/Apple/apple3-business-basic-1.2.dsk", BusinessBasicRelease::Version::Basic12); }
    TEST_METHOD (BusinessBasic_IsDebugged_Release13) { CheckRelease ("Disks/Apple/apple3-business-basic-1.3.dsk", BusinessBasicRelease::Version::Basic13); }
};