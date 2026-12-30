#pragma once

#include "Debugger/Pascal/PCodeExpressionStack.h"
#include "PCodeDisassembler.h"

class  PCodeCalleeTable;
class  PCodeFlowGraph;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder
//
//  Makes a procedure's statements from its p-code. It runs the instructions in
//  address order on a stack of expressions. The compiler empties the stack at the
//  end of a statement, so a store, a call, or a jump that empties it is one.
//
//  The statements it makes are in a row: PascalStructurer puts them together.
//
////////////////////////////////////////////////////////////////////////////////

class PCodeExpressionBuilder : public PCodeExpressionStack
{
public:
    PCodeExpressionBuilder (PascalTree & tree, const PCodeCalleeTable & callees, int procedure) :
        PCodeExpressionStack (tree, procedure),
        m_callees            (callees)
    {
    }

    //  False for a pattern the compiler doesn't write, at GetFailedOffset.
    bool  Build           (const std::vector<PCodeLine> & lines, const PCodeFlowGraph & graph);
    int   GetFailedOffset () const { return m_failedOffset; }

private:
    //  The operation numbers of the long integer procedure.
    enum class LongOperation
    {
        Adjust      = 0,
        Add         = 2,
        Subtract    = 4,
        Negate      = 6,
        Multiply    = 8,
        Divide      = 10,
        ToString    = 12,
        LengthenA   = 14,     // of the integer under a long integer
        Compare     = 16,
        FromInteger = 18,
        Truncate    = 20,
    };

    static constexpr int  kSegmentScale = 1000;     // a system call as one number: its segment and its procedure

    bool                RunLoad       (const PCodeLine & line, PCodeOp op);
    bool                RunStore      (const PCodeLine & line, PCodeOp op);
    bool                RunPlace      (const PCodeLine & line, PCodeOp op);
    bool                RunInteger    (PCodeOp op);
    bool                RunReal       (PCodeOp op);
    bool                RunSet        (const PCodeLine & line, PCodeOp op);
    bool                RunJump       (const PCodeLine & line, PCodeOp op, const PCodeFlowGraph & graph);
    bool                RunCall       (const PCodeLine & line, PCodeOp op);
    void                RunCompare    (const PCodeLine & line, PCodeOp op);
    void                RunStandard   (PCodeStandard procedure);
    void                RunLong       ();
    void                RunSystem     (int segment, int procedure);
    bool                RunFile       (int segment, int procedure);
    void                RunConcat     ();
    void                RunIoCheck    ();
    void                CallProcedure (int segment, int procedure);
    void                Run           (const PCodeLine & line, const PCodeFlowGraph & graph);
    void                AddTable      (const std::vector<PCodeLine> & lines, size_t & ioIndex);
    void                MergeIo       (const PCodeFlowGraph & graph);

    static bool         IsSamePlace   (const PascalExpression & a, const PascalExpression & b);

    const PCodeCalleeTable  & m_callees;
    int                       m_failedOffset = 0;
};
