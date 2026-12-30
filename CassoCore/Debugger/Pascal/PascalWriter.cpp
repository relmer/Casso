#include "Pch.h"

#include "Debugger/Pascal/PascalWriter.h"

#include "Disassembler.h"
#include "Debugger/Pascal/PascalLibrary.h"
#include "Debugger/Pascal/PascalRoutine.h"
#include "Debugger/Pascal/PascalTreeWalker.h"





static constexpr const char  * s_kpszInexact = "(* Some types here are unknown, so this procedure's text may not compile. *)";





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::PascalWriter
//
////////////////////////////////////////////////////////////////////////////////

PascalWriter::PascalWriter (
    const PascalCodeImage   & image,
    const PascalTree        & tree,
    const PascalTypeLayout  & layout,
    const Microcode         * instructionSet,
    PascalDecompiledText    & outText,
    const PascalWriter      * first)
    : m_image          (image),
      m_tree           (tree),
      m_layout         (layout),
      m_instructionSet (instructionSet),
      m_text           (outText),
      m_values         (tree, outText.declarations, layout.GetWiths(), layout.GetOthers()),
      m_first          (first)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::Wrap
//
//  A text on as many lines as it needs, broken at a space that isn't in quotes.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> PascalWriter::Wrap (int indent, const std::string & text, int most)
{
    std::vector<std::string>  lines;
    std::string               rest  = text;
    int                       width = most - indent;



    while ((int) rest.size() > width)
    {
        size_t  at       = std::string::npos;
        bool    isQuoted = false;

        for (size_t i = 0; i < rest.size() && ((int) i < width || at == std::string::npos); i++)
        {
            isQuoted = isQuoted != (rest[i] == '\'');
            at       = (rest[i] == ' ' && !isQuoted) ? i : at;
        }

        if (at == std::string::npos)
        {
            break;
        }

        lines.push_back (std::string ((size_t) indent, ' ') + rest.substr (0, at));
        rest    = rest.substr (at + 1);
        indent += (lines.size() == 1) ? kWrapped : 0;
        width   = most - indent;
    }

    lines.push_back (rest.empty() ? rest : std::string ((size_t) indent, ' ') + rest);
    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::Wrap
//
//  A text on a number of lines. One that needs more has longer lines, and one that
//  needs fewer has shorter ones or ends with empty lines.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> PascalWriter::Wrap (int indent, const std::string & text, int most, size_t count)
{
    constexpr int             kStep  = 4;
    std::vector<std::string>  lines  = Wrap (indent, text, most);
    int                       width  = most;



    while (lines.size() > count)
    {
        width += kStep;
        lines  = Wrap (indent, text, width);
    }

    while (lines.size() < count && width > indent + kWrapped + kStep)
    {
        std::vector<std::string>  shorter;

        width  -= kStep;
        shorter = Wrap (indent, text, width);

        if (shorter.size() > count)
        {
            break;
        }

        lines = std::move (shorter);
    }

    lines.resize (count);
    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::AddLine
//
//  Adds a line, and more when it is too long for one. Returns the first one's index.
//
////////////////////////////////////////////////////////////////////////////////

int PascalWriter::AddLine (int indent, const std::string & text)
{
    int                       line  = (int) m_lines.text.size();
    size_t                    index = m_plan.counts.size();
    std::vector<std::string>  lines;



    if (m_first != nullptr && index < m_first->m_plan.counts.size())
    {
        lines = Wrap (indent, text, kMostWidth, (size_t) m_first->m_plan.counts[index]);
    }
    else
    {
        lines = Wrap (indent, text, kMostWidth);
    }

    m_plan.counts.push_back ((int) lines.size());
    m_lines.text.append_range (std::move (lines));
    return line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::AddRange
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::AddRange (int line, int first, int end, bool isStart)
{
    if (end > first)
    {
        m_lines.ranges.push_back ({ m_procedure, first, end, line, isStart });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::AddCode
//
////////////////////////////////////////////////////////////////////////////////

int PascalWriter::AddCode (int indent, const std::string & text, int first, int end, bool isStart)
{
    int  line = AddLine (indent, text);



    AddRange (line, first, end, isStart);
    return line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::InsertLine
//
//  Puts a line before one of the lines of the procedure that was written last.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::InsertLine (int line, int indent, const std::string & text)
{
    m_lines.text.insert (m_lines.text.begin() + line, std::string ((size_t) indent, ' ') + text);

    for (Lines::Range & range : m_lines.ranges)
    {
        range.line += (range.line >= line) ? 1 : 0;
    }

    for (int & each : m_lines.inexact)
    {
        each += (each >= line) ? 1 : 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::SetOption
//
//  Puts the comment that turns a check off or on before a statement whose code is of
//  the other setting. Nothing is needed for a statement with none of the checks.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::SetOption (Option option, const PascalOptionUse & use, int indent)
{
    bool  & isOff = m_isOff[(size_t) option];
    char    code  = (option == Option::Range) ? 'R' : 'I';



    if (use.has && isOff)
    {
        AddLine (indent, std::format ("(*${}+*)", code));
        isOff = false;
    }
    else if (!use.has && use.lacks && !isOff)
    {
        AddLine (indent, std::format ("(*${}-*)", code));
        isOff = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::SetOptions
//
//  True when it added a line.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalWriter::SetOptions (const Statement & statement, int indent)
{
    size_t         before = m_lines.text.size();
    size_t         index  = m_plan.options.size();
    Plan::Options  options;



    options.range     = m_values.TakeRangeUse();
    options.io        = m_values.TakeIoUse();
    options.isInexact = m_values.TakeInexact();

    if (statement.isIo && statement.kind == Kind::Call)
    {
        options.io.has   = options.io.has || statement.isChecked;
        options.io.lacks = options.io.lacks || !statement.isChecked;
    }

    //  A label's type doesn't change what the code has.
    if (m_first != nullptr && index < m_first->m_plan.options.size())
    {
        options = m_first->m_plan.options[index];
    }

    m_plan.options.push_back (options);
    SetOption (Option::Range, options.range, indent);
    SetOption (Option::Io,    options.io,    indent);

    if (options.isInexact)
    {
        m_lines.inexact.push_back ((int) m_lines.text.size());
    }

    return m_lines.text.size() != before;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::IsSimple
//
////////////////////////////////////////////////////////////////////////////////

bool PascalWriter::IsSimple (const Statement & statement)
{
    return !statement.hasLabel && (statement.kind == Kind::Assign || statement.kind == Kind::Call || statement.kind == Kind::Write || statement.kind == Kind::Read || statement.kind == Kind::Goto);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::IsOpen
//
////////////////////////////////////////////////////////////////////////////////

bool PascalWriter::IsOpen (const std::vector<Statement> & body)
{
    if (body.size() != 1)
    {
        return false;
    }

    switch (body[0].kind)
    {
        case Kind::If:
            return !body[0].isLine || IsOpen (body[0].otherwise);

        case Kind::While:
        case Kind::For:
        case Kind::With:
            return IsOpen (body[0].body);

        default:
            return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::HasGoto
//
////////////////////////////////////////////////////////////////////////////////

bool PascalWriter::HasGoto (const std::vector<Statement> & body)
{
    std::vector<int>  labels;



    FindLabels (body, labels);
    return !labels.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::FindLabels
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::FindLabels (const std::vector<Statement> & body, std::vector<int> & outLabels)
{
    for (const Statement & statement : body)
    {
        if (statement.hasLabel)
        {
            outLabels.push_back (statement.label);
        }

        FindLabels (statement.body, outLabels);
        FindLabels (statement.otherwise, outLabels);

        for (const PascalCaseArm & arm : statement.arms)
        {
            FindLabels (arm.body, outLabels);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteBody
//
//  Statements with a semicolon between them, and none before the END.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteBody (const std::vector<Statement> & body, int indent)
{
    for (size_t i = 0; i < body.size(); i++)
    {
        WriteStatement (body[i], indent, std::string(), (i + 1 < body.size()) ? ";" : "");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteNested
//
//  The body of an IF or a loop, which is one statement or has a BEGIN and an END.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteNested (const std::vector<Statement> & body, int indent, const std::string & after)
{
    if (body.size() == 1)
    {
        WriteStatement (body[0], indent + kIndent, std::string(), after);
        return;
    }

    AddLine   (indent + kIndent, "BEGIN");
    WriteBody (body, indent + 2 * kIndent);
    AddLine   (indent + kIndent, "END" + after);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::GetHeader
//
//  The first line of a statement. That is all of one with no statements in it.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalWriter::GetHeader (const Statement & statement)
{
    switch (statement.kind)
    {
        case Kind::Assign: return m_values.GetAssignment (statement);
        case Kind::Call:   return m_values.GetCall       (*statement.value);
        case Kind::Write:
        case Kind::Read:   return m_values.GetTransfer   (statement);
        case Kind::Goto:   return std::format ("GOTO {}", m_labels[statement.jump]);
        case Kind::If:     return "IF " + m_values.GetCondition (*statement.value) + " THEN";
        case Kind::While:  return "WHILE " + m_values.GetCondition (*statement.value) + " DO";
        case Kind::Repeat: return "REPEAT";
        case Kind::For:    return m_values.GetFor        (statement);
        case Kind::With:   return m_values.GetWith       (statement);
        default:           return std::string();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteIf
//
//  An IF after an ELSE is on the same line, unless the code needs an option
//  between them.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteIf (const Statement & statement, int indent, const std::string & before, const std::string & after)
{
    std::string  header  = GetHeader (statement);
    bool         isBlock = statement.isLine && IsOpen (statement.body);
    std::string  start   = before;



    if (SetOptions (statement, indent) && !start.empty())
    {
        std::string  option = std::move (m_lines.text.back());

        m_lines.text.back() = std::string ((size_t) indent, ' ') + start.substr (0, start.size() - 1);
        m_lines.text.push_back (std::move (option));
        start.clear();
    }

    AddCode (indent, start + header + ((statement.body.empty() && !statement.isLine) ? after : ""), statement.first, statement.end);

    if (isBlock)
    {
        AddLine   (indent + kIndent, "BEGIN");
        WriteBody (statement.body, indent + 2 * kIndent);
        AddLine   (indent + kIndent, "END");
    }
    else if (!statement.body.empty())
    {
        WriteNested (statement.body, indent, statement.isLine ? "" : after);
    }

    if (!statement.isLine)
    {
        return;
    }

    if (statement.otherwise.size() == 1 && statement.otherwise[0].kind == Kind::If && !statement.otherwise[0].hasLabel)
    {
        WriteIf (statement.otherwise[0], indent, "ELSE ", after);
        return;
    }

    AddLine (indent, statement.otherwise.empty() ? "ELSE" + after : "ELSE");

    if (!statement.otherwise.empty())
    {
        WriteNested (statement.otherwise, indent, after);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteCase
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteCase (const Statement & statement, int indent, const std::string & before, const std::string & after)
{
    int          type   = PascalTypes::kInteger;
    std::string  header = "CASE " + m_values.GetSelector (*statement.value, type) + " OF";



    SetOptions (statement, indent);
    AddCode (indent, before + header, statement.first, statement.end);

    for (size_t i = 0; i < statement.arms.size(); i++)
    {
        const PascalCaseArm  & arm    = statement.arms[i];
        std::string            ending = (i + 1 < statement.arms.size() || statement.isLine) ? ";" : "";
        std::string            labels;

        for (int label : arm.labels)
        {
            labels += (labels.empty() ? "" : ", ") + m_values.GetOrdinal (type, label);
        }

        labels += " :";

        if (arm.body.empty())
        {
            AddLine (indent + kIndent, labels + ending);
        }
        else if (arm.body.size() == 1 && IsSimple (arm.body[0]))
        {
            WriteStatement (arm.body[0], indent + kIndent, labels + " ", ending);
        }
        else
        {
            AddLine     (indent + kIndent, labels);
            WriteNested (arm.body, indent + kIndent, ending);
        }
    }

    if (statement.isLine)
    {
        AddLine     (indent + kIndent, "OTHERWISE");
        WriteNested (statement.otherwise, indent + kIndent, "");
    }

    AddLine (indent, "END" + after);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteStatement
//
//  `before` is what the line has before the statement, such as a CASE's labels, and
//  `after` is its semicolon.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteStatement (const Statement & statement, int indent, const std::string & before, const std::string & after)
{
    std::string  header;
    int          line   = 0;



    if (statement.hasLabel)
    {
        AddLine (0, std::format ("{}:{}", m_labels[statement.label], (statement.kind == Kind::Empty) ? after : ""));
    }

    switch (statement.kind)
    {
        case Kind::Empty:
            break;

        case Kind::If:
            WriteIf (statement, indent, before, after);
            break;

        case Kind::Case:
            WriteCase (statement, indent, before, after);
            break;

        case Kind::Repeat:
            AddLine   (indent, before + "REPEAT");
            WriteBody (statement.body, indent + kIndent);
            header = "UNTIL " + m_values.GetCondition (*statement.value) + after;
            SetOptions (statement, indent);
            AddCode (indent, header, statement.tail, statement.tailEnd);
            break;

        case Kind::While:
        case Kind::For:
        case Kind::With:
            header = GetHeader (statement);
            SetOptions (statement, indent);
            line = AddCode (indent, before + header + (statement.body.empty() ? after : ""), statement.first, statement.end);

            if (!statement.body.empty())
            {
                WriteNested (statement.body, indent, after);
            }

            //  A step by line stops at the loop's line after each time around.
            AddRange (line, statement.tail, statement.tailEnd, true);
            break;

        default:
            header = GetHeader (statement);
            SetOptions (statement, indent);
            AddCode (indent, before + header + after, statement.first, statement.end);
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::GetChildren
//
//  The procedures declared in one, in the order of their code, which is the order of
//  their bodies. A segment's code is in another place, so segment procedures are
//  first, by their numbers.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> PascalWriter::GetChildren (int parent) const
{
    std::vector<int>  children;



    auto  getOrder = [&] (int procedure)
    {
        const PascalTreeProcedure  & one       = m_tree.procedures[(size_t) procedure];
        bool                         isSegment = one.segment != m_tree.procedures[(size_t) parent].segment;

        return std::tuple (isSegment ? 0 : one.isAssembly ? 1 : 2, isSegment ? one.segment : 0, one.isAssembly ? one.number : one.address);
    };

    for (size_t i = 0; i < m_tree.procedures.size(); i++)
    {
        const PascalTreeProcedure  & one      = m_tree.procedures[i];
        bool                         isOrphan = one.parent < 0 && one.unit < 0 && (int) i != m_program && parent == m_program;
        bool                         isInUnit = IsUnit (parent) && one.unit == parent && (int) i != parent && one.parent == m_tree.procedures[(size_t) parent].parent;
        bool                         isOther  = one.unit >= 0 && one.unit != parent && !IsUnit (one.parent);

        if ((one.parent == parent && !isOther) || isOrphan || isInUnit)
        {
            children.push_back ((int) i);
        }
    }

    std::ranges::sort (children, [&] (int a, int b) { return getOrder (a) < getOrder (b); });
    return children;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::FindFirstNested
//
//  The lowest number of the procedures in one, or INT_MAX.
//
////////////////////////////////////////////////////////////////////////////////

int PascalWriter::FindFirstNested (int procedure) const
{
    int  first = INT_MAX;



    for (int child : GetChildren (procedure))
    {
        if (m_tree.procedures[(size_t) child].segment == m_tree.procedures[(size_t) procedure].segment)
        {
            first = (std::min) (first, m_tree.procedures[(size_t) child].number);
        }
    }

    return first;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::FindCalls
//
//  The procedures that one calls, or that the procedures in it do.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::FindCalls (int procedure, std::set<int> & outCalled) const
{
    std::vector<Statement>  statements = m_tree.procedures[(size_t) procedure].statements;



    PascalTreeWalker::Walk (statements, [&] (PascalExpression & expression, PascalExpression *)
    {
        bool  isExit = expression.kind == PascalExpression::Kind::Routine && std::string_view (expression.routine->identifier) == "EXIT";

        if (expression.kind == PascalExpression::Kind::Call || isExit)
        {
            outCalled.insert (m_tree.Find (expression.segment, expression.procedure));
        }
    });

    for (int child : GetChildren (procedure))
    {
        FindCalls (child, outCalled);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteProcedures
//
//  The compiler numbers procedures by their headings. One whose heading has to come
//  before the body of another is declared FORWARD.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteProcedures (int parent, int indent)
{
    std::vector<int>  children = GetChildren (parent);



    for (int child : children)
    {
        const PascalTreeProcedure  & procedure = m_tree.procedures[(size_t) child];
        std::set<int>                called;
        std::vector<int>             ahead;
        int                          most      = 0;
        int                          first     = FindFirstNested (child);

        FindCalls (child, called);

        //  The last number whose heading has to be before this body.
        for (int other : children)
        {
            const PascalTreeProcedure  & sibling = m_tree.procedures[(size_t) other];
            bool                         isSame  = sibling.segment == procedure.segment;

            if (other != child && !m_declared.contains (other) && isSame && (sibling.number < procedure.number || (first != INT_MAX && sibling.number < first) || called.contains (other)))
            {
                most = (std::max) (most, sibling.number);
            }
            else if (other != child && !m_declared.contains (other) && !isSame && called.contains (other))
            {
                ahead.push_back (other);
            }
        }

        for (int other : children)
        {
            const PascalTreeProcedure  & sibling = m_tree.procedures[(size_t) other];
            bool                         isAhead = sibling.segment == procedure.segment && sibling.number <= most && (other != child || most > procedure.number);

            if (isAhead && !m_declared.contains (other))
            {
                ahead.push_back (other);
            }
        }

        std::ranges::sort (ahead, {}, [&] (int other) { return std::pair (m_tree.procedures[(size_t) other].segment, m_tree.procedures[(size_t) other].number); });

        for (int other : ahead)
        {
            m_procedure = other;
            WriteHeading (other, indent, false, m_tree.procedures[(size_t) other].isAssembly ? "" : " FORWARD;");
            m_declared.insert (other);

            if (m_tree.procedures[(size_t) other].isAssembly)
            {
                WriteAssembly (other, indent);
            }

            AddLine (0, "");
        }

        if (procedure.isAssembly && m_declared.contains (child))
        {
            continue;
        }

        WriteProcedure (child, indent, m_declared.contains (child));
        m_declared.insert (child);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteHeading
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteHeading (int procedure, int indent, bool isDeclared, const std::string & after)
{
    const PascalTreeProcedure  & owner      = m_tree.procedures[(size_t) procedure];
    const PascalScope          & scope      = m_text.declarations.scopes[(size_t) procedure];
    bool                         isSegment  = owner.unit < 0 && owner.parent >= 0 && m_tree.procedures[(size_t) owner.parent].segment != owner.segment;
    std::string                  text       = isSegment ? "SEGMENT " : "";
    std::string                  parameters;
    std::string                  result;



    for (const PascalVariable & variable : scope.variables)
    {
        std::string  type = m_text.declarations.types.GetText (variable.type);

        if (variable.isResult)
        {
            result = " : " + type;
        }

        if (variable.isParameter)
        {
            parameters += (parameters.empty() ? "" : "; ") + std::string (variable.isByReference ? "VAR " : "") + variable.identifier + ((owner.isAssembly && variable.isByReference) ? "" : " : " + type);
        }
    }

    text += (owner.IsFunction() ? "FUNCTION " : "PROCEDURE ") + scope.identifier;

    if (!isDeclared)
    {
        text += (parameters.empty() ? "" : " (" + parameters + ")") + result;
    }

    AddLine (indent, text + ";" + after);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteAssembly
//
//  An assembly procedure is EXTERNAL, and its 6502 code is in a comment.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteAssembly (int procedure, int indent)
{
    const PascalTreeProcedure             & owner   = m_tree.procedures[(size_t) procedure];
    const PascalCodeSegment               * segment = m_image.FindSegment (owner.segment);
    const PascalCodeProcedure             * code    = (segment != nullptr) ? segment->FindProcedure (owner.number) : nullptr;
    std::vector<DisassembledInstruction>    lines;



    AddLine (indent, "EXTERNAL;");

    if (code == nullptr || m_instructionSet == nullptr || code->end <= code->enter)
    {
        return;
    }

    Disassembler::Disassemble (std::span<const Byte> (segment->bytes).subspan (code->enter, code->end - code->enter), 0, m_instructionSet, lines);
    AddLine (indent, "(*");

    for (const DisassembledInstruction & line : lines)
    {
        AddLine (indent + kIndent, Disassembler::FormatLine (line));
    }

    AddLine (indent, "*)");
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteFailure
//
//  The p-code of a procedure that isn't decompiled, in a comment with the reason.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteFailure (int procedure, int indent)
{
    const PascalTreeProcedure  & owner   = m_tree.procedures[(size_t) procedure];
    const PascalCodeSegment    * segment = m_image.FindSegment (owner.segment);
    const PCodeLine            * last    = nullptr;
    std::vector<PCodeLine>       lines;



    m_lines.text.push_back (std::string ((size_t) indent, ' ') + "(* Casso can't show this procedure as Pascal: " + owner.failure + ".");

    if (segment != nullptr)
    {
        segment->GetInstructions (owner.number, lines);
        last = segment->FindReturn (owner.number, lines);
    }

    for (const PCodeLine & line : lines)
    {
        std::string  text = PCodeDisassembler::FormatLine (line);

        //  What is after the return isn't code.
        if (last != nullptr && line.offset > last->offset)
        {
            break;
        }

        m_lines.text.push_back (std::string ((size_t) (indent + kIndent), ' ') + text);
        AddRange ((int) m_lines.text.size() - 1, (int) line.offset, (int) (line.offset + (std::max) (line.bytes.size(), (size_t) 1)), true);
    }

    AddLine (indent, "*)");
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::FillRanges
//
//  The code between two lines, such as the jump over an ELSE, is in the one before it.
//  A step by line doesn't stop there.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::FillRanges (int procedure, size_t first)
{
    std::vector<Lines::Range>  ranges (m_lines.ranges.begin() + (ptrdiff_t) first, m_lines.ranges.end());
    int                        at     = 0;
    int                        line   = ranges.empty() ? 0 : ranges.front().line;



    std::ranges::stable_sort (ranges, {}, &Lines::Range::first);

    for (const Lines::Range & range : ranges)
    {
        if (range.first > at)
        {
            m_lines.ranges.push_back ({ procedure, at, range.first, line, false });
        }

        at   = (std::max) (at, range.end);
        line = range.line;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteCode
//
//  The statements of a procedure. The code before the first, which copies parameters and
//  opens files, is the BEGIN's, and the code after the last is the END's.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteCode (int procedure, int indent, const std::string & after)
{
    const PascalTreeProcedure  & owner   = m_tree.procedures[(size_t) procedure];
    size_t                       ranges  = m_lines.ranges.size();
    size_t                       inexact = m_lines.inexact.size();
    int                          first   = owner.statements.empty() ? owner.length : owner.statements.front().first;
    int                          begin   = 0;
    int                          last    = 0;



    m_procedure = procedure;

    if (!owner.failure.empty())
    {
        WriteFailure (procedure, indent);
        AddLine (indent, "BEGIN");
        AddLine (indent, "END" + after);
        return;
    }

    begin = AddLine (indent, "BEGIN");
    WriteBody (owner.statements, indent + kIndent);

    for (size_t i = ranges; i < m_lines.ranges.size(); i++)
    {
        last  = (std::max) (last, m_lines.ranges[i].end);
        first = (std::min) (first, m_lines.ranges[i].first);
    }

    AddRange (begin, 0, (std::min) (first, owner.length), true);
    AddCode  (indent, "END" + after, (std::max) (last, owner.statements.empty() ? owner.length : 0), owner.length + 1);
    FillRanges (procedure, ranges);

    if (m_lines.inexact.size() > inexact)
    {
        InsertLine (begin, indent, s_kpszInexact);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteLabels
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteLabels (int procedure, int indent)
{
    std::vector<int>  labels;
    std::string       text;



    FindLabels (m_tree.procedures[(size_t) procedure].statements, labels);
    m_labels.clear();

    for (int label : labels)
    {
        m_labels[label] = (int) m_labels.size() + 1;
        text           += (text.empty() ? "LABEL " : ", ") + std::to_string (m_labels[label]);
    }

    if (!text.empty())
    {
        AddLine (indent, text + ";");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteVariables
//
//  One variable in each declaration, since the compiler assigns the ones of one
//  declaration their words from the last. The variables are those whose words are from
//  `from` to `to`.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteVariables (int procedure, int indent, int from, int to)
{
    const PascalDeclarations  & declarations = m_text.declarations;
    const PascalDeclarations  & first        = (m_first != nullptr) ? m_first->m_text.declarations : declarations;
    std::string                 before       = "VAR ";



    for (const PascalVariable & variable : first.scopes[(size_t) procedure].variables)
    {
        int          end  = variable.offset + (std::max) (1, first.types.Get (variable.type).size);
        std::string  text = before;

        if (variable.isParameter || variable.isResult || variable.offset < from || variable.offset > to)
        {
            continue;
        }

        //  A type from a label can have the words of several variables, or fewer
        //  words than one.
        for (const PascalVariable & each : declarations.scopes[(size_t) procedure].variables)
        {
            if (!each.isParameter && !each.isResult && each.offset >= variable.offset && each.offset < end)
            {
                text += ((text == before) ? "" : " ") + each.identifier + " : " + declarations.types.GetText (each.type) + ";";
            }
        }

        AddLine (indent, (text == before) ? std::string() : text);
        before = "    ";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteProcedure
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteProcedure (int procedure, int indent, bool isDeclared)
{
    const PascalTreeProcedure  & owner = m_tree.procedures[(size_t) procedure];
    int                          first = (int) m_lines.text.size();



    WriteHeading (procedure, indent, isDeclared, "");

    if (owner.isAssembly)
    {
        WriteAssembly (procedure, indent);
    }
    else
    {
        WriteLabels     (procedure, indent);
        WriteVariables  (procedure, indent, 1, INT_MAX);

        if (!GetChildren (procedure).empty())
        {
            std::map<int, int>  labels = m_labels;

            AddLine (0, "");
            WriteProcedures (procedure, indent + kIndent);
            m_labels = std::move (labels);
        }

        WriteCode (procedure, indent, ";");
    }

    m_lines.procedures.push_back ({ owner.segment, owner.number, first, (int) m_lines.text.size() - 1, owner.failure });
    AddLine (0, "");
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::FindTypes
//
//  A type, and the ones it is made of.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::FindTypes (int type, std::set<int> & outTypes) const
{
    const PascalType  & of = m_text.declarations.types.Get (type);



    if (!outTypes.insert (type).second)
    {
        return;
    }

    for (int part : { of.base, of.index })
    {
        if (part >= 0)
        {
            FindTypes (part, outTypes);
        }
    }

    for (const PascalField & field : of.fields)
    {
        FindTypes (field.part.type, outTypes);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteFields
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteFields (int type, int indent)
{
    const PascalTypes  & types      = m_text.declarations.types;
    const PascalTypes  & firstTypes = (m_first != nullptr) ? m_first->m_text.declarations.types : types;
    const PascalType   & first      = firstTypes.Get (type);
    const PascalType   & record     = types.Get (type);
    bool                 isVariants = !first.fields.empty() && !first.fields[0].variant.empty();



    if (isVariants)
    {
        AddLine (indent, "CASE INTEGER OF");
    }

    for (size_t i = 0; i < first.fields.size(); i++)
    {
        const PascalField  & field  = first.fields[i];
        std::string          ending = (i + 1 < first.fields.size()) ? ";" : "";
        std::string          text;

        for (const PascalField & each : record.fields)
        {
            if (each.variant == field.variant && PascalTypes::IsWithin (each.part, field.part, firstTypes))
            {
                text += (text.empty() ? "" : "; ") + each.identifier + " : " + types.GetText (each.part.type);
            }
        }

        AddLine (isVariants ? indent + kIndent : indent, isVariants ? std::format ("{} : ({}){}", field.variant, text, ending) : text.empty() ? text : text + ending);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteType
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteType (int type)
{
    const PascalTypes  & types = m_text.declarations.types;
    const PascalType   & of    = types.Get (type);
    int                  start = kIndent + (int) of.identifier.size() + 3;



    AddLine (kIndent, of.identifier + " = " + types.GetDefinition (type) + ((of.kind == PascalType::Kind::Record) ? "" : ";"));

    if (of.kind == PascalType::Kind::Record)
    {
        WriteFields (type, start + kIndent);
        AddLine (start, "END;");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteTypes
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteTypes (const std::vector<int> & types)
{
    bool  isFirst = true;



    for (int type : types)
    {
        if (!m_types.insert (type).second)
        {
            continue;
        }

        if (isFirst)
        {
            AddLine (0, "TYPE");
            isFirst = false;
        }

        WriteType (type);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::FindUsers
//
//  The segments with code that uses each of the program's variables, by the
//  variable's first word.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::FindUsers (std::map<int, std::set<int>> & outUsers) const
{
    const PascalScope  & scope = m_text.declarations.scopes[(size_t) m_program];



    for (const PascalTreeProcedure & procedure : m_tree.procedures)
    {
        std::vector<Statement>  statements = procedure.statements;

        PascalTreeWalker::Walk (statements, [&] (PascalExpression & expression, PascalExpression *)
        {
            if (expression.kind != PascalExpression::Kind::Variable || expression.cell.scope != m_program)
            {
                return;
            }

            for (const PascalVariable & variable : scope.variables)
            {
                if (expression.cell.offset >= variable.offset && expression.cell.offset < variable.offset + (std::max) (1, m_text.declarations.types.Get (variable.type).size))
                {
                    outUsers[variable.offset].insert (procedure.segment);
                }
            }
        });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::FindGlobals
//
//  Which words of the program's variables are those of the units it uses. The units'
//  interfaces have the first ones, in the order of the units, and what only a unit uses
//  is after all the program's variables, where the Linker puts it.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::FindGlobals()
{
    const PascalTreeProcedure     & program   = m_tree.procedures[(size_t) m_program];
    const PascalScope             & scope     = m_text.declarations.scopes[(size_t) m_program];
    std::map<int, std::set<int>>    users;
    int                             next      = program.parameterWords + 1;
    bool                            isPrivate = true;



    if (m_first != nullptr)
    {
        m_unitWords    = m_first->m_unitWords;
        m_privateWords = m_first->m_privateWords;
        m_firstOwn     = m_first->m_firstOwn;
        m_lastOwn      = m_first->m_lastOwn;
        return;
    }

    FindUsers (users);

    m_lastOwn = (program.firstTemporary > 0) ? program.firstTemporary - 1 : INT_MAX;

    for (auto variable = scope.variables.rbegin(); variable != scope.variables.rend() && isPrivate; ++variable)
    {
        const std::set<int>  & segments = users[variable->offset];
        int                    unit     = (segments.size() == 1) ? m_tree.Find (*segments.begin(), 1) : -1;
        int                    last     = variable->offset + (std::max) (1, m_text.declarations.types.Get (variable->type).size) - 1;

        isPrivate = unit >= 0 && IsUnit (unit) && unit != m_program;

        if (isPrivate)
        {
            m_lastOwn            = (std::min) (m_lastOwn, variable->offset - 1);
            m_privateWords[unit] = { variable->offset, m_privateWords.contains (unit) ? m_privateWords[unit].second : last };
        }
    }

    for (size_t unit = 0; unit < m_tree.procedures.size(); unit++)
    {
        int  last = next - 1;

        if (!IsUnit ((int) unit) || (int) unit == m_program)
        {
            continue;
        }

        for (const PascalVariable & variable : scope.variables)
        {
            bool  isUsed = users[variable.offset].contains (m_tree.procedures[unit].segment);

            last = (isUsed && variable.offset <= m_lastOwn) ? (std::max) (last, variable.offset + m_text.declarations.types.Get (variable.type).size - 1) : last;
        }

        m_unitWords[(int) unit] = { next, last };
        next                    = last + 1;
    }

    m_firstOwn = next;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteUses
//
//  The units a program or a unit calls or whose variables it has, in the order of
//  their segments.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteUses (int body)
{
    std::set<int>  segments;
    std::string    text;



    for (const PascalTreeProcedure & procedure : m_tree.procedures)
    {
        std::vector<Statement>  statements = procedure.statements;

        PascalTreeWalker::Walk (statements, [&] (PascalExpression & expression, PascalExpression *)
        {
            if (expression.kind == PascalExpression::Kind::Call && m_tree.Find (expression.segment, expression.procedure) < 0)
            {
                segments.insert (expression.segment);
            }
        });
    }

    for (size_t unit = 0; unit < m_tree.procedures.size() && body == m_program; unit++)
    {
        if (IsUnit ((int) unit))
        {
            segments.insert (m_tree.procedures[unit].segment);
        }
    }

    for (int segment : segments)
    {
        auto          unit    = m_tree.segments.find (segment);
        const char  * library = PascalLibraryRoutine::FindUnit (segment);

        if (unit != m_tree.segments.end() || library != nullptr)
        {
            text += (text.empty() ? "USES " : ", ") + ((library != nullptr) ? std::string (library) : unit->second);
        }
    }

    if (!text.empty())
    {
        AddLine (0, text + ";");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteInterface
//
//  A unit's declarations, and the headings of its procedures.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteInterface (int body)
{
    std::vector<int>  children = GetChildren (body);
    int               segment  = m_tree.procedures[(size_t) body].segment;
    int               last     = 0;



    std::ranges::sort (children, {}, [&] (int child) { return m_tree.procedures[(size_t) child].number; });

    //  The last one that another segment calls.
    for (size_t i = 0; i < m_tree.procedures.size(); i++)
    {
        std::vector<Statement>  statements = m_tree.procedures[i].statements;

        PascalTreeWalker::Walk (statements, [&] (PascalExpression & expression, PascalExpression *)
        {
            bool  isCall = expression.kind == PascalExpression::Kind::Call && expression.segment == segment && m_tree.procedures[i].segment != segment;

            last = isCall ? (std::max) (last, expression.procedure) : last;
        });
    }

    for (int child : children)
    {
        if (last == 0 || m_tree.procedures[(size_t) child].number <= last)
        {
            WriteHeading (child, 0, false, "");
            m_declared.insert (child);
        }
    }

    AddLine (0, "");
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteDeclarations
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteDeclarations (int body, bool isUnit)
{
    std::set<int>     used;
    std::vector<int>  types;
    int               segment = m_tree.procedures[(size_t) body].segment;
    size_t            index   = m_plan.types.size();



    if (m_first != nullptr && index < m_first->m_plan.types.size())
    {
        m_plan.types.push_back (m_first->m_plan.types[index]);
        WriteTypes (m_plan.types.back());
        return;
    }

    for (size_t i = 0; i < m_tree.procedures.size(); i++)
    {
        for (const PascalVariable & variable : m_text.declarations.scopes[i].variables)
        {
            bool  isIn = m_tree.procedures[i].segment == segment && (int) i != m_program;

            if ((int) i == m_program && isUnit && m_unitWords.contains (body))
            {
                isIn = variable.offset >= m_unitWords[body].first && variable.offset <= m_unitWords[body].second;
            }

            if (!isUnit || isIn)
            {
                FindTypes (variable.type, used);
            }
        }
    }

    for (const auto & [cell, type] : m_layout.GetWiths())
    {
        if (!isUnit)
        {
            FindTypes (type, used);
        }
    }

    for (int type : m_layout.GetTypes())
    {
        if (used.contains (type))
        {
            types.push_back (type);
        }
    }

    WriteTypes (types);
    m_plan.types.push_back (std::move (types));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WritePragmas
//
//  The compiler options the whole program needs.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WritePragmas()
{
    size_t  index   = m_plan.looseStrings.size();
    bool    isLoose = (m_first != nullptr && index < m_first->m_plan.looseStrings.size()) ? m_first->m_plan.looseStrings[index] : m_values.HasLooseString();



    if (std::ranges::any_of (m_tree.procedures, [&] (const PascalTreeProcedure & one) { return HasGoto (one.statements); }))
    {
        AddLine (0, "(*$G+*)");
    }

    if (isLoose)
    {
        AddLine (0, "(*$V-*)");
    }

    m_plan.looseStrings.push_back (isLoose);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteConstants
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteConstants()
{
    size_t       index  = m_plan.constants.size();
    std::string  before = "CONST ";



    m_plan.constants.push_back ((m_first != nullptr && index < m_first->m_plan.constants.size()) ? m_first->m_plan.constants[index] : m_values.GetConstants());

    for (const auto & [text, identifier] : m_plan.constants.back())
    {
        AddLine (0, before + identifier + " = " + text + ";");
        before = "      ";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::WriteDocument
//
//  A program, or a unit. The statements are first, since the constants they use are
//  declared above them.
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::WriteDocument (int body)
{
    const PascalTreeProcedure  & owner   = m_tree.procedures[(size_t) body];
    bool                         isUnit  = IsUnit (body);
    Lines                        above   = std::exchange (m_lines, {});
    Lines                        head;
    std::map<int, int>           labels;
    std::vector<int>             offsets;
    std::string                  files;
    bool                         isBare  = isUnit && owner.failure.empty() && owner.statements.empty();
    auto                         words   = m_unitWords.find (body);



    std::ranges::fill (m_isOff, false);
    FindLabels (owner.statements, offsets);

    //  The headings a unit's interface has are declared before the bodies.
    if (isUnit)
    {
        WriteInterface (body);
        head = std::exchange (m_lines, {});
    }

    WriteProcedures (body, 0);

    for (int offset : offsets)
    {
        labels[offset] = (int) labels.size() + 1;
    }

    m_labels = labels;

    int  first = (int) m_lines.text.size();

    if (isBare)
    {
        m_procedure = body;
        AddCode (0, "END.", 0, owner.length + 1);
    }
    else
    {
        WriteCode (body, 0, ".");
    }

    m_lines.procedures.push_back ({ owner.segment, owner.number, first, (int) m_lines.text.size() - 1, owner.failure });
    AddLine (0, "");

    Lines  below = std::exchange (m_lines, std::move (above));

    WritePragmas();

    for (const PascalVariable & variable : m_text.declarations.scopes[(size_t) body].variables)
    {
        files += variable.isParameter ? (files.empty() ? "" : ", ") + variable.identifier : "";
    }

    AddLine (0, std::format ("{} {}{};", isUnit ? "UNIT" : "PROGRAM", m_text.declarations.scopes[(size_t) body].identifier, files.empty() ? files : " (" + files + ")"));

    if (isUnit)
    {
        AddLine (0, "");
        AddLine (0, "INTERFACE");
        AddLine (0, "");
    }

    WriteUses   (body);
    WriteLabels (body, 0);

    if (!isUnit)
    {
        WriteConstants();
    }

    WriteDeclarations (body, isUnit);

    if (words != m_unitWords.end())
    {
        WriteVariables (m_program, 0, words->second.first, words->second.second);
    }
    else
    {
        WriteVariables (body, 0, isUnit ? 1 : m_firstOwn, !isUnit ? m_lastOwn : (owner.firstPrivate > 0) ? owner.firstPrivate - 1 : INT_MAX);
    }

    AddLine (0, "");

    if (isUnit)
    {
        m_lines.text.insert (m_lines.text.end(), head.text.begin(), head.text.end());
        AddLine (0, "IMPLEMENTATION");
        AddLine (0, "");

        if (m_privateWords.contains (body))
        {
            WriteVariables (m_program, 0, m_privateWords[body].first, m_privateWords[body].second);
            AddLine (0, "");
        }
        else if (owner.firstPrivate > 0)
        {
            WriteVariables (body, 0, owner.firstPrivate, INT_MAX);
            AddLine (0, "");
        }
    }

    int  shift = (int) m_lines.text.size();

    m_lines.text.insert (m_lines.text.end(), below.text.begin(), below.text.end());

    for (Lines::Range & range : below.ranges)
    {
        range.line += shift;
        m_lines.ranges.push_back (range);
    }

    for (DecompiledProcedure & procedure : below.procedures)
    {
        procedure.first += shift;
        procedure.last  += shift;
        m_lines.procedures.push_back (std::move (procedure));
    }

    for (int line : below.inexact)
    {
        m_lines.inexact.push_back (line + shift);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter::Run
//
////////////////////////////////////////////////////////////////////////////////

void PascalWriter::Run()
{
    m_program = m_tree.program;

    if (m_program >= 0)
    {
        FindGlobals();
    }

    for (size_t i = 0; i < m_tree.procedures.size(); i++)
    {
        if (IsUnit ((int) i))
        {
            WriteDocument ((int) i);
        }
    }

    if (m_program >= 0)
    {
        WriteDocument (m_program);
    }

    m_text.lines      = std::move (m_lines.text);
    m_text.procedures = std::move (m_lines.procedures);

    for (int line : m_lines.inexact)
    {
        m_text.inexact.push_back (line + 1);
    }

    for (DecompiledProcedure & procedure : m_text.procedures)
    {
        procedure.first++;
        procedure.last++;
    }

    for (const Lines::Range & range : m_lines.ranges)
    {
        const PascalTreeProcedure  & procedure = m_tree.procedures[(size_t) range.procedure];
        const PascalCodeSegment    * segment   = m_image.FindSegment (procedure.segment);
        PascalLineRange              line;

        line.first   = { (segment != nullptr) ? segment->hash : std::string(), procedure.segment, procedure.number, range.first };
        line.end     = range.end;
        line.line    = range.line + 1;
        line.isStart = range.isStart;
        m_text.ranges.push_back (std::move (line));
    }
}
