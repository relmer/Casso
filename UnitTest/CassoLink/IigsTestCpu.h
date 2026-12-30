#pragma once

#include "Pch.h"

#include "../TestHelpers.h"
#include "Machines/Apple2/Apple2eGs/Apple2eGs.h"
#include "TimedScc8530.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IigsTestCpu
//
//  A 6502 with flat memory and what the Apple side checks for a IIgs's
//  ports: the 8530 and the speed register at $C036 to $C03B, and an empty
//  $C080 to $C0FF, so
//  no slot has a 6551 or a network chip. SetUpIigs adds the enhanced //e's
//  identification bytes and, for a IIgs, an ID call at $FE1F that clears
//  the C flag; for an enhanced //e it is an RTS. Slots 1 and 2 have a port's
//  firmware: the Pascal signature and the Super Serial Card's ID byte, with
//  each entry an RTS.
//
//  $FE20, the monitor's LT, is overwritten by the ID call's RTS. Nothing on
//  the Apple side calls it.
//
////////////////////////////////////////////////////////////////////////////////

class IigsTestCpu : public TestCpu
{
public:
    TimedScc8530  scc;

    //  An instruction, and its cycles on the 8530's clock.
    void  Step()
    {
        scc.Tick (StepAndCountCycles());
    }

    Byte  ReadByteSlow (Word address) override
    {
        Byte  value = 0;



        if (address >= scc.GetStart() && address <= scc.GetEnd())
        {
            value = scc.Read (address);
        }
        else if (address < 0xC080 || address > 0xC0FF)
        {
            value = memory[address];
        }

        return value;
    }

    void  WriteByte (Word address, Byte value) override
    {
        if (address >= scc.GetStart() && address <= scc.GetEnd())
        {
            scc.Write (address, value);
        }
        else if (address < 0xC080 || address > 0xC0FF)
        {
            memory[address] = value;
        }
    }

    void  SetUpIigs (bool iigs = true)
    {
        std::vector<Byte>  firmware = Apple2eGs::MakePortFirmware();



        Poke (0xFBB3, 0x06);
        Poke (0xFBC0, 0xE0);
        Poke (0xFE1F, iigs ? 0x18 : 0x60);          // CLC, or a //e's RTS
        Poke (0xFE20, 0x60);

        for (Word card : { (Word) 0xC100, (Word) 0xC200 })
        {
            for (size_t i = 0; i < firmware.size(); i++)
            {
                Poke ((Word) (card + i), firmware[i]);
            }
        }
    }

    //  Steps until `done` is true, at most `limit` instructions; false at the
    //  limit.
    bool  StepUntil (const std::function<bool()> & done, uint32_t limit)
    {
        uint32_t  steps = 0;



        while (!done() && steps < limit)
        {
            Step();
            steps++;
        }

        return done();
    }
};
