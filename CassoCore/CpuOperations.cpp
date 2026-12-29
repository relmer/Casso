#include "Pch.h"

#include "CpuOperations.h"
#include "Cpu.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AddWithCarry
//
//  ADC, in both binary and BCD mode. The decimal path is the NMOS 6502
//  algorithm specifically, quirks included -- Dormann's functional tests check
//  these exactly, so "simplify" here means "fail".
//
//  Three of those quirks are deliberate and easy to mistake for bugs:
//
//    Z comes from the BINARY sum even in decimal mode, which is why it is set
//    from `sum` before any BCD correction happens.
//
//    N and V come from the high-nibble intermediate BEFORE the +$60
//    correction, not from the stored result. On real hardware they fall out of
//    the adder mid-operation, so a decimal ADC can leave N disagreeing with
//    the sign bit of A.
//
//    The nibble corrections cascade: the low nibble is fixed first, and its
//    carry feeds the high nibble, so an invalid BCD input still produces the
//    same defined value the hardware does.
//
//  V is the signed-overflow rule -- set when both operands share a sign and
//  the result does not -- which is what (~(a^operand) & (a^result) & 0x80)
//  computes.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::AddWithCarry (Cpu & cpu, Byte operand)
{
    Byte carryIn   = cpu.status.flags.carry;
    Byte originalA = cpu.A;
    Word sum       = cpu.A + operand + carryIn;



    if (cpu.status.flags.decimal)
    {
        Word  lo = 0;
        Word  hi = 0;

        // BCD add: adjust low nibble then high nibble (NMOS 6502 algorithm).
        // Z flag is always from the binary result on NMOS 6502.
        cpu.status.flags.zero = (Byte) sum == 0;

        lo = (originalA & 0x0F) + (operand & 0x0F) + carryIn;

        if (lo > 0x09)
        {
            lo += 0x06;
        }

        hi = (originalA & 0xF0) + (operand & 0xF0) + (lo > 0x0F ? 0x10 : 0x00);

        // N and V flags are from the high nibble intermediate, before BCD correction.
        cpu.status.flags.negative = (bool) (hi & 0x80);
        cpu.status.flags.overflow = ((~(originalA ^ operand)) & (originalA ^ hi) & 0x80) != 0;

        if (hi > 0x90)
        {
            hi += 0x60;
        }

        cpu.A                  = (Byte) ((hi & 0xF0) | (lo & 0x0F));
        cpu.status.flags.carry = hi > 0xFF;
    }
    else
    {
        cpu.A                     = (Byte) sum;
        cpu.status.flags.carry    = sum > 0xFF;
        cpu.status.flags.zero     = cpu.A == 0;
        cpu.status.flags.negative = (bool) (cpu.A & 0x80);
        cpu.status.flags.overflow = ((~(originalA ^ operand)) & (originalA ^ cpu.A) & 0x80) != 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  And
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::And (Cpu & cpu, Byte operand)
{
    cpu.A &= operand;

    cpu.status.flags.zero     = cpu.A == 0;
    cpu.status.flags.negative = (bool) (cpu.A & 0x80);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BitTest
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::BitTest (Cpu & cpu, Byte operand)
{
    Byte test = cpu.A & operand;



    cpu.status.flags.zero     = test == 0;
    cpu.status.flags.overflow = (bool) (operand & 0x40);
    cpu.status.flags.negative = (bool) (operand & 0x80);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChargeBranchCycles
//
//  A taken branch costs one cycle beyond its not-taken form, and a second when
//  the target lands on a different page from the instruction that follows the
//  branch. Call it on the taken path only, and before PC moves -- PC is still
//  the address of that following instruction, which is what the page is
//  measured against.
//
//  The charge lives with the branch operations rather than in StepOne because
//  only they know whether the branch was taken. StepOne inferred it from PC
//  having moved, which is right for every displacement except zero: a branch
//  that is taken to the very next instruction leaves PC exactly where a
//  not-taken branch would, so it read as not taken and was billed a cycle
//  short. The Harte vectors for BPL and BNE exercise that case.
//
//  The NMOS 6502 samples IRQ on the first cycle of a branch, and again only if
//  the branch crosses a page. After a branch taken within its page, an IRQ
//  asserted later than that is therefore taken one instruction later.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::ChargeBranchCycles (Cpu & cpu, Word target)
{
    static constexpr Word    kPageMask = 0xFF00;



    cpu.m_lastCycles++;
    cpu.m_lastPenalties |= Cpu::kPenaltyBranchTaken;

    if ((cpu.PC & kPageMask) != (target & kPageMask))
    {
        cpu.m_lastCycles++;
        cpu.m_lastPenalties |= Cpu::kPenaltyBranchCross;
    }
    else
    {
        cpu.m_isIrqSampledEarly = !cpu.m_isCmos;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Branch
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::Branch (Cpu & cpu, Instruction instruction, Word operand)
{
    static constexpr Byte s_kflagMask[] =
    {
        0x80,   // Negative
        0x40,   // Overflow
        0x01,   // Carry
        0x02    // Zero
    };



    Byte flag = !!(s_kflagMask[instruction.asBranch.flag] & cpu.status.status);

    if (flag == instruction.asBranch.value)
    {
        ChargeBranchCycles (cpu, operand);

        cpu.PC = operand;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Break
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::Break (Cpu & cpu)
{
    cpu.m_fetchObservers.ObserveBreak (cpu.status.flags.interruptDisable != 0);

    cpu.status.flags.brk = 1;

    // BRK is a two-byte instruction though it ignores the second 
    // byte so we need to add one to the return address we push 
    cpu.PushWord (cpu.PC + 1, Cpu::kPushCycle);
    cpu.PushByte (cpu.status.status, Cpu::kPushCycle + 2);
    
    cpu.status.flags.interruptDisable = 1;
    cpu.PC                            = cpu.ReadWord (cpu.irqVector, Cpu::kVectorCycle);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Compare
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::Compare (Cpu & cpu, Byte & registerAffected, Byte operand)
{
    Word cmp = registerAffected - operand;



    cpu.status.flags.carry    = cmp < 0x100; // NB:  C functions as C' during subtraction (no borrow = carry set)
    cpu.status.flags.zero     = cmp == 0;
    cpu.status.flags.negative = (bool) (cmp & 0x80);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Decrement
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::Decrement (Cpu & cpu, Byte * pRegisterAffected, Word effectiveAddress)
{
    Byte value = pRegisterAffected ? *pRegisterAffected : cpu.ReadForModify (effectiveAddress);



    value--;

    if (pRegisterAffected)
    {
        *pRegisterAffected = value;
    }
    else
    {
        cpu.WriteByte (effectiveAddress, value, cpu.GetLastCycle());
    }

    cpu.status.flags.zero     = value == 0;
    cpu.status.flags.negative = (bool) (value & 0x80);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DecrementAndCompare
//
//  NMOS 6502 undocumented RMW opcode (DCP).  Decrements the byte at
//  effectiveAddress then sets C, Z, N as if CMP A,<decremented value>.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::DecrementAndCompare (Cpu & cpu, Word effectiveAddress)
{
    Byte value = cpu.ReadForModify (effectiveAddress);



    value--;

    cpu.WriteByte (effectiveAddress, value, cpu.GetLastCycle());

    Compare (cpu, cpu.A, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StoreAccumulatorAndX
//
//  NMOS undocumented SAX: stores A AND X to memory. Affects no flags.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::StoreAccumulatorAndX (Cpu & cpu, Word effectiveAddress)
{
    cpu.WriteByte (effectiveAddress, cpu.A & cpu.X, cpu.GetLastCycle());
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadAccumulatorAndX
//
//  NMOS undocumented LAX: loads the same fetched byte into both A and X,
//  setting N/Z from it (LDA + LDX fused).
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::LoadAccumulatorAndX (Cpu & cpu, Byte operand)
{
    Load (cpu, cpu.A, operand);
    Load (cpu, cpu.X, operand);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShiftLeftAndOr
//
//  NMOS undocumented SLO: ASL the memory byte (carry from bit 7), write it
//  back, then ORA it into A. ORA sets N/Z; the shift carry survives.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::ShiftLeftAndOr (Cpu & cpu, Word effectiveAddress)
{
    Byte value = cpu.ReadForModify (effectiveAddress);



    cpu.status.flags.carry = value >> 7;
    value <<= 1;

    cpu.WriteByte (effectiveAddress, value, cpu.GetLastCycle());

    Or (cpu, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RotateLeftAndAnd
//
//  NMOS undocumented RLA: ROL the memory byte (carry from bit 7, old carry
//  into bit 0), write it back, then AND it into A. AND sets N/Z.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::RotateLeftAndAnd (Cpu & cpu, Word effectiveAddress)
{
    Byte value   = cpu.ReadForModify (effectiveAddress);
    Byte carryIn = cpu.status.flags.carry;



    cpu.status.flags.carry = value >> 7;
    value <<= 1;
    value  |= carryIn;

    cpu.WriteByte (effectiveAddress, value, cpu.GetLastCycle());

    And (cpu, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShiftRightAndXor
//
//  NMOS undocumented SRE: LSR the memory byte (carry from bit 0), write it
//  back, then EOR it into A. EOR sets N/Z; the shift carry survives.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::ShiftRightAndXor (Cpu & cpu, Word effectiveAddress)
{
    Byte value = cpu.ReadForModify (effectiveAddress);



    cpu.status.flags.carry = value & 1;
    value >>= 1;

    cpu.WriteByte (effectiveAddress, value, cpu.GetLastCycle());

    Xor (cpu, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RotateRightAndAdd
//
//  NMOS undocumented RRA: ROR the memory byte (carry from bit 0, old carry
//  into bit 7), write it back, then ADC it into A. ADC (using the rotate's
//  carry-out) owns N/V/Z/C and honors decimal mode.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::RotateRightAndAdd (Cpu & cpu, Word effectiveAddress)
{
    Byte value   = cpu.ReadForModify (effectiveAddress);
    Byte carryIn = cpu.status.flags.carry;



    cpu.status.flags.carry = value & 1;
    value >>= 1;
    value  |= (Byte) (carryIn << 7);

    cpu.WriteByte (effectiveAddress, value, cpu.GetLastCycle());

    AddWithCarry (cpu, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IncrementAndSubtract
//
//  NMOS undocumented ISC: increments the memory byte, writes it back, then
//  SBC it from A. SBC owns N/V/Z/C and honors decimal mode.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::IncrementAndSubtract (Cpu & cpu, Word effectiveAddress)
{
    Byte value = cpu.ReadForModify (effectiveAddress);



    value++;

    cpu.WriteByte (effectiveAddress, value, cpu.GetLastCycle());

    SubtractWithCarry (cpu, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AndToCarry
//
//  NMOS undocumented ANC: AND the operand into A, then copy N into C.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::AndToCarry (Cpu & cpu, Byte operand)
{
    And (cpu, operand);

    cpu.status.flags.carry = cpu.status.flags.negative;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AndAndShiftRight
//
//  NMOS undocumented ALR: AND the operand into A, then LSR A.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::AndAndShiftRight (Cpu & cpu, Byte operand)
{
    And        (cpu, operand);
    ShiftRight (cpu, &cpu.A, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AndAndRotateRight
//
//  NMOS undocumented ARR: AND the operand into A, then ROR A, with C and V
//  from the adder rather than the shifter. In both modes N is the C input, Z
//  is from the rotated value, and V is set when the rotate changes bit 6.
//
//  In binary mode C is bit 6 of the result.
//
//  In decimal mode each nibble of the AND result gets a BCD fixup. A nibble
//  plus its lowest bit exceeding 5 adds 6 to that nibble of A. The low
//  fixup never affects the high nibble, and C is set when the high fixup is
//  applied. N, V and Z are from before the fixups.
//
//  Source: groepaz, "No More Secrets: NMOS 6510 Unintended Opcodes".
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::AndAndRotateRight (Cpu & cpu, Byte operand)
{
    static constexpr Byte  kBit6        = 0x40;
    static constexpr Byte  kLowNibble   = 0x0F;
    static constexpr Byte  kHighNibble  = 0xF0;
    static constexpr Byte  kLowestBit   = 0x01;
    static constexpr Byte  kLowLimit    = 0x05;
    static constexpr Byte  kLowFixup    = 0x06;
    static constexpr Byte  kHighLowBit  = 0x10;
    static constexpr Byte  kHighLimit   = 0x50;
    static constexpr Byte  kHighFixup   = 0x60;



    Byte  masked  = cpu.A & operand;
    bool  fixLow  = (masked & kLowNibble)  + (masked & kLowestBit)  > kLowLimit;
    bool  fixHigh = (masked & kHighNibble) + (masked & kHighLowBit) > kHighLimit;



    cpu.A = masked;
    RotateRight (cpu, &cpu.A, 0);

    cpu.status.flags.overflow = ((masked ^ cpu.A) & kBit6) != 0;

    if (cpu.status.flags.decimal)
    {
        if (fixLow)
        {
            cpu.A = (Byte) ((cpu.A & kHighNibble) | ((cpu.A + kLowFixup) & kLowNibble));
        }

        if (fixHigh)
        {
            cpu.A = (Byte) (cpu.A + kHighFixup);
        }

        cpu.status.flags.carry = fixHigh;
    }
    else
    {
        cpu.status.flags.carry = (cpu.A & kBit6) != 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SubtractFromAAndX
//
//  NMOS undocumented SBX: X = (A AND X) - operand, with the flags of a compare.
//  The C input and decimal mode have no effect on it, and V is unaffected.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::SubtractFromAAndX (Cpu & cpu, Byte operand)
{
    Byte masked = cpu.A & cpu.X;



    Compare (cpu, masked, operand);

    cpu.X = (Byte) (masked - operand);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AndWithStackPointer
//
//  NMOS undocumented LAS: AND memory with SP, and load the result into A, X
//  and SP.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::AndWithStackPointer (Cpu & cpu, Byte operand)
{
    cpu.SP &= operand;

    LoadAccumulatorAndX (cpu, cpu.SP);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AndXWithUnstableA
//
//  NMOS undocumented ANE (also XAA): A = (A OR kUnstableConstant) AND X AND
//  operand. See kUnstableConstant for where the result depends on the chip.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::AndXWithUnstableA (Cpu & cpu, Byte operand)
{
    Load (cpu, cpu.A, (Byte) ((cpu.A | kUnstableConstant) & cpu.X & operand));
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadAXWithUnstableA
//
//  NMOS undocumented LXA (also LAX #imm): A = X = (A OR kUnstableConstant) AND
//  operand. See kUnstableConstant for where the result depends on the chip.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::LoadAXWithUnstableA (Cpu & cpu, Byte operand)
{
    LoadAccumulatorAndX (cpu, (Byte) ((cpu.A | kUnstableConstant) & operand));
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetHighByteStore
//
//  The byte SHA, SHX, SHY and TAS store: `value` AND the high byte of the
//  target address plus one, where the address is the one before indexing.
//  Returns the address written to. When indexing crosses a page, the stored
//  byte also replaces the high byte of that address.
//
//  On a real 6502 the AND is lost when RDY halts the CPU in the middle of the
//  instruction. Nothing in an Apple II does that in normal operation, so RDY
//  is not modeled.
//
////////////////////////////////////////////////////////////////////////////////

Word CpuOperations::GetHighByteStore (Byte value, Word effectiveAddress, Byte index, Byte & stored)
{
    static constexpr Word  kPageMask   = 0xFF00;
    static constexpr Word  kOffsetMask = 0x00FF;
    static constexpr int   kByteBits   = 8;



    Word  baseAddress = (Word) (effectiveAddress - index);



    stored = (Byte) (value & ((baseAddress >> kByteBits) + 1));

    if ((baseAddress & kPageMask) != (effectiveAddress & kPageMask))
    {
        effectiveAddress = (Word) ((stored << kByteBits) | (effectiveAddress & kOffsetMask));
    }

    return effectiveAddress;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StoreAndHighByte
//
//  The store shared by SHA, SHX, SHY and TAS: see GetHighByteStore.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::StoreAndHighByte (Cpu & cpu, Byte value, Word effectiveAddress, Byte index)
{
    Byte  stored  = 0;
    Word  address = GetHighByteStore (value, effectiveAddress, index, stored);



    cpu.WriteByte (address, stored, cpu.GetLastCycle());
}





////////////////////////////////////////////////////////////////////////////////
//
//  StoreAXAndHighByte
//
//  NMOS undocumented SHA (also AHX): see StoreAndHighByte. No flags.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::StoreAXAndHighByte (Cpu & cpu, Word effectiveAddress)
{
    StoreAndHighByte (cpu, cpu.A & cpu.X, effectiveAddress, cpu.Y);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StoreXAndHighByte
//
//  NMOS undocumented SHX: see StoreAndHighByte. No flags.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::StoreXAndHighByte (Cpu & cpu, Word effectiveAddress)
{
    StoreAndHighByte (cpu, cpu.X, effectiveAddress, cpu.Y);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StoreYAndHighByte
//
//  NMOS undocumented SHY: see StoreAndHighByte. No flags.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::StoreYAndHighByte (Cpu & cpu, Word effectiveAddress)
{
    StoreAndHighByte (cpu, cpu.Y, effectiveAddress, cpu.X);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSpAndStore
//
//  NMOS undocumented TAS: SP = A AND X, then the store in StoreAndHighByte.
//  No flags.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::SetSpAndStore (Cpu & cpu, Word effectiveAddress)
{
    cpu.SP = cpu.A & cpu.X;

    StoreAndHighByte (cpu, cpu.SP, effectiveAddress, cpu.Y);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Increment
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::Increment (Cpu & cpu, Byte * pRegisterAffected, Word effectiveAddress)
{
    Byte value = pRegisterAffected ? *pRegisterAffected : cpu.ReadForModify (effectiveAddress);



    value++;

    if (pRegisterAffected)
    {
        *pRegisterAffected = value;
    }
    else
    {
        cpu.WriteByte (effectiveAddress, value, cpu.GetLastCycle());
    }

    cpu.status.flags.zero     = value == 0;
    cpu.status.flags.negative = (bool) (value & 0x80);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Jump
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::Jump (Cpu & cpu, Instruction instruction, Word operand)
{
    constexpr Word  kJumpBytes = 3;
    Word            from       = static_cast<Word> (cpu.PC - kJumpBytes);



    cpu.PC = operand;

    cpu.m_fetchObservers.ObserveJump (from, operand);
}





////////////////////////////////////////////////////////////////////////////////
//
//  JumpSubroutine
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::JumpSubroutine (Cpu & cpu, Word operand)
{
    Byte  hi = 0;



    // On the real 6502, JSR reads the low operand byte, pushes the return
    // address, then reads the high operand byte. If the stack overlaps the
    // operand, the push can overwrite the high byte before it's read.
    Word hiByteAddr = cpu.PC - 1;
    Byte lo         = (Byte) operand;

    cpu.PushWord (cpu.PC - 1, Cpu::kSubroutinePushCycle);

    hi = cpu.ReadByte (hiByteAddr, Cpu::kSubroutineHighCycle);
    cpu.PC  = lo | ((Word) hi << 8);

    cpu.m_fetchObservers.ObserveCall (cpu.PC);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Load
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::Load (Cpu & cpu, Byte & registerAffected, Byte operand)
{
    registerAffected = operand;

    cpu.status.flags.zero     = registerAffected == 0;
    cpu.status.flags.negative = (bool) (registerAffected & 0x80);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Or
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::Or (Cpu & cpu, Byte operand)
{
    cpu.A |= operand;

    cpu.status.flags.zero     = cpu.A == 0;
    cpu.status.flags.negative = (bool) (cpu.A & 0x80);
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoOperation
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::NoOperation (Cpu & /*cpu*/)
{
    // Intentionally empty: NOP has no observable effect.
}





////////////////////////////////////////////////////////////////////////////////
//
//  Push
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::Push (Cpu & cpu, Byte * pSourceRegister)
{
    Byte value = *pSourceRegister;



    // PHP pushes the status register with the Break and AlwaysOne bits set.
    if (pSourceRegister == &cpu.status.status)
    {
        value |= 0x30;
    }

    cpu.PushByte (value, Cpu::kPushCycle);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Pull
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::Pull (Cpu & cpu, Byte * pDestinationRegister)
{
    Byte value = cpu.PopByte (Cpu::kPullCycle);



    if (pDestinationRegister == &cpu.status.status)
    {
        // PLP: pull processor status. Break and AlwaysOne bits are not affected
        // in the actual status register (per 6502 hardware behavior).
        Byte preserved = cpu.status.status & 0x30;

        cpu.LatchIrqMask();
        cpu.status.status = (value & ~0x30) | preserved;
        cpu.m_fetchObservers.ObserveIrqMask (cpu.m_latchedIrqMask, cpu.status.flags.interruptDisable != 0);
    }
    else
    {
        *pDestinationRegister     = value;
        cpu.status.flags.zero     = value == 0;
        cpu.status.flags.negative = (bool) (value & 0x80);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReturnFromInterrupt
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::ReturnFromInterrupt (Cpu & cpu)
{
    Byte pulled      = cpu.PopByte (Cpu::kPullCycle);
    Byte preserved   = cpu.status.status & 0x30;
    bool wasDisabled = cpu.status.flags.interruptDisable != 0;



    cpu.status.status = (pulled & ~0x30) | preserved;

    cpu.PC = cpu.PopWord (Cpu::kPullCycle + 1);

    cpu.m_fetchObservers.ObserveReturn          (cpu.PC);
    cpu.m_fetchObservers.ObserveInterruptReturn (wasDisabled, cpu.status.flags.interruptDisable != 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReturnFromSubroutine
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::ReturnFromSubroutine (Cpu & cpu)
{
    cpu.PC = cpu.PopWord (Cpu::kPullCycle) + 1;

    cpu.m_fetchObservers.ObserveReturn (cpu.PC);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetIrqMask
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::SetIrqMask (Cpu & cpu, bool isDisabled)
{
    cpu.LatchIrqMask();
    cpu.status.flags.interruptDisable = isDisabled ? 1 : 0;
    cpu.m_fetchObservers.ObserveIrqMask (cpu.m_latchedIrqMask, isDisabled);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetFlag
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::SetFlag (Cpu & cpu, Instruction instruction)
{
    switch (instruction.asByte)
    {
    case 0x18: cpu.status.flags.carry            = 0; break;  // CLC
    case 0x38: cpu.status.flags.carry            = 1; break;  // SEC
    case 0x58: SetIrqMask (cpu, false);                    break;  // CLI
    case 0x78: SetIrqMask (cpu, true);                     break;  // SEI
    case 0xB8: cpu.status.flags.overflow         = 0; break;  // CLV
    case 0xD8: cpu.status.flags.decimal          = 0; break;  // CLD
    case 0xF8: cpu.status.flags.decimal          = 1; break;  // SED
    default:                                          break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Transfer
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::Transfer (Cpu & cpu, Byte * pSourceRegister, Byte * pDestinationRegister)
{
    *pDestinationRegister = *pSourceRegister;

    // TXS (destination is SP) does not affect any flags.
    if (pDestinationRegister != &cpu.SP)
    {
        cpu.status.flags.zero     = *pDestinationRegister == 0;
        cpu.status.flags.negative = (bool) (*pDestinationRegister & 0x80);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RotateLeft
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::RotateLeft (Cpu & cpu, Byte * pRegisterAffected, Word effectiveAddress)
{
    Byte value         = pRegisterAffected ? *pRegisterAffected : cpu.ReadForModify (effectiveAddress);
    Byte originalValue = value;



    value <<= 1;
    value  |= cpu.status.flags.carry;

    if (pRegisterAffected)
    {
        *pRegisterAffected = value;
    }
    else
    {
        cpu.WriteByte (effectiveAddress, value, cpu.GetLastCycle());
    }

    cpu.status.flags.carry    = originalValue >> 7;
    cpu.status.flags.zero     = value == 0;
    cpu.status.flags.negative = (bool) (value & 0x80);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RotateRight
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::RotateRight (Cpu & cpu, Byte * pRegisterAffected, Word effectiveAddress)
{
    Byte value         = pRegisterAffected ? *pRegisterAffected : cpu.ReadForModify (effectiveAddress);
    Byte originalValue = value;



    value >>= 1;
    value  |= cpu.status.flags.carry << 7;

    if (pRegisterAffected)
    {
        *pRegisterAffected = value;
    }
    else
    {
        cpu.WriteByte (effectiveAddress, value, cpu.GetLastCycle());
    }

    cpu.status.flags.carry    = originalValue & 1;
    cpu.status.flags.zero     = value == 0;
    cpu.status.flags.negative = (bool) (value & 0x80);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShiftLeft
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::ShiftLeft (Cpu & cpu, Byte * pRegisterAffected, Word effectiveAddress)
{
    // Rotate a 0 into bit 0
    cpu.status.flags.carry = 0;
    RotateLeft (cpu, pRegisterAffected, effectiveAddress);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShiftRight
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::ShiftRight (Cpu & cpu, Byte * pRegisterAffected, Word effectiveAddress)
{
    // Rotate a 0 into bit 7
    cpu.status.flags.carry = 0;
    RotateRight (cpu, pRegisterAffected, effectiveAddress);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Store
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::Store (Cpu & cpu, Byte & registerAffected, Word effectiveAddress)
{
    cpu.WriteByte (effectiveAddress, registerAffected, cpu.GetLastCycle());
}





////////////////////////////////////////////////////////////////////////////////
//
//  SubtractWithCarry
//
//  SBC, and NOT a mirror of AddWithCarry despite the symmetry the names
//  suggest. Every flag here -- V, N, Z and C -- comes from the BINARY
//  subtraction even in decimal mode; only the stored A is BCD-adjusted. ADC
//  computes N and V from a decimal intermediate. That asymmetry is real NMOS
//  6502 behavior, not an oversight, which is why the flags are set once up
//  front and the decimal branch touches nothing but A.
//
//  Carry is an inverted BORROW: set means no borrow occurred, so it is read in
//  as `!carry` and written back as the sign bit of the 16-bit difference being
//  clear. A caller that forgets to SEC first subtracts one too many.
//
//  The nibble corrections work downward -- the low nibble borrows $06 and
//  propagates -$10 into the high one, which then borrows $60 -- mirroring the
//  upward cascade in ADC.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::SubtractWithCarry (Cpu & cpu, Byte operand)
{
    Byte borrowIn   = !cpu.status.flags.carry;
    Word difference = cpu.A - operand - borrowIn;



    // On NMOS 6502, V, N, Z, C are all from the binary subtraction,
    // even in decimal mode. Only the result (A) is BCD-adjusted.
    cpu.status.flags.overflow =
        ((cpu.A ^ difference) & 0x80) &&           // Result sign differs from A
        ((cpu.A ^ operand) & 0x80);                 // A and operand have different signs

    cpu.status.flags.carry    = !(difference & 0x8000);
    cpu.status.flags.zero     = (Byte) difference == 0;
    cpu.status.flags.negative = (bool) (difference & 0x80);

    if (cpu.status.flags.decimal)
    {
        int  hi = 0;

        // BCD subtract: adjust low nibble then high nibble (NMOS 6502 algorithm).
        int lo = (int) (cpu.A & 0x0F) - (int) (operand & 0x0F) - (int) borrowIn;

        if (lo < 0)
        {
            lo = ((lo - 0x06) & 0x0F) - 0x10;
        }

        hi = (int) (cpu.A & 0xF0) - (int) (operand & 0xF0) + lo;

        if (hi < 0)
        {
            hi -= 0x60;
        }

        cpu.A = (Byte) (hi & 0xFF);
    }
    else
    {
        cpu.A = (Byte) difference;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Xor
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::Xor (Cpu & cpu, Byte operand)
{
    cpu.A ^= operand;

    cpu.status.flags.zero     = cpu.A == 0;
    cpu.status.flags.negative = (bool) (cpu.A & 0x80);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StoreZero
//
//  65C02 STZ: store $00 to memory. Affects no flags.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::StoreZero (Cpu & cpu, Word effectiveAddress)
{
    cpu.WriteByte (effectiveAddress, 0, cpu.GetLastCycle());
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestAndSetBits
//
//  65C02 TSB: Z from (A & memory), then set the A bits in memory.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::TestAndSetBits (Cpu & cpu, Word effectiveAddress)
{
    Byte value = cpu.ReadForModify (effectiveAddress);



    cpu.status.flags.zero = (cpu.A & value) == 0;

    cpu.WriteByte (effectiveAddress, static_cast<Byte> (value | cpu.A), cpu.GetLastCycle());
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestAndResetBits
//
//  65C02 TRB: Z from (A & memory), then clear the A bits in memory.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::TestAndResetBits (Cpu & cpu, Word effectiveAddress)
{
    Byte value = cpu.ReadForModify (effectiveAddress);



    cpu.status.flags.zero = (cpu.A & value) == 0;

    cpu.WriteByte (effectiveAddress, static_cast<Byte> (value & ~cpu.A), cpu.GetLastCycle());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResetMemoryBit
//
//  65C02 RMBn: clear bit n (from the opcode) of the memory byte. No flags.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::ResetMemoryBit (Cpu & cpu, Instruction instruction, Word effectiveAddress)
{
    Byte bit   = (instruction.asByte >> 4) & 0x07;
    Byte value = cpu.ReadForModify (effectiveAddress);



    value &= static_cast<Byte> (~(1 << bit));

    cpu.WriteByte (effectiveAddress, value, cpu.GetLastCycle());
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetMemoryBit
//
//  65C02 SMBn: set bit n (from the opcode) of the memory byte. No flags.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::SetMemoryBit (Cpu & cpu, Instruction instruction, Word effectiveAddress)
{
    Byte bit   = (instruction.asByte >> 4) & 0x07;
    Byte value = cpu.ReadForModify (effectiveAddress);



    value |= static_cast<Byte> (1 << bit);

    cpu.WriteByte (effectiveAddress, value, cpu.GetLastCycle());
}





////////////////////////////////////////////////////////////////////////////////
//
//  BitBranchReset
//
//  65C02 BBRn: branch to target if bit n of the tested byte is clear.
//
//  It is a branch, so it pays a branch's cycles: five to test and not take it,
//  six taken, seven taken to another page.
//
//  Sources: Bruce Clark, "65C02 Opcodes" (6502.org), which gives BBR/BBS one
//  additional cycle for a taken branch within the page and two for a taken
//  branch to a different page; and the oxyron.de 65C02 opcode matrix, which
//  lists them as zpr 5 under the same conditional-branch rule.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::BitBranchReset (Cpu & cpu, Instruction instruction, Byte value, Word target)
{
    Byte bit = (instruction.asByte >> 4) & 0x07;



    if ((value & (1 << bit)) == 0)
    {
        ChargeBranchCycles (cpu, target);

        cpu.PC = target;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BitBranchSet
//
//  65C02 BBSn: branch to target if bit n of the tested byte is set.
//
//  Same cycle rule as BBRn; see BitBranchReset for the sources.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::BitBranchSet (Cpu & cpu, Instruction instruction, Byte value, Word target)
{
    Byte bit = (instruction.asByte >> 4) & 0x07;



    if ((value & (1 << bit)) != 0)
    {
        ChargeBranchCycles (cpu, target);

        cpu.PC = target;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BranchAlways
//
//  65C02 BRA: unconditional relative branch. Always taken, so it always pays
//  the taken cycle.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::BranchAlways (Cpu & cpu, Word target)
{
    ChargeBranchCycles (cpu, target);

    cpu.PC = target;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BitTestImmediate
//
//  65C02 BIT #imm: affects only the Z flag (N and V are left unchanged, unlike
//  the memory forms of BIT).
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::BitTestImmediate (Cpu & cpu, Byte operand)
{
    cpu.status.flags.zero = (cpu.A & operand) == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddWithCarryCmos
//
//  65C02 ADC. Binary mode matches NMOS. Decimal mode sets N/Z from the final
//  BCD result (valid, unlike NMOS) and costs one extra cycle.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::AddWithCarryCmos (Cpu & cpu, const Microcode & microcode, Byte operand, Word effectiveAddress)
{
    Byte carryIn   = cpu.status.flags.carry;
    Byte originalA = cpu.A;
    Word sum       = cpu.A + operand + carryIn;



    if (cpu.status.flags.decimal)
    {
        Word  lo = (originalA & 0x0F) + (operand & 0x0F) + carryIn;
        Word  hi = 0;

        if (lo > 0x09)
        {
            lo += 0x06;
        }

        hi = (originalA & 0xF0) + (operand & 0xF0) + (lo > 0x0F ? 0x10 : 0x00);

        // V is from the pre-correction intermediate, as on NMOS.
        cpu.status.flags.overflow = ((~(originalA ^ operand)) & (originalA ^ hi) & 0x80) != 0;

        if (hi > 0x90)
        {
            hi += 0x60;
        }

        cpu.A                     = (Byte) ((hi & 0xF0) | (lo & 0x0F));
        cpu.status.flags.carry    = hi > 0xFF;
        cpu.status.flags.zero     = cpu.A == 0;
        cpu.status.flags.negative = (bool) (cpu.A & 0x80);

        ChargeDecimalCycle (cpu, microcode, effectiveAddress);
    }
    else
    {
        cpu.A                     = (Byte) sum;
        cpu.status.flags.carry    = sum > 0xFF;
        cpu.status.flags.zero     = cpu.A == 0;
        cpu.status.flags.negative = (bool) (cpu.A & 0x80);
        cpu.status.flags.overflow = ((~(originalA ^ operand)) & (originalA ^ cpu.A) & 0x80) != 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChargeDecimalCycle
//
//  The cycle a 65C02 ADC or SBC adds in decimal mode. The CPU reads the operand
//  again on it.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::ChargeDecimalCycle (Cpu & cpu, const Microcode & microcode, Word effectiveAddress)
{
    cpu.m_lastCycles++;

    if (microcode.targetAccess == Microcode::TargetAccess::Read)
    {
        cpu.ReadUnused (effectiveAddress, cpu.GetLastCycle());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SubtractWithCarryCmos
//
//  65C02 SBC. C and V are from the binary subtraction (as on NMOS); N and Z
//  reflect the final BCD result in decimal mode, which costs one extra cycle.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::SubtractWithCarryCmos (Cpu & cpu, const Microcode & microcode, Byte operand, Word effectiveAddress)
{
    Byte borrowIn   = !cpu.status.flags.carry;
    Word difference = cpu.A - operand - borrowIn;



    cpu.status.flags.overflow =
        ((cpu.A ^ difference) & 0x80) &&
        ((cpu.A ^ operand) & 0x80);
    cpu.status.flags.carry = !(difference & 0x8000);

    if (cpu.status.flags.decimal)
    {
        Byte originalA = cpu.A;
        int  loRaw     = (int) (originalA & 0x0F) - (int) (operand & 0x0F) - (int) borrowIn;
        int  loBorrow  = loRaw < 0 ? 1 : 0;
        int  lo        = loRaw - (loBorrow ? 0x06 : 0);

        // The high nibble takes a multi-nibble borrow (lo >> 4) so an invalid-BCD
        // low nibble propagates its full borrow, but the -$60 correction is decided
        // by the *binary* high borrow (before that extra borrow) — matching the
        // Synertek 65C02 silicon captured by Harte's synertek65c02 vectors.
        int  hiBinary  = (int) (originalA >> 4) - (int) (operand >> 4) - loBorrow;
        int  hi        = (int) (originalA >> 4) - (int) (operand >> 4) + (lo >> 4);

        if (hiBinary < 0)
        {
            hi -= 0x06;
        }

        cpu.A                     = (Byte) (((hi & 0x0F) << 4) | (lo & 0x0F));
        cpu.status.flags.zero     = cpu.A == 0;
        cpu.status.flags.negative = (bool) (cpu.A & 0x80);

        ChargeDecimalCycle (cpu, microcode, effectiveAddress);
    }
    else
    {
        cpu.A                     = (Byte) difference;
        cpu.status.flags.zero     = (Byte) difference == 0;
        cpu.status.flags.negative = (bool) (difference & 0x80);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakCmos
//
//  65C02 BRK: as NMOS, but clears the decimal flag on entry to the handler.
//
////////////////////////////////////////////////////////////////////////////////

void CpuOperations::BreakCmos (Cpu & cpu)
{
    cpu.m_fetchObservers.ObserveBreak (cpu.status.flags.interruptDisable != 0);

    cpu.status.flags.brk = 1;

    cpu.PushWord (cpu.PC + 1, Cpu::kPushCycle);
    cpu.PushByte (cpu.status.status, Cpu::kPushCycle + 2);

    cpu.status.flags.interruptDisable = 1;
    cpu.status.flags.decimal          = 0;
    cpu.PC                            = cpu.ReadWord (cpu.irqVector, Cpu::kVectorCycle);
}
