#include "Pch.h"

#include "Debugger/Pascal/PCodeUnknownCallees.h"

#include "Debugger/Pascal/PascalCodeImage.h"
#include "Debugger/Pascal/PCodeCalleeTable.h"
#include "Debugger/Pascal/PCodeStackTracker.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeUnknownCallees::IsStatementEnd
//
//  Whether an instruction ends a statement that has nothing on the stack before
//  its operand, with `words` on it. The jump to a case table has the selector.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeUnknownCallees::IsStatementEnd (const std::vector<PCodeLine> & lines, size_t at, int words)
{
    const PCodeLine  & line    = lines[at];
    PCodeOp            op      = (PCodeOp) line.opcode;
    bool               isTable = false;



    if (line.isCase)
    {
        return true;
    }

    if (op == PCodeOp::Ujp && words == 1)
    {
        isTable = std::ranges::any_of (lines, [&] (const PCodeLine & other) { return !other.isCase && (PCodeOp) other.opcode == PCodeOp::Xjp && line.target == other.offset; });
    }

    return PCodeDisassembler::IsReturn (line) || (op == PCodeOp::Ujp && !isTable) || (op == PCodeOp::Fjp && words != 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeUnknownCallees::FindResult
//
//  Runs the rest of the statement with a result on the stack. When the statement
//  takes it, that is the result's size.
//
////////////////////////////////////////////////////////////////////////////////

int PCodeUnknownCallees::FindResult (const PCodeCalleeTable & callees, int segment, const std::vector<PCodeLine> & lines, size_t call)
{
    constexpr int  kMaxResult = 2;



    for (int words = 1; words <= kMaxResult; words++)
    {
        PCodeStackTracker  stack (callees, segment);

        stack.PushWords (words);

        for (size_t i = call + 1; i < lines.size() && stack.IsExact() && !IsStatementEnd (lines, i, stack.GetWords()); i++)
        {
            stack.Run (lines[i]);

            if (stack.IsEmpty() && stack.IsExact())
            {
                return words;
            }
        }
    }

    return 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeUnknownCallees::Scan
//
////////////////////////////////////////////////////////////////////////////////

void PCodeUnknownCallees::Scan (const PascalCodeSegment & segment, const std::vector<PCodeLine> & lines, const PCodeCalleeTable & callees, const PCodeCalleeTable & guesses, Found & ioFound)
{
    PCodeStackTracker  stack (guesses, segment.number);



    for (size_t i = 0; i < lines.size(); i++)
    {
        PCodeOp              op      = (PCodeOp) lines[i].opcode;
        bool                 isOther = op == PCodeOp::Cxp;
        bool                 isCall  = !lines[i].isCase && (isOther || op == PCodeOp::Clp || op == PCodeOp::Cgp || op == PCodeOp::Cip || op == PCodeOp::Cbp);
        std::pair<int, int>  callee  = isOther ? std::pair (lines[i].first, lines[i].second) : std::pair (segment.number, lines[i].first);

        if (isCall && !callees.Find (callee.first, callee.second).has_value() && callee != std::pair (PCodeCalleeTable::kLongIntegerSegment, PCodeCalleeTable::kLongIntegerProcedure))
        {
            int   words  = stack.GetWords();
            int   result = FindResult (guesses, segment.number, lines, i);
            auto  row    = ioFound.try_emplace (callee, PCodeCallee { words, result }).first;

            row->second.parameterWords = (std::min) (row->second.parameterWords, words);
            row->second.resultWords    = (row->second.resultWords == 0 || result == 0) ? (std::max) (row->second.resultWords, result) : (std::min) (row->second.resultWords, result);
        }

        stack.Run (lines[i]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeUnknownCallees::Add
//
////////////////////////////////////////////////////////////////////////////////

void PCodeUnknownCallees::Add (const PascalCodeImage & image, PCodeCalleeTable & ioCallees)
{
    PCodeCalleeTable        guesses = ioCallees;
    std::vector<PCodeLine>  lines;



    for (int pass = 0; pass < kPasses; pass++)
    {
        Found  found;

        for (const PascalCodeSegment & segment : image.GetSegments())
        {
            for (const PascalCodeProcedure & procedure : segment.procedures)
            {
                segment.GetInstructions (procedure.number, lines);
                Scan (segment, lines, ioCallees, guesses, found);
            }
        }

        for (const auto & [callee, words] : found)
        {
            guesses.AddCallee (callee.first, callee.second, words);
        }
    }

    ioCallees = std::move (guesses);
}
