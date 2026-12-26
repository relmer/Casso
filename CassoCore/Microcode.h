#pragma once

#include "GlobalAddressingModes.h"
#include "Group00.h"
#include "Group01.h"
#include "Group10.h"
#include "Instruction.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Microcode
//
//  One instruction's decoded description: what OPERATION it performs, how it
//  ADDRESSES its operand, its size, and its cycle cost.
//
//  Separating the operation from the addressing mode is the whole design. The
//  6502's 256 opcodes are largely a cross product of a few dozen operations
//  and a dozen addressing modes, so describing them as a table of pairs
//  collapses what would otherwise be 256 hand-written cases into one operand
//  fetch and one operation dispatch. Adding an addressing mode to an existing
//  operation costs a table row.
//
//  The undocumented NMOS opcodes fit that model rather than breaking it: each
//  fuses a memory or register step with a following ALU primitive, and the ALU
//  step owns the final flags. Naming them that way (ShiftLeftAndOr for SLO) is
//  what lets them reuse the existing primitives instead of needing bespoke
//  implementations.
//
//  65C02 operations sit in the same enum but are never referenced by the NMOS
//  instruction table, so NMOS dispatch is unaffected by their presence -- one
//  enum serves both cores with no runtime cost to either.
//
////////////////////////////////////////////////////////////////////////////////

class Microcode
{
public:
    enum Operation
    {
        AddWithCarry,
        And,
        BitTest,
        Branch,
        Break,
        Compare,
        Decrement,
        DecrementAndCompare,
        Increment,
        Jump,
        JumpSubroutine,
        Load,
        NoOperation,
        Or,
        Pull,
        Push,
        ReturnFromInterrupt,
        ReturnFromSubroutine,
        RotateLeft,
        RotateRight,
        SetFlag,
        ShiftLeft,
        ShiftRight,
        Store,
        SubtractWithCarry,
        Transfer,
        Xor,

        // NMOS undocumented combined opcodes. Each fuses a memory (or
        // register) step with a following ALU primitive; the ALU step owns
        // the final flags. DCP reuses DecrementAndCompare above.
        StoreAccumulatorAndX,      // SAX = store (A & X); no flags
        LoadAccumulatorAndX,       // LAX = LDA + LDX (same fetched value)
        ShiftLeftAndOr,            // SLO = ASL mem + ORA
        RotateLeftAndAnd,          // RLA = ROL mem + AND
        ShiftRightAndXor,          // SRE = LSR mem + EOR
        RotateRightAndAdd,         // RRA = ROR mem + ADC
        IncrementAndSubtract,      // ISC = INC mem + SBC
        AndToCarry,                // ANC = AND + N into C
        AndAndShiftRight,          // ALR = AND + LSR A
        AndAndRotateRight,         // ARR = AND + ROR A; C and V from the adder
        SubtractFromAAndX,         // SBX = X = (A & X) - operand
        AndWithStackPointer,       // LAS = A = X = SP = mem & SP
        AndXWithUnstableA,         // ANE = A = (A | constant) & X & operand
        LoadAXWithUnstableA,       // LXA = A = X = (A | constant) & operand
        StoreAXAndHighByte,        // SHA = store A & X & (high byte + 1)
        StoreXAndHighByte,         // SHX = store X & (high byte + 1)
        StoreYAndHighByte,         // SHY = store Y & (high byte + 1)
        SetSpAndStore,             // TAS = SP = A & X; store SP & (high byte + 1)

        // 65C02 (CMOS) additions. Never referenced by the NMOS instruction
        // table, so NMOS dispatch is unaffected.
        StoreZero,          // STZ
        TestAndSetBits,     // TSB
        TestAndResetBits,   // TRB
        ResetMemoryBit,     // RMB0-7
        SetMemoryBit,       // SMB0-7
        BitBranchReset,     // BBR0-7
        BitBranchSet,       // BBS0-7
        BranchAlways,       // BRA
        BitTestImmediate,   // BIT #imm (affects Z only)

        // CMOS variants of NMOS operations that differ only in decimal mode /
        // interrupt entry. The 65C02 table points the affected opcodes here;
        // the NMOS ops (AddWithCarry / SubtractWithCarry / Break) are untouched.
        AddWithCarryCmos,       // ADC (decimal N/Z/V correct, +1 cycle)
        SubtractWithCarryCmos,  // SBC (decimal N/Z/V correct, +1 cycle)
        BreakCmos,              // BRK (clears decimal flag on entry)
    };

    // What an instruction does at its effective address. NoAccess is every
    // instruction that has no memory operand there: the implied, immediate,
    // branch and jump forms.
    enum class TargetAccess : Byte
    {
        NoAccess,
        Read,
        Write,
        ReadModifyWrite,
    };

    enum Group
    {
        Group00 = 0b00,
        Group01 = 0b01,
        Group10 = 0b10,

        Misc    = 0x80,
        Invalid = 0xFF,
    };

public:
    Microcode ();

    Microcode (Instruction    instruction, 
               const char   * instructionName, 
               Operation      operation, 
               Byte         * pSourceRegister, 
               Byte         * pDestinationRegister);

    Microcode (Instruction                            instruction, 
               const char                           * instructionName, 
               Operation                              operation, 
               GlobalAddressingMode::AddressingMode   addressingMode, 
               Byte                                 * pSourceRegister, 
               Byte                                 * pDestinationRegister);


public:
    bool                                   isLegal;
    Instruction                            instruction;
    Group                                  group;
    const char                           * instructionName;
    Byte                                 * pSourceRegister;
    Byte                                 * pDestinationRegister;
    Operation                              operation;
    GlobalAddressingMode::AddressingMode   globalAddressingMode;
    Byte                                   baseCycles;

    // Computed from the operation and the addressing mode by
    // Cpu::SetTargetAccess once the table is complete.
    TargetAccess                           targetAccess = TargetAccess::NoAccess;

    // Legal to execute and disassemble, but hidden from the assembler's opcode
    // table. Used for the 65C02 reserved/undefined-opcode NOP fill: those slots
    // really do execute as NOPs on the CMOS part (and must, for conformance), but
    // the only NOP the assembler should ever emit is the canonical $EA -- so these
    // filler entries must not shadow it. Defaults false; set only by the fill.
    bool                                   assemblerHidden = false;

    // Overrides the rule about the indexed page-crossing cycle in
    // Cpu::IndexAddress, for the one family where the two cores disagree at the
    // same opcode.
    //
    // The rule goes by TargetAccess: a read pays the extra cycle only when the
    // page actually crosses, while a store or a read-modify-write pays it every
    // time, so its cost is baked into baseCycles instead. That is right for the
    // NMOS part, where ASL/LSR/ROL/ROR in abs,X always spend seven cycles. The
    // 65C02 spends six unless the page crosses, which no rule keyed on the
    // operation can express -- the operation is identical on both cores and only
    // the timing differs. Defaults false; set only by the CMOS retiming pass.
    bool                                   crossingAPageCostsACycle = false;

    // An indirect instruction whose data access the CPU passes to
    // ResolveExtendedIndirect once the pointer is read: the Apple ///'s
    // extended addressing, where a byte beside the pointer selects the bank
    // of the access. Defaults false; set only by the Apple /// core.
    bool                                   isExtendedIndirect = false;

    // A jump, call, return or software interrupt: it loads PC however it runs,
    // so it is a transfer even when it lands on the next instruction. A branch
    // is not one, since it may not be taken.
    bool                                   isJump                   = false;

private:
    static bool  IsJump (Operation operation);
};
