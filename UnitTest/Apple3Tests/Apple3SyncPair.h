#pragma once

#include "Core/StateWriter.h"
#include "Core/TextEncoding.h"
#include "Debugger/Reverse/StateDiff.h"
#include "EmuTests/TestMachine.h"
#include "Machines/Apple3/Apple3System.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3SyncPair
//
//  Two machines that run the same program: `deferred` in slices, which join
//  the syncs of its devices, and `stepped` an instruction at a time, which
//  syncs them after each one. Both have the same clock, so their states are
//  the same bytes after every slice.
//
////////////////////////////////////////////////////////////////////////////////

struct Apple3SyncPair
{
    TestMachine  & deferred;
    TestMachine  & stepped;

    void  PinClocks()
    {
        for (TestMachine * machine : { &deferred, &stepped })
        {
            machine->GetApple3()->GetClock().SetTimeSource ([] () { return kFixedTime; });
            machine->GetApple3()->GetClock().PowerOn();
        }
    }

    void  ForEach (const std::function<void (TestMachine &)> & change)
    {
        change (deferred);
        change (stepped);
    }

    void  RunSlice (uint64_t cycles)
    {
        uint64_t  spent = 0;



        deferred.GetRunner().RunCycles (cycles);

        while (spent < cycles)
        {
            spent += stepped.GetRunner().StepOne();
        }
    }

    static std::vector<Byte>  Save (const IMachineState & part)
    {
        StateWriter  writer;
        HRESULT      hr = part.SaveState (writer);



        Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual (S_OK, hr);
        return writer.GetBytes();
    }

    //  The CPU, the interrupt controller and every part of the Apple ///
    //  system, with the RAM.
    static std::vector<IMachineState *>  GetParts (TestMachine & machine)
    {
        std::vector<IMachineState *>  parts;



        machine.GetApple3()->GetStateParts (parts);
        parts.push_back (machine.GetCpu());
        parts.push_back (&machine.GetInterruptController());

        return parts;
    }

    //  Compares the machines part by part. The header of a whole state has
    //  the number of each mounted disk, which no two disks have in common.
    void  CheckStates (const std::wstring & when)
    {
        std::vector<IMachineState *>  expected = GetParts (stepped);
        std::vector<IMachineState *>  actual   = GetParts (deferred);
        std::vector<Byte>             expectedBytes;
        std::vector<Byte>             actualBytes;
        std::wstring                  message;



        Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual (expected.size(), actual.size());

        for (size_t i = 0; i < expected.size(); i++)
        {
            expectedBytes = Save (*expected[i]);
            actualBytes   = Save (*actual[i]);

            if (expectedBytes != actualBytes)
            {
                message = std::format (L"{}: part {}, {}", when, i, TextEncoding::Utf8ToWide (StateDiff::Describe (expectedBytes, actualBytes)));
                Microsoft::VisualStudio::CppUnitTestFramework::Assert::Fail (message.c_str());
            }
        }
    }

    static constexpr int64_t  kFixedTime = 500000000;
};
