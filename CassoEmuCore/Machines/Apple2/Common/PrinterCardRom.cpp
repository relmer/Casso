#include "Pch.h"

#include "Machines/Apple2/Common/PrinterCardRom.h"
#include "Machines/Apple2/Common/ParallelFirmware.h"
#include "Machines/Apple2/Common/PrinterCard.h"





static constexpr Word  s_kSlotRomBase = 0xC000;
static constexpr Byte  s_kUnusedByte  = 0xFF;





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterCardRom::PrinterCardRom
//
////////////////////////////////////////////////////////////////////////////////

PrinterCardRom::PrinterCardRom (int slot, PrinterCard & card)
    : m_card (card)
{
    m_start = (Word) (s_kSlotRomBase + slot * kPageSize);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterCardRom::Read
//
////////////////////////////////////////////////////////////////////////////////

Byte PrinterCardRom::Read (Word address)
{
    bool  isStatus = (Word) (address - m_start) == kBusyOffset;



    return GetByte (address, isStatus && m_card.PollStatus() == PrinterCard::kStatusReady);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterCardRom::TryPeekIo
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterCardRom::TryPeekIo (Word address, Byte & value)
{
    value = GetByte (address, m_card.IsReady());

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterCardRom::GetByte
//
////////////////////////////////////////////////////////////////////////////////

Byte PrinterCardRom::GetByte (Word address, bool isReady) const
{
    Word  offset = (Word) (address - m_start);
    Byte  value  = s_kUnusedByte;



    if (offset == kBusyOffset)
    {
        value = isReady ? kNotBusy : kBusy;
    }
    else if (offset < std::size (s_kParallelFirmwareBytes))
    {
        value = s_kParallelFirmwareBytes[offset];
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterCardRom::Write
//
////////////////////////////////////////////////////////////////////////////////

void PrinterCardRom::Write (Word address, Byte value)
{
    (void) address;
    (void) value;
}
