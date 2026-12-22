#include "Pch.h"

#include "EmuTests/GuestSession.h"
#include "EmuTests/TestMachine.h"
#include "HResultAssert.h"
#include "Video/MachineFrameRenderer.h"
#include "Machines/Apple3/Apple3System.h"
#include "Machines/Apple3/Apple3TextCells.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/Denibblizer.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Debugger/Basic/BasicProgramFactory.h"
#include "Debugger/Basic/BasicStopMonitor.h"
#include "Debugger/BreakpointTable.h"
#include "Core/MachineConfig.h"
#include "Shell/MachineConnectors.h"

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
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3SosTests)
{
public:

    static constexpr uint64_t      kTicksPerSecond     = 2040968;
    static constexpr int           kSecondsToPrompt    = 40;
    static constexpr int           kDiskSlot           = 6;
    static constexpr int           kDrive1             = 0;
    static constexpr const char *  kpszBusinessBasic   = "Disks/Apple/apple3-business-basic.dsk";
    static constexpr size_t        kDiskBytes          = 143360;
    static constexpr size_t        kMixedFirstLine     = 160;


    //  The screen as text: 80 columns when the 80-column switch is set,
    //  40 otherwise, one line per row, with control codes as spaces.
    static std::string GetScreenText (Apple3System & system)
    {
        bool         is80    = system.GetVideo().Is80Columns();
        int          columns = is80 ? Apple3TextCells::kColumns * 2 : Apple3TextCells::kColumns;
        std::string  text;



        for (int row = 0; row < Apple3TextCells::kRows; row++)
        {
            for (int column = 0; column < columns; column++)
            {
                Word  page = (!is80 || column % 2 == 0) ? Apple3TextCells::kPage1 : Apple3TextCells::kPage2;
                Word  cell = (Word) (Apple3TextCells::GetRowAddress (row, page) + (is80 ? column / 2 : column));
                Byte  c    = (Byte) (system.GetMmu().PeekSystem (cell) & 0x7F);



                text += (c >= 0x20 && c < 0x7F) ? (char) c : ' ';
            }

            text += '\n';
        }

        return text;
    }


    //  Runs a second at a time until the screen contains the text.
    static bool RunUntilScreenHas (TestMachine & machine, const std::string & text, int seconds)
    {
        bool  isFound = false;



        for (int second = 0; second < seconds && !isFound; second++)
        {
            machine.GetRunner().RunCycles (kTicksPerSecond);
            isFound = GetScreenText (*machine.GetApple3()).find (text) != std::string::npos;
        }

        return isFound;
    }


    //  Types each character once the program has taken the one before.
    static void Type (TestMachine & machine, const std::string & text)
    {
        Apple3Keyboard  & keyboard = machine.GetApple3()->GetKeyboard();



        for (char c : text)
        {
            for (int wait = 0; wait < 100 && !keyboard.IsStrobeClear(); wait++)
            {
                machine.GetRunner().RunCycles (kTicksPerSecond / 100);
            }

            keyboard.PressKey ((Byte) c);
            machine.GetRunner().RunCycles (kTicksPerSecond / 50);
        }
    }


    //  Types a command and runs until Business BASIC's prompt is back on the
    //  last line that has text.
    static void RunCommand (TestMachine & machine, const std::string & command, int seconds = 20)
    {
        bool  isBack = false;



        Type (machine, command + "\r");

        for (int tenth = 0; tenth < seconds * 10 && !isBack; tenth++)
        {
            std::string  screen = GetScreenText (*machine.GetApple3());
            size_t       last   = screen.find_last_not_of (" \n");
            size_t       start  = (last == std::string::npos) ? 0 : screen.rfind ('\n', last);



            machine.GetRunner().RunCycles (kTicksPerSecond / 10);
            isBack = last != std::string::npos && screen.substr (start + 1, last - start) == ")";
        }
    }


    static void MountBusinessBasic (TestMachine & machine)
    {
        std::vector<Byte>  bytes = GuestSession::RequireRepoImage (kpszBusinessBasic);
        HRESULT            hr    = machine.GetDiskStore().MountFromBytes (kDiskSlot, kDrive1, "apple3-business-basic.dsk", DiskFormat::Dsk, bytes);



        AssertSucceeded (hr, L"the Business BASIC disk mounts");
        machine.GetStorage().ConnectDiskToController (kDiskSlot, kDrive1);
    }


    static void CheckBusinessBasicPrompt (uint32_t memoryK)
    {
        TestMachine  machine ("Apple3", [memoryK] (MachineConfig & config) { config.memoryK = memoryK; });



        MountBusinessBasic (machine);

        Assert::IsTrue (RunUntilScreenHas (machine, "Apple Business BASIC v1.23", kSecondsToPrompt),
                        L"SOS loads Business BASIC, and its banner is on the screen");
        Assert::IsTrue (RunUntilScreenHas (machine, "BLOCKS FREE", kSecondsToPrompt),
                        L"and the disk's startup program runs to its end");
    }


    TEST_METHOD (NoDisk_RetryIsOnTheScreen)
    {
        TestMachine  machine ("Apple3");



        Assert::IsTrue (RunUntilScreenHas (machine, "RETRY", kSecondsToPrompt));
    }


    TEST_METHOD (BusinessBasic_RunsTheStartupProgram_128K)
    {
        CheckBusinessBasicPrompt (128);
    }


    TEST_METHOD (BusinessBasic_RunsTheStartupProgram_256K)
    {
        CheckBusinessBasicPrompt (256);
    }


    TEST_METHOD (Plus_BootsBusinessBasic)
    {
        TestMachine  machine ("Apple3Plus");



        MountBusinessBasic (machine);

        Assert::IsTrue (RunUntilScreenHas (machine, "Apple Business BASIC v1.23", kSecondsToPrompt), L"the Plus boots SOS and Business BASIC");
        Assert::IsTrue (RunUntilScreenHas (machine, "BLOCKS FREE", kSecondsToPrompt));

        RunCommand (machine, "PRINT 6*7");
        Assert::IsTrue (GetScreenText (*machine.GetApple3()).find ("\n42 ") != std::string::npos, L"BASIC prints 42");
    }


    //  A SOS error is on the screen whatever the memory size. The stock
    //  SOS.DRIVER files have no .D4, so CATALOG .D4 is an error.
    static void CheckErrorIsReported (uint32_t memoryK)
    {
        TestMachine  machine ("Apple3", [memoryK] (MachineConfig & config) { config.memoryK = memoryK; });



        MountBusinessBasic (machine);
        Assert::IsTrue (RunUntilScreenHas (machine, "BLOCKS FREE", kSecondsToPrompt));

        Type (machine, "CATALOG .D4\r");

        Assert::IsTrue (RunUntilScreenHas (machine, "?FILE NOT FOUND ERROR", 10), TextEncoding::Utf8ToWide (GetScreenText (*machine.GetApple3())).c_str());
    }


    TEST_METHOD (BusinessBasic_ReportsAnError_128K)
    {
        CheckErrorIsReported (128);
    }


    TEST_METHOD (BusinessBasic_ReportsAnError_256K)
    {
        CheckErrorIsReported (256);
    }


    //  SOS reads the date from the clock chip, which starts at the host's
    //  local time.
    TEST_METHOD (BusinessBasic_DateIsTheHostsDate)
    {
        TestMachine  machine ("Apple3");
        SYSTEMTIME   local = {};
        std::string  date;



        MountBusinessBasic (machine);
        Assert::IsTrue (RunUntilScreenHas (machine, "BLOCKS FREE", kSecondsToPrompt));

        GetLocalTime (&local);
        date = std::format ("\n{:02}/{:02}/{:02}", local.wYear % 100, local.wMonth, local.wDay);

        RunCommand (machine, "PRINT DATE$");
        Assert::IsTrue (GetScreenText (*machine.GetApple3()).find (date) != std::string::npos, TextEncoding::Utf8ToWide (GetScreenText (*machine.GetApple3())).c_str());
    }

    //  The Confidence Program's Machine Configuration screen: the memory
    //  size, the drive online, and every interrupt source checked.
    static void CheckMachineConfiguration (uint32_t memoryK)
    {
        TestMachine        machine ("Apple3", [memoryK] (MachineConfig & config) { config.memoryK = memoryK; });
        std::vector<Byte>  bytes   = GuestSession::RequireRepoImage ("Disks/Apple/apple3-confidence-test.dsk");
        std::string        screen;



        MountBytes (machine, 0, "apple3-confidence-test.dsk", bytes);

        Assert::IsTrue (RunUntilScreenHas (machine, "RETURN to accept", kSecondsToPrompt), L"the menu is on the screen");
        Type (machine, "\r");
        Assert::IsTrue (RunUntilScreenHas (machine, "ESCAPE to exit", kSecondsToPrompt), L"the configuration checks are done");

        screen = GetScreenText (*machine.GetApple3());

        Assert::IsTrue (screen.find (std::format ("Memory Map good for: {}K", memoryK)) != std::string::npos, TextEncoding::Utf8ToWide (screen).c_str());
        Assert::IsTrue (screen.find ("Online          [*]") != std::string::npos, L".D1 is online");
        Assert::IsTrue (screen.find ("D.6522      [*]     [*]     [*]     [*]     [*]     [*]") != std::string::npos, L"D VIA interrupts");
        Assert::IsTrue (screen.find ("E.6522      [*]     [*]     [*]     [*]     [*]     [*]") != std::string::npos, L"E VIA interrupts");
        Assert::IsTrue (screen.find ("IRQ  [*]        I/O NMI  [*]           ACIA  [*]") != std::string::npos, L"IRQ, NMI and ACIA");
    }


    TEST_METHOD (ConfidenceProgram_MachineConfiguration_128K)
    {
        CheckMachineConfiguration (128);
    }


    TEST_METHOD (ConfidenceProgram_MachineConfiguration_256K)
    {
        CheckMachineConfiguration (256);
    }

    //  The Confidence Program's Memory Test on 128K: three passes with no
    //  mark in the rows of banks 0 to 2.
    TEST_METHOD (ConfidenceProgram_MemoryTestPasses)
    {
        TestMachine        machine ("Apple3");
        std::vector<Byte>  bytes   = GuestSession::RequireRepoImage ("Disks/Apple/apple3-confidence-test.dsk");
        std::string        screen;



        MountBytes (machine, 0, "apple3-confidence-test.dsk", bytes);
        Assert::IsTrue (RunUntilScreenHas (machine, "RETURN to accept", kSecondsToPrompt));

        machine.GetApple3()->GetKeyboard().PressSpecialKey (AppleSpecialKey::Down);
        machine.GetRunner().RunCycles (kTicksPerSecond);
        Type (machine, "\r");

        Assert::IsTrue (RunUntilScreenHas (machine, "Pass:      3", 60), L"the test runs three passes");

        screen = GetScreenText (*machine.GetApple3());

        for (const char * row : { "\n 64   0", "\n 96   1", "\n128   2" })
        {
            size_t       at   = screen.find (row);
            std::string  rest = (at != std::string::npos) ? screen.substr (at + strlen (row), Apple3TextCells::kColumns * 2 - strlen (row) + 1) : std::string ("missing");



            Assert::IsTrue (rest.find_first_not_of (' ') == std::string::npos, TextEncoding::Utf8ToWide (screen).c_str());
        }
    }

    TEST_METHOD (BusinessBasic_PrintsSixTimesSeven)
    {
        TestMachine  machine ("Apple3");



        MountBusinessBasic (machine);
        Assert::IsTrue (RunUntilScreenHas (machine, "BLOCKS FREE", kSecondsToPrompt));

        Type (machine, "PRINT 6*7\r");

        Assert::IsTrue (RunUntilScreenHas (machine, "\n42 ", 2), L"BASIC prints 42 on the next line");
    }


    //  A line written to .RS232 comes back through the loopback plug on the
    //  serial port.
    TEST_METHOD (Rs232_ALineComesBackThroughTheLoopbackPlug)
    {
        TestMachine  machine ("Apple3");
        std::string  screen;



        AssertSucceeded (machine.GetConnectors().ConnectSerialPort (1, kpszSerialLoopback, nullptr, nullptr));
        MountBusinessBasic (machine);
        Assert::IsTrue (RunUntilScreenHas (machine, "BLOCKS FREE", kSecondsToPrompt));

        RunCommand (machine, "10 OPEN#1,\".RS232\"");
        RunCommand (machine, "20 PRINT#1;\"CASSO\"");
        RunCommand (machine, "30 INPUT#1;A$");
        RunCommand (machine, "40 PRINT \"READ \";A$");
        RunCommand (machine, "50 CLOSE");
        RunCommand (machine, "RUN");

        screen = GetScreenText (*machine.GetApple3());
        Assert::IsTrue (screen.find ("\nREAD CASSO") != std::string::npos, TextEncoding::Utf8ToWide (screen).c_str());
    }


    //  A blank SOS volume, which has the ProDOS volume format.
    static std::vector<Byte> MakeBlankVolume (const std::string & name)
    {
        std::vector<Byte>  bytes (kDiskBytes);



        AssertSucceeded (ProDosSkeleton::Write (bytes, name), L"the blank volume is built");
        return bytes;
    }


    static void MountBytes (TestMachine & machine, int drive, const std::string & name, const std::vector<Byte> & bytes)
    {
        HRESULT  hr = machine.GetDiskStore().MountFromBytes (kDiskSlot, drive, name, DiskFormat::Dsk, bytes);



        AssertSucceeded (hr, L"the disk mounts");
        machine.GetStorage().ConnectDiskToController (kDiskSlot, drive);
    }


    //  Business BASIC in .D1, and blank volumes TWO, THREE and FOUR in .D2 to
    //  .D4. The SOS.DRIVER files on the stock disks define .D1 to .D3, so
    //  SOS accesses .D4 only with a driver configured for it.
    struct FourDriveMachine
    {
        TestMachine  machine;

        explicit FourDriveMachine (uint32_t memoryK = 128)
            : machine ("Apple3", [memoryK] (MachineConfig & config) { config.externalDrives = 3; config.memoryK = memoryK; })
        {
            MountBusinessBasic (machine);
            MountBytes (machine, 1, "two.dsk",   MakeBlankVolume ("TWO"));
            MountBytes (machine, 2, "three.dsk", MakeBlankVolume ("THREE"));
            MountBytes (machine, 3, "four.dsk",  MakeBlankVolume ("FOUR"));

            Assert::IsTrue (RunUntilScreenHas (machine, "BLOCKS FREE", kSecondsToPrompt), L"Business BASIC is at its prompt");
        }

        //  The disk in a drive as the 140K sector image.
        std::vector<Byte> GetDiskBytes (int drive)
        {
            std::vector<Byte>  bytes;



            AssertSucceeded (Denibblizer::Denibblize (*machine.GetDiskStore().GetImage (kDiskSlot, drive), DiskFormat::Dsk, bytes));
            return bytes;
        }

        std::wstring GetScreen() { return TextEncoding::Utf8ToWide (GetScreenText (*machine.GetApple3())); }
    };


    TEST_METHOD (FourDrives_EachVolumeIsListed)
    {
        FourDriveMachine  rig;



        Type (rig.machine, "CATALOG .D2\r");
        Assert::IsTrue (RunUntilScreenHas (rig.machine, "TWO ", 10), rig.GetScreen().c_str());

        Type (rig.machine, "CATALOG .D3\r");
        Assert::IsTrue (RunUntilScreenHas (rig.machine, "THREE ", 10), rig.GetScreen().c_str());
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



        RunCommand (rig.machine, "10 PRINT \"FOUR DRIVES\"");
        RunCommand (rig.machine, "SAVE .D2/HELLO");
        RunCommand (rig.machine, "SAVE .D3/HELLO");
        RunCommand (rig.machine, "CATALOG .D3");
        Assert::IsTrue (GetScreenText (*rig.machine.GetApple3()).find ("HELLO") != std::string::npos, rig.GetScreen().c_str());

        AssertSucceeded (ProDosReader::ExtractFile (rig.GetDiskBytes (1), "HELLO", two,   fileType, auxType), L"HELLO is on .D2");
        AssertSucceeded (ProDosReader::ExtractFile (rig.GetDiskBytes (2), "HELLO", three, fileType, auxType), L"HELLO is on .D3");

        Assert::IsFalse (two.empty());
        Assert::IsTrue  (two == three, L"the two copies are the same bytes");
    }


    TEST_METHOD (FourDrives_AWriteProtectedDiskTakesNoSave)
    {
        FourDriveMachine  rig;



        rig.machine.GetDiskStore().GetImage (kDiskSlot, 2)->SetWriteProtected (true);

        RunCommand (rig.machine, "10 PRINT 1");
        RunCommand (rig.machine, "SAVE .D3/HELLO");

        Assert::IsTrue (GetScreenText (*rig.machine.GetApple3()).find ("?WRITE PROTECT ERROR") != std::string::npos, rig.GetScreen().c_str());
    }


    //  With one external drive plugged in, .D3 has no drive behind it, so no
    //  volume is found there.
    TEST_METHOD (OneExternalDrive_D3IsNotThere)
    {
        TestMachine  machine ("Apple3", [] (MachineConfig & config) { config.externalDrives = 1; });



        MountBusinessBasic (machine);
        Assert::IsTrue (RunUntilScreenHas (machine, "BLOCKS FREE", kSecondsToPrompt));

        RunCommand (machine, "CATALOG .D3");
        Assert::IsTrue (GetScreenText (*machine.GetApple3()).find ("?VOLUME NOT FOUND ERROR") != std::string::npos, TextEncoding::Utf8ToWide (GetScreenText (*machine.GetApple3())).c_str());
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
            Type (apple3, command + "\r");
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


    //  The Apple II Emulation disk's menu, then Return: the machine is locked
    //  into emulation, with INSERT APPLE II DISK on the screen. The DOS 3.3
    //  System Master boots to Applesoft, and lo-res and hi-res drawings match
    //  a ][+ given the same commands.
    TEST_METHOD (Emulation_BootsDos33_AndDrawsAsAnApple2Plus)
    {
        TestMachine        apple3 ("Apple3");
        TestMachine        apple2 ("Apple2Plus");
        std::vector<Byte>  emulation = GuestSession::RequireRepoImage ("Disks/Apple/apple3-apple2-emulation.dsk");
        std::vector<Byte>  master    = GuestSession::RequireDos33Master();



        MountBytes (apple3, kDrive1, "apple3-apple2-emulation.dsk", emulation);
        Assert::IsTrue (RunUntilScreenHas (apple3, "EMULATION MODE", kSecondsToPrompt), L"the emulation disk's menu");
        Assert::IsFalse (apple3.GetApple3()->GetMmu().IsLockedOut(), L"the menu runs before the lockout");

        apple3.GetApple3()->GetKeyboard().PressKey ('\r');
        Assert::IsTrue (RunUntilScreenHas (apple3, "INSERT APPLE II DISK", kSecondsToPrompt), L"INSERT APPLE II DISK is on the screen");
        Assert::IsTrue (apple3.GetApple3()->GetMmu().IsLockedOut(), L"and the machine is locked into emulation");
        Assert::IsTrue (apple3.GetApple3()->IsResetKeyEnabled(), L"the reset key is on under the lockout");

        MountBytes (apple3, kDrive1, "master.dsk", master);
        Assert::IsTrue (RunUntilScreenHas (apple3, "SYSTEM MASTER", kSecondsToPrompt), L"the System Master boots");
        apple3.GetRunner().RunCycles (kTicksPerSecond * 2);

        RunCommand (apple3, "PRINT 6*7");
        Assert::IsTrue (GetScreenText (*apple3.GetApple3()).find ("\n42 ") != std::string::npos, TextEncoding::Utf8ToWide (GetScreenText (*apple3.GetApple3())).c_str());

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


    TEST_METHOD (BusinessBasic_DebugsAProgramAtSourceLevel)
    {
        static constexpr const char * kLines[] =
        {
            "10 A=1.5:B%=7", "20 C&=123456789012:D$=\"HELLO\"", "30 DIM E(3):GOTO 60", "40 E(I)=I*2:PRINT E(I)", "50 RETURN",
            "60 FOR I=1 TO 3", "70 GOSUB 40", "80 NEXT I", "90 PRINT \"DONE\"", "100 END",
        };

        TestMachine                     machine ("Apple3");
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



        MountBusinessBasic (machine);
        Assert::IsTrue (RunUntilScreenHas (machine, "BLOCKS FREE", kSecondsToPrompt));

        for (const char * line : kLines)
        {
            RunCommand (machine, line);
        }

        program = BasicProgramFactory::Create (context, reason);
        Assert::IsNotNull (program.get(), TextEncoding::Utf8ToWide (reason).c_str());
        Assert::AreEqual (std::string ("Business BASIC"), std::string (program->GetDialectName()), L"release 1.23 is identified");
        Assert::IsTrue   (program->TryGetListing (lines));
        Assert::AreEqual ((size_t) 10, lines.size());

        table.AddBasicLine (40);
        Type (machine, "RUN\r");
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
};