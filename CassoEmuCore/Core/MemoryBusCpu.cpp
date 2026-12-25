#include "Pch.h"

#include "MemoryBusCpu.h"
#include "Core/DramPowerOnPattern.h"
#include "Prng.h"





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
////////////////////////////////////////////////////////////////////////////////

Byte MemoryBusCpu::ReadByteSlow (Word address)
{
    UpdateBusCycle();

    return m_memoryBus.ReadByte (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteByte
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBusCpu::WriteByte (Word address, Byte value)
{
    UpdateBusCycle();

    m_memoryBus.WriteByte (address, value);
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

    PC = ReadWord (resVector);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PowerCycle
//
//  Refills Cpu::memory[$0000-$BFFF) with the DRAM power-on pattern, then
//  runs the SoftReset sequence.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryBusCpu::PowerCycle (Prng & prng)
{
    DramPowerOnPattern::Fill (memory.data(), 0xC000, prng);

    A             = 0;
    X             = 0;
    Y             = 0;
    m_totalCycles = 0;

    status.status                 = 0;
    status.flags.alwaysOne        = 1;
    status.flags.interruptDisable = 1;

    SoftReset();
}
