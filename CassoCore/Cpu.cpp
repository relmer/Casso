#include "Pch.h"

#include "Cpu.h"
#include "CpuOperations.h"
#include "Group00.h"
#include "Group01.h"
#include "Group10.h"
#include "GroupMisc.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cpu
//
////////////////////////////////////////////////////////////////////////////////

Cpu::Cpu()
{
    InitializeInstructionSet();

#ifdef _DEBUG
    // Preserve the always-on illegal-opcode look-back in Debug builds even
    // when --trace is not passed. The --trace switch re-enables with a far
    // larger ring at runtime.
    EnableTrace (kTraceDefaultLookback);
#endif
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::Reset()
{
    status.status          = 0;
    status.flags.alwaysOne = 1;

    A  = 0;
    X  = 0;
    Y  = 0;
    SP = 0xFF;
    PC = 0;

    m_isJammed         = false;
    m_isIrqMaskLatched  = false;
    m_isIrqSampledEarly = false;

    std::fill (memory.begin(), memory.end(), Byte (0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  EnableTrace
//
//  Allocate (or free) the execution-trace ring. Capacity is in entries;
//  0 disables tracing and releases the buffer. Resets head/count.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::EnableTrace (size_t capacity)
{
    m_traceHead        = 0;
    m_traceCount       = 0;
    m_pendingTraceIntr = kTraceIntrNone;

    if (capacity == 0)
    {
        m_traceEnabled  = false;
        m_traceCapacity = 0;
        m_trace.clear();
        m_trace.shrink_to_fit();
        return;
    }

    m_traceCapacity = capacity;
    m_trace.assign (capacity, TraceEntry {});
    m_traceEnabled  = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PeekForTrace
//
//  Read one byte for the trace: the byte the CPU would fetch, without
//  disturbing anything.
//
//  It goes through the SAME read-page table the instruction fetch uses,
//  because memory[] is the wrong buffer the moment an MMU re-points a page.
//  On the //e and //c the MMU rebinds all of $0000-$BFFF from RAMRD / RAMWRT /
//  ALTZP / 80STORE, so a trace that read memory[] printed operands from main
//  RAM while the CPU executed from aux -- and a disassembly whose operands
//  belong to a different bank is worse than none, because it reads as fact.
//  This was visible in a //e trace of a stack-page disk loader, where a
//  branch that plainly jumped backwards printed a forward operand.
//
//  A null page is I/O ($C000-$CFFF) or unmapped space, and those fall back to
//  memory[] rather than the bus ON PURPOSE: a bus read of $C0xx toggles soft
//  switches. Recording the machine must never change it, so the trace accepts
//  a stale byte there instead of a side effect.
//
////////////////////////////////////////////////////////////////////////////////

Byte Cpu::PeekForTrace (Word address) const
{
    if (m_readPages != nullptr)
    {
        const Byte *  page = m_readPages[address >> 8];

        if (page != nullptr)
        {
            return page[address & 0xFF];
        }
    }

    return memory[address];
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePush
//
//  Snap the current pre-execution CPU state into the ring buffer.
//  Called at the top of StepOne so the entry captures the instruction
//  that is about to run -- the head-1 entry on dump is the faulting
//  instruction itself; head-2 is its predecessor; and so on.
//
//  `opcode` is the byte StepOne actually fetched via ReadByte (the
//  bus-routed value, which honors ROM/language-card/soft-switch
//  banking). It must NOT be re-read from the raw Cpu::memory[] array,
//  which only backs $00-$BF RAM and is stale for ROM/$Cxxx/$Dxxx-$FFFF
//  -- doing so makes the disassembly lie in exactly the banked regions
//  a fault trace most needs to be correct about. The operand bytes go
//  through PeekForTrace for the same reason.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::TracePush (Byte opcode)
{
    TraceEntry &  e = m_trace[m_traceHead];



    e.pc     = PC;
    e.opcode = opcode;
    e.op1    = PeekForTrace ((Word) (PC + 1));
    e.op2    = PeekForTrace ((Word) (PC + 2));
    e.a      = A;
    e.x      = X;
    e.y      = Y;
    e.sp     = SP;
    e.p      = status.status;

    // Move any pending interrupt-dispatch tag onto this entry: TracePush runs
    // for the handler's first instruction right after the vector was taken.
    e.intr             = m_pendingTraceIntr;
    m_pendingTraceIntr = kTraceIntrNone;

    // A compare rather than %: this runs for every instruction while tracing,
    // and a 64-bit divide was the costliest thing in it.
    m_traceHead++;

    if (m_traceHead == m_traceCapacity)
    {
        m_traceHead = 0;
    }

    m_traceCount++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTracePcs
//
//  The recorded instructions' addresses, oldest first.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::GetTracePcs (std::vector<Word> & outPcs) const
{
    size_t  total = (m_traceCount < (uint64_t) m_traceCapacity) ? (size_t) m_traceCount : m_traceCapacity;
    size_t  start = (m_traceCount > (uint64_t) m_traceCapacity) ? m_traceHead : 0;



    outPcs.clear();
    outPcs.reserve (total);

    for (size_t i = 0; i < total; i++)
    {
        outPcs.push_back (m_trace[(start + i) % m_traceCapacity].pc);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTraceSteps
//
//  The traced instructions, oldest first.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::GetTraceSteps (std::vector<CpuTraceStep> & outSteps) const
{
    size_t  total = (m_traceCount < (uint64_t) m_traceCapacity) ? (size_t) m_traceCount : m_traceCapacity;
    size_t  start = (m_traceCount > (uint64_t) m_traceCapacity) ? m_traceHead : 0;



    outSteps.clear();
    outSteps.reserve (total);

    for (size_t i = 0; i < total; i++)
    {
        const TraceEntry  & entry = m_trace[(start + i) % m_traceCapacity];

        outSteps.push_back ({ entry.pc, entry.opcode, entry.sp });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DumpInstructionTrace
//
//  Dumps the ring buffer newest-first via DEBUGMSG. Format mirrors
//  conventional 6502 disassemblers so the output is easy to skim:
//
//    [-N]  PC=$XXXX  op=$XX (NAME)   A=$XX X=$XX Y=$XX SP=$XX P=$XX
//
//  Pre-faces with a banner so the dump is easy to spot in DbgView.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::DumpInstructionTrace (Byte faultOpcode, Word faultPC) const
{
    size_t  i = 0;



    // Short newest-first look-back to stderr -- enough to see the
    // JMP/JSR/RTS chain that landed PC on the bad byte. The full ring
    // (which may be millions of entries under --trace) is written
    // separately by DumpTraceToFile, so cap this quick dump.
    static constexpr size_t  kMaxLookback = 256;

    size_t  total   = (m_traceCount < (uint64_t) m_traceCapacity) ? (size_t) m_traceCount
                                                                  : m_traceCapacity;

    if (total > kMaxLookback)
    {
        total = kMaxLookback;
    }

    DEBUGMSG (L"\n");
    DEBUGMSG (L"[Casso] === CPU illegal-opcode fault ===\n");
    DEBUGMSG (L"[Casso] Fault: opcode $%02X at PC=$%04X\n",
              faultOpcode, faultPC);
    DEBUGMSG (L"[Casso] Trace (newest-first, %zu entries):\n", total);

    for (i = 0; i < total; i++)
    {
        // head currently points one PAST the most recent push, so the
        // newest entry is (head - 1) mod size. Step backward from there.
        const TraceEntry &  e        = m_trace[(m_traceHead + m_traceCapacity - 1 - i) % m_traceCapacity];
        const char *        opName   = instructionSet[e.opcode].instructionName != nullptr
                                       ? instructionSet[e.opcode].instructionName
                                       : "???";

        DEBUGMSG (L"[Casso] [-%03zu] PC=$%04X  op=$%02X (%hs)  "
                  L"A=$%02X X=$%02X Y=$%02X SP=$%02X P=$%02X\n",
                  i, (unsigned) e.pc, (unsigned) e.opcode, opName,
                  (unsigned) e.a, (unsigned) e.x, (unsigned) e.y,
                  (unsigned) e.sp, (unsigned) e.p);
    }

    DEBUGMSG (L"[Casso] === end trace ===\n");
}





////////////////////////////////////////////////////////////////////////////////
//
//  DumpTraceToFile
//
//  Write the recorded ring to `path` as text, oldest-first (chronological).
//  One instruction per line:
//
//    00000001  PC=$XXXX  op=$XX OPS=$XX $XX (NAME)  A=$XX X=$XX Y=$XX SP=$XX P=$XX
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

HRESULT Cpu::DumpTraceToFile (const std::wstring & path,
                              const std::string  & preamble,
                              const std::function<void (uint64_t, uint64_t)> & onProgress) const
{
    static constexpr uint64_t  kProgressStride = 100000;
    size_t                     start           = 0;
    bool                       isOpen          = false;
    bool                       wrote           = false;
    char                       line[160];



    HRESULT        hr    = S_OK;
    std::ofstream  out (path, std::ios::binary | std::ios::trunc);
    uint64_t       total = (m_traceCount < (uint64_t) m_traceCapacity) ? m_traceCount
                                                                       : (uint64_t) m_traceCapacity;

    isOpen = out.is_open();

    CBREx (isOpen,               E_INVALIDARG);
    CBREx (m_traceCapacity != 0, E_UNEXPECTED);

    {
        uint64_t  irqCount = 0;
        uint64_t  nmiCount = 0;

        // When the ring has wrapped, the oldest surviving entry sits at the
        // current head; otherwise it starts at index 0.
        start = (m_traceCount > (uint64_t) m_traceCapacity) ? m_traceHead : 0;

        out << "Casso CPU execution trace -- " << total << " instructions (oldest first)\n";
        out << preamble;

        // Pre-scan for the interrupt-rate summary. An interrupt storm (stuck
        // IRQ line, unacknowledged source, an ISR that never returns) is
        // otherwise invisible in a flat instruction trace, so surface the rate
        // up top. Cheap -- one pass reading a single byte per entry, dwarfed by
        // the write below.

        for (uint64_t i = 0; i < total; i++)
        {
            Byte  kind = m_trace[(start + (size_t) i) % m_traceCapacity].intr;

            if      (kind == kTraceIntrIrq) { ++irqCount; }
            else if (kind == kTraceIntrNmi) { ++nmiCount; }
        }

        {
            char  hdr[128];
            int   hn = (irqCount > 0)
                     ? std::snprintf (hdr, sizeof (hdr),
                           "interrupts: %llu IRQ, %llu NMI  (1 IRQ per %llu instrs, ~%.1f/frame)\n",
                           (unsigned long long) irqCount, (unsigned long long) nmiCount,
                           (unsigned long long) (total / irqCount),
                           (double) irqCount * 17030.0 / ((double) total * 3.0))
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
            size_t              index = (start + (size_t) i) % m_traceCapacity;
            const TraceEntry &  e     = m_trace[index];
            const char *        name  = instructionSet[e.opcode].instructionName != nullptr
                                        ? instructionSet[e.opcode].instructionName
                                        : "???";
            const char *        mark  = (e.intr == kTraceIntrIrq) ? "  [IRQ]"
                                      : (e.intr == kTraceIntrNmi) ? "  [NMI]"
                                      :                             "";

            int  n = std::snprintf (line, sizeof (line),
                                    "%08llu  PC=$%04X  op=$%02X OPS=$%02X $%02X (%s)  "
                                    "A=$%02X X=$%02X Y=$%02X SP=$%02X P=$%02X%s\n",
                                    (unsigned long long) i,
                                    (unsigned) e.pc, (unsigned) e.opcode,
                                    (unsigned) e.op1, (unsigned) e.op2, name,
                                    (unsigned) e.a, (unsigned) e.x, (unsigned) e.y,
                                    (unsigned) e.sp, (unsigned) e.p, mark);
            if (n > 0)
            {
                out.write (line, n);
            }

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





////////////////////////////////////////////////////////////////////////////////
//
//  StepOne
//
//  Executes one instruction and leaves its exact cycle cost in m_lastCycles,
//  which the host loop reads to keep emulated time honest. Timing is why this
//  is more than fetch-decode-execute: two penalties are not in the table.
//
//  Page-crossing (+1) is added by IndexAddress, before the first access at the
//  effective address, so the cost is final by the time that access needs its
//  cycle.
//
//  Branch penalties (+1 taken, +1 more crossing a page) are added by the branch
//  operations, because no other code has the outcome of the branch:
//  this used to infer it from PC having moved, and a taken branch with a zero
//  displacement moves PC nowhere.
//
//  An NMOS JAM opcode stops the CPU, as it does on a real 6502: PC stays at
//  the JAM and every later step uses kJammedStepCycles until a reset clears
//  m_isJammed. The trace is written once, when the CPU jams.
//
//  An opcode with no table entry that is not a JAM runs as a 2-cycle NOP. The
//  NMOS and 65C02 tables have an entry for every other opcode.
//
////////////////////////////////////////////////////////////////////////////////
void Cpu::StepOne()
{

    Byte               opcode      = ReadByte (PC, kOpcodeCycle);
    const Microcode  & microcode   = instructionSet[opcode];
    OperandInfo        operandInfo = { 0 };



    if (m_isJammed)
    {
        m_lastCycles = kJammedStepCycles;
        return;
    }

    if (m_traceEnabled)
    {
        TracePush (opcode);
    }

    if (!microcode.isLegal && IsJamOpcode (opcode))
    {
        DEBUGMSG (L"JAM opcode $%02X at PC=$%04X; the CPU is halted until a reset\n", opcode, PC);

        if (m_traceEnabled)
        {
            DumpInstructionTrace (opcode, PC);
        }

        m_isJammed   = true;
        m_lastCycles = kJammedStepCycles;

        return;
    }

    if (!microcode.isLegal)
    {
        m_lastCycles = 2;
        ++PC;

        return;
    }

    m_lastCycles        = microcode.baseCycles;
    m_isIrqSampledEarly = false;

    FetchOperand (microcode, operandInfo);
    ++PC;

    ExecuteInstruction (microcode, operandInfo);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsJamOpcode
//
//  The twelve NMOS opcodes that halt the CPU: $x2 for every high nibble but
//  8, A, C and E, whose $x2 slots are 2-byte NOPs.
//
////////////////////////////////////////////////////////////////////////////////

bool Cpu::IsJamOpcode (Byte opcode)
{
    constexpr Byte  kLowNibbleMask = 0x0F;
    constexpr Byte  kJamLowNibble  = 0x02;
    constexpr Byte  kNopColumnMask = 0x90;
    constexpr Byte  kNopColumn     = 0x80;



    return (opcode & kLowNibbleMask) == kJamLowNibble && (opcode & kNopColumnMask) != kNopColumn;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintSingleStepInfo
//
//  One trace line per instruction: registers, flags, address, opcode bytes and
//  disassembly, in fixed columns so a run diffs cleanly against a reference
//  trace -- which is how this gets used.
//
//  The flags[][] pair is a lookup rather than seven conditionals: index 0 is
//  all dots, index 1 the letters, so a bool selects the row and the flag's
//  position selects the column. A clear flag shows '.' in the same column its
//  letter would occupy, keeping the field a constant width.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::PrintSingleStepInfo (Word initialPC, Byte opcode, const OperandInfo & operandInfo)
{
    static constexpr char flags[][8] =
    {
        ".......",
        "CZIDBVN"
    };



    // Print the registers and the opcode byte
    std::printf ("SP: %02x  A: %04X  X: %04X  Y: %04X  %c%c%c%c%c%c%c    [%04X] %02X ",
                 SP,
                 A,
                 X,
                 Y,
                 flags[status.flags.carry][0],
                 flags[status.flags.zero][1],
                 flags[status.flags.interruptDisable][2],
                 flags[status.flags.decimal][3],
                 flags[status.flags.brk][4],
                 flags[status.flags.overflow][5],
                 flags[status.flags.negative][6],
                 initialPC,
                 opcode);

    PrintOperandBytes (initialPC, opcode);

    std::printf ("%s ", instructionSet[opcode].instructionName);

    PrintOperandAndComment (opcode, operandInfo);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintOperandBytes
//
//  The raw operand bytes of an instruction, blank-padded to a fixed width so
//  the disassembly after them stays in column no matter how many bytes the
//  addressing mode has.
//
//  Grouped by SIZE rather than listed per mode: every mode taking one operand
//  byte prints the same way, so the cases fall through to three bodies --
//  none, one byte, two bytes.
//
//  Reads go through ReadByte at PC+1 / PC+2 rather than through operandInfo,
//  so this shows what is actually in memory, including for an instruction
//  whose operand was never decoded.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::PrintOperandBytes (Word initialPC, Byte opcode)
{
    switch (instructionSet[opcode].globalAddressingMode)
    {
        case GlobalAddressingMode::Accumulator:
        case GlobalAddressingMode::SingleByteNoOperand:
            std::printf ("             ");
            break;

        case GlobalAddressingMode::Immediate:
        case GlobalAddressingMode::ZeroPage:
        case GlobalAddressingMode::ZeroPageIndirectY:
        case GlobalAddressingMode::ZeroPageXIndirect:
        case GlobalAddressingMode::ZeroPageX:
        case GlobalAddressingMode::ZeroPageY:
            std::printf ("%02X           ", ReadByte (static_cast<Word> (initialPC + 1), kOperandCycle));
            break;

        case GlobalAddressingMode::Absolute:
        case GlobalAddressingMode::AbsoluteX:
        case GlobalAddressingMode::AbsoluteY:
        case GlobalAddressingMode::JumpAbsolute:
        case GlobalAddressingMode::JumpIndirect:
        case GlobalAddressingMode::Relative:
            std::printf ("%02X %02X        ", ReadByte (static_cast<Word> (initialPC + 1), kOperandCycle), ReadByte (static_cast<Word> (initialPC + 2), kOperandCycle + 1));
            break;

        default:
            ASSERT (false);
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrintOperandAndComment
//
//  Disassembly half of the single-step debug trace: renders the operand in the
//  syntax its addressing mode would be written in, plus the value actually
//  fetched.
//
//  The resolved value is the point -- `$1234,X ; $07` shows both what the
//  source said and what it came to at run time, which is the thing a stepping
//  session needs and static disassembly cannot give.
//
//  Illegal opcodes print nothing: their operand bytes were never decoded, so
//  any rendering would be invented.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::PrintOperandAndComment (Byte opcode, const OperandInfo & operandInfo)
{
    if (!instructionSet[opcode].isLegal)
    {
        return;
    }

    // print the operand and comment if applicable
    switch (instructionSet[opcode].globalAddressingMode)
    {
        case GlobalAddressingMode::Absolute:
            printf ("$%04X   ; $%02X", operandInfo.location, operandInfo.operand);
            break;

        case GlobalAddressingMode::AbsoluteX:
            printf ("$%04X,X ; $%02X", operandInfo.location, operandInfo.operand);
            break;

        case GlobalAddressingMode::AbsoluteY:
            printf ("$%04X,Y ; $%02X", operandInfo.location, operandInfo.operand);
            break;

        case GlobalAddressingMode::Immediate:
            printf ("#$%02X", operandInfo.operand);
            break;

        case GlobalAddressingMode::JumpAbsolute:
            printf ("$%04X", operandInfo.location);
            break;

        case GlobalAddressingMode::JumpIndirect:
            printf ("($%04X) ; $%04X", operandInfo.location, operandInfo.operand);
            break;

        case GlobalAddressingMode::Relative:
            printf ("$%02X     ; $%04X", operandInfo.location, operandInfo.operand);
            break;

        case GlobalAddressingMode::ZeroPage:
            printf ("$%02X     ; $%02X", operandInfo.location, operandInfo.operand);
            break;

        case GlobalAddressingMode::ZeroPageXIndirect:
            printf ("($%02X,X) ; ($%04X) = $%02X", operandInfo.location, operandInfo.effectiveAddress, operandInfo.operand);
            break;

        case GlobalAddressingMode::ZeroPageIndirectY:
            printf ("($%02X),Y ; ($%04X) = $%02X", operandInfo.location, operandInfo.effectiveAddress, operandInfo.operand);
            break;

        case GlobalAddressingMode::ZeroPageX:
            printf ("$%02X,X   ; $%02X", operandInfo.location, operandInfo.operand);
            break;

        case GlobalAddressingMode::ZeroPageY:
            printf ("$%02X,Y   ; $%02X", operandInfo.location, operandInfo.operand);
            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTargetAccess
//
//  What an instruction does at its effective address. A store only writes it,
//  so a read there would be an extra access to an I/O location. The //c's
//  ROM-bank flip-flop at $C028 toggles on any access, and the Uthernet II's
//  data register advances its address pointer on a read; a read before the
//  store's write switches the bank back, or puts the byte at the next address.
//
////////////////////////////////////////////////////////////////////////////////

Microcode::TargetAccess Cpu::GetTargetAccess (const Microcode & microcode)
{
    Microcode::TargetAccess  access = Microcode::TargetAccess::NoAccess;



    switch (microcode.operation)
    {
    case Microcode::Store:
    case Microcode::StoreZero:
    case Microcode::StoreAccumulatorAndX:
    case Microcode::StoreAXAndHighByte:
    case Microcode::StoreXAndHighByte:
    case Microcode::StoreYAndHighByte:
    case Microcode::SetSpAndStore:
        access = Microcode::TargetAccess::Write;
        break;

    case Microcode::ShiftLeft:
    case Microcode::ShiftRight:
    case Microcode::RotateLeft:
    case Microcode::RotateRight:
    case Microcode::Increment:
    case Microcode::Decrement:
    case Microcode::DecrementAndCompare:
    case Microcode::ShiftLeftAndOr:
    case Microcode::RotateLeftAndAnd:
    case Microcode::ShiftRightAndXor:
    case Microcode::RotateRightAndAdd:
    case Microcode::IncrementAndSubtract:
    case Microcode::TestAndSetBits:
    case Microcode::TestAndResetBits:
    case Microcode::ResetMemoryBit:
    case Microcode::SetMemoryBit:
        access = Microcode::TargetAccess::ReadModifyWrite;
        break;

    default:
        access = Microcode::TargetAccess::Read;
        break;
    }

    switch (microcode.globalAddressingMode)
    {
    case GlobalAddressingMode::Absolute:
    case GlobalAddressingMode::AbsoluteX:
    case GlobalAddressingMode::AbsoluteY:
    case GlobalAddressingMode::ZeroPage:
    case GlobalAddressingMode::ZeroPageX:
    case GlobalAddressingMode::ZeroPageY:
    case GlobalAddressingMode::ZeroPageXIndirect:
    case GlobalAddressingMode::ZeroPageIndirectY:
    case GlobalAddressingMode::ZeroPageIndirect:
        break;

    default:
        access = Microcode::TargetAccess::NoAccess;
        break;
    }

    return access;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTargetAccess
//
//  Computes Microcode::targetAccess for the whole table. Call it after the last
//  change to the table's operations and addressing modes.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::SetTargetAccess()
{
    for (Microcode & microcode : instructionSet)
    {
        microcode.targetAccess = GetTargetAccess (microcode);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperand
//
//  Resolves the addressing mode into operandInfo -- the effective address, and
//  the operand value where the mode implies one -- leaving PC on the LAST byte
//  of the instruction. StepOne's trailing ++PC is what finally advances past
//  it, so the two must be read together: the fetch helpers deliberately stop
//  one short.
//
//  A mode with no operand bytes skips the whole block, PC never moves here,
//  and that same trailing increment lands on the next instruction.
//
//  The default arm asserts rather than falling through quietly: an addressing
//  mode with no fetch would leave operandInfo zeroed, so the instruction would
//  execute against address $0000 instead of failing visibly.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperand (const Microcode & microcode, OperandInfo & operandInfo)
{
    // An illegal opcode has no operand to fetch, and the two implied modes
    // encode their operand in the opcode itself. Both leave PC on the opcode
    // byte -- only a real operand advances it.
    bool  hasOperand = microcode.isLegal
                       && microcode.globalAddressingMode != GlobalAddressingMode::SingleByteNoOperand
                       && microcode.globalAddressingMode != GlobalAddressingMode::Accumulator;



    operandInfo.location         = 0;
    operandInfo.effectiveAddress = 0;
    operandInfo.operand          = 0;

    if (hasOperand)
    {
        // Advance the program counter to the operand byte
        ++PC;

        switch (microcode.globalAddressingMode)
        {
        case GlobalAddressingMode::Absolute:          FetchOperandAbsolute          (operandInfo);               break;
        case GlobalAddressingMode::AbsoluteX:         FetchOperandAbsoluteX         (microcode, operandInfo);    break;
        case GlobalAddressingMode::AbsoluteY:         FetchOperandAbsoluteY         (microcode, operandInfo);    break;
        case GlobalAddressingMode::Immediate:         FetchOperandImmediate         (operandInfo);               break;
        case GlobalAddressingMode::JumpAbsolute:      FetchOperandJumpAbsolute      (microcode, operandInfo);    break;
        case GlobalAddressingMode::JumpIndirect:      FetchOperandJumpIndirect      (operandInfo);               break;
        case GlobalAddressingMode::Relative:          FetchOperandRelative          (operandInfo);               break;
        case GlobalAddressingMode::ZeroPage:          FetchOperandZeroPage          (operandInfo);               break;
        case GlobalAddressingMode::ZeroPageX:         FetchOperandZeroPageX         (operandInfo);               break;
        case GlobalAddressingMode::ZeroPageY:         FetchOperandZeroPageY         (operandInfo);               break;
        case GlobalAddressingMode::ZeroPageXIndirect: FetchOperandZeroPageXIndirect (operandInfo);               break;
        case GlobalAddressingMode::ZeroPageIndirectY: FetchOperandZeroPageIndirectY (microcode, operandInfo);    break;
        case GlobalAddressingMode::ZeroPageIndirect:  FetchOperandZeroPageIndirect  (operandInfo);               break;
        case GlobalAddressingMode::AbsoluteXIndirect: FetchOperandAbsoluteXIndirect (operandInfo);               break;
        case GlobalAddressingMode::ZeroPageRelative:  FetchOperandZeroPageRelative  (operandInfo);               break;
        case GlobalAddressingMode::JumpIndirectCmos:  FetchOperandJumpIndirectCmos  (operandInfo);               break;

        default:
            std::printf ("Unhandled addressing mode %d\n", microcode.instruction.asBits.addressingMode);
            ASSERT (false);
            break;
        }

        if (microcode.targetAccess == Microcode::TargetAccess::Read)
        {
            operandInfo.operand = ReadByte (operandInfo.effectiveAddress, GetLastCycle());
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandZeroPageXIndirect
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperandZeroPageXIndirect (Cpu::OperandInfo & operandInfo)
{
    Byte zpBase = ReadByte (PC, kOperandCycle);
    Byte zpAddr = (zpBase + X) & 0xFF;



    // Zero page word read wraps within zero page
    operandInfo.location         = zpBase;
    operandInfo.effectiveAddress = ReadByte (zpAddr, kIndexedPointerCycle) | (ReadByte ((zpAddr + 1) & 0xFF, kIndexedPointerCycle + 1) << 8);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandZeroPage
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperandZeroPage (Cpu::OperandInfo & operandInfo)
{
    operandInfo.location         = ReadByte (PC, kOperandCycle);
    operandInfo.effectiveAddress = operandInfo.location;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandImmediate
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperandImmediate (Cpu::OperandInfo & operandInfo)
{
    operandInfo.location = ReadByte (PC, kOperandCycle);
    operandInfo.operand  = operandInfo.location;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandJumpAbsolute
//
//  JSR reads its high byte after the push, in CpuOperations::JumpSubroutine, so
//  only the low byte is read here.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperandJumpAbsolute (const Microcode & microcode, Cpu::OperandInfo & operandInfo)
{
    if (microcode.operation == Microcode::JumpSubroutine)
    {
        operandInfo.location = ReadByte (PC++, kOperandCycle);
    }
    else
    {
        operandInfo.location = ReadWord (PC++, kOperandCycle);
    }

    operandInfo.effectiveAddress = operandInfo.location;
    operandInfo.operand          = operandInfo.location;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandJumpIndirect
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperandJumpIndirect (Cpu::OperandInfo & operandInfo)
{
    Word  lo = 0;
    Word  hi = 0;



    operandInfo.location = ReadWord (PC++, kOperandCycle);

    // NMOS 6502 bug: JMP indirect wraps within the page.
    // If the pointer is at $xxFF, the high byte is read from $xx00.
    lo = ReadByte (operandInfo.location, kIndexedPointerCycle);
    hi = ReadByte ((operandInfo.location & 0xFF00) | ((operandInfo.location + 1) & 0x00FF), kIndexedPointerCycle + 1);

    operandInfo.effectiveAddress = lo | (hi << 8);
    operandInfo.operand          = operandInfo.effectiveAddress;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandJumpIndirectCmos
//
//  65C02 JMP (indirect). Reads the high byte from the next address, fixing the
//  NMOS $xxFF page-boundary bug. The added cycle reads the address the NMOS part
//  takes the high byte from.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperandJumpIndirectCmos (Cpu::OperandInfo & operandInfo)
{
    Word  lo = 0;
    Word  hi = 0;



    operandInfo.location = ReadWord (PC++, kOperandCycle);

    lo = ReadByte (operandInfo.location, kIndexedPointerCycle);
    ReadUnused ((operandInfo.location & 0xFF00) | ((operandInfo.location + 1) & 0x00FF), kIndexedPointerCycle + 1);
    hi = ReadByte (static_cast<Word> (operandInfo.location + 1), kIndexedPointerCycle + 2);

    operandInfo.effectiveAddress = lo | (hi << 8);
    operandInfo.operand          = operandInfo.effectiveAddress;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandZeroPageIndirect
//
//  65C02 (zp) mode: the effective address is the 16-bit pointer stored at the
//  zero-page location, wrapping within zero page.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperandZeroPageIndirect (Cpu::OperandInfo & operandInfo)
{
    Byte zpAddr = ReadByte (PC, kOperandCycle);



    operandInfo.location         = zpAddr;
    operandInfo.effectiveAddress = ReadByte (zpAddr, kZpPointerCycle) | (ReadByte ((zpAddr + 1) & 0xFF, kZpPointerCycle + 1) << 8);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandAbsoluteXIndirect
//
//  65C02 JMP (abs,X): read the 16-bit vector at (absolute base + X).
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperandAbsoluteXIndirect (Cpu::OperandInfo & operandInfo)
{
    Word  ptr = 0;



    Word base = ReadWord (PC++, kOperandCycle);
    ptr = static_cast<Word> (base + X);

    operandInfo.location         = base;
    operandInfo.effectiveAddress = ReadWord (ptr, kCmosPointerCycle);
    operandInfo.operand          = operandInfo.effectiveAddress;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandZeroPageRelative
//
//  65C02 BBRx/BBSx: a zero-page byte to test followed by a signed branch
//  displacement. operand carries the tested byte; effectiveAddress the target.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperandZeroPageRelative (Cpu::OperandInfo & operandInfo)
{
    Byte  zpAddr = ReadByte (PC++, kOperandCycle);
    Byte  rel    = 0;



    operandInfo.location = zpAddr;
    operandInfo.operand  = ReadByte (zpAddr, kBitBranchTestCycle);

    rel = ReadByte (PC, kBitBranchOffsetCycle);

    operandInfo.effectiveAddress = static_cast<Word> ((PC + 1) + (SByte) rel);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandRelative
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperandRelative (Cpu::OperandInfo & operandInfo)
{
    operandInfo.location         = ReadByte (PC, kOperandCycle);
    operandInfo.effectiveAddress = (PC + 1) + (SByte) operandInfo.location;
    operandInfo.operand          = operandInfo.effectiveAddress;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandAbsolute
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperandAbsolute (Cpu::OperandInfo & operandInfo)
{
    operandInfo.location         = ReadWord (PC++, kOperandCycle);
    operandInfo.effectiveAddress = operandInfo.location;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IndexAddress
//
//  Adds an index to a 16-bit base address, for abs,X, abs,Y and (zp),Y.
//
//  The CPU adds the index to the low byte first and corrects the high byte on
//  the next cycle. A read that doesn't cross a page doesn't need that cycle. A
//  store or a read-modify-write always spends it, because it can't write until
//  the address is known to be right, so for those it is part of baseCycles. The
//  65C02's abs,X shifts and rotates are the exception; see
//  Microcode::crossingAPageCostsACycle.
//
//  On that cycle the NMOS 6502 reads the address with the high byte not yet
//  corrected. Without a page crossing that is the effective address, so
//  STA (zp),Y reads a device's register on the cycle before it writes it.
//
//  Across a page boundary, the 65C02 reads the last instruction byte again
//  instead, and its read-modify-write is two reads and one write. Both are in
//  Table 7-1 of the WDC W65C02S datasheet, which has no entry for an indexed
//  store that stays in its page. In abs,X and abs,Y, that store reads the
//  effective address as the NMOS part does. The sources are:
//    - Jim Sather, Understanding the Apple IIe, page 4-27 and row 22 of Table
//      4.3: STA abs,X without a page crossing has an ignored read of the target
//      before the write. The NMOS cycles are in Appendix A of the MOS MCS6500
//      Hardware Manual.
//    - Test 1 for the SSI-263 in mb-audit, on a real enhanced //e. It requires
//      the read for the stores, $99, $9D and $9E.
//
//  For INC abs,X and DEC abs,X, $FE and $DE, the 65C02's read of the target on
//  this cycle is INFERRED. No hardware source was found. It is what the NMOS
//  part does and what the 65C02's stores do in the same addressing mode, and
//  Clock Signal has it. The Harte 65C02 vectors, which come from an emulator,
//  have an instruction byte there, and also for the stores.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::IndexAddress (const Microcode & microcode, Cpu::OperandInfo & operandInfo, Word base, Byte index)
{
    static constexpr Word  kPageMask         = 0xFF00;
    static constexpr Word  kOffsetMask       = 0x00FF;
    static constexpr Byte  kCyclesToWrite    = 1;     // the index cycle is this far ahead of the last one
    static constexpr Byte  kCyclesToRmwWrite = 3;
    Word                   address           = static_cast<Word> (base + index);
    bool                   isCrossed         = ((base ^ address) & kPageMask) != 0;
    bool                   isRead            = microcode.targetAccess == Microcode::TargetAccess::Read;
    bool                   isCostFixed       = !isRead && !microcode.crossingAPageCostsACycle;
    bool                   isUnusedRead      = isCrossed || isCostFixed;
    Byte                   cyclesToLast      = kCyclesToWrite;



    operandInfo.effectiveAddress = address;

    if (isCrossed && !isCostFixed)
    {
        m_lastCycles++;
    }

    if (m_isCmos)
    {
        isUnusedRead = isCostFixed && !isCrossed && microcode.globalAddressingMode != GlobalAddressingMode::ZeroPageIndirectY;
    }

    if (isUnusedRead)
    {
        if (microcode.targetAccess == Microcode::TargetAccess::ReadModifyWrite)
        {
            cyclesToLast = kCyclesToRmwWrite;
        }

        ReadUnused (static_cast<Word> ((base & kPageMask) | (address & kOffsetMask)),
                    static_cast<Byte> (GetLastCycle() - cyclesToLast));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandZeroPageIndirectY
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperandZeroPageIndirectY (const Microcode & microcode, Cpu::OperandInfo & operandInfo)
{
    Byte zpAddr = ReadByte (PC, kOperandCycle);
    Word base   = 0;



    // Zero page word read wraps within zero page
    base                 = ReadByte (zpAddr, kZpPointerCycle) | (ReadByte ((zpAddr + 1) & 0xFF, kZpPointerCycle + 1) << 8);
    operandInfo.location = zpAddr;

    IndexAddress (microcode, operandInfo, base, Y);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandZeroPageX
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperandZeroPageX (Cpu::OperandInfo & operandInfo)
{
    operandInfo.location         = ReadByte (PC, kOperandCycle);
    operandInfo.effectiveAddress = (operandInfo.location + X) & 0xFF;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandZeroPageY
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperandZeroPageY (Cpu::OperandInfo & operandInfo)
{
    operandInfo.location         = ReadByte (PC, kOperandCycle);
    operandInfo.effectiveAddress = (operandInfo.location + Y) & 0xFF;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandAbsoluteY
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperandAbsoluteY (const Microcode & microcode, Cpu::OperandInfo & operandInfo)
{
    operandInfo.location = ReadWord (PC++, kOperandCycle);

    IndexAddress (microcode, operandInfo, operandInfo.location, Y);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandAbsoluteX
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperandAbsoluteX (const Microcode & microcode, Cpu::OperandInfo & operandInfo)
{
    operandInfo.location = ReadWord (PC++, kOperandCycle);

    IndexAddress (microcode, operandInfo, operandInfo.location, X);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteInstruction
//
//  Dispatches an already-decoded instruction to its CpuOperations handler.
//  Pure routing: addressing has been resolved into operandInfo and the cycle
//  count settled by the caller, so nothing here reads memory or touches PC
//  except through the operations themselves.
//
//  Accumulator mode is turned into a POINTER rather than a flag, which is what
//  lets the shift and rotate operations take one code path for `ASL A` and
//  `ASL $1234` alike -- null means "operate on the effective address". Handing
//  them a mode to branch on would put the same test in six places.
//
//  Switching on operation rather than opcode is what collapses 256 opcodes to
//  this list: the addressing mode is already spent, so every LDA variant
//  arrives here as one Load.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::ExecuteInstruction (const Microcode & microcode, const OperandInfo & operandInfo)
{
    Byte * pAccumulator = nullptr;



    if (microcode.globalAddressingMode == GlobalAddressingMode::Accumulator)
    {
        pAccumulator = &A;
    }

    switch (microcode.operation)
    {
    case Microcode::AddWithCarry:         CpuOperations::AddWithCarry         (*this, (Byte) operandInfo.operand);                                   break;
    case Microcode::And:                  CpuOperations::And                  (*this, (Byte) operandInfo.operand);                                   break;
    case Microcode::BitTest:              CpuOperations::BitTest              (*this, (Byte) operandInfo.operand);                                   break;
    case Microcode::Branch:               CpuOperations::Branch               (*this, microcode.instruction, operandInfo.operand);                   break;
    case Microcode::Break:                CpuOperations::Break                (*this);                                                               break;
    case Microcode::Compare:              CpuOperations::Compare              (*this, *microcode.pSourceRegister, (Byte) operandInfo.operand);       break;
    case Microcode::Decrement:            CpuOperations::Decrement            (*this, microcode.pSourceRegister, operandInfo.effectiveAddress);      break;
    case Microcode::DecrementAndCompare:  CpuOperations::DecrementAndCompare  (*this, operandInfo.effectiveAddress);                                   break;
    case Microcode::Increment:            CpuOperations::Increment            (*this, microcode.pSourceRegister, operandInfo.effectiveAddress);        break;
    case Microcode::Jump:                 CpuOperations::Jump                 (*this, microcode.instruction, operandInfo.operand);                   break;
    case Microcode::JumpSubroutine:       CpuOperations::JumpSubroutine       (*this, operandInfo.operand);                                          break;
    case Microcode::Load:                 CpuOperations::Load                 (*this, *microcode.pDestinationRegister, (Byte) operandInfo.operand);  break;
    case Microcode::NoOperation:          CpuOperations::NoOperation          (*this);                                                               break;
    case Microcode::Or:                   CpuOperations::Or                   (*this, (Byte) operandInfo.operand);                                   break;
    case Microcode::Pull:                 CpuOperations::Pull                 (*this, microcode.pDestinationRegister);                               break;
    case Microcode::Push:                 CpuOperations::Push                 (*this, microcode.pSourceRegister);                                    break;
    case Microcode::ReturnFromInterrupt:  CpuOperations::ReturnFromInterrupt  (*this);                                                               break;
    case Microcode::ReturnFromSubroutine: CpuOperations::ReturnFromSubroutine (*this);                                                               break;
    case Microcode::RotateLeft:           CpuOperations::RotateLeft           (*this, pAccumulator, operandInfo.effectiveAddress);                   break;
    case Microcode::RotateRight:          CpuOperations::RotateRight          (*this, pAccumulator, operandInfo.effectiveAddress);                   break;
    case Microcode::SetFlag:              CpuOperations::SetFlag              (*this, microcode.instruction);                                        break;
    case Microcode::ShiftLeft:            CpuOperations::ShiftLeft            (*this, pAccumulator, operandInfo.effectiveAddress);                   break;
    case Microcode::ShiftRight:           CpuOperations::ShiftRight           (*this, pAccumulator, operandInfo.effectiveAddress);                   break;
    case Microcode::Store:                CpuOperations::Store                (*this, *microcode.pSourceRegister, operandInfo.effectiveAddress);     break;
    case Microcode::SubtractWithCarry:    CpuOperations::SubtractWithCarry    (*this, (Byte) operandInfo.operand);                                   break;
    case Microcode::Transfer:             CpuOperations::Transfer             (*this, microcode.pSourceRegister, microcode.pDestinationRegister);    break;
    case Microcode::Xor:                  CpuOperations::Xor                  (*this, (Byte) operandInfo.operand);                                   break;

    case Microcode::StoreAccumulatorAndX: CpuOperations::StoreAccumulatorAndX (*this, operandInfo.effectiveAddress);                                 break;
    case Microcode::LoadAccumulatorAndX:  CpuOperations::LoadAccumulatorAndX  (*this, (Byte) operandInfo.operand);                                   break;
    case Microcode::ShiftLeftAndOr:       CpuOperations::ShiftLeftAndOr       (*this, operandInfo.effectiveAddress);                                 break;
    case Microcode::RotateLeftAndAnd:     CpuOperations::RotateLeftAndAnd     (*this, operandInfo.effectiveAddress);                                 break;
    case Microcode::ShiftRightAndXor:     CpuOperations::ShiftRightAndXor     (*this, operandInfo.effectiveAddress);                                 break;
    case Microcode::RotateRightAndAdd:    CpuOperations::RotateRightAndAdd    (*this, operandInfo.effectiveAddress);                                 break;
    case Microcode::IncrementAndSubtract: CpuOperations::IncrementAndSubtract (*this, operandInfo.effectiveAddress);                                 break;

    case Microcode::AndToCarry:           CpuOperations::AndToCarry           (*this, (Byte) operandInfo.operand);                                     break;
    case Microcode::AndAndShiftRight:     CpuOperations::AndAndShiftRight     (*this, (Byte) operandInfo.operand);                                     break;
    case Microcode::AndAndRotateRight:    CpuOperations::AndAndRotateRight    (*this, (Byte) operandInfo.operand);                                     break;
    case Microcode::SubtractFromAAndX:    CpuOperations::SubtractFromAAndX    (*this, (Byte) operandInfo.operand);                                     break;
    case Microcode::AndWithStackPointer:  CpuOperations::AndWithStackPointer  (*this, (Byte) operandInfo.operand);                                     break;
    case Microcode::AndXWithUnstableA:    CpuOperations::AndXWithUnstableA    (*this, (Byte) operandInfo.operand);                                     break;
    case Microcode::LoadAXWithUnstableA:  CpuOperations::LoadAXWithUnstableA  (*this, (Byte) operandInfo.operand);                                     break;
    case Microcode::StoreAXAndHighByte:   CpuOperations::StoreAXAndHighByte   (*this, operandInfo.effectiveAddress);                                   break;
    case Microcode::StoreXAndHighByte:    CpuOperations::StoreXAndHighByte    (*this, operandInfo.effectiveAddress);                                   break;
    case Microcode::StoreYAndHighByte:    CpuOperations::StoreYAndHighByte    (*this, operandInfo.effectiveAddress);                                   break;
    case Microcode::SetSpAndStore:        CpuOperations::SetSpAndStore        (*this, operandInfo.effectiveAddress);                                   break;

    // 65C02 (CMOS) operations.
    case Microcode::StoreZero:            CpuOperations::StoreZero            (*this, operandInfo.effectiveAddress);                                 break;
    case Microcode::TestAndSetBits:       CpuOperations::TestAndSetBits       (*this, operandInfo.effectiveAddress);                                 break;
    case Microcode::TestAndResetBits:     CpuOperations::TestAndResetBits     (*this, operandInfo.effectiveAddress);                                 break;
    case Microcode::ResetMemoryBit:       CpuOperations::ResetMemoryBit       (*this, microcode.instruction, operandInfo.effectiveAddress);          break;
    case Microcode::SetMemoryBit:         CpuOperations::SetMemoryBit         (*this, microcode.instruction, operandInfo.effectiveAddress);          break;
    case Microcode::BitBranchReset:       CpuOperations::BitBranchReset       (*this, microcode.instruction, (Byte) operandInfo.operand, operandInfo.effectiveAddress);  break;
    case Microcode::BitBranchSet:         CpuOperations::BitBranchSet         (*this, microcode.instruction, (Byte) operandInfo.operand, operandInfo.effectiveAddress);  break;
    case Microcode::BranchAlways:         CpuOperations::BranchAlways         (*this, operandInfo.operand);                                          break;
    case Microcode::BitTestImmediate:     CpuOperations::BitTestImmediate     (*this, (Byte) operandInfo.operand);                                   break;
    case Microcode::AddWithCarryCmos:     CpuOperations::AddWithCarryCmos     (*this, microcode, (Byte) operandInfo.operand, operandInfo.effectiveAddress);         break;
    case Microcode::SubtractWithCarryCmos: CpuOperations::SubtractWithCarryCmos (*this, microcode, (Byte) operandInfo.operand, operandInfo.effectiveAddress);       break;
    case Microcode::BreakCmos:            CpuOperations::BreakCmos            (*this);                                                               break;

    default:
        std::printf ("Unimplemented instruction:  %s\n", microcode.instructionName);                                
        ASSERT (false);
        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PushByte
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::PushByte (Byte value, Byte cycle)
{
    WriteByte (stackAddress + SP--, value, cycle);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PushWord
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::PushWord (Word value, Byte cycle)
{
    PushByte (value >> 8, cycle);
    PushByte (value & 0xFF, static_cast<Byte> (cycle + 1));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PopByte
//
////////////////////////////////////////////////////////////////////////////////

Byte Cpu::PopByte (Byte cycle)
{
    return ReadByte (stackAddress + ++SP, cycle);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PopWord
//
////////////////////////////////////////////////////////////////////////////////

Word Cpu::PopWord (Byte cycle)
{
    Byte lo = PopByte (cycle);
    Byte hi = PopByte (static_cast<Byte> (cycle + 1));



    return lo | (hi << 8);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadForModify
//
//  The read of a read-modify-write instruction, which spends its last three
//  cycles at the effective address. The second one is while the new value is
//  computed: the NMOS 6502 writes the old value back, and the 65C02 reads the
//  address again. The caller writes the new value on the last cycle.
//
////////////////////////////////////////////////////////////////////////////////

Byte Cpu::ReadForModify (Word address)
{
    Byte  modifyCycle = static_cast<Byte> (GetLastCycle() - 1);
    Byte  readCycle   = static_cast<Byte> (modifyCycle - 1);
    Byte  value       = 0;



    if (m_isCmos)
    {
        ReadUnused (address, readCycle);
        value = ReadByte (address, modifyCycle);
    }
    else
    {
        value = ReadByte (address, readCycle);
        WriteUnused (address, value, modifyCycle);
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteByte
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::WriteByte (Word address, Byte value)
{
    memory[address] = value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteWord
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::WriteWord (Word address, Word value)
{
    WriteByte (address, static_cast<Byte> (value & 0xFF));
    WriteByte (static_cast<Word> (address + 1), static_cast<Byte> (value >> 8));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadByteSlow
//
//  Base (standalone) slow path: the built-in 64 KB memory[] array. A derived
//  strategy (MemoryBusCpu) overrides this to route I/O and unmapped accesses
//  through the emulator bus; RAM/ROM reads are served by the non-virtual
//  ReadByte fast path in the header and never reach here on that CPU.
//
////////////////////////////////////////////////////////////////////////////////

Byte Cpu::ReadByteSlow (Word address)
{
    return memory[address];
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadWord
//
//  Reads a word between instructions, such as the reset vector.
//
////////////////////////////////////////////////////////////////////////////////

Word Cpu::ReadWord (Word address)
{
    Byte lo = ReadByte (address, kOpcodeCycle);
    Byte hi = ReadByte (static_cast<Word> (address + 1), kOpcodeCycle);



    return static_cast<Word> (lo | (hi << 8));
}





////////////////////////////////////////////////////////////////////////////////
//
//  InitializeInstructionSet
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::InitializeInstructionSet()
{
    InitializeGroup00();
    InitializeGroup01();
    InitializeGroup10();
    InitializeMisc();
    InitializeUndocumented();
    SetTargetAccess();
}





////////////////////////////////////////////////////////////////////////////////
//
//  InitializeGroup00
//
//  Builds the group-00 opcodes -- the 6502's cc=00 column: branches, flag
//  ops, the index-register loads and compares, JMP, BIT.
//
//  Each row is a mnemonic plus a BITMASK of the addressing modes it supports,
//  and CreateInstruction expands that into one table entry per mode. The mask
//  is the encoding: the 6502 derives an opcode from (mnemonic, mode) bit
//  fields, so a row saying which modes are legal produces exactly the opcodes
//  the hardware has, and the gaps are the illegal ones.
//
//  Source and destination register pointers are what let one Microcode
//  operation serve several mnemonics -- Load with &Y is LDY, with &X is LDX --
//  instead of an operation per register.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::InitializeGroup00()
{
    using _00 = Group00;
    struct TableEntry
    {
        _00::Opcode            opcode;
        Byte                   addressingModeFlags;
        Microcode::Operation   operation;
        Byte                 * pSourceRegister;
        Byte                 * pDestinationRegister;
    };

    TableEntry table[] =
    {
        { _00::BIT,          _00::AMF_ZeroPage  | _00::AMF_Absolute,                      Microcode::BitTest, nullptr, nullptr },
        { _00::JMP,          _00::AMF_Absolute,                                           Microcode::Jump,    nullptr, nullptr },
        { _00::JMP_indirect, _00::AMF_Absolute,                                           Microcode::Jump,    nullptr, nullptr },
        { _00::STY,          _00::AMF_ZeroPage  | _00::AMF_Absolute | _00::AMF_ZeroPageX, Microcode::Store,   &Y,      nullptr },
        { _00::LDY,          _00::__AMF_AllModes,                                         Microcode::Load,    nullptr, &Y      },
        { _00::CPY,          _00::AMF_Immediate | _00::AMF_ZeroPage | _00::AMF_Absolute,  Microcode::Compare, &Y,      nullptr },
        { _00::CPX,          _00::AMF_Immediate | _00::AMF_ZeroPage | _00::AMF_Absolute,  Microcode::Compare, &X,      nullptr },
    };


    for (TableEntry entry : table)
    {
        CreateInstruction (_00::__AM_Count, _00::instructionName, entry.opcode, entry.addressingModeFlags, Microcode::Group00, entry.operation, entry.pSourceRegister, entry.pDestinationRegister);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InitializeGroup01
//
//  The cc=01 column: the eight accumulator ALU operations, which are the only
//  group where nearly every mnemonic supports the full addressing-mode set --
//  hence __AMF_AllModes on almost every row.
//
//  STA is the exception, masking OFF immediate: storing to a literal has no
//  meaning, and the hardware leaves that encoding to something else.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::InitializeGroup01()
{
    using _01 = Group01;
    struct TableEntry
    {
        _01::Opcode            opcode;
        Byte                   addressingModeFlags;
        Microcode::Operation   operation;
        Byte                 * pSourceRegister;
        Byte                 * pDestinationRegister;
    };

    TableEntry table[] =
    {
        { _01::ORA, _01::__AMF_AllModes,                         Microcode::Or,                nullptr, nullptr },
        { _01::AND, _01::__AMF_AllModes,                         Microcode::And,               nullptr, nullptr },
        { _01::EOR, _01::__AMF_AllModes,                         Microcode::Xor,               nullptr, nullptr },
        { _01::ADC, _01::__AMF_AllModes,                         Microcode::AddWithCarry,      nullptr, nullptr },
        { _01::STA, _01::__AMF_AllModes & ~(_01::AMF_Immediate), Microcode::Store,             &A,      nullptr },
        { _01::LDA, _01::__AMF_AllModes,                         Microcode::Load,              nullptr, &A      },
        { _01::CMP, _01::__AMF_AllModes,                         Microcode::Compare,           &A,      nullptr },
        { _01::SBC, _01::__AMF_AllModes,                         Microcode::SubtractWithCarry, nullptr, nullptr },
    };


    for (TableEntry entry : table)
    {
        CreateInstruction (_01::__AM_Count, _01::instructionName, entry.opcode, entry.addressingModeFlags, Microcode::Group01, entry.operation, entry.pSourceRegister, entry.pDestinationRegister);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InitializeGroup10
//
//  The cc=10 column: the read-modify-write shifts and rotates, plus the X
//  register's load/store and the memory increment/decrement.
//
//  Nearly every row masks OFF immediate, because these write their result
//  back -- there is nowhere to write to a literal. LDX is the exception (it
//  only reads) and instead masks off accumulator mode, since ASL A has meaning
//  but LDX A does not.
//
//  ASL / ROL / LSR / ROR carry &A as their source register, which is how
//  accumulator mode reaches the operation; CreateInstruction pairs that with
//  the mode flag to produce both the `ASL A` and `ASL addr` encodings.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::InitializeGroup10()
{
    using _10 = Group10;
    struct TableEntry
    {
        _10::Opcode            opcode;
        Byte                   addressingModeFlags;
        Microcode::Operation   operation;
        Byte                 * pSourceRegister;
        Byte                 * pDestinationRegister;
    };

    TableEntry table[] =
    {
        { _10::ASL, _10::__AMF_AllModes & ~(_10::AMF_Immediate),                     Microcode::ShiftLeft,   &A,      nullptr },
        { _10::ROL, _10::__AMF_AllModes & ~(_10::AMF_Immediate),                     Microcode::RotateLeft,  &A,      nullptr },
        { _10::LSR, _10::__AMF_AllModes & ~(_10::AMF_Immediate),                     Microcode::ShiftRight,  &A,      nullptr },
        { _10::ROR, _10::__AMF_AllModes & ~(_10::AMF_Immediate),                     Microcode::RotateRight, &A,      nullptr },
        { _10::STX, _10::AMF_ZeroPage | _10::AMF_Absolute | _10::AMF_ZeroPageX,                     Microcode::Store,       &X,      nullptr },
        { _10::LDX, _10::__AMF_AllModes & ~(_10::AMF_Accumulator),                                  Microcode::Load,        nullptr, &X      },
        { _10::DEC, _10::__AMF_AllModes & ~(_10::AMF_Immediate | _10::AMF_Accumulator),             Microcode::Decrement,   nullptr, nullptr },
        { _10::INC, _10::__AMF_AllModes & ~(_10::AMF_Immediate | _10::AMF_Accumulator),             Microcode::Increment,   nullptr, nullptr },
    };


    for (TableEntry entry : table)
    {
        CreateInstruction (_10::__AM_Count, _10::instructionName, entry.opcode, entry.addressingModeFlags, Microcode::Group10, entry.operation, entry.pSourceRegister, entry.pDestinationRegister);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InitializeMisc
//
//  Everything the cc-column encoding does not reach: branches, flag sets and
//  clears, stack pushes and pulls, the register transfers, BRK / RTI / RTS /
//  JSR / NOP.
//
//  These carry an EXPLICIT addressing mode and cycle count per row rather than
//  a mode bitmask, because each is a single fixed opcode with no family of
//  variants -- there is nothing for CreateInstruction to expand. Their cycle
//  counts are irregular for the same reason (JSR 6, RTI 6, PHA 3), so they are
//  stated rather than derived.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::InitializeMisc()
{
    struct TableEntry
    {
        GroupMisc::Opcode                      opcode;
        GlobalAddressingMode::AddressingMode   addressingMode;
        Microcode::Operation                   operation;
        Byte                                 * pSourceRegister;
        Byte                                 * pDestinationRegister;
        Byte                                   baseCycles;
    };

    TableEntry table[] =
    {
        { GroupMisc::BPL, GlobalAddressingMode::Relative,            Microcode::Branch,               nullptr,        nullptr,        2 },
        { GroupMisc::BMI, GlobalAddressingMode::Relative,            Microcode::Branch,               nullptr,        nullptr,        2 },
        { GroupMisc::BVC, GlobalAddressingMode::Relative,            Microcode::Branch,               nullptr,        nullptr,        2 },
        { GroupMisc::BVS, GlobalAddressingMode::Relative,            Microcode::Branch,               nullptr,        nullptr,        2 },
        { GroupMisc::BCC, GlobalAddressingMode::Relative,            Microcode::Branch,               nullptr,        nullptr,        2 },
        { GroupMisc::BCS, GlobalAddressingMode::Relative,            Microcode::Branch,               nullptr,        nullptr,        2 },
        { GroupMisc::BNE, GlobalAddressingMode::Relative,            Microcode::Branch,               nullptr,        nullptr,        2 },
        { GroupMisc::BEQ, GlobalAddressingMode::Relative,            Microcode::Branch,               nullptr,        nullptr,        2 },
        
        { GroupMisc::BRK, GlobalAddressingMode::SingleByteNoOperand, Microcode::Break,                nullptr,        nullptr,        7 },
        { GroupMisc::JSR, GlobalAddressingMode::JumpAbsolute,        Microcode::JumpSubroutine,       nullptr,        nullptr,        6 },
        { GroupMisc::RTI, GlobalAddressingMode::SingleByteNoOperand, Microcode::ReturnFromInterrupt,  nullptr,        nullptr,        6 },
        { GroupMisc::RTS, GlobalAddressingMode::SingleByteNoOperand, Microcode::ReturnFromSubroutine, nullptr,        nullptr,        6 },
         
        { GroupMisc::PHP, GlobalAddressingMode::SingleByteNoOperand, Microcode::Push,                 &status.status, nullptr,        3 },
        { GroupMisc::PLP, GlobalAddressingMode::SingleByteNoOperand, Microcode::Pull,                 nullptr,        &status.status, 4 },
        { GroupMisc::PHA, GlobalAddressingMode::SingleByteNoOperand, Microcode::Push,                 &A,             nullptr,        3 },
        { GroupMisc::PLA, GlobalAddressingMode::SingleByteNoOperand, Microcode::Pull,                 nullptr,        &A,             4 },
        { GroupMisc::DEY, GlobalAddressingMode::SingleByteNoOperand, Microcode::Decrement,            &Y,             nullptr,        2 },
        { GroupMisc::TAY, GlobalAddressingMode::SingleByteNoOperand, Microcode::Transfer,             &A,             &Y,             2 },
        { GroupMisc::INY, GlobalAddressingMode::SingleByteNoOperand, Microcode::Increment,            &Y,             nullptr,        2 },
        { GroupMisc::INX, GlobalAddressingMode::SingleByteNoOperand, Microcode::Increment,            &X,             nullptr,        2 },
         
        { GroupMisc::CLC, GlobalAddressingMode::SingleByteNoOperand, Microcode::SetFlag,              &status.status, nullptr,        2 },
        { GroupMisc::SEC, GlobalAddressingMode::SingleByteNoOperand, Microcode::SetFlag,              &status.status, nullptr,        2 },
        { GroupMisc::CLI, GlobalAddressingMode::SingleByteNoOperand, Microcode::SetFlag,              &status.status, nullptr,        2 },
        { GroupMisc::SEI, GlobalAddressingMode::SingleByteNoOperand, Microcode::SetFlag,              &status.status, nullptr,        2 },
        { GroupMisc::TYA, GlobalAddressingMode::SingleByteNoOperand, Microcode::Transfer,             &Y,             &A,             2 },
        { GroupMisc::CLV, GlobalAddressingMode::SingleByteNoOperand, Microcode::SetFlag,              &status.status, nullptr,        2 },
        { GroupMisc::CLD, GlobalAddressingMode::SingleByteNoOperand, Microcode::SetFlag,              &status.status, nullptr,        2 },
        { GroupMisc::SED, GlobalAddressingMode::SingleByteNoOperand, Microcode::SetFlag,              &status.status, nullptr,        2 },
         
        { GroupMisc::TXA, GlobalAddressingMode::SingleByteNoOperand, Microcode::Transfer,             &X,             &A,             2 },
        { GroupMisc::TXS, GlobalAddressingMode::SingleByteNoOperand, Microcode::Transfer,             &X,             &SP,            2 },
        { GroupMisc::TAX, GlobalAddressingMode::SingleByteNoOperand, Microcode::Transfer,             &A,             &X,             2 },
        { GroupMisc::TSX, GlobalAddressingMode::SingleByteNoOperand, Microcode::Transfer,             &SP,            &X,             2 },
        { GroupMisc::DEX, GlobalAddressingMode::SingleByteNoOperand, Microcode::Decrement,            &X,             nullptr,        2 },
        { GroupMisc::NOP, GlobalAddressingMode::SingleByteNoOperand, Microcode::NoOperation,          nullptr,        nullptr,        2 },
    };


    for (TableEntry entry : table)
    {
        Instruction instruction            = Instruction (GroupMisc::instruction[entry.opcode].instruction);
        instructionSet[instruction.asByte] = Microcode (instruction, GroupMisc::instruction[entry.opcode].name, entry.operation, entry.addressingMode, entry.pSourceRegister, entry.pDestinationRegister);
        instructionSet[instruction.asByte].baseCycles = entry.baseCycles;
    }

}





////////////////////////////////////////////////////////////////////////////////
//
//  InitializeUndocumented
//
//  Registers every NMOS 6502 undocumented opcode except the JAMs, which
//  StepOne handles. Each combined opcode fuses a memory step with an ALU
//  step and is dispatched to the matching CpuOperations method; the NOP
//  family just consumes its operand bytes.
//
//  Six are unstable on a real 6502:
//
//    ANE and LXA OR a constant into A first. The constant depends on the
//    individual chip, so with a non-zero operand (and A not $FF) so does the
//    result. Casso uses $EE, the value in the Tom Harte SingleStepTests
//    vectors; see CpuOperations::kUnstableConstant.
//
//    SHA, SHX, SHY and TAS store a register ANDed with the high byte of the
//    target address plus one. They vary only when RDY halts the CPU in the
//    middle of the instruction. Nothing in an Apple II does that in normal
//    operation, so RDY is not modeled; see CpuOperations::StoreAndHighByte.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::InitializeUndocumented()
{
    struct UndocumentedOpcode
    {
        Byte                                 opcode;
        const char                         * name;
        Microcode::Operation                 operation;
        GlobalAddressingMode::AddressingMode mode;
        Byte                                 cycles;
    };

    // Read-modify-write combos (SLO/RLA/SRE/RRA/DCP/ISC): standard 6502 RMW
    // timing. The +1 page-cross penalty is never applied (see IndexAddress).
    static constexpr Byte s_kRmwZeroPage        = 5;
    static constexpr Byte s_kRmwZeroPageX       = 6;
    static constexpr Byte s_kRmwAbsolute        = 6;
    static constexpr Byte s_kRmwAbsoluteIndexed = 7;   // abs,X and abs,Y
    static constexpr Byte s_kRmwIndirect        = 8;   // (zp,X) and (zp),Y

    // SAX store timing.
    static constexpr Byte s_kSaxZeroPage  = 3;
    static constexpr Byte s_kSaxZeroPageY = 4;
    static constexpr Byte s_kSaxAbsolute  = 4;
    static constexpr Byte s_kSaxIndirectX = 6;

    // LAX load timing. abs,Y and (zp),Y add 1 on page cross at run time.
    static constexpr Byte s_kLaxZeroPage  = 3;
    static constexpr Byte s_kLaxZeroPageY = 4;
    static constexpr Byte s_kLaxAbsolute  = 4;
    static constexpr Byte s_kLaxAbsoluteY = 4;
    static constexpr Byte s_kLaxIndirectX = 6;
    static constexpr Byte s_kLaxIndirectY = 5;

    // NOP family timing. abs,X adds 1 on page cross at run time.
    static constexpr Byte s_kNopImplied   = 2;
    static constexpr Byte s_kNopImmediate = 2;
    static constexpr Byte s_kNopZeroPage  = 3;
    static constexpr Byte s_kNopZeroPageX = 4;
    static constexpr Byte s_kNopAbsolute  = 4;
    static constexpr Byte s_kNopAbsoluteX = 4;

    // Immediate, LAS and unstable store timing. LAS adds 1 on page cross at
    // run time; the stores never do.
    static constexpr Byte s_kImmediate      = 2;
    static constexpr Byte s_kLasAbsoluteY   = 4;
    static constexpr Byte s_kStoreAbsolute  = 5;
    static constexpr Byte s_kStoreIndirectY = 6;

    static constexpr UndocumentedOpcode s_kUndocumentedOpcodes[] =
    {
        { 0x03, "SLO", Microcode::ShiftLeftAndOr,       GlobalAddressingMode::ZeroPageXIndirect,   s_kRmwIndirect },
        { 0x07, "SLO", Microcode::ShiftLeftAndOr,       GlobalAddressingMode::ZeroPage,            s_kRmwZeroPage },
        { 0x0F, "SLO", Microcode::ShiftLeftAndOr,       GlobalAddressingMode::Absolute,            s_kRmwAbsolute },
        { 0x13, "SLO", Microcode::ShiftLeftAndOr,       GlobalAddressingMode::ZeroPageIndirectY,   s_kRmwIndirect },
        { 0x17, "SLO", Microcode::ShiftLeftAndOr,       GlobalAddressingMode::ZeroPageX,           s_kRmwZeroPageX },
        { 0x1B, "SLO", Microcode::ShiftLeftAndOr,       GlobalAddressingMode::AbsoluteY,           s_kRmwAbsoluteIndexed },
        { 0x1F, "SLO", Microcode::ShiftLeftAndOr,       GlobalAddressingMode::AbsoluteX,           s_kRmwAbsoluteIndexed },
        { 0x23, "RLA", Microcode::RotateLeftAndAnd,     GlobalAddressingMode::ZeroPageXIndirect,   s_kRmwIndirect },
        { 0x27, "RLA", Microcode::RotateLeftAndAnd,     GlobalAddressingMode::ZeroPage,            s_kRmwZeroPage },
        { 0x2F, "RLA", Microcode::RotateLeftAndAnd,     GlobalAddressingMode::Absolute,            s_kRmwAbsolute },
        { 0x33, "RLA", Microcode::RotateLeftAndAnd,     GlobalAddressingMode::ZeroPageIndirectY,   s_kRmwIndirect },
        { 0x37, "RLA", Microcode::RotateLeftAndAnd,     GlobalAddressingMode::ZeroPageX,           s_kRmwZeroPageX },
        { 0x3B, "RLA", Microcode::RotateLeftAndAnd,     GlobalAddressingMode::AbsoluteY,           s_kRmwAbsoluteIndexed },
        { 0x3F, "RLA", Microcode::RotateLeftAndAnd,     GlobalAddressingMode::AbsoluteX,           s_kRmwAbsoluteIndexed },
        { 0x43, "SRE", Microcode::ShiftRightAndXor,     GlobalAddressingMode::ZeroPageXIndirect,   s_kRmwIndirect },
        { 0x47, "SRE", Microcode::ShiftRightAndXor,     GlobalAddressingMode::ZeroPage,            s_kRmwZeroPage },
        { 0x4F, "SRE", Microcode::ShiftRightAndXor,     GlobalAddressingMode::Absolute,            s_kRmwAbsolute },
        { 0x53, "SRE", Microcode::ShiftRightAndXor,     GlobalAddressingMode::ZeroPageIndirectY,   s_kRmwIndirect },
        { 0x57, "SRE", Microcode::ShiftRightAndXor,     GlobalAddressingMode::ZeroPageX,           s_kRmwZeroPageX },
        { 0x5B, "SRE", Microcode::ShiftRightAndXor,     GlobalAddressingMode::AbsoluteY,           s_kRmwAbsoluteIndexed },
        { 0x5F, "SRE", Microcode::ShiftRightAndXor,     GlobalAddressingMode::AbsoluteX,           s_kRmwAbsoluteIndexed },
        { 0x63, "RRA", Microcode::RotateRightAndAdd,    GlobalAddressingMode::ZeroPageXIndirect,   s_kRmwIndirect },
        { 0x67, "RRA", Microcode::RotateRightAndAdd,    GlobalAddressingMode::ZeroPage,            s_kRmwZeroPage },
        { 0x6F, "RRA", Microcode::RotateRightAndAdd,    GlobalAddressingMode::Absolute,            s_kRmwAbsolute },
        { 0x73, "RRA", Microcode::RotateRightAndAdd,    GlobalAddressingMode::ZeroPageIndirectY,   s_kRmwIndirect },
        { 0x77, "RRA", Microcode::RotateRightAndAdd,    GlobalAddressingMode::ZeroPageX,           s_kRmwZeroPageX },
        { 0x7B, "RRA", Microcode::RotateRightAndAdd,    GlobalAddressingMode::AbsoluteY,           s_kRmwAbsoluteIndexed },
        { 0x7F, "RRA", Microcode::RotateRightAndAdd,    GlobalAddressingMode::AbsoluteX,           s_kRmwAbsoluteIndexed },
        { 0x83, "SAX", Microcode::StoreAccumulatorAndX, GlobalAddressingMode::ZeroPageXIndirect,   s_kSaxIndirectX },
        { 0x87, "SAX", Microcode::StoreAccumulatorAndX, GlobalAddressingMode::ZeroPage,            s_kSaxZeroPage },
        { 0x8F, "SAX", Microcode::StoreAccumulatorAndX, GlobalAddressingMode::Absolute,            s_kSaxAbsolute },
        { 0x97, "SAX", Microcode::StoreAccumulatorAndX, GlobalAddressingMode::ZeroPageY,           s_kSaxZeroPageY },
        { 0xA3, "LAX", Microcode::LoadAccumulatorAndX,  GlobalAddressingMode::ZeroPageXIndirect,   s_kLaxIndirectX },
        { 0xA7, "LAX", Microcode::LoadAccumulatorAndX,  GlobalAddressingMode::ZeroPage,            s_kLaxZeroPage },
        { 0xAF, "LAX", Microcode::LoadAccumulatorAndX,  GlobalAddressingMode::Absolute,            s_kLaxAbsolute },
        { 0xB3, "LAX", Microcode::LoadAccumulatorAndX,  GlobalAddressingMode::ZeroPageIndirectY,   s_kLaxIndirectY },
        { 0xB7, "LAX", Microcode::LoadAccumulatorAndX,  GlobalAddressingMode::ZeroPageY,           s_kLaxZeroPageY },
        { 0xBF, "LAX", Microcode::LoadAccumulatorAndX,  GlobalAddressingMode::AbsoluteY,           s_kLaxAbsoluteY },
        { 0xC3, "DCP", Microcode::DecrementAndCompare,  GlobalAddressingMode::ZeroPageXIndirect,   s_kRmwIndirect },
        { 0xC7, "DCP", Microcode::DecrementAndCompare,  GlobalAddressingMode::ZeroPage,            s_kRmwZeroPage },
        { 0xCF, "DCP", Microcode::DecrementAndCompare,  GlobalAddressingMode::Absolute,            s_kRmwAbsolute },
        { 0xD3, "DCP", Microcode::DecrementAndCompare,  GlobalAddressingMode::ZeroPageIndirectY,   s_kRmwIndirect },
        { 0xD7, "DCP", Microcode::DecrementAndCompare,  GlobalAddressingMode::ZeroPageX,           s_kRmwZeroPageX },
        { 0xDB, "DCP", Microcode::DecrementAndCompare,  GlobalAddressingMode::AbsoluteY,           s_kRmwAbsoluteIndexed },
        { 0xDF, "DCP", Microcode::DecrementAndCompare,  GlobalAddressingMode::AbsoluteX,           s_kRmwAbsoluteIndexed },
        { 0xE3, "ISC", Microcode::IncrementAndSubtract, GlobalAddressingMode::ZeroPageXIndirect,   s_kRmwIndirect },
        { 0xE7, "ISC", Microcode::IncrementAndSubtract, GlobalAddressingMode::ZeroPage,            s_kRmwZeroPage },
        { 0xEF, "ISC", Microcode::IncrementAndSubtract, GlobalAddressingMode::Absolute,            s_kRmwAbsolute },
        { 0xF3, "ISC", Microcode::IncrementAndSubtract, GlobalAddressingMode::ZeroPageIndirectY,   s_kRmwIndirect },
        { 0xF7, "ISC", Microcode::IncrementAndSubtract, GlobalAddressingMode::ZeroPageX,           s_kRmwZeroPageX },
        { 0xFB, "ISC", Microcode::IncrementAndSubtract, GlobalAddressingMode::AbsoluteY,           s_kRmwAbsoluteIndexed },
        { 0xFF, "ISC", Microcode::IncrementAndSubtract, GlobalAddressingMode::AbsoluteX,           s_kRmwAbsoluteIndexed },
        { 0x1A, "NOP", Microcode::NoOperation,          GlobalAddressingMode::SingleByteNoOperand, s_kNopImplied },
        { 0x3A, "NOP", Microcode::NoOperation,          GlobalAddressingMode::SingleByteNoOperand, s_kNopImplied },
        { 0x5A, "NOP", Microcode::NoOperation,          GlobalAddressingMode::SingleByteNoOperand, s_kNopImplied },
        { 0x7A, "NOP", Microcode::NoOperation,          GlobalAddressingMode::SingleByteNoOperand, s_kNopImplied },
        { 0xDA, "NOP", Microcode::NoOperation,          GlobalAddressingMode::SingleByteNoOperand, s_kNopImplied },
        { 0xFA, "NOP", Microcode::NoOperation,          GlobalAddressingMode::SingleByteNoOperand, s_kNopImplied },
        { 0x04, "NOP", Microcode::NoOperation,          GlobalAddressingMode::ZeroPage,            s_kNopZeroPage },
        { 0x44, "NOP", Microcode::NoOperation,          GlobalAddressingMode::ZeroPage,            s_kNopZeroPage },
        { 0x64, "NOP", Microcode::NoOperation,          GlobalAddressingMode::ZeroPage,            s_kNopZeroPage },
        { 0x14, "NOP", Microcode::NoOperation,          GlobalAddressingMode::ZeroPageX,           s_kNopZeroPageX },
        { 0x34, "NOP", Microcode::NoOperation,          GlobalAddressingMode::ZeroPageX,           s_kNopZeroPageX },
        { 0x54, "NOP", Microcode::NoOperation,          GlobalAddressingMode::ZeroPageX,           s_kNopZeroPageX },
        { 0x74, "NOP", Microcode::NoOperation,          GlobalAddressingMode::ZeroPageX,           s_kNopZeroPageX },
        { 0xD4, "NOP", Microcode::NoOperation,          GlobalAddressingMode::ZeroPageX,           s_kNopZeroPageX },
        { 0xF4, "NOP", Microcode::NoOperation,          GlobalAddressingMode::ZeroPageX,           s_kNopZeroPageX },
        { 0x80, "NOP", Microcode::NoOperation,          GlobalAddressingMode::Immediate,           s_kNopImmediate },
        { 0x82, "NOP", Microcode::NoOperation,          GlobalAddressingMode::Immediate,           s_kNopImmediate },
        { 0x89, "NOP", Microcode::NoOperation,          GlobalAddressingMode::Immediate,           s_kNopImmediate },
        { 0xC2, "NOP", Microcode::NoOperation,          GlobalAddressingMode::Immediate,           s_kNopImmediate },
        { 0xE2, "NOP", Microcode::NoOperation,          GlobalAddressingMode::Immediate,           s_kNopImmediate },
        { 0x0C, "NOP", Microcode::NoOperation,          GlobalAddressingMode::Absolute,            s_kNopAbsolute },
        { 0x1C, "NOP", Microcode::NoOperation,          GlobalAddressingMode::AbsoluteX,           s_kNopAbsoluteX },
        { 0x3C, "NOP", Microcode::NoOperation,          GlobalAddressingMode::AbsoluteX,           s_kNopAbsoluteX },
        { 0x5C, "NOP", Microcode::NoOperation,          GlobalAddressingMode::AbsoluteX,           s_kNopAbsoluteX },
        { 0x7C, "NOP", Microcode::NoOperation,          GlobalAddressingMode::AbsoluteX,           s_kNopAbsoluteX },
        { 0xDC, "NOP", Microcode::NoOperation,          GlobalAddressingMode::AbsoluteX,           s_kNopAbsoluteX },
        { 0xFC, "NOP", Microcode::NoOperation,          GlobalAddressingMode::AbsoluteX,           s_kNopAbsoluteX },
        { 0x0B, "ANC", Microcode::AndToCarry,           GlobalAddressingMode::Immediate,           s_kImmediate },
        { 0x2B, "ANC", Microcode::AndToCarry,           GlobalAddressingMode::Immediate,           s_kImmediate },
        { 0x4B, "ALR", Microcode::AndAndShiftRight,     GlobalAddressingMode::Immediate,           s_kImmediate },
        { 0x6B, "ARR", Microcode::AndAndRotateRight,    GlobalAddressingMode::Immediate,           s_kImmediate },
        { 0x8B, "ANE", Microcode::AndXWithUnstableA,    GlobalAddressingMode::Immediate,           s_kImmediate },
        { 0xAB, "LXA", Microcode::LoadAXWithUnstableA,  GlobalAddressingMode::Immediate,           s_kImmediate },
        { 0xCB, "SBX", Microcode::SubtractFromAAndX,    GlobalAddressingMode::Immediate,           s_kImmediate },
        { 0xEB, "SBC", Microcode::SubtractWithCarry,    GlobalAddressingMode::Immediate,           s_kImmediate },
        { 0xBB, "LAS", Microcode::AndWithStackPointer,  GlobalAddressingMode::AbsoluteY,           s_kLasAbsoluteY },
        { 0x93, "SHA", Microcode::StoreAXAndHighByte,   GlobalAddressingMode::ZeroPageIndirectY,   s_kStoreIndirectY },
        { 0x9F, "SHA", Microcode::StoreAXAndHighByte,   GlobalAddressingMode::AbsoluteY,           s_kStoreAbsolute },
        { 0x9E, "SHX", Microcode::StoreXAndHighByte,    GlobalAddressingMode::AbsoluteY,           s_kStoreAbsolute },
        { 0x9C, "SHY", Microcode::StoreYAndHighByte,    GlobalAddressingMode::AbsoluteX,           s_kStoreAbsolute },
        { 0x9B, "TAS", Microcode::SetSpAndStore,        GlobalAddressingMode::AbsoluteY,           s_kStoreAbsolute },
    };

    for (const UndocumentedOpcode & op : s_kUndocumentedOpcodes)
    {
        instructionSet[op.opcode]                 = Microcode (Instruction (op.opcode), op.name, op.operation, op.mode, nullptr, nullptr);
        instructionSet[op.opcode].baseCycles      = op.cycles;
        instructionSet[op.opcode].assemblerHidden = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CreateInstruction
//
//  Expands one table row into every opcode it covers, walking the addressing-
//  mode flags and emitting an instructionSet entry per set bit. This is what
//  lets the group tables list eight mnemonics instead of 256 opcodes.
//
//  It also assigns baseCycles, and that is the subtle part. The count comes
//  from the addressing mode, adjusted by what the operation DOES with memory:
//
//    isMemoryRmw  a read-modify-write to memory pays for the read, the
//                 modify and the write ($1234 ASL is 6 cycles where LDA is 4)
//                 -- but only in memory. Accumulator mode is 2, which is why
//                 isRmw is further qualified by the mode.
//
//    isStore      an indexed store always pays the page-crossing cycle: the
//                 hardware cannot know whether the page crossed until it has
//                 read, and it must write regardless. Baking it in here is
//                 what lets StepOne skip stores when applying that penalty --
//                 the two must agree, or indexed stores are mistimed by one
//                 cycle in every instruction.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::CreateInstruction (uint32_t                      addressingModeMax,
                             const char           * const  instructionName[],
                             Byte                          opcode,
                             Byte                          addressingModeFlags,
                             Byte                          group,
                             Microcode::Operation          operation,
                             Byte                 *        pSourceRegister,
                             Byte                 *        pDestinationRegister)
{
    Byte  addressingMode            = 0;
    Byte  currentAddressingModeFlag = 1;



    while (addressingMode < addressingModeMax)
    {
        if (addressingModeFlags & currentAddressingModeFlag)
        {
            Instruction  instruction = Instruction (opcode, addressingMode, group);
            bool         isStore     = false;
            bool         isMemoryRmw = false;
            Byte         cycles      = 0;
            instructionSet[instruction.asByte] = Microcode   (instruction, instructionName[opcode], operation, pSourceRegister, pDestinationRegister);

            // Compute base cycle count from addressing mode and operation type
            isStore = (operation == Microcode::Store);
            bool isRmw       = (operation == Microcode::ShiftLeft  || operation == Microcode::ShiftRight  ||
                                operation == Microcode::RotateLeft || operation == Microcode::RotateRight ||
                                operation == Microcode::Decrement  || operation == Microcode::Increment);
            isMemoryRmw = isRmw && (instructionSet[instruction.asByte].globalAddressingMode != GlobalAddressingMode::Accumulator);

            cycles = 2;

            switch (instructionSet[instruction.asByte].globalAddressingMode)
            {
            case GlobalAddressingMode::Immediate:           cycles = 2;                                        break;
            case GlobalAddressingMode::ZeroPage:            cycles = isMemoryRmw ? 5 : 3;                      break;
            case GlobalAddressingMode::ZeroPageX:           cycles = isMemoryRmw ? 6 : 4;                      break;
            case GlobalAddressingMode::ZeroPageY:           cycles = 4;                                        break;
            case GlobalAddressingMode::Absolute:            cycles = isMemoryRmw ? 6 : 4;                      break;
            case GlobalAddressingMode::AbsoluteX:           cycles = isMemoryRmw ? 7 : (isStore ? 5 : 4);     break;
            case GlobalAddressingMode::AbsoluteY:           cycles = isStore ? 5 : 4;                          break;
            case GlobalAddressingMode::ZeroPageXIndirect:   cycles = 6;                                        break;
            case GlobalAddressingMode::ZeroPageIndirectY:   cycles = isStore ? 6 : 5;                          break;
            case GlobalAddressingMode::Accumulator:         cycles = 2;                                        break;
            case GlobalAddressingMode::JumpAbsolute:        cycles = 3;                                        break;
            case GlobalAddressingMode::JumpIndirect:        cycles = 5;                                        break;
            case GlobalAddressingMode::Relative:            cycles = 2;                                        break;
            case GlobalAddressingMode::SingleByteNoOperand: cycles = 2;                                        break;
            default:                                                                                           break;
            }

            instructionSet[instruction.asByte].baseCycles = cycles;
        }

        ++addressingMode;
        currentAddressingModeFlag <<= 1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadBinary
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Cpu::LoadBinary (const std::string & filename, Word address)
{
    HRESULT       hr     = S_OK;
    bool          isOpen = false;
    std::ifstream file     (filename, std::ios::binary);



    isOpen = file.is_open();
    CBRAEx (isOpen, E_INVALIDARG);

    hr = LoadBinary (file, address);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadBinary  (stream)
//
//  Loads a raw image from a stream directly into CPU memory at an address.
//
//  Read straight into the memory array with no intermediate buffer, since the
//  destination is a plain byte array of known size and copying through a
//  vector would double the work for a 64 KB image.
//
//  The two failure kinds are reported DIFFERENTLY on purpose. A stream fault
//  is the environment's problem and asserts; a negative size (tellg failed) or
//  an image that would run off the top of memory is the CALLER's problem and
//  returns E_INVALIDARG. Collapsing them would make a caller's bad address
//  look like a broken file.
//
//  The bounds test is written as size <= memSize - address rather than
//  address + size <= memSize, so it cannot overflow on a large address.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Cpu::LoadBinary (std::istream & stream, Word address)
{
    HRESULT         hr       = S_OK;
    bool            readWell = false;
    bool            fits     = false;
    std::streampos  size     = 0;



    // Determine stream size
    stream.seekg (0, std::ios::end);
    size = stream.tellg();
    stream.seekg (0, std::ios::beg);

    readWell = !stream.bad();
    CBRA (readWell);

    // A negative size means tellg failed; too large means the image would run
    // off the top of memory. Both are the caller's problem, not a stream fault,
    // so they read as E_INVALIDARG rather than E_FAIL.
    fits = (size >= 0 && (size_t) size <= memSize - address);
    CBREx (fits, E_INVALIDARG);

    // Read directly into CPU memory — no intermediate buffer
    stream.read (reinterpret_cast<char *>(memory.data() + address), size);

    readWell = !stream.bad();
    CBRA (readWell);

Error:
    return hr;
}
