#pragma once

#include "Pch.h"

#include "GuestSession.h"
#include "Core/TextEncoding.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  GuestRun
//
//  Runs a machine a slice at a time until a condition is true, so a test runs
//  no longer than its subject needs. Each run has a cycle cap, and the test
//  fails at the cap with the condition and the text screen in the message.
//
////////////////////////////////////////////////////////////////////////////////

class GuestRun
{
public:
    static constexpr uint64_t  kSliceCycles = 10'000ULL;

    //  Reading the text screen costs more than reading a register, so a wait
    //  for text has a longer slice.
    static constexpr uint64_t  kTextSliceCycles = 50'000ULL;


    //  Returns the cycles that ran. `isDone` is called after each slice.
    static uint64_t  RunUntil (MachineHost & host, const std::function<bool()> & isDone, uint64_t cycleCap, const std::wstring & what, uint64_t slice = kSliceCycles)
    {
        uint64_t  spent = 0;
        bool      isMet = isDone();



        //  No test reads the instruction trace, and recording it costs time on
        //  every instruction.
        host.GetCpu()->EnableTrace (0);

        while (!isMet && spent < cycleCap)
        {
            spent += host.GetRunner().RunCycles (slice);
            isMet  = isDone();
        }

        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (isMet, std::format (L"{} (ran {} cycles, PC ${:04X}). The screen: {}",
                                                                                            what, spent, host.GetCpu()->GetPC(), JoinScreen (host)).c_str());

        return spent;
    }


    //  Until the processor is at `pc`, the address of a jump to itself.
    static uint64_t  RunUntilPc (MachineHost & host, Word pc, uint64_t cycleCap, const std::wstring & what)
    {
        return RunUntil (host, [&host, pc] () { return host.GetCpu()->GetPC() == pc; }, cycleCap, what);
    }


    //  Until a row of the text screen contains `text`.
    static uint64_t  RunUntilText (MachineHost & host, const std::string & text, uint64_t cycleCap, const std::wstring & what)
    {
        return RunUntil (host, [&host, &text] () { return IsOnScreen (host, text); }, cycleCap, what, kTextSliceCycles);
    }


    static bool  IsOnScreen (MachineHost & host, const std::string & text)
    {
        std::vector<std::string>  rows;



        GuestSession::CollectRows (host, rows);

        return GuestSession::AnyRowContains (rows, text);
    }


private:
    static std::wstring  JoinScreen (MachineHost & host)
    {
        std::vector<std::string>  rows;
        std::string               text;



        GuestSession::CollectRows (host, rows);

        for (const std::string & row : rows)
        {
            text += row + " | ";
        }

        return TextEncoding::NarrowToWide (text);
    }
};
