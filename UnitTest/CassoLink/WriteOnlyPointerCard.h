#pragma once

#include "Pch.h"

#include "Core/MemoryDevice.h"
#include "Machines/Apple2/Common/UthernetCard.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WriteOnlyPointerCard
//
//  An Uthernet II whose address pointer can be written but not read back, as
//  the W5100's datasheet doesn't document a read of it. The two pointer
//  registers read as kUnreadable, and every other access goes to the emulated
//  card. On the bus, it replaces that card.
//
////////////////////////////////////////////////////////////////////////////////

class WriteOnlyPointerCard : public MemoryDevice
{
public:
    static constexpr Byte  kUnreadable = 0xFF;

    explicit WriteOnlyPointerCard (UthernetCard & card)
        : m_card (card)
    {
    }

    Byte  Read (Word address) override
    {
        int  offset = address - m_card.GetStart();



        return (offset == kPointerHigh || offset == kPointerLow) ? kUnreadable : m_card.Read (address);
    }

    void  Write      (Word address, Byte value)  override { m_card.Write (address, value); }
    Word  GetStart   () const                    override { return m_card.GetStart(); }
    Word  GetEnd     () const                    override { return m_card.GetEnd(); }
    void  Reset      ()                          override { m_card.Reset(); }
    void  SoftReset  ()                          override { m_card.SoftReset(); }
    void  PowerCycle (Prng & prng)               override { m_card.PowerCycle (prng); }

private:
    static constexpr int  kPointerHigh = 1;
    static constexpr int  kPointerLow  = 2;

    UthernetCard  & m_card;
};
