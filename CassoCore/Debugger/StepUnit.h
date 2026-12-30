#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  StepUnit
//
//  What one step of the debugger runs: a 6502 instruction, a p-code instruction
//  of Apple Pascal, or a line of source. A step runs a 6502 instruction where
//  the unit chosen has no meaning.
//
////////////////////////////////////////////////////////////////////////////////

enum class StepUnit
{
    Instruction,
    PCode,
    SourceLine,
};
