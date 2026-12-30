#pragma once

#include "Pch.h"

#include "Core/IInterruptController.h"
#include "Core/IMachineState.h"
#include "Core/MemoryDevice.h"
#include "Devices/Scc8530Channel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530
//
//  Zilog's 8530 serial communications controller, the chip behind a IIgs's
//  two serial ports. It occupies four addresses, in the IIgs's order:
//
//      +0  channel B command     +2  channel B data
//      +1  channel A command     +3  channel A data
//
//  A channel's command address accesses register 0 until a write selects
//  another in its low three bits, plus 8 with the point high command. The
//  next read or write accesses that register, and register 0 is selected
//  again. The data address accesses the receive and transmit buffers
//  directly.
//
//  The chip doesn't decode every read register number, so the numbers it
//  doesn't decode return another register.
//
//  The interrupt line is on while write register 9's master enable is set and
//  either channel has an interrupt pending. There is no interrupt acknowledge
//  cycle on an Apple II, so no interrupt is ever under service, and the reset
//  highest IUS command does nothing.
//
////////////////////////////////////////////////////////////////////////////////

class Scc8530 : public MemoryDevice, public IMachineState, public IScc8530ChannelOwner
{
public:
    static constexpr Word  kChannelBCommand = 0;
    static constexpr Word  kChannelACommand = 1;
    static constexpr Word  kChannelBData    = 2;
    static constexpr Word  kChannelAData    = 3;
    static constexpr Word  kAddressCount    = 4;

    // Write register 9.
    static constexpr Byte  kWr9MasterEnable  = 0x08;
    static constexpr Byte  kWr9StatusHigh    = 0x10;
    static constexpr Byte  kWr9ResetMask     = 0xC0;
    static constexpr Byte  kWr9ResetB        = 0x40;
    static constexpr Byte  kWr9ResetA        = 0x80;
    static constexpr Byte  kWr9ResetHardware = 0xC0;

    // Read register 3's bits for channel B. Channel A's are three higher.
    static constexpr Byte  kRr3External = 0x01;
    static constexpr Byte  kRr3Tx       = 0x02;
    static constexpr Byte  kRr3Rx       = 0x04;

    Scc8530 (Word baseAddress, const Scc8530Clocks & clocks);

    // MemoryDevice
    Byte  Read       (Word address) override;
    bool  TryPeekIo  (Word address, Byte & value) override;
    void  Write      (Word address, Byte value) override;
    Word  GetStart   () const override { return m_baseAddress; }
    Word  GetEnd     () const override { return (Word) (m_baseAddress + kAddressCount - 1); }
    void  Reset      () override       { ResetChip(); }
    void  SoftReset  () override       { ResetChip(); }
    void  PowerCycle (Prng & prng) override;

    // IScc8530ChannelOwner
    void         OnInterruptsChanged () override;
    IrqSourceId  GetIrqSource        () const override { return m_irqSource; }

    HRESULT           AttachInterruptController (IInterruptController * ic);
    void              SetCpuClockHz             (uint32_t hz);
    Scc8530Channel &  GetChannelA               () { return m_channelA; }
    Scc8530Channel &  GetChannelB               () { return m_channelB; }
    bool              IsInterrupting            () const { return m_isInterrupting; }

    // IMachineState: both channels, the selected registers, and the registers
    // the channels share. The attachments, the interrupt source, and the
    // clocks are wiring.
    HRESULT  SaveState (StateWriter & writer) const override;
    HRESULT  LoadState (StateReader & reader) override;

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('S', 'C', 'C', '8');
    static constexpr uint16_t  kStateVersion = 3;

private:
    // The registers handled here rather than by a channel.
    static constexpr int  kVectorRegister = 2;
    static constexpr int  kDataRegister   = 8;
    static constexpr int  kMasterRegister = 9;

    void  ResetChip          ();
    Byte  GetReadRegister    (bool isA, int index) const;
    Byte  GetVectorStatus    () const;
    Byte  GetVector          (bool isA) const;
    Byte  GetPendingBits     () const;
    void  WriteCommand       (bool isA, Byte value);
    void  WriteMasterControl (Byte value);

    Word            m_baseAddress = 0;
    Scc8530Channel  m_channelA;
    Scc8530Channel  m_channelB;
    int             m_selectedA   = 0;
    int             m_selectedB   = 0;
    Byte            m_vector      = 0;      // write register 2
    Byte            m_master      = 0;      // write register 9, less its reset bits

    IInterruptController  * m_ic             = nullptr;
    IrqSourceId             m_irqSource      = 0;
    bool                    m_isInterrupting = false;
};
