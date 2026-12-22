#include "Pch.h"

#include "Debugger/InstructionSemantics.h"





#define F_C  InstructionSemantics::kCarry
#define F_Z  InstructionSemantics::kZero
#define F_I  InstructionSemantics::kIrqOff
#define F_D  InstructionSemantics::kDecimal
#define F_B  InstructionSemantics::kBreak
#define F_V  InstructionSemantics::kOverflow
#define F_N  InstructionSemantics::kNegative
#define F_NZ (F_N | F_Z)
#define F_ALL (F_C | F_Z | F_I | F_D | F_B | F_V | F_N)

#define R_A  InstructionSemantics::kAccumulator
#define R_X  InstructionSemantics::kIndexX
#define R_Y  InstructionSemantics::kIndexY
#define R_S  InstructionSemantics::kStackPointer



//  One row per operation: the flags it reads, the flags it writes, and the
//  registers it reads and writes that the microcode row has no pointer to.
//  The index register an addressing mode uses isn't in the row.
//
//  Read as: adding takes the carry in and decimal mode decides how, and it
//  leaves N, V, Z and C behind, working on A at both ends.
static constexpr struct
{
    Microcode::Operation  operation;
    Byte                  reads;
    Byte                  writes;
    Byte                  readsRegisters;
    Byte                  writesRegisters;
}  s_kEffects[] =
{
    { Microcode::AddWithCarry,          F_C | F_D, F_N | F_V | F_Z | F_C, R_A,       R_A             },
    { Microcode::SubtractWithCarry,     F_C | F_D, F_N | F_V | F_Z | F_C, R_A,       R_A             },
    { Microcode::AddWithCarryCmos,      F_C | F_D, F_N | F_V | F_Z | F_C, R_A,       R_A             },
    { Microcode::SubtractWithCarryCmos, F_C | F_D, F_N | F_V | F_Z | F_C, R_A,       R_A             },

    { Microcode::And,                   0,         F_NZ,                  R_A,       R_A             },
    { Microcode::Or,                    0,         F_NZ,                  R_A,       R_A             },
    { Microcode::Xor,                   0,         F_NZ,                  R_A,       R_A             },

    //  A compare works on the register its row points at, so no accumulator
    //  of its own.
    { Microcode::Compare,               0,         F_N | F_Z | F_C,       0,         0               },

    { Microcode::Load,                  0,         F_NZ,                  0,         0               },
    { Microcode::Store,                 0,         0,                     0,         0               },
    { Microcode::StoreZero,             0,         0,                     0,         0               },
    { Microcode::Transfer,              0,         F_NZ,                  0,         0               },

    { Microcode::Increment,             0,         F_NZ,                  0,         0               },
    { Microcode::Decrement,             0,         F_NZ,                  0,         0               },

    { Microcode::ShiftLeft,             0,         F_NZ | F_C,            0,         0               },
    { Microcode::ShiftRight,            0,         F_NZ | F_C,            0,         0               },
    { Microcode::RotateLeft,            F_C,       F_NZ | F_C,            0,         0               },
    { Microcode::RotateRight,           F_C,       F_NZ | F_C,            0,         0               },

    { Microcode::BitTest,               0,         F_N | F_V | F_Z,       R_A,       0               },
    { Microcode::BitTestImmediate,      0,         F_Z,                   R_A,       0               },

    //  A branch reads the flag it tests. WHICH flag is in the opcode itself,
    //  not here: the caller reads it off the instruction.
    { Microcode::Branch,                0,         0,                     0,         0               },
    { Microcode::BranchAlways,          0,         0,                     0,         0               },
    { Microcode::BitBranchReset,        0,         0,                     0,         0               },
    { Microcode::BitBranchSet,          0,         0,                     0,         0               },

    //  SetFlag covers CLC, SEC, CLI, SEI, CLD, SED and CLV. WHICH flag is in
    //  the opcode, so the caller works it out the same way.
    { Microcode::SetFlag,               0,         0,                     0,         0               },

    { Microcode::Jump,                  0,         0,                     0,         0               },
    { Microcode::JumpSubroutine,        0,         0,                     0,         0               },
    { Microcode::ReturnFromSubroutine,  0,         0,                     0,         0               },
    { Microcode::ReturnFromInterrupt,   0,         F_ALL,                 0,         0               },
    { Microcode::Break,                 0,         F_I | F_B,             0,         0               },
    { Microcode::BreakCmos,             0,         F_I | F_B | F_D,       0,         0               },
    { Microcode::NoOperation,           0,         0,                     0,         0               },

    //  A push or pull moves the register its row points at. Pulling A sets
    //  the two flags; pulling the status register sets them all, and that
    //  row's destination IS the status register, so it is left to the caller.
    { Microcode::Push,                  0,         0,                     0,         0               },
    { Microcode::Pull,                  0,         F_NZ,                  0,         0               },

    { Microcode::TestAndSetBits,        0,         F_Z,                   R_A,       0               },
    { Microcode::TestAndResetBits,      0,         F_Z,                   R_A,       0               },
    { Microcode::ResetMemoryBit,        0,         0,                     0,         0               },
    { Microcode::SetMemoryBit,          0,         0,                     0,         0               },

    //  The undocumented instructions, each the sum of the two steps it
    //  fuses: a memory step and an ALU step that owns the flags.
    { Microcode::StoreAccumulatorAndX,  0,         0,                     R_A | R_X, 0               },
    { Microcode::LoadAccumulatorAndX,   0,         F_NZ,                  0,         R_A | R_X       },
    { Microcode::DecrementAndCompare,   0,         F_N | F_Z | F_C,       R_A,       0               },
    { Microcode::ShiftLeftAndOr,        0,         F_NZ | F_C,            R_A,       R_A             },
    { Microcode::RotateLeftAndAnd,      F_C,       F_NZ | F_C,            R_A,       R_A             },
    { Microcode::ShiftRightAndXor,      0,         F_NZ | F_C,            R_A,       R_A             },
    { Microcode::RotateRightAndAdd,     F_C | F_D, F_N | F_V | F_Z | F_C, R_A,       R_A             },
    { Microcode::IncrementAndSubtract,  F_C | F_D, F_N | F_V | F_Z | F_C, R_A,       R_A             },
    { Microcode::AndToCarry,            0,         F_NZ | F_C,            R_A,       R_A             },
    { Microcode::AndAndShiftRight,      0,         F_NZ | F_C,            R_A,       R_A             },
    { Microcode::AndAndRotateRight,     F_C | F_D, F_N | F_V | F_Z | F_C, R_A,       R_A             },
    { Microcode::SubtractFromAAndX,     0,         F_N | F_Z | F_C,       R_A | R_X, R_X             },
    { Microcode::AndWithStackPointer,   0,         F_NZ,                  R_S,       R_A | R_X | R_S },
    { Microcode::AndXWithUnstableA,     0,         F_NZ,                  R_A | R_X, R_A             },
    { Microcode::LoadAXWithUnstableA,   0,         F_NZ,                  R_A,       R_A | R_X       },
    { Microcode::StoreAXAndHighByte,    0,         0,                     R_A | R_X, 0               },
    { Microcode::StoreXAndHighByte,     0,         0,                     R_X,       0               },
    { Microcode::StoreYAndHighByte,     0,         0,                     R_Y,       0               },
    { Microcode::SetSpAndStore,         0,         0,                     R_A | R_X, R_S             },
};



//  The operations that work on the register their row points at when the
//  addressing mode gives them no memory to work on.
static constexpr Microcode::Operation  s_kRegisterOperations[] =
{
    Microcode::Increment, Microcode::Decrement,
    Microcode::ShiftLeft, Microcode::ShiftRight, Microcode::RotateLeft, Microcode::RotateRight,
};





////////////////////////////////////////////////////////////////////////////////
//
//  InstructionSemantics::Find
//
////////////////////////////////////////////////////////////////////////////////

InstructionSemantics::Effect InstructionSemantics::Find (Microcode::Operation operation)
{
    for (const auto & entry : s_kEffects)
    {
        if (entry.operation == operation)
        {
            return Effect { entry.reads, entry.writes, entry.readsRegisters, entry.writesRegisters };
        }
    }

    return Effect {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  InstructionSemantics::IsRegisterOperation
//
////////////////////////////////////////////////////////////////////////////////

bool InstructionSemantics::IsRegisterOperation (Microcode::Operation operation)
{
    return std::find (std::begin (s_kRegisterOperations), std::end (s_kRegisterOperations), operation) != std::end (s_kRegisterOperations);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InstructionSemantics::IsUnstable
//
////////////////////////////////////////////////////////////////////////////////

bool InstructionSemantics::IsUnstable (Microcode::Operation operation)
{
    return operation == Microcode::AndXWithUnstableA
        || operation == Microcode::LoadAXWithUnstableA
        || operation == Microcode::StoreAXAndHighByte
        || operation == Microcode::StoreXAndHighByte
        || operation == Microcode::StoreYAndHighByte
        || operation == Microcode::SetSpAndStore;
}
