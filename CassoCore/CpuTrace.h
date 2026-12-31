#pragma once

#include "Pch.h"

#include "Debugger/DebugProcessor.h"
#include "ITraceBankSource.h"
#include "JamLog.h"
#include "Z80/Z80TraceRegisters.h"

class CpuFetchObservers;
class IZ80DebugInfo;
class Microcode;





////////////////////////////////////////////////////////////////////////////////
//
//  CpuTraceStep
//
//  One traced instruction: its address, its opcode and the stack pointer
//  before it ran.
//
////////////////////////////////////////////////////////////////////////////////

struct CpuTraceStep
{
    Word  pc     = 0;
    Byte  opcode = 0;
    Byte  sp     = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CpuTrace
//
//  A circular trace of the instructions a CPU ran, for post-mortem
//  debugging and the debugger's HISTORY. Turned on at run time and
//  allocated only then, so it costs one predicted branch per step while
//  off, in every build config (the --trace switch).
//
//  The trace's on state is one of the CPU's fetch observers, so turning it
//  on or off sets the observers' flag the fetch path tests.
//
//  On a machine with a Z80 card, the machine's runner adds the Z80's
//  instructions, so the entries of the two processors are in the order the
//  instructions ran.
//
////////////////////////////////////////////////////////////////////////////////

class CpuTrace
{
public:
    //  What an entry of a 6502 instruction has besides its bytes. The access
    //  fields have the instruction's last data access, filled by RecordAccess
    //  while a bus reports every access; hasAccess is false otherwise.
    struct State6502
    {
        Byte      a;
        Byte      x;
        Byte      y;
        Byte      sp;
        Byte      p;
        Byte      intr;           // kIntr*: this instruction is a handler entry
        Byte      dispatch;       // kIntr*: the interrupt taken here in place of an instruction
        bool      hasAccess;
        bool      accessIsWrite;
        Byte      accessData;
        Word      accessAddress;
        Byte      pcSpace;        // the debugger's space and bank of the PC
        Byte      pcBank;         // and of the access; 0 without banks
        Byte      accessSpace;
        Byte      accessBank;
        Word      pcResolved;     // the addresses in those spaces, which
        Word      accessResolved; // differ in a moved zero page or stack
    };

    //  One instruction, before it ran.
    struct Entry
    {
        uint64_t          cycles;         // the cycle counter before the instruction
        Word              pc;
        Byte              opcode;
        Byte              op1;            // operand bytes at PC+1 and PC+2, read
        Byte              op2;            // through the bank the CPU executes from
        Byte              op3;            // the Z80's fourth byte, 0 for the 6502
        DebugProcessor    processor;      // which of m6502 and z80 is in use

        union
        {
            State6502            m6502;
            Z80TraceRegisters    z80;
        };

        //  True for a 6502 instruction, false for a Z80's or an interrupt.
        bool  Is6502Instruction() const { return processor == DebugProcessor::M6502 && m6502.dispatch == kIntrNone; }
    };

    static constexpr size_t  kEntrySize = 40;

    static_assert (sizeof (Entry) == kEntrySize, "The ring has a million entries or more.");

    // Interrupt-dispatch tags. An interrupt is a step of the machine like an
    // instruction, so it has an entry, with the kind in dispatch and no
    // opcode. The dispatch path then marks the pending kind before the
    // vector is taken; the next push moves it onto that entry
    // (the handler's first instruction). The dump flags interrupt entries and
    // summarizes the rate: an interrupt storm (a stuck IRQ line, an
    // unacknowledged source, an ISR that never returns) is otherwise
    // invisible in a flat instruction trace.
    static constexpr Byte    kIntrNone = 0;
    static constexpr Byte    kIntrIrq  = 1;
    static constexpr Byte    kIntrNmi  = 2;

    // Steps with no entry. A jammed CPU counts cycles, and a row for each step
    // would push the code that led to the jam out of the ring. count is the
    // number of entries pushed before them.
    struct Gap
    {
        uint64_t  count = 0;
        uint64_t  steps = 0;
    };

    CpuTrace (CpuFetchObservers & observers, const Microcode * instructionSet);

    CpuTrace (const CpuTrace &)             = delete;
    CpuTrace & operator= (const CpuTrace &) = delete;

    // Turns tracing on with a ring of capacity entries, emptied; 0 turns it
    // off and frees the ring.
    void      Enable      (size_t capacity);
    bool      IsEnabled   () const { return m_isEnabled; }
    uint64_t  GetCount    () const { return m_count; }
    size_t    GetCapacity () const { return m_capacity; }

    // Stops recording and keeps what the ring has.
    void      Stop        ();

    // Empties the ring and starts tracing again into the ring it has, with
    // no new allocation; nothing when there is no ring.
    void      Restart     ();

    // Where an entry's cycle count is read: the counter, plus the base that
    // puts it on history's clock. Null for none.
    void      SetCycleSources (const uint64_t * cycles, const uint64_t * cycleBase) { m_cycles = cycles; m_cycleBase = cycleBase; }

    // The source of the banks of the PC and the access; null, the default,
    // on a machine without banks.
    void      SetBankSource (const ITraceBankSource * source) { m_bankSource = source; }

    // Sets an entry's PC bank. Inline, and one predicted branch on a machine
    // without banks.
    void      StampBank (Entry & e) const
    {
        if (m_bankSource != nullptr)
        {
            e.m6502.pcResolved = m_bankSource->ResolveTraceAddress (e.pc, e.m6502.pcSpace, e.m6502.pcBank);
        }
    }

    // Marked from the interrupt-dispatch path just before the vector is
    // taken. A no-op while tracing is off, the common case.
    void      MarkInterrupt (Byte kind) { if (m_isEnabled) m_pendingIntr = kind; }

    // Counts a jammed CPU's step, for GetGaps and in the log of jams.
    void      SkipStep    ();

    // Every jammed step is added to jams, with the trace on or off. Null for
    // none.
    void      SetJamLog   (JamLog * jams) { m_jams = jams; }

    // Since the ring was last emptied, oldest first.
    const std::vector<Gap> &  GetGaps () const { return m_gaps; }

    // The next entry, stamped with the cycle count and any pending
    // interrupt, for the caller to fill with the instruction about to run.
    // Inline: it runs for every instruction while tracing.
    Entry  &  PushNext()
    {
        Entry  & e = m_entries[m_head];



        e.cycles          = GetNow();
        e.op3             = 0;
        e.processor       = DebugProcessor::M6502;
        e.m6502.hasAccess = false;
        e.m6502.intr      = m_pendingIntr;
        e.m6502.dispatch  = kIntrNone;

        m_pendingIntr = kIntrNone;

        Advance();
        return e;
    }

    // Adds the instruction a Z80 is about to run. A pending interrupt is the
    // 6502's, so it stays pending until PushNext.
    void      PushZ80      (IZ80DebugInfo & z80);

    // Sets the newest entry's last bus access. pc is the address of the
    // next instruction. A Z80 entry has no access.
    void      RecordAccess (Word address, Byte data, bool isWrite, Word pc);

    // The entries the ring has, oldest first. GetPcs and GetSteps have only
    // the 6502's instructions.
    size_t    GetSize     () const;
    bool      TryGetEntry (size_t index, Entry & entry) const;
    void      GetPcs      (std::vector<Word> & outPcs) const;
    void      GetSteps    (std::vector<CpuTraceStep> & outSteps) const;

    // Writes the ring to a text file, oldest first. onProgress (may be
    // empty) is called periodically with (entriesWritten, totalEntries) so a
    // UI can show progress; CassoCore stays UI-free. preamble is written
    // under the title line as given.
    HRESULT   DumpToFile (const std::wstring                              & path,
                          const std::string                               & preamble,
                          const std::function<void (uint64_t, uint64_t)>  & onProgress) const;

private:
    const char  * GetName       (Byte opcode) const;
    std::string   FormatZ80Line (uint64_t number, const Entry & entry) const;

    // The cycle count for a new entry.
    uint64_t      GetNow        () const { return ((m_cycles != nullptr) ? *m_cycles : 0) + ((m_cycleBase != nullptr) ? *m_cycleBase : 0); }

    // Moves past the slot just filled. A compare rather than %: a 64-bit
    // divide was the costliest part.
    void          Advance       ()
    {
        m_head++;

        if (m_head == m_capacity)
        {
            m_head = 0;
        }

        m_count++;
    }

    CpuFetchObservers      & m_observers;
    const Microcode        * m_instructionSet = nullptr;
    std::vector<Entry>       m_entries;                     // sized by Enable
    std::vector<Gap>         m_gaps;
    size_t                   m_capacity       = 0;
    size_t                   m_head           = 0;          // next slot to write
    uint64_t                 m_count          = 0;          // total entries pushed
    bool                     m_isEnabled      = false;
    Byte                     m_pendingIntr    = kIntrNone;
    JamLog                 * m_jams           = nullptr;
    const uint64_t         * m_cycles         = nullptr;
    const uint64_t         * m_cycleBase      = nullptr;    // added to m_cycles, so a trace counts on history's clock
    const ITraceBankSource * m_bankSource     = nullptr;
};
