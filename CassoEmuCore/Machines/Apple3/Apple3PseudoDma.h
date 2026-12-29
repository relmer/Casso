#pragma once

#include "Pch.h"

class Apple3Mmu;
class Apple3Slots;
class IPseudoDmaCard;
class MemoryBus;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3PseudoDma
//
//  The Apple ///'s block transfer between RAM and a card, from Apple's
//  schematics of the main logic board and the ProFile interface. While the
//  ROM is selected, a read of $F800-$F8FF asserts /DMAOK at the slots. The
//  card whose memory space is selected asserts /DMAI in return, and then the
//  zero page register replaces the high byte of the address: the CPU reads
//  the ROM, and the card reads or writes the RAM at the same offset of the
//  page that register selects.
//
//  The ROM's page is SBC #1 and BEQ pairs, which the CPU reads one byte per
//  cycle, so a call to $F800 with $FF in A moves 256 bytes. With a smaller
//  count a BEQ ends the transfer early. The two extra cycles of that branch
//  are reads as well: the byte after the BEQ, and the target's low byte with
//  the high byte not yet corrected. Each one moves a byte.
//
////////////////////////////////////////////////////////////////////////////////

class Apple3PseudoDma
{
public:
    Apple3PseudoDma (MemoryBus & bus, Apple3Mmu & mmu, Apple3Slots & slots);

    //  Whether an instruction at `pc` can move bytes.
    static bool  IsTransferPage (Word pc) { return (pc >> kPageShift) == kTransferPage; }

    //  The instruction just run at `pc` took `cycles` CPU cycles.
    void  OnInstruction (Word pc, uint32_t cycles)
    {
        if (IsTransferPage (pc))
        {
            OnTransferPage (pc, cycles);
        }
    }

private:
    static constexpr int       kPageShift           = 8;
    static constexpr Word      kPageMask            = 0xFF00;
    static constexpr Word      kOffsetMask          = 0x00FF;
    static constexpr Word      kTransferPage        = 0xF8;
    static constexpr Word      kInstructionBytes    = 2;
    static constexpr uint32_t  kTakenBranchCycles   = 3;
    static constexpr uint32_t  kCrossedBranchCycles = 4;

    void  OnTransferPage (Word pc, uint32_t cycles);
    void  MoveByte       (IPseudoDmaCard & card, Word address);

    MemoryBus    & m_bus;
    Apple3Mmu    & m_mmu;
    Apple3Slots  & m_slots;
};
