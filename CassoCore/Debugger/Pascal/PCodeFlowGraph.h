#pragma once

#include "Pch.h"

struct PCodeLine;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeBlock
//
//  Instructions that run in a row: only the first is the target of a jump, and
//  only the last jumps. Offsets are from the procedure's first instruction.
//
////////////////////////////////////////////////////////////////////////////////

struct PCodeBlock
{
    int               first = 0;
    int               end   = 0;
    std::vector<int>  next;          // the first offsets of the blocks that can run after it
};





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeFlowGraph
//
//  The blocks of a procedure and the jumps between them. Code the compiler wrote
//  has every jump land on an instruction of the same procedure, so a jump that
//  doesn't is a sign of code that was changed or damaged.
//
////////////////////////////////////////////////////////////////////////////////

class PCodeFlowGraph
{
public:
    enum class Problem
    {
        None,
        NoReturn,          // the code ends with no return
        Undefined,         // an opcode that isn't one
        JumpOutside,       // of the procedure
        JumpInside,        // of an instruction
    };

    //  `last` is the procedure's return, or null.
    void                             Build      (const std::vector<PCodeLine> & lines, const PCodeLine * last);

    const std::vector<PCodeBlock>  & GetBlocks        () const { return m_blocks; }
    Problem                          GetProblem       () const { return m_problem; }
    int                              GetProblemOffset () const { return m_problemOffset; }
    bool                             IsTarget         (int offset) const { return m_targets.contains (offset); }

    //  The offset of the return.
    int                              GetReturn  () const { return m_return; }

private:
    void  SetProblem  (Problem problem, int offset);
    void  FindTargets (const std::vector<PCodeLine> & lines);
    void  MakeBlocks  (const std::vector<PCodeLine> & lines);

    std::vector<PCodeBlock>  m_blocks;
    std::set<int>            m_targets;
    Problem                  m_problem       = Problem::None;
    int                      m_problemOffset = 0;
    int                      m_return        = 0;
};
