#pragma once

#include "Pch.h"

#include "Core/MemoryDevice.h"

class PrinterCard;





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterCardRom
//
//  The parallel printer card's page at $Cn00-$CnFF: its firmware, and the
//  status register of Apple's parallel card at $CnC1, where bit 7 is set while
//  the printer is busy. CP/M on a SoftCard waits for that bit to clear before
//  each character. Every other unused address reads $FF.
//
////////////////////////////////////////////////////////////////////////////////

class PrinterCardRom : public MemoryDevice
{
public:
    static constexpr Word  kPageSize   = 0x100;
    static constexpr Word  kBusyOffset = 0xC1;
    static constexpr Byte  kBusy       = 0xFF;
    static constexpr Byte  kNotBusy    = 0x7F;

    PrinterCardRom (int slot, PrinterCard & card);

    Byte  Read      (Word address) override;
    void  Write     (Word address, Byte value) override;
    Word  GetStart  () const override { return m_start; }
    Word  GetEnd    () const override { return (Word) (m_start + kPageSize - 1); }
    void  Reset     () override {}
    bool  TryPeekIo (Word address, Byte & value) override;

private:
    Byte  GetByte (Word address, bool isReady) const;

    PrinterCard  & m_card;
    Word           m_start = 0;
};
