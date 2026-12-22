#include "Pch.h"

#include "Apple3PseudoDma.h"
#include "Apple3Mmu.h"
#include "Apple3Slots.h"
#include "Core/MemoryBus.h"
#include "IPseudoDmaCard.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3PseudoDma
//
////////////////////////////////////////////////////////////////////////////////

Apple3PseudoDma::Apple3PseudoDma (MemoryBus & bus, Apple3Mmu & mmu, Apple3Slots & slots)
    : m_bus   (bus),
      m_mmu   (mmu),
      m_slots (slots)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnTransferPage
//
//  Moves a byte for each read the instruction made. Every instruction in the
//  page is two bytes: two cycles, a third for a taken branch, which reads the
//  byte after it, and a fourth when the target is on another page, which
//  reads the target's low byte on the branch's page. An interrupt sequence
//  takes more cycles than any of them, is reported at the address of the
//  instruction before it, and moves nothing.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3PseudoDma::OnTransferPage (Word pc, uint32_t cycles)
{
    IPseudoDmaCard  * card          = m_slots.GetSelectedDmaCard();
    bool              isRomSelected = (m_mmu.GetEnvironment() & Apple3Mmu::kEnvRomSelect) != 0;
    Word              operand       = (Word) (pc + 1);
    Word              next          = (Word) (pc + kInstructionBytes);
    Byte              displacement  = 0;



    if (card == nullptr || !isRomSelected || cycles > kCrossedBranchCycles)
    {
        return;
    }

    MoveByte (*card, pc);
    MoveByte (*card, operand);

    if (cycles >= kTakenBranchCycles)
    {
        MoveByte (*card, next);
    }

    if (cycles == kCrossedBranchCycles && m_mmu.TryPeekIo (operand, displacement))
    {
        MoveByte (*card, (Word) ((next & kPageMask) | ((next + displacement) & kOffsetMask)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MoveByte
//
//  One byte between the card and the RAM at the address's offset of the zero
//  page register's page, which is where the memory map has page $00. A read
//  of another page moves nothing. The page can be on the screen, and a write
//  at page $00 doesn't set the bus's video dirty flag, so a transfer to RAM
//  sets it here.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3PseudoDma::MoveByte (IPseudoDmaCard & card, Word address)
{
    Word  cell = (Word) (address & kOffsetMask);



    if ((address >> kPageShift) != kTransferPage)
    {
        return;
    }

    if (card.IsDmaToMemory())
    {
        m_bus.WriteByte (cell, card.ReadDmaByte());
        m_bus.MarkVideoDirty();
    }
    else
    {
        card.WriteDmaByte (m_bus.ReadByte (cell));
    }
}
