#include "Pch.h"

#include "Machines/Apple2/Common/CassettePort.h"
#include "Debugger/Events/ICommEventSink.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Devices/Tape/ITapeDeckPort.h"
#include "Shell/HostInputGate.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassettePort
//
////////////////////////////////////////////////////////////////////////////////

CassettePort::CassettePort (MemoryBus * bus) :
    m_bus (bus)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
//  $C020-$C02F: toggles the output. Nothing drives the data bus here, so the
//  read returns what the bus already held.
//
////////////////////////////////////////////////////////////////////////////////

Byte CassettePort::Read (Word address)
{
    UNREFERENCED_PARAMETER (address);

    ToggleOutput();

    return m_bus != nullptr ? m_bus->GetFloatingBusValue() : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Write
//
////////////////////////////////////////////////////////////////////////////////

void CassettePort::Write (Word address, Byte value)
{
    UNREFERENCED_PARAMETER (address);
    UNREFERENCED_PARAMETER (value);

    ToggleOutput();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
////////////////////////////////////////////////////////////////////////////////

void CassettePort::Reset()
{
    m_outputLevel = false;
    m_toggleCount = 0;
    m_readLevel   = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftReset
//
//  The flip-flop is not on the reset line; only power-up clears it.
//
////////////////////////////////////////////////////////////////////////////////

void CassettePort::SoftReset()
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToggleOutput
//
////////////////////////////////////////////////////////////////////////////////

void CassettePort::ToggleOutput()
{
    bool  isBehindLive = m_inputGate != nullptr && m_inputGate->IsHeld();



    m_outputLevel = !m_outputLevel;
    m_toggleCount++;

    Emit (IoEventKind::TapeOut, kFirstOutputAddress, m_outputLevel);

    //  A toggle replayed from history went to the tape when it was live,
    //  and does not go to it a second time.
    if (m_deck != nullptr && !isBehindLive)
    {
        m_deck->OnOutputToggle (GetCycle());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadInputLevel
//
//  Low with nothing plugged in or nothing playing.
//
////////////////////////////////////////////////////////////////////////////////

bool CassettePort::ReadInputLevel()
{
    bool  isBehindLive = m_inputGate != nullptr && m_inputGate->IsHeld();
    bool  level        = false;



    //  Behind live the recorder is not where it was, so the read returns
    //  the level the live run read, which ApplyInput put here.
    if (isBehindLive)
    {
        return m_readLevel;
    }

    level = m_deck != nullptr && m_deck->ReadInputLevel (GetCycle());

    if (level != m_readLevel && m_inputJournal != nullptr)
    {
        m_inputJournal->RecordObserved (m_inputJournal->GetCycle(), InputKind::TapeLevel, level ? 1 : 0, 0, 0);
    }

    if (level != m_readLevel)
    {
        Emit (IoEventKind::TapeIn, kInputAddress, level);
    }

    m_readLevel = level;
    return level;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyInput
//
//  A journaled level goes back in ahead of the instruction that read it. It
//  is journaled only when it changed, so each is a device log entry.
//
////////////////////////////////////////////////////////////////////////////////

bool CassettePort::ApplyInput (const InputRecord & record)
{
    bool  isApplied = record.kind == InputKind::TapeLevel;



    if (isApplied)
    {
        m_readLevel = record.value != 0;
        Emit (IoEventKind::TapeIn, kInputAddress, m_readLevel);
    }

    return isApplied;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Emit
//
//  An entry in the debugger's device log.
//
////////////////////////////////////////////////////////////////////////////////

void CassettePort::Emit (IoEventKind kind, Word address, bool level)
{
    IoEvent  event;



    if (m_commSink == nullptr)
    {
        return;
    }

    event.kind    = kind;
    event.address = address;
    event.value   = level ? 1 : 0;

    m_commSink->OnCommEvent (event, {});
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
//  The level the last read returned is here so that a replay from this
//  state starts from it: the journal has only the changes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassettePort::SaveState (StateWriter & writer) const
{
    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteBool   (m_outputLevel);
    writer.WriteUInt64 (m_toggleCount);
    writer.WriteBool   (m_readLevel);

    return writer.EndSection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassettePort::LoadState (StateReader & reader)
{
    HRESULT   hr      = S_OK;
    uint16_t  version = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadBool   (m_outputLevel);
    reader.ReadUInt64 (m_toggleCount);
    reader.ReadBool   (m_readLevel);

    hr = reader.EndSection();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadInputOverFloatingBus
//
//  The ][ and ][+ drive only bit 7 at $C060; bits 0-6 are whatever the bus
//  last held.
//
////////////////////////////////////////////////////////////////////////////////

Byte CassettePort::ReadInputOverFloatingBus()
{
    Byte  floating = m_bus != nullptr ? m_bus->GetFloatingBusValue() : 0;



    return (Byte) ((floating & ~kInputBit) | (ReadInputLevel() ? kInputBit : 0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PeekInputLevel
//
////////////////////////////////////////////////////////////////////////////////

bool CassettePort::PeekInputLevel() const
{
    bool  isBehindLive = m_inputGate != nullptr && m_inputGate->IsHeld();



    return isBehindLive ? m_readLevel : (m_deck != nullptr && m_deck->PeekInputLevel (GetCycle()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PeekInputOverFloatingBus
//
////////////////////////////////////////////////////////////////////////////////

Byte CassettePort::PeekInputOverFloatingBus() const
{
    Byte  floating = m_bus != nullptr ? m_bus->GetFloatingBusValue() : 0;



    return (Byte) ((floating & ~kInputBit) | (PeekInputLevel() ? kInputBit : 0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryPeekIo
//
////////////////////////////////////////////////////////////////////////////////

bool CassettePort::TryPeekIo (Word address, Byte & value)
{
    (void) address;

    value = m_bus != nullptr ? m_bus->GetFloatingBusValue() : 0;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCycle
//
////////////////////////////////////////////////////////////////////////////////

uint64_t CassettePort::GetCycle() const
{
    return m_cycleSource != nullptr ? *m_cycleSource : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Create
//
////////////////////////////////////////////////////////////////////////////////

unique_ptr<MemoryDevice> CassettePort::Create (const DeviceConfig & config, MemoryBus & bus)
{
    UNREFERENCED_PARAMETER (config);

    return make_unique<CassettePort> (&bus);
}
