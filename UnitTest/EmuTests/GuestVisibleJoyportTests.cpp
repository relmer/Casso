#include "Pch.h"

#include "../EhmTestHelper.h"
#include "GuestRun.h"
#include "GuestSession.h"
#include "KeystrokeInjector.h"
#include "TestMachine.h"
#include "TextScreenScraper.h"
#include "ApplesoftTokenizer.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/SiriusJoyport.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GuestVisibleJoyportTests
//
//  The programs on the two committed Joyport disks, run on a //e and read the
//  way a user reads them. Neither has a DOS command in it, so each is copied
//  from its disk into the memory of a machine at the ROM's BASIC prompt, and
//  run.
//
//  The readout program sets the annunciators with POKE and reads the buttons
//  with PEEK, so its screen has all ten switches, in both AN1 states, on both
//  jacks. It is run with two patterns, each the other's complement, so every
//  switch of both jacks is closed once and open once.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (GuestVisibleJoyportTests)
{
public:

    //  The //e only. The ][+ reads the same switches through its game port,
    //  which JoyportMachineTests checks through the bus.
    TEST_METHOD (TheReadoutProgramReadsEverySwitchOfBothJacks)
    {
        TestMachine   machine ("Apple2e", TestMachine::Slots::Empty);
        JoyportJacks  first;
        JoyportJacks  second;



        //  Left: up and fire. Right: down, left and right. Neither a real stick
        //  nor the rules can close left and right together, but the Joyport
        //  reads whatever lines it is given, and the complement needs them.
        first.jack[JoyportJacks::kLeftJack].set  (static_cast<size_t> (JoystickSwitch::Up));
        first.jack[JoyportJacks::kLeftJack].set  (static_cast<size_t> (JoystickSwitch::Fire));
        first.jack[JoyportJacks::kRightJack].set (static_cast<size_t> (JoystickSwitch::Down));
        first.jack[JoyportJacks::kRightJack].set (static_cast<size_t> (JoystickSwitch::Left));
        first.jack[JoyportJacks::kRightJack].set (static_cast<size_t> (JoystickSwitch::Right));

        second.jack[JoyportJacks::kLeftJack]  = ~first.jack[JoyportJacks::kLeftJack];
        second.jack[JoyportJacks::kRightJack] = ~first.jack[JoyportJacks::kRightJack];

        machine.GetJoyport()->SetAttached (true);
        RunProgram (machine, ReadProgram (kReadoutDiskPath));

        for (const JoyportJacks & jacks : { first, second })
        {
            SetJacks (machine, jacks);
            GuestRun::RunUntil (machine, [&] () { return CountCorrectWords (machine, jacks) == kSwitchCount; }, kRedrawCap,
                                L"five switches on each of two jacks read as they are");
        }
    }


    //  The Joyport test program on Joyport.do, run as its prompts direct:
    //  every test from the menu, Space at each setup screen, and the stick or
    //  fire within each step's wait. Its first two tests are for the rear
    //  Controller Select switch at Right and then Left, which pins the jack.
    //  Casso has only Center, where AN0 picks the jack. AN0 is off in those
    //  tests, so the switches go on both jacks, as one controller drives
    //  them. The third is the two-stick test, with the rear switch in the
    //  middle, and there each switch goes on only the jack under test: a
    //  swapped AN0 fails it. The paddle test comes last and needs Apple mode,
    //  so its first screen is the pass.
    TEST_METHOD (TheTestProgramPassesEveryAtariJoystickStep)
    {
        TestMachine  machine ("Apple2e", TestMachine::Slots::Empty);
        ProgramRun   run;



        StartTheTestProgram (machine, true);
        KeystrokeInjector::InjectKey (machine, kEveryTestKey);

        for (int step = 0; step < kMaxSteps && !run.isFailed && !Contains (run.screen, "GAME PADDLE TEST"); step++)
        {
            AdvanceTheJoystickTests (machine, run);
        }

        Assert::IsFalse  (run.isFailed, (L"the program reported NOTHING HAPPENED at: " + Widen (run.screen)).c_str());
        Assert::IsTrue   (Contains (run.screen, "GAME PADDLE TEST"), L"the program is at its paddle test, past every Atari joystick step");
        Assert::AreEqual (kCenteredSteps, run.centeredSteps,
            L"five switches on each jack, each closed on that jack alone, with the rear switch in the middle");
    }


    //  The paddle test, chosen straight from the menu. It is the Joyport's
    //  Apple mode, which passes the paddles through; Casso does not emulate
    //  Apple mode, but with the Joyport detached the paddles are on the game
    //  port directly, which is the same thing to the program. Every paddle is
    //  turned end to end at each step, and both buttons are pressed at a
    //  button step.
    TEST_METHOD (ThePaddleTestPassesFromTheMenu)
    {
        TestMachine  machine ("Apple2e", TestMachine::Slots::Empty);
        ProgramRun   run;



        StartTheTestProgram (machine, false);
        KeystrokeInjector::InjectKey (machine, kPaddleTestKey);

        for (int step = 0; step < kMaxSteps && !run.isFailed && !Contains (run.screen, "ALL DONE"); step++)
        {
            AdvanceThePaddleTest (machine, run, step, kPaddleCount);
        }

        Assert::IsFalse  (run.isFailed, (L"the program reported NOTHING HAPPENED at: " + Widen (run.screen)).c_str());
        Assert::IsTrue   (Contains (run.screen, "ALL DONE"), (L"every paddle and button step passed: " + Widen (run.screen)).c_str());
        Assert::AreEqual (kPaddleSteps, run.paddleSteps, L"four paddles in the middle position, two in each of the others");
    }


    //  One controller drives only paddles 0 and 1, so paddles 2 and 3 are
    //  skipped with S. The test finishes, and its last screen has the
    //  number of steps skipped in place of every step passing.
    TEST_METHOD (TheSkipKeyPassesOverPaddlesThatAreNotThere)
    {
        TestMachine  machine ("Apple2e", TestMachine::Slots::Empty);
        ProgramRun   run;



        StartTheTestProgram (machine, false);
        KeystrokeInjector::InjectKey (machine, kPaddleTestKey);

        for (int step = 0; step < kMaxSteps && !run.isFailed && !Contains (run.screen, "PRESS SPACE FOR THE MENU"); step++)
        {
            AdvanceThePaddleTest (machine, run, step, kOneControllersPaddles);
        }

        Assert::IsFalse  (run.isFailed, (L"the program reported NOTHING HAPPENED at: " + Widen (run.screen)).c_str());
        Assert::IsTrue   (Contains (run.screen, "DONE, WITH 2 STEPS SKIPPED."), (L"paddles 2 and 3 skipped: " + Widen (run.screen)).c_str());
        Assert::IsFalse  (Contains (run.screen, "ALL DONE"),                    L"and not reported as every step passing");
        Assert::AreEqual (kPaddleSteps, run.paddleSteps,                        L"every paddle has a step");
    }


    //  Beeps start off each time the program is run, and B on the menu turns
    //  them on and off again. The setting is at $300 so that Esc, which
    //  clears the program's variables, does not turn them back off.
    TEST_METHOD (TheBeepOptionStartsOffAndTheMenuTogglesIt)
    {
        TestMachine  machine ("Apple2e", TestMachine::Slots::Empty);



        StartTheTestProgram (machine, true);

        Assert::IsTrue   (Contains (ReadScreen (machine), "B  BEEPS: OFF"), L"beeps start off");
        Assert::AreEqual (static_cast<Byte> (0), machine.GetMemoryBus().ReadByte (kBeepSetting));

        KeystrokeInjector::InjectKey (machine, 'B');
        RunUntilScreenHas (machine, "B  BEEPS: ON", L"B turns them on");
        Assert::AreEqual (static_cast<Byte> (1), machine.GetMemoryBus().ReadByte (kBeepSetting));

        KeystrokeInjector::InjectKey (machine, 'B');
        RunUntilScreenHas (machine, "B  BEEPS: OFF", L"and off again");
        Assert::AreEqual (static_cast<Byte> (0), machine.GetMemoryBus().ReadByte (kBeepSetting));
    }


    //  Space after a step times out runs that step again: the same prompt
    //  comes back, and the whole test doesn't restart. The
    //  program's wait is cut to a few passes of its loop.
    TEST_METHOD (AFailedStepIsTriedAgainNotRestarted)
    {
        TestMachine   machine ("Apple2e", TestMachine::Slots::Empty);
        JoyportJacks  jacks;
        std::string   screen;



        StartTheTestProgram (machine, true, true);
        KeystrokeInjector::InjectKey (machine, '1');
        RunUntilScreenHas (machine, "PRESS SPACE WHEN READY", L"the test's setup screen");
        KeystrokeInjector::InjectKey (machine, ' ');
        RunUntilScreenHas (machine, "BACK TO THE MENU", L"timed out with nothing pressed");

        screen = ReadScreen (machine);
        Assert::IsTrue (Contains (screen, "NOTHING HAPPENED"),              L"the message for a step that timed out");
        Assert::IsTrue (Contains (screen, "RIGHT JOYSTICK: PUSH IT RIGHT"), L"the step that timed out");

        //  The program clears the keyboard after it prints the message, so a
        //  key pressed before that is lost.
        machine.GetRunner().RunCycles (kClearKeyCycles);
        KeystrokeInjector::InjectKey (machine, ' ');
        GuestRun::RunUntil (machine, [&machine] () { return !Contains (ReadScreen (machine), "NOTHING HAPPENED"); }, kScreenCap, L"the message is cleared");
        RunUntilScreenHas (machine, "RIGHT JOYSTICK: PUSH IT RIGHT", L"Space runs the same step again");

        jacks.jack[JoyportJacks::kLeftJack].set (static_cast<size_t> (JoystickSwitch::Right));
        SetJacks (machine, jacks);
        RunUntilScreenHas (machine, "RIGHT JOYSTICK: PUSH IT LEFT", L"and passing it moves on to the next step");
    }


private:

    static constexpr const char *  kReadoutDiskPath       = "Disks/Casso/JoyportTest.dsk";
    static constexpr const char *  kProgramDiskPath       = "Apple2/Demos/Joyport.do";
    static constexpr const char *  kProgramFile           = "JOYPORT";
    static constexpr int           kMaxSteps              = 400;
    static constexpr int           kCenteredSteps         = 10;
    static constexpr int           kPaddleSteps           = 8;
    static constexpr int           kSwitchCount           = 10;
    static constexpr char          kEveryTestKey          = '5';
    static constexpr char          kPaddleTestKey         = '4';
    static constexpr Byte          kPaddleLeft            = 0;
    static constexpr Byte          kPaddleRight           = 255;
    static constexpr int           kPaddleCount           = 4;
    static constexpr int           kOneControllersPaddles = 2;
    static constexpr Byte          kPaddleCenter          = 127;
    static constexpr size_t        kPaddleDigit           = 12;       // past "TURN PADDLE "
    static constexpr Word          kBeepSetting           = 0x0300;

    static constexpr uint64_t      kBootCap               = 10'000'000ULL;
    static constexpr uint64_t      kScreenCap             = 5'000'000ULL;
    static constexpr uint64_t      kRedrawCap             = 5'000'000ULL;

    static constexpr uint64_t      kClearKeyCycles        = 50'000ULL;

    //  Longer than the program's wait loop takes to see a switch, for a step
    //  whose screen doesn't change.
    static constexpr uint64_t      kStepCap               = 200'000ULL;

    //  Where the readout program prints: one row per switch, one column per
    //  jack.
    static constexpr int           kFirstSwitchRow        = 4;        // VTAB 5, zero-based
    static constexpr size_t        kLeftColumn            = 9;        // HTAB 10
    static constexpr size_t        kRightColumn           = 21;       // HTAB 22
    static constexpr size_t        kWordLength            = 6;        // "CLOSED" / "OPEN  "


    struct ProgramRun
    {
        bool          isCentered    = false;
        bool          isFailed      = false;
        int           centeredSteps = 0;
        int           paddleSteps   = 0;
        std::string   screen;
        std::string   prompt;
    };


    static std::wstring Widen (const std::string & text)
    {
        return TextEncoding::NarrowToWide (text);
    }


    //  The tokenized program on a committed disk.
    static std::vector<Byte> ReadProgram (const char * diskPath)
    {
        std::vector<Byte>  disk = GuestSession::RequireRepoImage (diskPath);
        FilePayload        payload;



        AssertSucceeded  (Dos33Volume (disk).Read (FilePath::FromName (kProgramFile), payload));
        Assert::AreEqual (Dos33Volume::kTypeApplesoft, payload.type);
        Assert::IsFalse  (payload.bytes.empty(), L"the disk has the program");

        return payload.bytes;
    }


    //  Boots to the ROM's BASIC prompt, copies the program to the start of
    //  program memory with Applesoft's pointers set past its end, as LOAD
    //  sets them, and types RUN.
    static void RunProgram (TestMachine & machine, const std::vector<Byte> & program)
    {
        constexpr Word  kTxtTab    = 0x0067;
        constexpr Word  kVarTab    = 0x0069;
        constexpr Word  kArrayTab  = 0x006B;
        constexpr Word  kStringEnd = 0x006D;
        constexpr Word  kProgEnd   = 0x00AF;

        MemoryBus  & bus = machine.GetMemoryBus();
        Word         end = static_cast<Word> (ApplesoftTokenizer::kProgramBase + program.size());



        machine.PowerCycle();
        GuestRun::RunUntil (machine, [&machine] () { return GuestSession::IsAtBarePrompt (machine); }, kBootCap, L"the ROM's BASIC prompt");

        //  For a short time after a reset the Joyport's switches aren't
        //  connected.
        machine.GetRunner().RunCycles (SiriusJoyport::kReleaseCycles);

        for (size_t i = 0; i < program.size(); i++)
        {
            bus.WriteByte (static_cast<Word> (ApplesoftTokenizer::kProgramBase + i), program[i]);
        }

        WriteWord (bus, kTxtTab, ApplesoftTokenizer::kProgramBase);

        for (Word pointer : { kVarTab, kArrayTab, kStringEnd, kProgEnd })
        {
            WriteWord (bus, pointer, end);
        }

        Assert::AreEqual (size_t (4), KeystrokeInjector::InjectString (machine, "RUN\r"));
    }


    static void WriteWord (MemoryBus & bus, Word address, Word value)
    {
        bus.WriteByte (address,                         static_cast<Byte> (value));
        bus.WriteByte (static_cast<Word> (address + 1), static_cast<Byte> (value >> 8));
    }


    //  Runs the test program and waits for its menu, with the Joyport attached
    //  or not. With isWaitShort, each step times out after 20 passes of the
    //  loop at line 2020 instead of 1,500.
    static void StartTheTestProgram (TestMachine & machine, bool isJoyportAttached, bool isWaitShort = false)
    {
        //  Applesoft's TO token is ahead of the number, which is also a line
        //  number in the program.
        constexpr std::string_view  kWait      = "\xC1" "1500";
        constexpr std::string_view  kShortWait = "\xC1" "0020";

        std::vector<Byte>  program = ReadProgram (kProgramDiskPath);



        if (isWaitShort)
        {
            auto  wait = std::ranges::search (program, kWait, {}, {}, [] (char c) { return static_cast<Byte> (c); });

            Assert::IsFalse (wait.empty(), L"the program has its wait of 1,500 passes");
            std::ranges::copy (kShortWait, wait.begin());
        }

        machine.GetJoyport()->SetAttached (isJoyportAttached);
        RunProgram (machine, program);
        RunUntilScreenHas (machine, "CHOOSE A TEST: ", L"the program's menu");
    }


    static void RunUntilScreenHas (MachineHost & machine, const char * phrase, const std::wstring & what)
    {
        GuestRun::RunUntil (machine, [&machine, phrase] () { return Contains (ReadScreen (machine), phrase); }, kScreenCap, what);
    }


    //  Until the screen differs from the last one the step looked at, or for
    //  kStepCap cycles.
    static void RunOneStep (MachineHost & machine, const ProgramRun & run)
    {
        uint64_t  spent = 0;



        while (spent < kStepCap && ReadScreen (machine) == run.screen)
        {
            spent += machine.GetRunner().RunCycles (GuestRun::kSliceCycles);
        }
    }


    //  The whole screen as one line, rows run together, so a phrase that
    //  wraps at column 40 is one phrase.
    static std::string ReadScreen (MachineHost & machine)
    {
        std::vector<std::string>  rows   = TextScreenScraper::Scrape40 (machine.GetMemoryBus(), TextScreenScraper::kTextPage1);
        std::string               screen;



        for (std::string row : rows)
        {
            row.resize (TextScreenScraper::kCols40, ' ');
            screen += row;
        }

        return screen;
    }


    static bool Contains (const std::string & screen, const char * phrase)
    {
        return screen.find (phrase) != std::string::npos;
    }


    //  The switch in the prompt on the screen, or Count for none. A prompt
    //  starts the screen with the jack: "LEFT JOYSTICK: PUSH IT UP".
    static JoystickSwitch GetAskedSwitch (const std::string & screen, size_t & jack)
    {
        if (!Contains (screen, "JOYSTICK: "))
        {
            return JoystickSwitch::Count;
        }

        jack = screen.starts_with ("LEFT ") ? JoyportJacks::kLeftJack : JoyportJacks::kRightJack;

        if (Contains (screen, "PUSH IT RIGHT")) { return JoystickSwitch::Right; }
        if (Contains (screen, "PUSH IT LEFT"))  { return JoystickSwitch::Left;  }
        if (Contains (screen, "PRESS FIRE"))    { return JoystickSwitch::Fire;  }
        if (Contains (screen, "PUSH IT UP"))    { return JoystickSwitch::Up;    }
        if (Contains (screen, "PUSH IT DOWN"))  { return JoystickSwitch::Down;  }

        return JoystickSwitch::Count;
    }


    //  One look at the screen and one response to it, then time for the
    //  program to act on it.
    static void AdvanceTheJoystickTests (MachineHost & machine, ProgramRun & run)
    {
        std::string     screen = ReadScreen (machine);
        std::string     prompt = screen.substr (0, TextScreenScraper::kCols40);
        JoyportJacks    jacks;
        size_t          jack   = JoyportJacks::kLeftJack;
        JoystickSwitch  asked  = GetAskedSwitch (screen, jack);



        run.screen     = screen;
        run.isFailed   = Contains (screen, "NOTHING HAPPENED");
        run.isCentered = run.isCentered || Contains (screen, "REAR SWITCH TO THE MIDDLE");

        if (asked != JoystickSwitch::Count && run.isCentered)
        {
            jacks.jack[jack].set (static_cast<size_t> (asked));
            run.centeredSteps += (prompt != run.prompt) ? 1 : 0;
            run.prompt         = prompt;
        }
        else if (asked != JoystickSwitch::Count)
        {
            jacks.jack[JoyportJacks::kLeftJack].set  (static_cast<size_t> (asked));
            jacks.jack[JoyportJacks::kRightJack].set (static_cast<size_t> (asked));
        }

        SetJacks (machine, jacks);

        if (Contains (screen, "PRESS SPACE WHEN READY"))
        {
            Assert::IsTrue (Contains (screen, "SET THE FRONT SWITCH TO THE FRONT") || Contains (screen, "GAME PADDLE TEST"),
                            (L"the front switch is on every joystick setup screen: " + Widen (screen)).c_str());
            KeystrokeInjector::InjectKey (machine, ' ');
        }

        RunOneStep (machine, run);
    }


    //  One look at the screen and one response: Space at a setup screen, a
    //  paddle at the other end from the last look while one is to be turned,
    //  and both buttons down while one is to be pressed. Paddles from
    //  `connected` up stay centered, as nothing drives them, and are skipped
    //  with S at their steps.
    static void AdvanceThePaddleTest (MachineHost & machine, ProgramRun & run, int step, int connected)
    {
        std::string              screen    = ReadScreen (machine);
        std::string              prompt    = screen.substr (0, TextScreenScraper::kCols40);
        Apple2eSoftSwitchBank  * bank      = machine.GetRefs().iieSoftSwitches;
        Apple2eKeyboard        * keyboard  = machine.GetRefs().iieKeyboard;
        bool                     isButton  = Contains (screen, "PRESS ITS BUTTON");
        Byte                     position  = (step % 2 == 0) ? kPaddleLeft : kPaddleRight;
        bool                     isTurn    = prompt.starts_with ("TURN PADDLE ") && Contains (prompt, "ALL THE WAY LEFT,");
        int                      asked     = isTurn ? screen[kPaddleDigit] - '0' : -1;



        run.paddleSteps += (isTurn && prompt != run.prompt) ? 1 : 0;
        run.prompt       = prompt;
        run.screen       = screen;
        run.isFailed     = Contains (screen, "NOTHING HAPPENED");

        for (int axis = 0; axis < kPaddleCount; axis++)
        {
            bank->SetPaddle (axis, axis < connected ? position : kPaddleCenter);
        }

        keyboard->SetOpenApple   (isButton);
        keyboard->SetClosedApple (isButton);

        if (Contains (screen, "PRESS SPACE WHEN READY"))
        {
            Assert::IsTrue (Contains (screen, "SET THE FRONT SWITCH TO THE REAR"),
                            (L"the front switch is on every paddle setup screen: " + Widen (screen)).c_str());
            KeystrokeInjector::InjectKey (machine, ' ');
        }

        if (asked >= connected)
        {
            KeystrokeInjector::InjectKey (machine, 'S');
        }

        RunOneStep (machine, run);
    }


    static void SetJacks (MachineHost & machine, const JoyportJacks & jacks)
    {
        machine.GetJoyport()->SetJackSwitches (JoyportJacks::kLeftJack,  jacks.jack[JoyportJacks::kLeftJack]);
        machine.GetJoyport()->SetJackSwitches (JoyportJacks::kRightJack, jacks.jack[JoyportJacks::kRightJack]);
    }


    //  How many of the readout's ten words are right, five switches on each
    //  of two jacks.
    static int CountCorrectWords (MachineHost & machine, const JoyportJacks & jacks)
    {
        //  The order the program prints them in, top to bottom.
        constexpr JoystickSwitch  kRowOrder[] =
        {
            JoystickSwitch::Up, JoystickSwitch::Down, JoystickSwitch::Left, JoystickSwitch::Right, JoystickSwitch::Fire,
        };

        std::string  screen  = ReadScreen (machine);
        int          correct = 0;



        for (size_t i = 0; i < std::size (kRowOrder); i++)
        {
            for (size_t jack = 0; jack < JoyportJacks::kJackCount; jack++)
            {
                size_t       column   = (jack == JoyportJacks::kLeftJack) ? kLeftColumn : kRightColumn;
                size_t       at       = (kFirstSwitchRow + i) * TextScreenScraper::kCols40 + column;
                bool         isClosed = jacks.jack[jack].test (static_cast<size_t> (kRowOrder[i]));
                std::string  expected = isClosed ? "CLOSED" : "OPEN  ";

                correct += (screen.compare (at, kWordLength, expected) == 0) ? 1 : 0;
            }
        }

        return correct;
    }
};
