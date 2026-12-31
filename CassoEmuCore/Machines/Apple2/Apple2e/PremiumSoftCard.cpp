#include "Pch.h"

#include "Machines/Apple2/Apple2e/PremiumSoftCard.h"
#include "Core/DramPowerOnPattern.h"
#include "Core/Prng.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Core/Z80StateSection.h"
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
    bool  wasRunning = m_isRunning;



    m_register = value;

    if ((value & kNotReset) == 0)
    {
        ResetZ80();
    }

    m_isRunning   = (value & kNotReset) != 0 && (value & kRun) != 0;
    m_startCount += (m_isRunning && !wasRunning) ? 1 : 0;

    m_mmu.SetAuxProcessorState ((value & kInvertAddress) != 0, (value & kRun) != 0, m_interruptPage);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::Advance
//
//  Time with the Z80 stopped isn't added.
//
////////////////////////////////////////////////////////////////////////////////

void PremiumSoftCard::Advance (uint32_t machineCycles)
{
    m_credit = m_isRunning ? m_credit + (int64_t) machineCycles * kClockHz : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::Step
//
//  An instruction can take longer than the time that is left, and the
//  difference is subtracted from the time Advance adds next.
//
//  Only a change of bit 7 from 0 to 1 is a request. The bit is 1 when the 6502
//  starts the Z80 again, and the Z80's next instructions clear it.
//
////////////////////////////////////////////////////////////////////////////////

void PremiumSoftCard::Step()
{
    uint32_t  tStates = 0;
    HRESULT   hr      = m_cpu.Step (tStates);
    Byte      before  = m_interruptPage;



    IGNORE_RETURN_VALUE (hr, S_OK);

    m_credit        -= (int64_t) tStates * m_machineClockHz;
    m_interruptPage  = m_cpu.GetRegisters().i;
    m_instructionCount++;

    if (m_interruptPage != before)
    {
        m_mmu.SetAuxProcessorState ((m_register & kInvertAddress) != 0, true, m_interruptPage);

        m_isRunning = (before & kRequest) != 0 || (m_interruptPage & kRequest) == 0;
        m_credit    = m_isRunning ? m_credit : 0;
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

    m_startCount       = 0;
    m_instructionCount = 0;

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
    Byte  value = *GetMemory (address);



    if (m_watchSink != nullptr && m_watchedPages[address >> 8])
    {
        m_watchSink->OnZ80Access (address, value, BusAccess::Read, std::nullopt);
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::WriteMemory
//
////////////////////////////////////////////////////////////////////////////////

void PremiumSoftCard::WriteMemory (Word address, Byte value)
{
    Byte  previous = *GetMemory (address);



    PokeMemory (address, value);

    if (m_watchSink != nullptr && m_watchedPages[address >> 8])
    {
        m_watchSink->OnZ80Access (address, value, BusAccess::Write, previous);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::PokeMemory
//
//  Double hi-res displays the card's $2000-$5FFF. The Z80's writes don't go
//  through the bus, which marks the screen and the written pages for the
//  6502's, so they are marked here.
//
////////////////////////////////////////////////////////////////////////////////

void PremiumSoftCard::PokeMemory (Word address, Byte value)
{
    Byte  * cell        = GetMemory (address);
    bool    isUnderText = address >= kTextFirst && address < kTextFirst + kTextSize;



    if (address >= kHiResFirst && address <= kHiResLast && *cell != value)
    {
        m_bus.MarkVideoDirty();
    }

    if (!isUnderText)
    {
        m_mmu.MarkAuxWritten (address);
    }

    *cell = value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::SetWatch
//
////////////////////////////////////////////////////////////////////////////////

void PremiumSoftCard::SetWatch (IWatchSink * sink, const std::array<bool, 0x100> & pages)
{
    m_watchSink    = sink;
    m_watchedPages = pages;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::TryGetZ80Address
//
////////////////////////////////////////////////////////////////////////////////

bool PremiumSoftCard::TryGetZ80Address (const Byte * cell, Word & address) const
{
    const Byte  * aux         = m_mmu.GetAuxBuffer();
    const Byte  * underText   = m_underText.data();
    bool          isUnderText = cell != nullptr && cell >= underText && cell < underText + kTextSize;
    bool          isAux       = cell != nullptr && cell >= aux && cell < aux + kMemorySize;



    address = isUnderText ? (Word) (kTextFirst + (cell - underText)) : isAux ? (Word) (cell - aux) : (Word) 0;

    //  The display memory at $0400 isn't the Z80's.
    return isUnderText || (isAux && (address < kTextFirst || address >= kTextFirst + kTextSize));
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





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PremiumSoftCard::SaveState (StateWriter & writer) const
{
    HRESULT  hr = S_OK;



    writer.BeginSection (kStateTag, kStateVersion);
    writer.WriteByte    (m_register);
    writer.WriteBool    (m_isRunning);
    writer.WriteUInt64  (static_cast<uint64_t> (m_credit));
    writer.WriteBytes   (m_underText.data(), m_underText.size());
    writer.WriteUInt64  (m_startCount);
    writer.WriteUInt64  (m_instructionCount);

    hr = Z80StateSection::Save (writer, m_cpu);
    CHR (hr);

    hr = writer.EndSection();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::LoadState
//
//  A state can be saved between two of the Z80's instructions, so the credit is
//  at most the time of one machine step, and at least one instruction's time
//  below 0.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PremiumSoftCard::LoadState (StateReader & reader)
{
    HRESULT   hr       = S_OK;
    uint16_t  version  = 0;
    uint64_t  credit   = 0;
    bool      isCredit = false;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadByte   (m_register);
    reader.ReadBool   (m_isRunning);
    reader.ReadUInt64 (credit);
    reader.ReadBytes  (m_underText.data(), m_underText.size());

    if (version >= kCountsVersion)
    {
        reader.ReadUInt64 (m_startCount);
        reader.ReadUInt64 (m_instructionCount);
    }

    m_credit = static_cast<int64_t> (credit);
    isCredit = m_credit <= kMostCycles * kClockHz && m_credit > -kMostTStates * m_machineClockHz;
    CBREx (isCredit, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = Z80StateSection::Load (reader, m_cpu);
    CHR (hr);

    hr = reader.EndSection();
    CHR (hr);

    m_interruptPage = m_cpu.GetRegisters().i;

    m_mmu.SetAuxProcessorState ((m_register & kInvertAddress) != 0, (m_register & kRun) != 0, m_interruptPage);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::GetDiagnostics
//
//  A request is pending from when I gets bit 7 until the 6502 starts the Z80
//  again.
//
////////////////////////////////////////////////////////////////////////////////

void PremiumSoftCard::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    bool              isReset   = (m_register & kNotReset) == 0;
    bool              isRequest = !isReset && !m_isRunning && (m_register & kRun) != 0;
    DiagnosticsGroup  group     { "Z80", {} };



    group.rows.push_back (MakeTextRow ("State",         isReset ? "in reset" : m_isRunning ? "running" : isRequest ? "waiting for the 6502" : "stopped"));
    group.rows.push_back (MakeByteRow ("$C07E",         m_register, { nullptr, "Run", nullptr, nullptr, nullptr, "Invert A15", nullptr, "Not reset" }));
    group.rows.push_back (MakeHexRow  ("I register",    m_interruptPage, kByteDigits));
    group.rows.push_back (MakeFlagRow ("Halted",        m_cpu.GetRegisters().isHalted));
    group.rows.push_back (MakeTextRow ("Starts",        std::format ("{}", m_startCount)));
    group.rows.push_back (MakeTextRow ("Instructions",  std::format ("{}", m_instructionCount)));

    snapshot.groups.push_back (std::move (group));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PremiumSoftCard::AddIoRegisters
//
////////////////////////////////////////////////////////////////////////////////

void PremiumSoftCard::AddIoRegisters (std::vector<DiagnosticsIoRegister> & registers) const
{
    registers.push_back ({ kRegisterAddress, "Premium SoftCard IIe: control register" });
}
