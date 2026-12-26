#include "Pch.h"

#include "MemoryBusCpu.h"
#include "Core/DramPowerOnPattern.h"
#include "Disassembler.h"
#include "Prng.h"
#include "StateReader.h"
#include "StateWriter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryBusCpu
//
////////////////////////////////////////////////////////////////////////////////

MemoryBusCpu::MemoryBusCpu (MemoryBus & memoryBus)
    : Cpu6502(),
      m_memoryBus (memoryBus)
{
    Byte * pBase = memory.data();
    int    page  = 0;



    // Register this CPU's 64 KB memory[] as the default page-table backing
    // for $0000-$BFFF. The bus's fast-path read/write for RAM pages will
    // land in memory[], keeping PeekByte/PokeByte/GetMemory() coherent
    // with bus-routed reads and writes. EmulatorShell may later remap
    // individual pages (e.g. $0400-$07FF to aux RAM under 80STORE+PAGE2);
    // those calls override these defaults.
    m_pages.Attach (&m_memoryBus, pBase, kStateRamSize);

    for (page = 0x00; page <= 0xBF; page++)
    {
        m_memoryBus.SetReadPage  (page, pBase + (page * 0x100));
        m_memoryBus.SetWritePage (page, pBase + (page * 0x100));
    }

    // Serve RAM/ROM reads through the base Cpu's inline fast path instead of
    // the virtual read dispatch: point it at the bus's read-page table (whose
    // entries the MMU re-points on banking changes, so the pointer stays
    // valid). I/O ($C000+) and unmapped low pages still fall through the
    // virtual ReadByteSlow into the bus.
    m_readPages = m_memoryBus.GetReadPageTable();

    //  Each opcode fetch sets the fetched byte's bit; a write clears the bits
    //  of the instructions it lands in, by their opcodes' lengths.
    m_fetchTable = m_memoryBus.GetFetchTable();
    m_memoryBus.SetOpcodeLengths (MakeOpcodeLengths());

    // The trace reads operand bytes from the pages the MMU mapped, which a
    // watched page keeps in the shadow table while the read table holds null.
    m_tracePeekPages = m_memoryBus.GetShadowReadPageTable();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeOpcodeLengths
//
////////////////////////////////////////////////////////////////////////////////

std::array<uint8_t, 256> MemoryBusCpu::MakeOpcodeLengths() const
{
    Disassembler              disassembler (GetInstructionSet());
    std::array<uint8_t, 256>  lengths      = {};



    for (int opcode = 0; opcode < 256; opcode++)
    {
        lengths[(size_t) opcode] = (uint8_t) disassembler.GetLength ((Byte) opcode);
    }

    return lengths;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadByteSlow
//
//  Slow path for I/O ($C000+) and unmapped low pages. RAM/ROM reads never
//  reach here -- the base Cpu's non-virtual ReadByte serves them inline from
//  the read-page table wired up in the constructor. UpdateBusCycle refreshes
//  the sub-instruction cycle estimate the disk controller samples at $C0Ex.
//
//  While an access sink is set, every page is on the bus's watched path, so
//  every read the CPU makes comes here and is reported. Reads the bus serves
//  for anyone else, such as the video modes reading the screen, are not. The
//  sink is tested first so that the bus read is a tail call without one.
//
////////////////////////////////////////////////////////////////////////////////

Byte MemoryBusCpu::ReadByteSlow (Word address)
{
    UpdateBusCycle();

    if (m_accessSink != nullptr)
    {
        return ReadReported (address);
    }

    return m_memoryBus.ReadByte (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadReported
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) Byte MemoryBusCpu::ReadReported (Word address)
{
    Byte  value = m_memoryBus.ReadByte (address);



    m_accessSink->OnWatchedAccess (address, value, BusAccess::Read, std::nullopt);

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteByte
//
//  Every write the CPU makes comes here, and is reported while an access
//  sink is set: before the store, so the sink can read the byte it
//  replaces, and after it.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBusCpu::WriteByte (Word address, Byte value)
{
    UpdateBusCycle();

    if (m_accessSink != nullptr)
    {
        WriteReported (address, value);
        return;
    }

    m_memoryBus.WriteByte (address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WritePushed
//
//  While the call record watches the stack page's stores, a push is stored
//  without going to the watch, which has no use for one.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBusCpu::WritePushed (Word address, Byte value)
{
    if (m_accessSink != nullptr)
    {
        WriteByte (address, value);
        return;
    }

    UpdateBusCycle();
    m_memoryBus.WritePushed (address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteReported
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) void MemoryBusCpu::WriteReported (Word address, Byte value)
{
    m_accessSink->OnBeforeWrite (address);
    m_memoryBus.WriteByte (address, value);
    m_accessSink->OnWatchedAccess (address, value, BusAccess::Write, std::nullopt);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadWord
//
////////////////////////////////////////////////////////////////////////////////

Word MemoryBusCpu::ReadWord (Word address)
{
    Byte lo = ReadByte (address, kOpcodeCycle);
    Byte hi = ReadByte (static_cast<Word> (address + 1), kOpcodeCycle);



    return static_cast<Word> (lo | (hi << 8));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteWord
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBusCpu::WriteWord (Word address, Word value)
{
    WriteByte (address, static_cast<Byte> (value & 0xFF));
    WriteByte (static_cast<Word> (address + 1), static_cast<Byte> (value >> 8));
}





////////////////////////////////////////////////////////////////////////////////
//
//  InitForEmulation
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBusCpu::InitForEmulation (Prng & prng)
{
    // Fill RAM ($0000-$BFFF) with the DRAM power-on pattern, its seeded
    // bytes drawn from the same Prng PowerCycle uses, so a pinned seed
    // reproduces cold boot byte-for-byte.
    DramPowerOnPattern::Fill (memory.data(), 0xC000, prng);
    m_pages.MarkAllWritten();

    SP = 0xFD;

    status.status                 = 0;
    status.flags.alwaysOne        = 1;
    status.flags.interruptDisable = 1;

    A = 0;
    X = 0;
    Y = 0;

    m_totalCycles     = 0;
    m_irqPollCycle    = 0;
    m_irqReleaseCycle = kNoIrqRelease;

    PC = ReadWord (resVector);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftReset
//
//  Phase 4 / FR-034. Mirrors the 6502 /RESET sequence: forces I=1, sets
//  SP to the post-reset 0xFD value, and reloads PC from $FFFC. RAM, A/X/
//  Y and the cycle counter are preserved (audit §10). A reset is the one
//  way out of a JAM.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBusCpu::SoftReset()
{
    SP = 0xFD;

    status.flags.interruptDisable = 1;
    status.flags.alwaysOne        = 1;

    m_irqLine           = false;
    m_nmiLine           = false;
    m_nmiPending        = false;
    m_isJammed          = false;
    m_isIrqMaskLatched  = false;
    m_isIrqSampledEarly = false;
    m_irqPollCycle      = 0;
    m_irqReleaseCycle   = kNoIrqRelease;

    m_hasLastBranch   = false;
    m_hasLastBranchTo = false;

    PC = ReadWord (resVector);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PowerCycle
//
//  Refills Cpu::memory[$0000-$BFFF) with the DRAM power-on pattern, then
//  runs the SoftReset sequence. The access sink hears of it, since every
//  byte of RAM is now unwritten again.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBusCpu::PowerCycle (Prng & prng)
{
    DramPowerOnPattern::Fill (memory.data(), 0xC000, prng);
    m_pages.MarkAllWritten();

    if (m_accessSink != nullptr)
    {
        m_accessSink->OnPowerCycle();
    }

    A             = 0;
    X             = 0;
    Y             = 0;
    m_cycleBase  += m_totalCycles;
    m_totalCycles = 0;

    status.status                 = 0;
    status.flags.alwaysOne        = 1;
    status.flags.interruptDisable = 1;

    SoftReset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
//  The CPU section. The interrupt lines are saved as latched here rather than
//  re-derived from the interrupt controller, because the NMI pending edge has
//  no other home.
//
//  The bus cycle is saved as the total. It holds where the last access the
//  CPU made through the bus fell, which depends on which reads took the slow
//  path: every one while a heat map, a trace or a watchpoint puts pages on the
//  watched path, otherwise only I/O. Between instructions nothing reads it
//  before an access sets it again, and one not past the total offsets nothing,
//  so it is not state, and saving it would make the same machine hash
//  differently with the debugger watching and without.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MemoryBusCpu::SaveState (StateWriter & writer) const
{
    writer.BeginSection (kStateTag, kStateVersion);

    SaveRegisters (writer);

    m_pages.Save (writer, memory.data(), kStateRamSize);

    SaveIrqTiming (writer);

    return writer.EndSection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveRegisters
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBusCpu::SaveRegisters (StateWriter & writer) const
{
    writer.WriteWord   (PC);
    writer.WriteByte   (SP);
    writer.WriteByte   (A);
    writer.WriteByte   (X);
    writer.WriteByte   (Y);
    writer.WriteByte   (status.status);

    writer.WriteBool   (m_irqLine);
    writer.WriteBool   (m_nmiLine);
    writer.WriteBool   (m_nmiPending);

    writer.WriteUInt64 (m_totalCycles);
    writer.WriteUInt64 (m_totalCycles);

    writer.WriteByte   (m_lastCycles);
    writer.WriteByte   (m_lastPenalties);
    writer.WriteWord   (m_lastBranchFrom);
    writer.WriteBool   (m_hasLastBranch);
    writer.WriteWord   (m_lastBranchTo);
    writer.WriteBool   (m_hasLastBranchTo);
    writer.WriteUInt64 (m_cycleBase);
    writer.WriteBool   (m_isJammed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MemoryBusCpu::LoadState (StateReader & reader)
{
    HRESULT   hr      = S_OK;
    uint16_t  version = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    LoadRegisters (reader, version);

    reader.ReadBytes  (memory.data(), kStateRamSize);

    m_pages.MarkAllWritten();

    LoadIrqTiming (reader, version);

    hr = reader.EndSection();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadRegisters
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBusCpu::LoadRegisters (StateReader & reader, uint16_t version)
{
    reader.ReadWord   (PC);
    reader.ReadByte   (SP);
    reader.ReadByte   (A);
    reader.ReadByte   (X);
    reader.ReadByte   (Y);
    reader.ReadByte   (status.status);

    reader.ReadBool   (m_irqLine);
    reader.ReadBool   (m_nmiLine);
    reader.ReadBool   (m_nmiPending);

    reader.ReadUInt64 (m_totalCycles);
    reader.ReadUInt64 (m_busCycle);

    reader.ReadByte   (m_lastCycles);
    reader.ReadByte   (m_lastPenalties);
    reader.ReadWord   (m_lastBranchFrom);
    reader.ReadBool   (m_hasLastBranch);

    //  Version 1 has no destination for the last branch.
    m_hasLastBranchTo = false;

    if (version >= 2)
    {
        reader.ReadWord (m_lastBranchTo);
        reader.ReadBool (m_hasLastBranchTo);
    }

    //  Before version 3 history's cycles began at the CPU's.
    m_cycleBase = 0;

    if (version >= 3)
    {
        reader.ReadUInt64 (m_cycleBase);
    }

    //  Before version 4 a state had no jam flag, and none was saved jammed.
    m_isJammed = false;

    if (version >= 4)
    {
        reader.ReadBool (m_isJammed);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveIrqTiming
//
//  What the next interrupt poll uses besides the line: the I flag latched
//  before CLI, SEI or PLP, a branch's early sample, and the cycles on which IRQ
//  was asserted and released. A device's CPU doesn't save it, since
//  SaveRegisters is part of the device's section.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBusCpu::SaveIrqTiming (StateWriter & writer) const
{
    writer.WriteBool   (m_isIrqMaskLatched);
    writer.WriteBool   (m_isIrqMaskLatched && m_latchedIrqMask);
    writer.WriteBool   (m_isIrqSampledEarly);
    writer.WriteUInt64 (m_irqPollCycle);
    writer.WriteUInt64 (m_irqReleaseCycle);
    writer.WriteUInt64 (m_releasedPollCycle);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadIrqTiming
//
//  Before version 5 a state had none of this. Its IRQ line has no cycle, so the
//  next poll can take the interrupt.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBusCpu::LoadIrqTiming (StateReader & reader, uint16_t version)
{
    constexpr uint16_t  kFirstWithIrqTiming = 5;



    m_isIrqMaskLatched  = false;
    m_latchedIrqMask    = false;
    m_isIrqSampledEarly = false;
    m_irqPollCycle      = 0;
    m_irqReleaseCycle   = kNoIrqRelease;
    m_releasedPollCycle = 0;

    if (version >= kFirstWithIrqTiming)
    {
        reader.ReadBool   (m_isIrqMaskLatched);
        reader.ReadBool   (m_latchedIrqMask);
        reader.ReadBool   (m_isIrqSampledEarly);
        reader.ReadUInt64 (m_irqPollCycle);
        reader.ReadUInt64 (m_irqReleaseCycle);
        reader.ReadUInt64 (m_releasedPollCycle);
    }
}
