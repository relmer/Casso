#include "Pch.h"

#include "Machines/Apple2/Common/Z80Card.h"
#include "Core/MachineConfig.h"
#include "Core/MemoryBus.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Core/Z80StateSection.h"
#include "Machines/Apple2/Common/Z80AddressMap.h"





static constexpr Word  s_kSlotRomBase = 0xC000;





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Card::Z80Card
//
////////////////////////////////////////////////////////////////////////////////

Z80Card::Z80Card (int slot, MemoryBus & bus, OddTState oddTState)
    : m_bus (bus),
      m_cpu (*this)
{
    m_slot      = slot;
    m_start     = (Word) (s_kSlotRomBase + slot * kPageSize);
    m_oddTState = oddTState;

    Reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Card::Create
//
//  ComponentRegistry factory for the SoftCard.
//
////////////////////////////////////////////////////////////////////////////////

unique_ptr<MemoryDevice> Z80Card::Create (const DeviceConfig & config, MemoryBus & bus)
{
    int  slot = config.hasSlot ? config.slot : kDefaultSlot;



    return make_unique<Z80Card> (slot, bus, OddTState::kCounted);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Card::Read
//
////////////////////////////////////////////////////////////////////////////////

Byte Z80Card::Read (Word address)
{
    (void) address;

    return m_bus.ReadFloatingBus();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Card::Write
//
//  The other processor has the bus from the next instruction. The value
//  written has no meaning to the card.
//
////////////////////////////////////////////////////////////////////////////////

void Z80Card::Write (Word address, Byte value)
{
    (void) address;
    (void) value;

    m_isActive   = !m_isActive;
    m_turnCount += m_isActive ? 1 : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Card::Reset
//
//  The Apple's RESET line stops the Z80 and resets it, so the next time it runs
//  it starts at address 0.
//
////////////////////////////////////////////////////////////////////////////////

void Z80Card::Reset()
{
    HRESULT  hr = m_cpu.Reset();



    IGNORE_RETURN_VALUE (hr, S_OK);

    m_isActive         = false;
    m_remainder        = 0;
    m_turnCount        = 0;
    m_instructionCount = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Card::Step
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Z80Card::Step()
{
    uint32_t  tStates = 0;
    HRESULT   hr      = m_cpu.Step (tStates);



    IGNORE_RETURN_VALUE (hr, S_OK);

    m_instructionCount++;

    if (m_oddTState == OddTState::kCounted)
    {
        tStates     += m_remainder;
        m_remainder  = tStates % kTStatesPerCycle;
    }

    return tStates / kTStatesPerCycle;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Card::ReadMemory
//
////////////////////////////////////////////////////////////////////////////////

Byte Z80Card::ReadMemory (Word address)
{
    return m_bus.ReadByte (Z80AddressMap::ToApple (address));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Card::PeekMemory
//
////////////////////////////////////////////////////////////////////////////////

Byte Z80Card::PeekMemory (Word address)
{
    Word          apple = Z80AddressMap::ToApple (address);
    const Byte  * page  = m_bus.GetShadowReadPage (apple);



    return page != nullptr ? page[apple % kPageSize] : (Byte) 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Card::WriteMemory
//
////////////////////////////////////////////////////////////////////////////////

void Z80Card::WriteMemory (Word address, Byte value)
{
    m_bus.WriteByte (Z80AddressMap::ToApple (address), value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Card::ReadPort
//
//  Neither card has anything on the Z80's I/O ports.
//
////////////////////////////////////////////////////////////////////////////////

Byte Z80Card::ReadPort (Word port)
{
    (void) port;

    return kUndrivenByte;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Card::WritePort
//
////////////////////////////////////////////////////////////////////////////////

void Z80Card::WritePort (Word port, Byte value)
{
    (void) port;
    (void) value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Card::SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Z80Card::SaveState (StateWriter & writer) const
{
    HRESULT  hr = S_OK;



    writer.BeginSection (kStateTag, kStateVersion);
    writer.WriteBool    (m_isActive);
    writer.WriteUInt32  (m_remainder);
    writer.WriteUInt64  (m_turnCount);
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
//  Z80Card::LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Z80Card::LoadState (StateReader & reader)
{
    HRESULT   hr      = S_OK;
    uint16_t  version = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadBool   (m_isActive);
    reader.ReadUInt32 (m_remainder);

    if (version >= kCountsVersion)
    {
        reader.ReadUInt64 (m_turnCount);
        reader.ReadUInt64 (m_instructionCount);
    }

    CBREx (m_remainder < kTStatesPerCycle, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = Z80StateSection::Load (reader, m_cpu);
    CHR (hr);

    hr = reader.EndSection();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Card::GetDiagnostics
//
////////////////////////////////////////////////////////////////////////////////

void Z80Card::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    snapshot.groups.push_back (MakeProcessorGroup());
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Card::MakeProcessorGroup
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticsGroup Z80Card::MakeProcessorGroup() const
{
    DiagnosticsGroup  group { "Processors", {} };



    group.rows.push_back (MakeTextRow ("Running",          m_isActive ? "Z80" : "6502"));
    group.rows.push_back (MakeTextRow ("Control page",     std::format ("${:04X}-${:04X}", GetStart(), GetEnd())));
    group.rows.push_back (MakeFlagRow ("Z80 halted",       m_cpu.GetRegisters().isHalted));
    group.rows.push_back (MakeTextRow ("Z80 turns",        std::format ("{}", m_turnCount)));
    group.rows.push_back (MakeTextRow ("Z80 instructions", std::format ("{}", m_instructionCount)));

    return group;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Card::AddIoRegisters
//
////////////////////////////////////////////////////////////////////////////////

void Z80Card::AddIoRegisters (std::vector<DiagnosticsIoRegister> & registers) const
{
    registers.push_back ({ m_start, std::format ("Z-80 SoftCard, slot {}: a write switches between the 6502 and the Z80", m_slot) });
}
