#include "Pch.h"

#include "Cpu.h"
#include "CpuOperations.h"
#include "Group00.h"
#include "Group01.h"
#include "Group10.h"
#include "GroupMisc.h"
#include "InstructionSetBuilder.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cpu
//
////////////////////////////////////////////////////////////////////////////////

Cpu::Cpu() :
    m_trace (m_fetchObservers, instructionSet.data())
{
    InitializeInstructionSet();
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

    m_hasLastBranch     = false;
    m_hasLastBranchTo   = false;
    m_isJammed          = false;
    m_isIrqMaskLatched  = false;
    m_isIrqSampledEarly = false;

    std::fill (memory.begin(), memory.end(), Byte (0));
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
    Byte * const *  pages = (m_tracePeekPages != nullptr) ? m_tracePeekPages : m_readPages;



    if (pages != nullptr)
    {
        const Byte *  page = pages[address >> 8];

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
//  Snaps the CPU state before the instruction into the trace. Called at the
//  top of StepOne, so the newest entry on a dump is the faulting instruction
//  itself and the one before is its predecessor.
//
//  `opcode` is the byte StepOne fetched through ReadByte (the bus-routed
//  value, which honors ROM, language-card and soft-switch banking). It must
//  NOT be read again from the raw Cpu::memory[] array, which only backs RAM
//  at $00-$BF and is stale for ROM, $Cxxx and $Dxxx-$FFFF; that would make
//  the disassembly wrong in exactly the banked regions a fault trace most
//  needs. The operand bytes go through PeekForTrace for the same reason.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::TracePush (Byte opcode)
{
    CpuTrace::Entry  & e = m_trace.PushNext();



    e.pc     = PC;
    e.opcode = opcode;
    e.op1    = PeekForTrace ((Word) (PC + 1));
    e.op2    = PeekForTrace ((Word) (PC + 2));

    e.m6502.a  = A;
    e.m6502.x  = X;
    e.m6502.y  = Y;
    e.m6502.sp = SP;
    e.m6502.p  = status.status;

    m_trace.StampBank (e);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TracePushInterrupt
//
//  The state before the vector is taken: PC is the instruction the interrupt
//  came ahead of, which hasn't run.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::TracePushInterrupt (Byte kind)
{
    CpuTrace::Entry  & e = m_trace.PushNext();



    e.pc     = PC;
    e.opcode = 0;
    e.op1    = 0;
    e.op2    = 0;

    e.m6502.a        = A;
    e.m6502.x        = X;
    e.m6502.y        = Y;
    e.m6502.sp       = SP;
    e.m6502.p        = status.status;
    e.m6502.dispatch = kind;

    m_trace.StampBank     (e);
    m_trace.MarkInterrupt (kind);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepOne
//
//  The instruction step is compiled twice, for a core with the Apple ///'s
//  extended addressing and for one without, so an Apple II's step has one
//  test for it. With the tests throughout a step used by both, the Apple II
//  cores were up to a tenth slower.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::StepOne()
{
    if (m_hasExtendedAddressing)
    {
        StepOneExtended();
        return;
    }

    RunStep<false>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepOneExtended
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) void Cpu::StepOneExtended()
{
    RunStep<true>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStep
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
//  m_isJammed.
//
//  An opcode with no table entry that is not a JAM runs as a 2-cycle NOP. The
//  NMOS and 65C02 tables have an entry for every other opcode.
//
////////////////////////////////////////////////////////////////////////////////

template <bool kIsExtended>
__forceinline void Cpu::RunStep()
{
    Word               start       = PC;
    Byte               opcode      = ReadByte (PC, kOpcodeCycle);
    const Microcode  & microcode   = instructionSet[opcode];
    CpuOperandInfo     operandInfo = { 0 };
    Word               next        = 0;



    if (m_isJammed)
    {
        m_trace.SkipStep();

        m_lastCycles    = kJammedStepCycles;
        m_lastPenalties = 0;
        return;
    }

    m_instructionStart = start;

    if (m_fetchTable != nullptr && m_fetchTable[start >> 8] != nullptr)
    {
        m_fetchTable[start >> 8][start & 0xFF] = 1;
    }

    if (m_fetchObservers.IsObserved())
    {
        ObserveFetch (opcode);
    }

    if (!microcode.isLegal && IsJamOpcode (opcode))
    {
        DEBUGMSG (L"JAM opcode $%02X at PC=$%04X; the CPU is halted until a reset\n", opcode, PC);

        m_isJammed      = true;
        m_lastCycles    = kJammedStepCycles;
        m_lastPenalties = 0;

        return;
    }

    if (!microcode.isLegal)
    {
        m_lastCycles    = 2;
        m_lastPenalties = 0;
        ++PC;

        return;
    }

    m_lastCycles        = microcode.baseCycles;
    m_lastPenalties     = 0;
    m_isIrqSampledEarly = false;

    FetchOperand<kIsExtended> (microcode, operandInfo);
    ++PC;
    next = PC;

    ExecuteInstruction (microcode, operandInfo);

    if constexpr (kIsExtended)
    {
        if (m_isExtendedAccess)
        {
            m_isExtendedAccess = false;
            EndExtendedAccess();
        }
    }

    // A taken branch or a jump to the very next instruction leaves PC where it
    // would have been anyway, so PC alone does not tell a transfer apart.
    if (PC != next || microcode.isJump || (m_lastPenalties & kPenaltyBranchTaken) != 0)
    {
        m_lastBranchFrom  = start;
        m_hasLastBranch   = true;
        m_lastBranchTo    = PC;
        m_hasLastBranchTo = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsAbsoluteData
//
//  Whether an instruction accesses data at an absolute address, plain or
//  indexed. A jump's target is an opcode fetch, not a data access.
//
////////////////////////////////////////////////////////////////////////////////

bool Cpu::IsAbsoluteData (const Microcode & microcode)
{
    GlobalAddressingMode::AddressingMode  mode = microcode.globalAddressingMode;



    return mode == GlobalAddressingMode::Absolute
        || mode == GlobalAddressingMode::AbsoluteX
        || mode == GlobalAddressingMode::AbsoluteY;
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
//  GetIndirectPointerHigh
//
//  The zero page offset of the high byte of an indirect instruction's
//  pointer: the operand byte for (zp),Y, the operand byte plus X for
//  (zp,X), each followed by one, wrapping within the page as the 6502 does.
//
////////////////////////////////////////////////////////////////////////////////

Byte Cpu::GetIndirectPointerHigh (const Microcode & microcode, const CpuOperandInfo & operandInfo) const
{
    Byte  pointer = (Byte) operandInfo.location;



    if (microcode.globalAddressingMode == GlobalAddressingMode::ZeroPageXIndirect)
    {
        pointer = (Byte) (pointer + X);
    }

    return (Byte) (pointer + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolveExtension
//
//  Calls ResolveExtendedIndirect for an instruction whose data access the
//  Apple ///'s hardware can extend, once its effective address is computed and
//  before any access to it.
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::ResolveExtension (const Microcode & microcode, const CpuOperandInfo & operandInfo)
{
    if (microcode.isExtendedIndirect)
    {
        ResolveExtendedIndirect (GetIndirectPointerHigh (microcode, operandInfo), operandInfo.effectiveAddress);
    }
    else if (PC <= kLastZeroPageAddress && IsAbsoluteData (microcode))
    {
        ResolveExtendedIndirect ((Byte) PC, operandInfo.effectiveAddress);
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

template <bool kIsExtended>
void Cpu::FetchOperand (const Microcode & microcode, CpuOperandInfo & operandInfo)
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
        case GlobalAddressingMode::Absolute:          FetchOperandAbsolute                      (operandInfo);                break;
        case GlobalAddressingMode::AbsoluteX:         FetchOperandAbsoluteX<kIsExtended>        (microcode, operandInfo);     break;
        case GlobalAddressingMode::AbsoluteY:         FetchOperandAbsoluteY<kIsExtended>        (microcode, operandInfo);     break;
        case GlobalAddressingMode::Immediate:         FetchOperandImmediate                     (operandInfo);                break;
        case GlobalAddressingMode::JumpAbsolute:      FetchOperandJumpAbsolute                  (microcode, operandInfo);     break;
        case GlobalAddressingMode::JumpIndirect:      FetchOperandJumpIndirect                  (operandInfo);                break;
        case GlobalAddressingMode::Relative:          FetchOperandRelative                      (operandInfo);                break;
        case GlobalAddressingMode::ZeroPage:          FetchOperandZeroPage                      (operandInfo);                break;
        case GlobalAddressingMode::ZeroPageX:         FetchOperandZeroPageX                     (operandInfo);                break;
        case GlobalAddressingMode::ZeroPageY:         FetchOperandZeroPageY                     (operandInfo);                break;
        case GlobalAddressingMode::ZeroPageXIndirect: FetchOperandZeroPageXIndirect             (operandInfo);                break;
        case GlobalAddressingMode::ZeroPageIndirectY: FetchOperandZeroPageIndirectY<kIsExtended>(microcode, operandInfo);     break;
        case GlobalAddressingMode::ZeroPageIndirect:  FetchOperandZeroPageIndirect              (operandInfo);                break;
        case GlobalAddressingMode::AbsoluteXIndirect: FetchOperandAbsoluteXIndirect             (operandInfo);                break;
        case GlobalAddressingMode::ZeroPageRelative:  FetchOperandZeroPageRelative              (operandInfo);                break;
        case GlobalAddressingMode::JumpIndirectCmos:  FetchOperandJumpIndirectCmos              (operandInfo);                break;

        default:
            std::printf ("Unhandled addressing mode %d\n", microcode.instruction.asBits.addressingMode);
            ASSERT (false);
            break;
        }

        // The indexed modes resolve it in IndexAddress, ahead of an unused read.
        if constexpr (kIsExtended)
        {
            if (microcode.globalAddressingMode == GlobalAddressingMode::Absolute ||
                microcode.globalAddressingMode == GlobalAddressingMode::ZeroPageXIndirect)
            {
                ResolveExtension (microcode, operandInfo);
            }
        }

        if (microcode.targetAccess == Microcode::TargetAccess::Read)
        {
            operandInfo.operand = ReadByte (operandInfo.effectiveAddress, GetLastCycle());
        }
    }
}

// For a caller outside this file, such as a test's bare step.
template void Cpu::FetchOperand<false> (const Microcode & microcode, CpuOperandInfo & operandInfo);





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandZeroPageXIndirect
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperandZeroPageXIndirect (CpuOperandInfo & operandInfo)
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

void Cpu::FetchOperandZeroPage (CpuOperandInfo & operandInfo)
{
    operandInfo.location         = ReadByte (PC, kOperandCycle);
    operandInfo.effectiveAddress = operandInfo.location;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandImmediate
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperandImmediate (CpuOperandInfo & operandInfo)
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

void Cpu::FetchOperandJumpAbsolute (const Microcode & microcode, CpuOperandInfo & operandInfo)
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

void Cpu::FetchOperandJumpIndirect (CpuOperandInfo & operandInfo)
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

void Cpu::FetchOperandJumpIndirectCmos (CpuOperandInfo & operandInfo)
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

void Cpu::FetchOperandZeroPageIndirect (CpuOperandInfo & operandInfo)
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

void Cpu::FetchOperandAbsoluteXIndirect (CpuOperandInfo & operandInfo)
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

void Cpu::FetchOperandZeroPageRelative (CpuOperandInfo & operandInfo)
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

void Cpu::FetchOperandRelative (CpuOperandInfo & operandInfo)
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

void Cpu::FetchOperandAbsolute (CpuOperandInfo & operandInfo)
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

template <bool kIsExtended>
void Cpu::IndexAddress (const Microcode & microcode, CpuOperandInfo & operandInfo, Word base, Byte index)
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

    if constexpr (kIsExtended)
    {
        ResolveExtension (microcode, operandInfo);
    }

    if (isCrossed && !isCostFixed)
    {
        m_lastCycles++;
        m_lastPenalties |= kPenaltyPageCross;
    }

    if (m_isCmos)
    {
        isUnusedRead = isCostFixed && !isCrossed && microcode.globalAddressingMode != GlobalAddressingMode::ZeroPageIndirectY;
    }

    // An extended access is to RAM on every cycle, so its unused read has no
    // effect, and the address alone could be a device's.
    if constexpr (kIsExtended)
    {
        isUnusedRead = isUnusedRead && !m_isExtendedAccess;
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

template <bool kIsExtended>
void Cpu::FetchOperandZeroPageIndirectY (const Microcode & microcode, CpuOperandInfo & operandInfo)
{
    Byte zpAddr = ReadByte (PC, kOperandCycle);
    Word base   = 0;



    // Zero page word read wraps within zero page
    base                 = ReadByte (zpAddr, kZpPointerCycle) | (ReadByte ((zpAddr + 1) & 0xFF, kZpPointerCycle + 1) << 8);
    operandInfo.location = zpAddr;

    IndexAddress<kIsExtended> (microcode, operandInfo, base, Y);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandZeroPageX
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperandZeroPageX (CpuOperandInfo & operandInfo)
{
    operandInfo.location         = ReadByte (PC, kOperandCycle);
    operandInfo.effectiveAddress = (operandInfo.location + X) & 0xFF;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandZeroPageY
//
////////////////////////////////////////////////////////////////////////////////

void Cpu::FetchOperandZeroPageY (CpuOperandInfo & operandInfo)
{
    operandInfo.location         = ReadByte (PC, kOperandCycle);
    operandInfo.effectiveAddress = (operandInfo.location + Y) & 0xFF;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandAbsoluteY
//
////////////////////////////////////////////////////////////////////////////////

template <bool kIsExtended>
void Cpu::FetchOperandAbsoluteY (const Microcode & microcode, CpuOperandInfo & operandInfo)
{
    operandInfo.location = ReadWord (PC++, kOperandCycle);

    IndexAddress<kIsExtended> (microcode, operandInfo, operandInfo.location, Y);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FetchOperandAbsoluteX
//
////////////////////////////////////////////////////////////////////////////////

template <bool kIsExtended>
void Cpu::FetchOperandAbsoluteX (const Microcode & microcode, CpuOperandInfo & operandInfo)
{
    operandInfo.location = ReadWord (PC++, kOperandCycle);

    IndexAddress<kIsExtended> (microcode, operandInfo, operandInfo.location, X);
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

void Cpu::ExecuteInstruction (const Microcode & microcode, const CpuOperandInfo & operandInfo)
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
    Word  address = (Word) (stackAddress + SP--);



    m_accessCycle = cycle;
    m_lowestSp    = std::min (m_lowestSp, SP);

    if (m_fetchObservers.IsPushAt ((Byte) address))
    {
        WritePushed (address, value);
    }
    else
    {
        WriteByte (address, value);
    }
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
    InstructionSetBuilder::Registers  registers = { &A, &X, &Y, &SP, &status.status };



    InstructionSetBuilder (instructionSet, registers).Build();
    SetTargetAccess();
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
