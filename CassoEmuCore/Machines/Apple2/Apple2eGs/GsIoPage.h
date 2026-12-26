#pragma once

#include "Pch.h"

#include "Core/MemoryDevice.h"

class FpiClock;





////////////////////////////////////////////////////////////////////////////////
//
//  GsIoPage
//
//  Sends each address of $C000 to $C063 to its device on an Apple2eGs. The
//  //e's keyboard device covers that range, with the speaker at $C030 to
//  $C03F, and a IIgs has the speaker at $C030 only and other registers above
//  it. This device has the keyboard's range and is added to the bus after it,
//  so it is dispatched first.
//
//      $C030           the speaker
//      $C036           the speed register; FpiClock takes the access itself
//      $C038-$C03B     the 8530
//      $C031-$C03F     otherwise, registers this machine lacks: a read is 0
//      the rest        the keyboard's device
//
////////////////////////////////////////////////////////////////////////////////

class GsIoPage : public MemoryDevice
{
public:
    GsIoPage (MemoryDevice & keyboard, MemoryDevice & scc) : m_keyboard (keyboard), m_scc (scc) {}

    //  The clock, which is built after the I/O page.
    void  SetClock (const FpiClock * clock) { m_clock = clock; }

    // MemoryDevice
    Word  GetStart  () const override { return m_keyboard.GetStart(); }
    Word  GetEnd    () const override { return m_keyboard.GetEnd(); }
    void  Reset     () override       {}
    Byte  Read      (Word address) override;
    bool  TryPeekIo (Word address, Byte & value) override;
    void  Write     (Word address, Byte value) override;

private:
    //  The device at `address`, or null for a register this machine lacks.
    MemoryDevice *  FindDevice (Word address) const;

    MemoryDevice    & m_keyboard;
    MemoryDevice    & m_scc;
    const FpiClock  * m_clock = nullptr;
};
