#include "Pch.h"

#include "Machines/Apple2/Apple2e/PremiumSoftCard.h"
#include "Core/DramPowerOnPattern.h"
#include "Core/Prng.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::PremiumSoftCard
//
////////////////////////////////////////////////////////////////////////////////

PremiumSoftCard::PremiumSoftCard (uint32_t machineClockHz, MemoryBus & bus, Apple2eMmu & mmu)
    : m_bus            (bus),
      m_mmu            (mmu),
      m_machineClockHz (machineClockHz),
      m_underText      (kTextSize, 0),
      m_cpu            (*this)
{
    ResetZ80();

    m_mmu.ConnectAuxProcessor (m_underText.data());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::OnIoAccess
//
//  The paddle timers start on any access to $C070-$C07F, so a write also goes
//  to its device.
//
////////////////////////////////////////////////////////////////////////////////

bool PremiumSoftCard::OnIoAccess (Word address, bool isWrite, Byte value, Byte & outValue)
{
    UNREFERENCED_PARAMETER (outValue);

    if (isWrite && address == kRegisterAddress)
    {
        SetRegister (value);
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::SetRegister
//
////////////////////////////////////////////////////////////////////////////////

void PremiumSoftCard::SetRegister (Byte value)
{
    m_register = value;

    if ((value & kNotReset) == 0)
    {
        ResetZ80();
    }

    m_isRunning = (value & kNotReset) != 0 && (value & kRun) != 0;

    m_mmu.SetAuxProcessorState ((value & kInvertAddress) != 0, (value & kRun) != 0, m_interruptPage);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::Advance
//
//  A Z80 instruction can take longer than the 6502's, and the difference is
//  subtracted from the next call's time. Time with the Z80 stopped isn't added.
//
////////////////////////////////////////////////////////////////////////////////

void PremiumSoftCard::Advance (uint32_t machineCycles)
{
    if (m_isRunning)
    {
        m_credit += (int64_t) machineCycles * kClockHz;
    }

    while (m_isRunning && m_credit > 0)
    {
        StepZ80();
    }

    if (!m_isRunning)
    {
        m_credit = 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::StepZ80
//
//  Only a change of bit 7 from 0 to 1 is a request. The bit is 1 when the 6502
//  starts the Z80 again, and the Z80's next instructions clear it.
//
////////////////////////////////////////////////////////////////////////////////

void PremiumSoftCard::StepZ80()
{
    uint32_t  tStates = 0;
    HRESULT   hr      = m_cpu.Step (tStates);
    Byte      before  = m_interruptPage;



    IGNORE_RETURN_VALUE (hr, S_OK);

    m_credit        -= (int64_t) tStates * m_machineClockHz;
    m_interruptPage  = m_cpu.GetRegisters().i;

    if (m_interruptPage != before)
    {
        m_mmu.SetAuxProcessorState ((m_register & kInvertAddress) != 0, true, m_interruptPage);

        m_isRunning = (before & kRequest) != 0 || (m_interruptPage & kRequest) == 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::ResetZ80
//
////////////////////////////////////////////////////////////////////////////////

void PremiumSoftCard::ResetZ80()
{
    HRESULT  hr = m_cpu.Reset();



    IGNORE_RETURN_VALUE (hr, S_OK);

    m_interruptPage = m_cpu.GetRegisters().i;
    m_credit        = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::PowerCycle
//
////////////////////////////////////////////////////////////////////////////////

void PremiumSoftCard::PowerCycle (Prng & prng)
{
    SetRegister (0);

    DramPowerOnPattern::Fill (m_underText.data(), m_underText.size(), prng);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::GetMemory
//
////////////////////////////////////////////////////////////////////////////////

Byte * PremiumSoftCard::GetMemory (Word address)
{
    bool  isUnderText = address >= kTextFirst && address < kTextFirst + kTextSize;



    return isUnderText ? &m_underText[(size_t) (address - kTextFirst)] : m_mmu.GetAuxBuffer() + address;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::ReadMemory
//
////////////////////////////////////////////////////////////////////////////////

Byte PremiumSoftCard::ReadMemory (Word address)
{
    return *GetMemory (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::WriteMemory
//
//  Double hi-res displays the card's $2000-$5FFF. The Z80's writes don't go
//  through the bus, which marks the screen for the 6502's, so they mark it here.
//
////////////////////////////////////////////////////////////////////////////////

void PremiumSoftCard::WriteMemory (Word address, Byte value)
{
    Byte  * cell = GetMemory (address);



    if (address >= kHiResFirst && address <= kHiResLast && *cell != value)
    {
        m_bus.MarkVideoDirty();
    }

    *cell = value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::ReadPort
//
//  The card has nothing on the Z80's I/O ports.
//
////////////////////////////////////////////////////////////////////////////////

Byte PremiumSoftCard::ReadPort (Word port)
{
    UNREFERENCED_PARAMETER (port);

    return kUndrivenByte;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::WritePort
//
////////////////////////////////////////////////////////////////////////////////

void PremiumSoftCard::WritePort (Word port, Byte value)
{
    UNREFERENCED_PARAMETER (port);
    UNREFERENCED_PARAMETER (value);
}
