#include "Pch.h"

#include "Debugger/Pascal/PascalListingLines.h"

#include "Debugger/Pascal/PCodeStackTracker.h"
#include "Debugger/Pascal/PascalCodeImage.h"
#include "Debugger/Pascal/PascalListingReader.h"





//  A FOR's increment: the variable, one, ADI or SBI, and the store.
static constexpr size_t  s_kIncrementSteps = 4;



//  The words after which a new statement starts, or that end one.
static constexpr std::string_view  s_kSeparators[] =
{
    ";", "THEN", "DO", "ELSE", "BEGIN", "REPEAT", "OF", "END",
};



//  The words that start a statement whose code ends with a test or a store.
static constexpr std::string_view  s_kTests[] =
{
    "IF", "WHILE", "UNTIL", "CASE", "WITH",
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingLines::HasToken
//
////////////////////////////////////////////////////////////////////////////////

bool PascalListingLines::HasToken (const std::vector<PascalToken> & tokens, std::string_view word)
{
    return std::ranges::any_of (tokens, [word] (const PascalToken & token) { return token.Is (word); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingLines::NoteTokens
//
//  The tokens of the statement that is unfinished after a line, given those that
//  were before it. A colon outside parentheses ends a label.
//
////////////////////////////////////////////////////////////////////////////////

void PascalListingLines::NoteTokens (const std::vector<PascalToken> & tokens, std::vector<PascalToken> & ioPending, int & ioDepth)
{
    for (const PascalToken & token : tokens)
    {
        bool  isOpen      = token.Is ("(") || token.Is ("[");
        bool  isClose     = token.Is (")") || token.Is ("]");
        bool  isSeparator = std::ranges::any_of (s_kSeparators, [&token] (std::string_view word) { return token.Is (word); });



        ioDepth += isOpen ? 1 : (isClose && ioDepth > 0) ? -1 : 0;

        if (isSeparator || (token.Is (":") && ioDepth == 0))
        {
            ioPending.clear();
            ioDepth = 0;
            continue;
        }

        if (token.Is ("UNTIL"))
        {
            ioPending.clear();
        }

        ioPending.push_back (token);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingLines::GetRows
//
//  The code lines of a segment's procedures. A line of comment or with no text is
//  left out: the compiler doesn't write code while it reads one.
//
////////////////////////////////////////////////////////////////////////////////

void PascalListingLines::GetRows (const PascalListing & listing, int segment, std::map<int, std::vector<Row>> & outRows)
{
    PascalTokenizer           tokenizer;
    std::vector<PascalToken>  tokens;
    std::vector<PascalToken>  pending;
    int                       depth    = 0;



    for (const PascalListingLine & line : listing.lines)
    {
        tokenizer.Tokenize (line.text, tokens);

        if (line.isDeclaration)
        {
            pending.clear();
            depth = 0;
            continue;
        }

        if (tokens.empty())
        {
            continue;
        }

        NoteTokens (tokens, pending, depth);

        if (line.segment == segment)
        {
            outRows[line.procedure].push_back ({ line.number, line.offset, tokens, pending });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingLines::GetSteps
//
////////////////////////////////////////////////////////////////////////////////

void PascalListingLines::GetSteps (const PascalCodeSegment & code, int procedure, const PCodeCalleeTable & callees, std::vector<Step> & outSteps)
{
    PCodeStackTracker       tracker (callees, code.number);
    std::vector<PCodeLine>  lines;



    outSteps.clear();
    code.GetInstructions (procedure, lines);

    for (PCodeLine & line : lines)
    {
        bool  isEmpty = tracker.IsEmpty();



        tracker.Run (line);
        outSteps.push_back ({ std::move (line), isEmpty });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingLines::FindStep
//
//  The first instruction at an offset or after it.
//
////////////////////////////////////////////////////////////////////////////////

size_t PascalListingLines::FindStep (const std::vector<Step> & steps, size_t offset)
{
    auto  found = std::ranges::lower_bound (steps, offset, std::less(), [] (const Step & step) { return step.line.offset; });



    return (size_t) (found - steps.begin());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingLines::SkipStatement
//
//  To the next instruction with an empty stack before it, past the NOPs that align
//  a constant.
//
////////////////////////////////////////////////////////////////////////////////

size_t PascalListingLines::SkipStatement (const std::vector<Step> & steps, size_t at)
{
    while (at < steps.size() && steps[at].line.opcode == (Byte) PCodeOp::Nop)
    {
        at++;
    }

    at = (std::min) (at + 1, steps.size());

    while (at < steps.size() && !steps[at].isStatement)
    {
        at++;
    }

    return at;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingLines::SkipCheck
//
//  Past the check of the I/O result that follows a call.
//
////////////////////////////////////////////////////////////////////////////////

size_t PascalListingLines::SkipCheck (const std::vector<Step> & steps, size_t at)
{
    bool  isCheck = at < steps.size() && steps[at].line.opcode == (Byte) PCodeOp::Csp && steps[at].line.first == (int) PCodeStandard::Ioc;



    return isCheck ? at + 1 : at;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingLines::FindTailEnd
//
//  Where the code of an unfinished statement ends. The compiler writes a standard
//  procedure's code before it reads past the closing parenthesis, and any other
//  statement's last code after.
//
////////////////////////////////////////////////////////////////////////////////

size_t PascalListingLines::FindTailEnd (const std::vector<Step> & steps, size_t at, const std::vector<PascalToken> & pending)
{
    bool  isAssignment = HasToken (pending, ":=");
    bool  isStatement  = at < steps.size() && steps[at].isStatement;
    bool  isTest       = !pending.empty() && std::ranges::any_of (s_kTests, [&pending] (std::string_view word) { return pending.front().Is (word); });
    bool  isWaiting    = false;



    if (pending.empty() || at >= steps.size())
    {
        return at;
    }

    //  The stack is empty between a FOR's first value, its limit, and its
    //  test.
    if (pending.front().Is ("FOR"))
    {
        while (at < steps.size() && steps[at].line.opcode != (Byte) PCodeOp::Fjp)
        {
            at++;
        }

        return (std::min) (at + 1, steps.size());
    }

    isWaiting = isAssignment || isTest || (!pending.back().Is (")") && !pending.back().Is (","));

    if (isStatement && !isWaiting)
    {
        return at;
    }

    return SkipCheck (steps, SkipStatement (steps, at));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingLines::AssignRows
//
//  Each instruction to the row whose code it is, by the offsets and the tails.
//
////////////////////////////////////////////////////////////////////////////////

void PascalListingLines::AssignRows (std::vector<Row> & ioRows, std::vector<Step> & ioSteps)
{
    for (size_t i = 1; i < ioRows.size(); i++)
    {
        size_t  at       = FindStep (ioSteps, (size_t) ioRows[i].offset);
        size_t  previous = ioRows[i - 1].first;



        //  A statement of three lines or more ended where the second one's
        //  code starts.
        ioRows[i].first = (previous > at) ? previous : FindTailEnd (ioSteps, at, ioRows[i - 1].pending);
    }

    for (size_t i = 0; i < ioRows.size(); i++)
    {
        size_t  end = (i + 1 < ioRows.size()) ? ioRows[i + 1].first : ioSteps.size();



        for (size_t at = ioRows[i].first; at < end; at++)
        {
            ioSteps[at].row = i;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingLines::IsIncrement
//
//  Whether the four instructions before a jump add one to a variable or take one
//  from it.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalListingLines::IsIncrement (const std::vector<Step> & steps, size_t jump)
{
    const Step  * first = (jump >= s_kIncrementSteps) ? &steps[jump - s_kIncrementSteps] : nullptr;



    if (first == nullptr || !first->isStatement)
    {
        return false;
    }

    return first[1].line.opcode == 1 && (first[2].line.opcode == (Byte) PCodeOp::Adi || first[2].line.opcode == (Byte) PCodeOp::Sbi) &&
           !first[3].isStatement && steps[jump].isStatement;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingLines::MoveLoopEnds
//
//  A program's code past its exit starts its units and jumps back to its first
//  line, which is not a loop.
//
////////////////////////////////////////////////////////////////////////////////

void PascalListingLines::MoveLoopEnds (const std::vector<Row> & rows, size_t exit, std::vector<Step> & ioSteps)
{
    for (size_t at = 0; at < ioSteps.size() && ioSteps[at].line.offset < exit; at++)
    {
        const PCodeLine  & jump   = ioSteps[at].line;
        bool               isBack = !jump.isCase && jump.opcode == (Byte) PCodeOp::Ujp && jump.target.has_value() && *jump.target <= jump.offset;
        size_t             loop   = 0;
        size_t             first  = at;
        bool               isFor  = false;



        if (!isBack)
        {
            continue;
        }

        loop = ioSteps[FindStep (ioSteps, *jump.target)].row;

        isFor = HasToken (rows[loop].tokens, "FOR") && IsIncrement (ioSteps, at);

        //  The other jumps back are those of a GOTO.
        if (loop >= ioSteps[at].row || (!isFor && !HasToken (rows[loop].tokens, "WHILE")))
        {
            continue;
        }

        if (isFor)
        {
            first                  = at - s_kIncrementSteps;
            ioSteps[first].isStart = true;
        }

        for (size_t i = first; i <= at; i++)
        {
            ioSteps[i].row = loop;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingLines::MoveJumps
//
//  A jump forward at the start of a row that begins with END, ELSE or UNTIL is the
//  end of the statement before it. The XJP a CASE's first jump goes to, the jump
//  for a value with no label, and the table are the row's with that jump.
//
////////////////////////////////////////////////////////////////////////////////

void PascalListingLines::MoveJumps (const std::vector<Row> & rows, std::vector<Step> & ioSteps)
{
    for (size_t at = 0; at < ioSteps.size(); at++)
    {
        const PCodeLine    & jump      = ioSteps[at].line;
        size_t               row       = ioSteps[at].row;
        bool                 isForward = !jump.isCase && jump.opcode == (Byte) PCodeOp::Ujp && jump.target.has_value() && *jump.target > jump.offset;
        const PascalToken  & word      = rows[row].tokens.front();
        size_t               target    = 0;



        if (!isForward)
        {
            continue;
        }

        if (at == rows[row].first && at > 0 && (word.Is ("END") || word.Is ("ELSE") || word.Is ("UNTIL")))
        {
            ioSteps[at].row = ioSteps[at - 1].row;
        }

        target = FindStep (ioSteps, *jump.target);

        if (target >= ioSteps.size() || ioSteps[target].line.opcode != (Byte) PCodeOp::Xjp || ioSteps[target].line.isCase)
        {
            continue;
        }

        ioSteps[target].row = ioSteps[at].row;

        for (size_t i = target + 1; i < ioSteps.size() && (i == target + 1 || ioSteps[i].line.isCase); i++)
        {
            ioSteps[i].row = ioSteps[at].row;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingLines::AddRanges
//
////////////////////////////////////////////////////////////////////////////////

void PascalListingLines::AddRanges (
    const PascalListing           & listing,
    int                             listingSegment,
    const PascalCodeSegment       & code,
    const PCodeCalleeTable        & callees,
    std::vector<PascalLineRange>  & ioRanges)
{
    std::map<int, std::vector<Row>>  procedures;
    std::vector<Step>                steps;



    GetRows (listing, listingSegment, procedures);

    for (auto & [procedure, rows] : procedures)
    {
        std::set<size_t>  started;



        GetSteps (code, procedure, callees, steps);

        if (steps.empty())
        {
            continue;
        }

        AssignRows   (rows, steps);
        MoveLoopEnds (rows, code.FindProcedure (procedure)->exit - code.FindProcedure (procedure)->enter, steps);
        MoveJumps    (rows, steps);

        for (size_t at = 0; at < steps.size(); at++)
        {
            const Step      & step    = steps[at];
            size_t            row     = step.row;
            bool              isStart = step.isStart || (at >= rows[row].first && started.insert (row).second);
            PascalLineRange   range;



            if (at > 0 && !isStart && steps[at - 1].row == row)
            {
                ioRanges.back().end = (int) (step.line.offset + step.line.bytes.size());
                continue;
            }

            range.first   = { code.hash, code.number, procedure, (int) step.line.offset };
            range.end     = (int) (step.line.offset + step.line.bytes.size());
            range.line    = rows[row].line;
            range.isStart = isStart;
            ioRanges.push_back (range);
        }
    }
}
