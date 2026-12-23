#include "Pch.h"
#include "GuestSession.h"
#include "GuestWait.h"
#include "SharedBoot.h"
#include "TestMachine.h"
#include "TextScreenScraper.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GuestVisibleKermitTests
//
//  Kermit-65 3.87 for ProDOS, installed and configured by the programs on its
//  disk and run to its prompt, on an enhanced //e.
//
//  Setup selects the 80-column display. In 40 columns, Kermit clears a line
//  with JMP $FC95, which is SCRL3 inside SCROLL in the ][ and ][+ monitor and
//  not an entry point in any //e-class ROM. Kermit executes that clear at the
//  end of KERMIT.INIT, when it switches its input from the file to the
//  keyboard. What the genuine ROMs have at $FC95:
//
//    //e           the operand of a BPL, which the 6502 executes as SLO
//                  ($2C,X), EOR $C0,X, RTS, returning to Kermit intact
//    Enhanced //e  the middle of COUT1, which pops one byte too many, so a
//                  later RTS returns into Applesoft
//    //c           a line clear past its LDA #$A0, which fills the rest of
//                  the line with $00, displayed as @, and returns intact
//
//  So in 40 columns the Enhanced //e crashes and a row of @ appears at the
//  //c's prompt, both because of Kermit; Casso executes those bytes as the
//  hardware does. The 80-column setup clears the line through the firmware's
//  control codes instead.
//
//  Keys are typed with a pause after each one, and each answer waits for the
//  question the program prints next.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (GuestVisibleKermitTests)
{
public:

    //  The installer, the setup program and KERMIT.INIT all run, and Kermit
    //  runs a command typed at its prompt and prints the result.
    TEST_METHOD (KermitRunsItsInitFileAndACommandTypedAtItsPrompt)
    {
        TestMachine        machine ("Apple2eEnhanced", TestMachine::Video::Timed);
        std::vector<Byte>  disk    = GuestSession::RequireKermitDisk();



        SharedBoot::DisableTrace (machine);
        GuestSession::Mount      (machine, disk);
        SharedBoot::Boot         (machine, L"Kermit's disk");

        TypeKeys (machine, "-KERMIT.INSTALL\r", "WHICH DRIVER?");
        TypeKeys (machine, "1",                 "PRESS RETURN TO ACCEPT");
        TypeKeys (machine, "\r",                "RUN KERMIT.SETUP NOW?");
        TypeKeys (machine, "Y",                 kSetupAnswers[0].prompt);

        for (size_t i = 1; i < std::size (kSetupAnswers); i++)
        {
            TypeKeys (machine, kSetupAnswers[i - 1].keys, kSetupAnswers[i].prompt);
        }

        TypeKeys (machine, kSetupAnswers[std::size (kSetupAnswers) - 1].keys, "BREAK IN 920");
        SharedBoot::RunToPrompt (machine, kCeilingCycles, SharedBoot::kLineQuietCycles, L"the setup program ends");

        SharedBoot::Type (machine, "CLOSE");

        TypeKeys (machine, "-KERMIT\r", kLastHelpKeyword);
        WaitForKermitPrompt (machine, L"the help list is followed by Kermit's prompt");

        TypeKeys (machine, "PWD\r", "PREFIX IS");
        WaitForKermitPrompt (machine, L"Kermit is back at its prompt after PWD");

        Assert::IsTrue (GuestSession::AnyRowIs (ReadScreen (machine), "KERMIT-65>PWD"), L"the command is echoed");
    }


private:

    //  One answer to the setup program, and what it prints next.
    struct SetupAnswer
    {
        const char *  keys;
        const char *  prompt;
    };

    //  No escape-character change, no XON/XOFF, no terminal emulation, text
    //  transfers, no parity, the Kermit protocol, the modem in slot 2 and the
    //  printer in slot 1, 9,600 baud, and the 80-column display in slot 3.
    static constexpr SetupAnswer  kSetupAnswers[] =
    {
        { "N", "CHANGE ESCAPE CHARACTER TO ESC?" },
        { "N", "XON/XOFF FLOW CONTROL?" },
        { "3", "WHICH TERMINAL?" },
        { "4", "WHICH TYPE? (1 - 4)" },
        { "1", "WHICH TYPE? (1 - 5)" },
        { "1", "WHICH PROTOCOL?" },
        { "Y", "MODEM IN SLOT 2?" },
        { "Y", "PRINTER IN SLOT 1?" },
        { "6", "WHICH SPEED?" },
        { "Y", "80 COLUMN DISPLAY?" },
        { "Y", "IN SLOT 3?" },
        { "N", "CHANGE SOMETHING?" },
    };

    //  The last row of the list Kermit prints for the `?` at the end of
    //  KERMIT.INIT.
    static constexpr const char *  kLastHelpKeyword = "UNLOCK";
    static constexpr const char *  kKermitPrompt    = "KERMIT-65>";

    //  While it sends a character, the Super Serial Card firmware discards
    //  keys pressed in that time, so each key is followed by this pause.
    static constexpr uint64_t  kKeyGapCycles = 60'000;

    //  The cycles run before a missing prompt fails the test.
    static constexpr uint64_t  kCeilingCycles = 80'000'000;


    //  The text screen's rows, 40 or 80 columns as displayed, without their
    //  trailing blanks.
    static std::vector<std::string> ReadScreen (MachineHost & machine)
    {
        std::vector<std::string>  rows = TextScreenScraper::Scrape (machine);

        for (std::string & row : rows)
        {
            row = GuestSession::TrimTrailingBlanks (row);
        }

        return rows;
    }


    //  True when the bottom-most non-blank row begins with Kermit's prompt,
    //  which is followed by the cursor on the frames it is lit.
    static bool IsAtKermitPrompt (MachineHost & machine)
    {
        std::vector<std::string>  rows = ReadScreen (machine);

        for (auto row = rows.rbegin(); row != rows.rend(); row++)
        {
            if (!row->empty())
            {
                return row->starts_with (kKermitPrompt);
            }
        }

        return false;
    }


    static void WaitForKermitPrompt (MachineHost & machine, const std::wstring & what)
    {
        GuestWait::RunUntil (machine, [&machine] () { return IsAtKermitPrompt (machine); }, kCeilingCycles, what);
    }


    //  Types the keys, then runs until a row contains `prompt` and the program
    //  has finished printing.
    static void TypeKeys (MachineHost & machine, const char * keys, const char * prompt)
    {
        for (const char * c = keys; *c != '\0'; c++)
        {
            SharedBoot::Press (machine, static_cast<Byte> (*c));
            machine.GetRunner().RunCycles (kKeyGapCycles);
        }

        GuestWait::RunUntilText (machine, prompt, kCeilingCycles, L"after " + TextEncoding::NarrowToWide (keys));
    }
};
