#include "Pch.h"

#include "CpuTrace.h"
#include "CpuFetchObservers.h"
#include "IZ80DebugInfo.h"
#include "Microcode.h"
#include "Z80/Z80Disassembler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CpuTrace::CpuTrace
//
////////////////////////////////////////////////////////////////////////////////

CpuTrace::CpuTrace (CpuFetchObservers & observers, const Microcode * instructionSet) :
    m_observers      (observers),
    m_instructionSet (instructionSet)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpuTrace::Enable
//
//  Allocates the ring, or frees it with a capacity of 0, and empties it.
//
////////////////////////////////////////////////////////////////////////////////

void CpuTrace::Enable (size_t capacity)
{
    m_head        = 0;
    m_count       = 0;
    m_pendingIntr = kIntrNone;
    m_gaps.clear();

    if (capacity == 0)
    {
        m_isEnabled = false;
        m_capacity  = 0;
        m_entries.clear();
        m_entries.shrink_to_fit();
    }
    else
    {
        m_capacity  = capacity;
        m_entries.assign (capacity, Entry {});
        m_isEnabled = true;
    }

    m_observers.SetTraceOn (m_isEnabled);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpuTrace::Stop
//
////////////////////////////////////////////////////////////////////////////////

void CpuTrace::Stop()
{
    m_isEnabled   = false;
    m_pendingIntr = kIntrNone;

    m_observers.SetTraceOn (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpuTrace::Restart
//
////////////////////////////////////////////////////////////////////////////////

void CpuTrace::Restart()
{
    m_head        = 0;
    m_count       = 0;
    m_pendingIntr = kIntrNone;
    m_isEnabled   = m_capacity != 0;
    m_gaps.clear();

    m_observers.SetTraceOn (m_isEnabled);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpuTrace::PushZ80
//
////////////////////////////////////////////////////////////////////////////////

void CpuTrace::PushZ80 (IZ80DebugInfo & z80)
{
    Z80Registers    registers = z80.GetRegisters();
    Entry         & e         = m_entries[m_head];



    e.cycles    = GetNow();
    e.pc        = registers.pc;
    e.opcode    = z80.PeekMemory (registers.pc);
    e.op1       = z80.PeekMemory ((Word) (registers.pc + 1));
    e.op2       = z80.PeekMemory ((Word) (registers.pc + 2));
    e.op3       = z80.PeekMemory ((Word) (registers.pc + 3));
    e.processor = DebugProcessor::Z80;
    e.z80       = Z80TraceRegisters::Make (registers);

    Advance();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpuTrace::SkipStep
//
////////////////////////////////////////////////////////////////////////////////

void CpuTrace::SkipStep()
{
    if (m_jams != nullptr)
    {
        m_jams->AddStep();
    }

    if (!m_isEnabled)
    {
        return;
    }

    if (m_gaps.empty() || m_gaps.back().count != m_count)
    {
        m_gaps.push_back ({ m_count, 0 });
    }

    m_gaps.back().steps++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpuTrace::GetSize
//
//  Every entry pushed until the ring wraps, then its capacity.
//
////////////////////////////////////////////////////////////////////////////////

size_t CpuTrace::GetSize() const
{
    return (m_count < (uint64_t) m_capacity) ? (size_t) m_count : m_capacity;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpuTrace::TryGetEntry
//
//  The entry `index` places from the oldest the ring has.
//
////////////////////////////////////////////////////////////////////////////////

bool CpuTrace::TryGetEntry (size_t index, Entry & entry) const
{
    size_t  size  = GetSize();
    size_t  start = (m_count > (uint64_t) m_capacity) ? m_head : 0;



    if (index >= size)
    {
        return false;
    }

    entry = m_entries[(start + index) % m_capacity];
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpuTrace::GetPcs
//
//  The recorded instructions' addresses, oldest first.
//
////////////////////////////////////////////////////////////////////////////////

void CpuTrace::GetPcs (std::vector<Word> & outPcs) const
{
    Entry   entry = {};
    size_t  size  = GetSize();



    outPcs.clear();
    outPcs.reserve (size);

    for (size_t i = 0; i < size && TryGetEntry (i, entry); i++)
    {
        if (entry.Is6502Instruction())
        {
            outPcs.push_back (entry.pc);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpuTrace::GetSteps
//
//  The traced instructions, oldest first.
//
////////////////////////////////////////////////////////////////////////////////

void CpuTrace::GetSteps (std::vector<CpuTraceStep> & outSteps) const
{
    Entry   entry = {};
    size_t  size  = GetSize();



    outSteps.clear();
    outSteps.reserve (size);

    for (size_t i = 0; i < size && TryGetEntry (i, entry); i++)
    {
        if (entry.Is6502Instruction())
        {
            outSteps.push_back ({ entry.pc, entry.opcode, entry.m6502.sp });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpuTrace::RecordAccess
//
//  A bus access, stored on the newest entry as its last access. Only the
//  instruction's data accesses count, so three kinds are left out:
//
//    - the reads of the instruction's bytes, at pc to pc+2;
//    - the next instruction's opcode fetch, which reads at pc before that
//      instruction's entry exists;
//    - an interrupt's stack writes and vector reads, which happen while a
//      tag is pending and belong to no instruction.
//
//  A data read that falls on those addresses is rare (code reading its
//  bytes) and is left out with them.
//
////////////////////////////////////////////////////////////////////////////////

void CpuTrace::RecordAccess (Word address, Byte data, bool isWrite, Word pc)
{
    static constexpr Word  kInstructionSpan = 3;
    Entry                * e                = nullptr;



    if (!m_isEnabled || m_count == 0 || m_pendingIntr != kIntrNone)
    {
        return;
    }

    e = &m_entries[(m_head == 0 ? m_capacity : m_head) - 1];

    if (e->processor != DebugProcessor::M6502)
    {
        return;
    }

    if (!isWrite && (address == pc || (Word) (address - e->pc) < kInstructionSpan))
    {
        return;
    }

    e->m6502.hasAccess     = true;
    e->m6502.accessIsWrite = isWrite;
    e->m6502.accessData    = data;
    e->m6502.accessAddress = address;

    if (m_bankSource != nullptr)
    {
        e->m6502.accessResolved = m_bankSource->ResolveTraceAddress (address, e->m6502.accessSpace, e->m6502.accessBank);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpuTrace::GetName
//
////////////////////////////////////////////////////////////////////////////////

const char * CpuTrace::GetName (Byte opcode) const
{
    const char  * name = m_instructionSet[opcode].instructionName;



    return (name != nullptr) ? name : "???";
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpuTrace::FormatZ80Line
//
////////////////////////////////////////////////////////////////////////////////

std::string CpuTrace::FormatZ80Line (uint64_t number, const Entry & entry) const
{
    const std::array<Byte, Z80Disassembler::kMaxInstructionBytes>    bytes = { entry.opcode, entry.op1, entry.op2, entry.op3 };
    Z80Instruction                                                   instruction;
    const Z80TraceRegisters                                        & r     = entry.z80;



    (void) Z80Disassembler::TryDecode (entry.pc, bytes, instruction);

    return std::format ("{:08}  Z80:PC=${:04X}  op=${:02X} OPS=${:02X} ${:02X} ${:02X} ({})  "
                        "AF=${:04X} BC=${:04X} DE=${:04X} HL=${:04X} SP=${:04X} IX=${:04X} IY=${:04X}\n",
                        number, entry.pc, entry.opcode, entry.op1, entry.op2, entry.op3, instruction.line.mnemonic,
                        r.af, r.bc, r.de, r.hl, r.sp, r.ix, r.iy);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpuTrace::DumpToFile
//
//  Write the recorded ring to `path` as text, oldest-first (chronological).
//  One instruction per line:
//
//    00000001  PC=$XXXX  op=$XX OPS=$XX $XX (NAME)  A=$XX X=$XX Y=$XX SP=$XX P=$XX
//
//  An interrupt has no line; its handler's first instruction has the mark. A
//  Z80 instruction's line has Z80: ahead of PC, and the Z80's registers.
//
//  `preamble` follows the title line verbatim; the emulator puts the power-on
//  seed there. `onProgress` (if set) is called every kProgressStride entries and once
//  at completion with (entriesWritten, totalEntries). CassoCore owns no UI;
//  the caller drives any progress dialog.
//
//  The user asks for this dump explicitly, so a failure has to say which one
//  it was: E_INVALIDARG for an unopenable path, E_UNEXPECTED for a trace ring
//  that was never allocated (--trace not on), E_FAIL for a write that started
//  and then failed. A bool collapsed all three into "nothing happened".
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CpuTrace::DumpToFile (
    const std::wstring                              & path,
    const std::string                               & preamble,
    const std::function<void (uint64_t, uint64_t)>  & onProgress) const
{
    static constexpr uint64_t  kProgressStride = 100000;
    size_t                     start           = 0;
    bool                       isOpen          = false;
    bool                       wrote           = false;
    char                       line[160];



    HRESULT        hr    = S_OK;
    std::ofstream  out (path, std::ios::binary | std::ios::trunc);
    uint64_t       total = (m_count < (uint64_t) m_capacity) ? m_count
                                                                       : (uint64_t) m_capacity;

    isOpen = out.is_open();

    CBREx (isOpen,               E_INVALIDARG);
    CBREx (m_capacity != 0, E_UNEXPECTED);

    {
        uint64_t  irqCount   = 0;
        uint64_t  nmiCount   = 0;
        uint64_t  dispatches = 0;
        uint64_t  number     = 0;

        // When the ring has wrapped, the oldest surviving entry sits at the
        // current head; otherwise it starts at index 0.
        start = (m_count > (uint64_t) m_capacity) ? m_head : 0;

        // Pre-scan for the interrupt-rate summary. An interrupt storm (stuck
        // IRQ line, unacknowledged source, an ISR that never returns) is
        // otherwise invisible in a flat instruction trace, so surface the rate
        // up top. Cheap -- one pass reading a single byte per entry, dwarfed by
        // the write below.

        for (uint64_t i = 0; i < total; i++)
        {
            const Entry  & each  = m_entries[(start + (size_t) i) % m_capacity];
            bool           isZ80 = each.processor == DebugProcessor::Z80;
            Byte           kind  = isZ80 ? kIntrNone : each.m6502.intr;

            dispatches += (!isZ80 && each.m6502.dispatch != kIntrNone) ? 1 : 0;

            if      (kind == kIntrIrq) { ++irqCount; }
            else if (kind == kIntrNmi) { ++nmiCount; }
        }

        out << "Casso CPU execution trace -- " << (total - dispatches) << " instructions (oldest first)\n";
        out << preamble;

        {
            char  hdr[128];
            int   hn = (irqCount > 0)
                     ? std::snprintf (hdr, sizeof (hdr),
                           "interrupts: %llu IRQ, %llu NMI  (1 IRQ per %llu instrs, ~%.1f/frame)\n",
                           (unsigned long long) irqCount, (unsigned long long) nmiCount,
                           (unsigned long long) ((total - dispatches) / irqCount),
                           (double) irqCount * 17030.0 / ((double) (total - dispatches) * 3.0))
                     : std::snprintf (hdr, sizeof (hdr),
                           "interrupts: %llu IRQ, %llu NMI\n",
                           (unsigned long long) irqCount, (unsigned long long) nmiCount);

            if (hn > 0)
            {
                out.write (hdr, hn);
            }
        }

        for (uint64_t i = 0; i < total; i++)
        {
            size_t              index = (start + (size_t) i) % m_capacity;
            const Entry &       e     = m_entries[index];
            const char *        name  = GetName (e.opcode);
            const char *        mark  = (e.m6502.intr == kIntrIrq) ? "  [IRQ]"
                                      : (e.m6502.intr == kIntrNmi) ? "  [NMI]"
                                      :                             "";

            int                 n     = 0;

            if (e.processor == DebugProcessor::Z80)
            {
                out << FormatZ80Line (number, e);
                number++;
                continue;
            }

            if (e.m6502.dispatch != kIntrNone)
            {
                continue;
            }

            n = std::snprintf (line, sizeof (line),
                                    "%08llu  PC=$%04X  op=$%02X OPS=$%02X $%02X (%s)  "
                                    "A=$%02X X=$%02X Y=$%02X SP=$%02X P=$%02X%s\n",
                                    (unsigned long long) number,
                                    (unsigned) e.pc, (unsigned) e.opcode,
                                    (unsigned) e.op1, (unsigned) e.op2, name,
                                    (unsigned) e.m6502.a, (unsigned) e.m6502.x, (unsigned) e.m6502.y,
                                    (unsigned) e.m6502.sp, (unsigned) e.m6502.p, mark);
            if (n > 0)
            {
                out.write (line, n);
            }

            number++;

            if (onProgress && (i % kProgressStride) == 0)
            {
                onProgress (i, total);
            }
        }

        out.flush();

        if (onProgress)
        {
            onProgress (total, total);
        }

        // Distinct from the open failure above: the file opened and we wrote
        // into it, then the stream went bad -- a full disk or a vanished share,
        // not a bad path. E_FAIL is the CBR default, so no -Ex here.
        wrote = out.good();

        CBR (wrote);
    }

Error:
    return hr;
}
