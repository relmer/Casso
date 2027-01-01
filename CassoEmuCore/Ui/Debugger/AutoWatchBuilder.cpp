#include "Pch.h"

#include "Ui/Debugger/AutoWatchBuilder.h"
#include "Ui/Debugger/BankList.h"
#include "Ui/Debugger/CodeAnnotations.h"
#include "Ui/Debugger/InstructionLookup.h"
#include "Ui/Debugger/Z80CodeAnnotations.h"

#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CFrameUnwinder.h"
#include "Debugger/CSessionWatches.h"
#include "Debugger/DebugSession.h"
#include "Debugger/Handlers/DataDirectiveHandlers.h"
#include "Debugger/Pascal/PascalSessionWatches.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder::UpdateLastStop
//
//  A new stop. The instruction that just ran is known only when this stop
//  is exactly where the last one's instruction would have put the machine,
//  which is what a step looks like; after a free run it is not known, and
//  nothing is marked rather than the wrong instruction.
//
//  The branch that brought the machine to the PC, by a step or a run that
//  stopped, is the CPU's last transfer when that is a branch, jump or call
//  whose target is the PC: PC moves on in order from a transfer's target,
//  so the instruction at the target runs only after a transfer to it. The
//  snapshot has its address, so the window draws its arrow whether or not
//  its line is in a view. The same is true of the branch, jump or call at
//  the PC, and its target.
//
////////////////////////////////////////////////////////////////////////////////

void AutoWatchBuilder::UpdateLastStop (DebugSession & session, DebuggerViewSnapshot & snapshot) const
{
    const Cpu6502Registers      & now     = session.GetTarget().GetRegisters();
    Word                          length  = 0;
    InstructionTouches::Result    current;
    bool                          isStep  = false;
    Word                          from    = 0;
    DisassemblyData               transfer;
    DisassemblyData               atPc;



    if (session.GetProcessor() == DebugProcessor::Z80)
    {
        UpdateLastZ80Stop (session, snapshot);
        return;
    }

    length  = InstructionLookup::GetInstructionLength (session, now.pc);
    current = InstructionTouches::FindInSession (session, now, now.pc, length);

    ResolveBanks (session.GetTarget(), current);

    if (!m_lastStop.isValid || !IsSameRegisters (m_lastStop.at, now))
    {
        isStep = m_lastStop.isValid && m_lastStop.here.isKnown && IsSameRegisters (m_lastStop.here.after, now);

        m_lastStop.previous = isStep ? std::optional<InstructionTouches::Result> (m_lastStop.here) : std::nullopt;
        m_lastStop.at       = now;
        m_lastStop.isValid  = true;
    }

    //  At the same stop, memory the debugger edited can change what the
    //  instruction does, so it is worked out again on every build.
    m_lastStop.here = current;

    if (session.GetTarget().TryGetLastBranch (from))
    {
        (void) DataDirectiveHandlers::Disassemble (session, from, std::nullopt, 1, transfer);
    }

    if (!transfer.lines.empty() && transfer.lines.front().instruction.hasTarget && transfer.lines.front().instruction.target == now.pc)
    {
        snapshot.branchedFrom = from;
    }

    (void) DataDirectiveHandlers::Disassemble (session, now.pc, std::nullopt, 1, atPc);

    if (!atPc.lines.empty() && atPc.lines.front().dataOrigin == DataOrigin::None && atPc.lines.front().instruction.hasTarget)
    {
        snapshot.pcTarget        = atPc.lines.front().instruction.target;
        snapshot.isPcTargetTaken = !current.isKnown || current.after.pc == *snapshot.pcTarget;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder::ResolveBanks
//
//  The bank each address is in as the instruction runs, which the next one's
//  may not be. An indirect instruction's access can go to a bank that isn't
//  mapped; its pointer is in the zero page and is resolved as any other is.
//
////////////////////////////////////////////////////////////////////////////////

void AutoWatchBuilder::ResolveBanks (const IDebugTarget & target, InstructionTouches::Result & touches)
{
    DebugAddress                 access;
    bool                         hasAccess = target.TryGetStopAccess (access);
    InstructionTouches::Item   * last      = nullptr;



    for (InstructionTouches::Item & item : touches.items)
    {
        if (item.kind == InstructionTouches::Kind::Address)
        {
            item.at = target.ResolveCurrentView (item.address);
            last    = &item;
        }
    }

    //  The access is predicted after the two bytes of its pointer.
    if (hasAccess && last != nullptr)
    {
        last->at = access;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder::UpdateLastZ80Stop
//
//  The 6502's next stop isn't a step from the last one it had. The Z80's can be,
//  because its registers don't change during the 6502's turn.
//
////////////////////////////////////////////////////////////////////////////////

void AutoWatchBuilder::UpdateLastZ80Stop (DebugSession & session, DebuggerViewSnapshot & snapshot) const
{
    std::optional<DisassemblyLine>  atPc   = InstructionLookup::GetInstructionAt (session, snapshot.pc);
    const Z80Registers              now    = session.GetTarget().GetZ80Registers();
    bool                            isStep = m_lastZ80Stop.isValid && m_lastZ80Stop.here.isKnown && m_lastZ80Stop.here.after == now;



    m_lastStop.isValid = false;

    if (!m_lastZ80Stop.isValid || m_lastZ80Stop.at != now)
    {
        bool  isBranch = isStep && m_lastZ80Stop.target == now.pc;



        m_lastZ80Stop.previous     = isStep ? std::optional<Z80InstructionTouches::Result> (m_lastZ80Stop.here) : std::nullopt;
        m_lastZ80Stop.branchedFrom = isBranch ? std::optional<Word> (m_lastZ80Stop.at.pc) : std::nullopt;
        m_lastZ80Stop.at           = now;
        m_lastZ80Stop.isValid      = true;
    }

    //  A halted Z80 doesn't run the instruction at the PC.
    m_lastZ80Stop.here   = now.isHalted ? Z80InstructionTouches::Result() : Z80InstructionTouches::Find (session.GetContext (DebugProcessor::Z80), now, now.pc);
    m_lastZ80Stop.target = (atPc.has_value() && atPc->instruction.hasTarget) ? std::optional<Word> (atPc->instruction.target) : std::nullopt;

    snapshot.branchedFrom    = m_lastZ80Stop.branchedFrom;
    snapshot.pcTarget        = m_lastZ80Stop.target;
    snapshot.isPcTargetTaken = !m_lastZ80Stop.here.isKnown || m_lastZ80Stop.here.after.pc == m_lastZ80Stop.target;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder::BuildAutoWatches
//
//  What the instruction at the PC touches, then what the one just executed
//  touched that this one does not (FR-095). UpdateLastStop works both out
//  with InstructionTouches, the same account the code pane annotates from.
//
////////////////////////////////////////////////////////////////////////////////

void AutoWatchBuilder::BuildAutoWatches (DebugSession & session, DebuggerViewSnapshot & snapshot) const
{
    const Cpu6502Registers  & now    = session.GetTarget().GetRegisters();
    const Z80Registers        nowZ80 = session.GetTarget().GetZ80Registers();



    if (session.GetProcessor() == DebugProcessor::Z80)
    {
        AddZ80AutoWatches (session, m_lastZ80Stop.here, nowZ80, false, snapshot.autoWatches);

        if (m_lastZ80Stop.previous.has_value())
        {
            AddZ80AutoWatches (session, *m_lastZ80Stop.previous, nowZ80, true, snapshot.autoWatches);
        }

        return;
    }

    AddAutoWatches (session, m_lastStop.here, now, false, snapshot.autoWatches);

    if (m_lastStop.previous.has_value())
    {
        AddAutoWatches (session, *m_lastStop.previous, now, true, snapshot.autoWatches);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder::BuildCWatches
//
//  With llvm-mos debug info: the C frames of the call stack, and the
//  parameters and locals of the one selected, the innermost unless the Call
//  stack pane selected another. The source view's tips are the innermost
//  frame's.
//
////////////////////////////////////////////////////////////////////////////////

void AutoWatchBuilder::BuildCWatches (DebugSession & session, size_t frame, DebuggerViewSnapshot & snapshot) const
{
    snapshot.cFrames = CSessionWatches::GetFrames (session, snapshot.callStack);
    snapshot.cFrame  = (frame < snapshot.cFrames.size()) ? frame : 0;
    snapshot.cLocals = snapshot.cFrames.empty() ? CSessionWatches::GetFrameRows (session)
                                                : CSessionWatches::GetFrameRows (session, CFrameUnwinder::GetWatchFrame (snapshot.cFrames[snapshot.cFrame]));
    snapshot.cTips   = CSessionWatches::GetTips (session);
    snapshot.cFrameTips = CSessionWatches::GetFrameTips (session, snapshot.cFrames);

    snapshot.softStack = CSessionWatches::GetSoftStack (session, snapshot.cFrames);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder::BuildPascalWatches
//
//  With a compiler listing: the variables of the selected Pascal procedure, in
//  place of the words of its frame, and the source view's tips.
//
////////////////////////////////////////////////////////////////////////////////

void AutoWatchBuilder::BuildPascalWatches (DebugSession & session, DebuggerViewSnapshot & snapshot) const
{
    snapshot.isPascalDeclared = PascalSessionWatches::IsDeclared (session, snapshot.pascalFrame);
    snapshot.pascalTips       = PascalSessionWatches::GetTips    (session, snapshot.pascalFrame);

    if (snapshot.isPascalDeclared)
    {
        snapshot.cLocals = PascalSessionWatches::GetFrameRows (session, snapshot.pascalFrame);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder::BuildCAutoWatches
//
//  In the selected frame's function, the variables the frame's source line
//  reads or writes, each as an expression with its members under it: locals,
//  parameters, globals, and member expressions such as `p->x` or `a[2]`, in
//  the order they appear, each member expression after its variable. Then,
//  marked previous, what the statement above the line in the source assigned:
//  for an element or member, the variable it is in, with the rows down to it
//  marked. The assembly rows are replaced, as the instruction's registers and
//  addresses are not what a C line is about. A stop that is not in a C
//  function with line info has the assembly rows.
//
////////////////////////////////////////////////////////////////////////////////

void AutoWatchBuilder::BuildCAutoWatches (DebugSession & session, DebuggerViewSnapshot & snapshot) const
{
    std::string                                        text;
    std::string                                        previousText;
    std::vector<Reference>                             references;
    std::vector<Reference>                             assigned;
    std::set<std::string>                              listed;
    std::vector<DebuggerViewSnapshot::CAutoWatch>      autos;
    std::vector<DebuggerViewSnapshot::AutoWatchLine>   lines;
    const CFrame                                     * pFrame         = nullptr;
    CWatchFrame                                        watchFrame;
    bool                                               isSameFunction = false;
    auto                                               markAssigned   = [] (DebuggerViewSnapshot::CAutoWatch & watch, const std::string & assignedText)
    {
        watch.isPrevious = true;

        for (const CWatchRow & row : watch.rows)
        {
            if (IsOnPath (row.path, assignedText))
            {
                watch.assignedPaths.insert (row.path);
            }
        }
    };
    auto                                               addRows        = [&] (const Reference & reference, const std::string & assignedText)
    {
        std::vector<CWatchRow>  rows;
        bool                    isLocal = false;
        auto                    found   = std::ranges::find_if (autos, [&] (const DebuggerViewSnapshot::CAutoWatch & each) { return each.key == reference.text; });



        //  A variable the line lists is marked when the previous statement
        //  assigned an element or member of it, and not when it assigned the
        //  variable itself.
        if (listed.contains (reference.text))
        {
            if (!assignedText.empty() && assignedText != reference.text && found != autos.end())
            {
                markAssigned (*found, assignedText);
            }

            return;
        }

        for (size_t i = 0; i < snapshot.cLocals.size(); i++)
        {
            if (snapshot.cLocals[i].depth == 0 && snapshot.cLocals[i].name == reference.root)
            {
                isLocal = true;

                if (reference.text == reference.root)
                {
                    rows.push_back (snapshot.cLocals[i]);

                    for (size_t j = i + 1; j < snapshot.cLocals.size() && snapshot.cLocals[j].depth > 0; j++)
                    {
                        rows.push_back (snapshot.cLocals[j]);
                    }
                }

                break;
            }
        }

        //  The row of a variable is listed whatever its value is, as Locals
        //  lists it; an expression that does not evaluate is left out.
        if (rows.empty() && (isLocal || IsGlobalName (session, reference.root)))
        {
            rows = CSessionWatches::Evaluate (session, reference.text, watchFrame);

            if (!rows.empty() && rows[0].isError)
            {
                rows.clear();
            }
        }

        if (rows.empty())
        {
            return;
        }

        listed.insert (reference.text);
        autos.push_back ({ reference.text, std::move (rows) });

        if (!assignedText.empty())
        {
            markAssigned (autos.back(), assignedText);
        }
    };



    if (snapshot.cFrames.empty() || snapshot.cFrame >= snapshot.cFrames.size())
    {
        return;
    }

    pFrame = &snapshot.cFrames[snapshot.cFrame];

    if (pFrame->file < 0 || pFrame->line == 0 || (snapshot.cFrame == 0 && pFrame->pc != snapshot.pc))
    {
        return;
    }

    watchFrame = CFrameUnwinder::GetWatchFrame (*pFrame);

    if (session.GetFiles().TryGetSourceText (pFrame->file, (int) pFrame->line, text))
    {
        references = GetReferences (text);
    }

    //  The line the last stop in this function was on is the statement that
    //  ran before this one: the machine arrives at a loop's header from the end
    //  of its body, not from the line above it. With no such stop, the line above
    //  is the statement before. What a line assigns is worked out at its stop,
    //  so an element is the one the statement wrote, not the one its subscripts
    //  select once they have moved on.
    if (snapshot.cFrame == 0 && (!m_lastCStop.isValid || m_lastCStop.pc != snapshot.pc))
    {
        isSameFunction = m_lastCStop.isValid && m_lastCStop.file == pFrame->file &&
                         m_lastCStop.function == pFrame->function && m_lastCStop.line != pFrame->line;

        m_lastCStop.previousLine     = isSameFunction ? m_lastCStop.line : 0;
        m_lastCStop.previousAssigned = isSameFunction ? std::move (m_lastCStop.assigned) : std::vector<Reference>();
        m_lastCStop.pc               = snapshot.pc;
        m_lastCStop.file             = pFrame->file;
        m_lastCStop.function         = pFrame->function;
        m_lastCStop.line             = pFrame->line;
        m_lastCStop.isValid          = true;
        m_lastCStop.assigned         = GetAssigned (text);

        for (Reference & reference : m_lastCStop.assigned)
        {
            reference.text = ResolveSubscripts (reference.text, [&] (const std::string & expression, std::string & value)
            {
                return TryGetIndex (session, snapshot, watchFrame, expression, value);
            });
        }
    }

    if (snapshot.cFrame == 0 && m_lastCStop.previousLine != 0)
    {
        assigned = m_lastCStop.previousAssigned;
    }
    else if (TryGetPreviousStatement (session, pFrame->file, (int) pFrame->line, previousText))
    {
        assigned = GetAssigned (previousText);
    }

    for (const Reference & reference : references)
    {
        addRows ({ reference.root, reference.root, 0, 0 }, "");
        addRows (reference, "");
    }

    //  An element or member the statement assigned is a row of its own after
    //  the variable it is in, which is marked too.
    for (const Reference & reference : assigned)
    {
        addRows ({ reference.root, reference.root, 0, 0 }, reference.text);

        if (reference.text != reference.root)
        {
            addRows (reference, reference.text);
        }
    }

    for (const DebuggerViewSnapshot::CAutoWatch & watch : autos)
    {
        DebuggerViewSnapshot::AutoWatchLine  line;



        line.key        = "C:" + watch.key;
        line.label      = watch.key;
        line.value      = watch.rows[0].value;
        line.isPrevious = watch.isPrevious;
        lines.push_back (std::move (line));
    }

    snapshot.autoWatches   = std::move (lines);
    snapshot.cAutoWatches  = std::move (autos);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder::IsOnPath
//
//  Whether a row's path is the expression or the start of one of its
//  members or elements: `gGrid[0]` is on the path to `gGrid[0][1]`, and `p`
//  to `p->y`, but `p` is not on the path to `pq`.
//
////////////////////////////////////////////////////////////////////////////////

bool AutoWatchBuilder::IsOnPath (const std::string & path, const std::string & text)
{
    if (!text.starts_with (path))
    {
        return false;
    }

    return text.size() == path.size() || text[path.size()] == '[' || text[path.size()] == '.' || text.compare (path.size(), 2, "->") == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder::IsGlobalName
//
//  Whether the program has a global or file static of the name.
//
////////////////////////////////////////////////////////////////////////////////

bool AutoWatchBuilder::IsGlobalName (const DebugSession & session, const std::string & name)
{
    std::shared_ptr<const CDebugInfo>  info = session.GetFiles().GetCDebugInfo();



    if (info == nullptr)
    {
        return false;
    }

    return std::ranges::any_of (info->variables, [&] (const CVariable & variable)
    {
        return variable.name == name && (variable.scope == CVariableScope::Global || variable.scope == CVariableScope::FileStatic);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder::TryGetIndex
//
//  A subscript's value at the stop: a local's from the frame's rows, anything
//  else evaluated in the frame.
//
////////////////////////////////////////////////////////////////////////////////

bool AutoWatchBuilder::TryGetIndex (DebugSession & session, const DebuggerViewSnapshot & snapshot, const CWatchFrame & frame,
                                    const std::string & expression, std::string & value)
{
    std::vector<CWatchRow>  rows;



    for (const CWatchRow & local : snapshot.cLocals)
    {
        if (local.depth == 0 && local.name == expression)
        {
            value = local.value;
            return !local.isError;
        }
    }

    rows = CSessionWatches::Evaluate (session, expression, frame);

    if (rows.empty() || rows[0].isError)
    {
        return false;
    }

    value = rows[0].value;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder::ResolveSubscripts
//
//  Each `[...]` at any depth, from the left: a subscript that is a number is
//  left as it is, and another is replaced by the integer its value starts with.
//
////////////////////////////////////////////////////////////////////////////////

std::string AutoWatchBuilder::ResolveSubscripts (const std::string & text, const IndexFn & getIndex)
{
    std::string  out;
    size_t       i = 0;



    while (i < text.size())
    {
        size_t       close  = 0;
        int          depth  = 0;
        std::string  inner;
        std::string  value;
        size_t       digits = 0;
        size_t       sign   = 0;

        if (text[i] != '[')
        {
            out += text[i++];
            continue;
        }

        for (close = i; close < text.size(); close++)
        {
            depth += text[close] == '[' ? 1 : text[close] == ']' ? -1 : 0;

            if (depth == 0)
            {
                break;
            }
        }

        if (close >= text.size())
        {
            out += text.substr (i);
            break;
        }

        inner = text.substr (i + 1, close - i - 1);

        //  A value such as `65 'A'` is the integer it starts with.
        if (inner.find_first_not_of ("0123456789") != std::string::npos && getIndex (inner, value))
        {
            sign   = value.starts_with ('-') ? 1 : 0;
            digits = value.find_first_not_of ("0123456789", sign);
            digits = (digits == std::string::npos) ? value.size() : digits;

            if (digits > sign && (digits == value.size() || value[digits] == ' '))
            {
                inner = value.substr (0, digits);
            }
        }

        out += "[" + inner + "]";
        i    = close + 1;
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder::TryGetPreviousStatement
//
//  The source text of the statement above a line: the nearest line above it
//  that has code on it. A line with only a brace is passed over while it is
//  indented, and a brace in the first column is the edge of the function, so
//  there is no statement above.
//
////////////////////////////////////////////////////////////////////////////////

bool AutoWatchBuilder::TryGetPreviousStatement (const DebugSession & session, int file, int line, std::string & text)
{
    for (int above = line - 1; above >= 1; above--)
    {
        std::string  raw;
        size_t       first = 0;
        size_t       last  = 0;
        std::string  trimmed;



        if (!session.GetFiles().TryGetSourceText (file, above, raw))
        {
            return false;
        }

        first = raw.find_first_not_of (" \t\r");

        if (first == std::string::npos)
        {
            continue;
        }

        last    = raw.find_last_not_of (" \t\r");
        trimmed = raw.substr (first, last - first + 1);

        if (trimmed.starts_with ("//") || trimmed.starts_with ("/*") || trimmed.starts_with ("*"))
        {
            continue;
        }

        if (trimmed == "{" || trimmed == "}")
        {
            if (first == 0)
            {
                return false;
            }

            continue;
        }

        text = trimmed;
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder::GetReferences
//
////////////////////////////////////////////////////////////////////////////////

std::vector<AutoWatchBuilder::Reference> AutoWatchBuilder::GetReferences (const std::string & text)
{
    std::vector<Reference>  references;



    ScanReferences (text, 0, text.size(), references);
    return references;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder::ScanReferences
//
//  A name starts a reference, which goes on through `.name`, `->name` and
//  `[...]`. A subscript's references follow the one it is in. A name
//  followed by `(` is called, so it is no variable: of `p->f (x)` only `p`
//  is a reference.
//
////////////////////////////////////////////////////////////////////////////////

void AutoWatchBuilder::ScanReferences (const std::string & text, size_t from, size_t to, std::vector<Reference> & references)
{
    auto    isNameStart = [&] (size_t at) { return at < to && (std::isalpha ((unsigned char) text[at]) || text[at] == '_'); };
    auto    isNameChar  = [&] (size_t at) { return at < to && (std::isalnum ((unsigned char) text[at]) || text[at] == '_'); };
    size_t  i           = from;



    while (i < to)
    {
        char  ch = text[i];



        if (ch == '/' && i + 1 < to && text[i + 1] == '/')
        {
            break;
        }

        if (ch == '/' && i + 1 < to && text[i + 1] == '*')
        {
            i = text.find ("*/", i + 2);
            i = (i == std::string::npos || i >= to) ? to : i + 2;
            continue;
        }

        if (ch == '"' || ch == '\'')
        {
            i++;

            while (i < to && text[i] != ch)
            {
                i += (text[i] == '\\') ? 2 : 1;
            }

            i++;
            continue;
        }

        if (std::isdigit ((unsigned char) ch))
        {
            while (isNameChar (i) || (i < to && text[i] == '.'))
            {
                i++;
            }

            continue;
        }

        if (isNameStart (i))
        {
            size_t                  start     = i;
            size_t                  end       = 0;
            size_t                  next      = 0;
            size_t                  before    = start;
            std::string             root;
            std::vector<Reference>  inner;
            bool                    isMember  = false;
            bool                    isCalled  = false;



            while (isNameChar (i))
            {
                i++;
            }

            root = text.substr (start, i - start);
            end  = i;

            while (before > from && text[before - 1] == ' ')
            {
                before--;
            }

            isMember = (before > from && text[before - 1] == '.') ||
                       (before > from + 1 && text[before - 1] == '>' && text[before - 2] == '-');

            if (isMember)
            {
                continue;
            }

            for (;;)
            {
                if (end < to && text[end] == '.' && isNameStart (end + 1))
                {
                    end += 2;

                    while (isNameChar (end))
                    {
                        end++;
                    }
                }
                else if (end + 2 < to && text[end] == '-' && text[end + 1] == '>' && isNameStart (end + 2))
                {
                    end += 3;

                    while (isNameChar (end))
                    {
                        end++;
                    }
                }
                else if (end < to && text[end] == '[')
                {
                    size_t  depth = 0;
                    size_t  close = end;



                    for (; close < to; close++)
                    {
                        depth += (text[close] == '[') ? 1 : 0;
                        depth -= (text[close] == ']') ? 1 : 0;

                        if (depth == 0)
                        {
                            break;
                        }
                    }

                    if (close >= to)
                    {
                        break;
                    }

                    ScanReferences (text, end + 1, close, inner);
                    end = close + 1;
                }
                else
                {
                    break;
                }
            }

            next     = text.find_first_not_of (' ', end);
            isCalled = next != std::string::npos && next < to && text[next] == '(';

            if (!isCalled)
            {
                references.push_back ({ text.substr (start, end - start), root, start, end });
            }
            else if (end > start + root.size())
            {
                references.push_back ({ root, root, start, start + root.size() });
            }

            references.insert (references.end(), inner.begin(), inner.end());
            i = end;
            continue;
        }

        i++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder::GetAssigned
//
//  The reference left of a lone `=` or of a compound assignment, and the
//  operand of `++` and `--` before or after it. A `*` ahead of a reference
//  that starts a statement or follows an operator is a dereference, which is
//  part of what is assigned.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<AutoWatchBuilder::Reference> AutoWatchBuilder::GetAssigned (const std::string & text)
{
    std::vector<Reference>  references = GetReferences (text);
    std::vector<Reference>  assigned;
    size_t                  i          = 0;
    auto                    skipBack   = [&] (size_t at) { while (at > 0 && text[at - 1] == ' ') { at--; } return at; };
    auto                    findEnding = [&] (size_t end) -> const Reference *
    {
        for (const Reference & reference : references)
        {
            if (reference.end == end)
            {
                return &reference;
            }
        }

        return nullptr;
    };
    auto                    findStarting = [&] (size_t start) -> const Reference *
    {
        for (const Reference & reference : references)
        {
            if (reference.start == start)
            {
                return &reference;
            }
        }

        return nullptr;
    };
    auto                    add          = [&] (const Reference * reference)
    {
        Reference  target;
        size_t     star = 0;



        if (reference == nullptr)
        {
            return;
        }

        target = *reference;
        star   = skipBack (reference->start);

        if (star > 0 && text[star - 1] == '*')
        {
            size_t  ahead = skipBack (star - 1);



            if (ahead == 0 || std::strchr (";{}(,=", text[ahead - 1]) != nullptr)
            {
                target.text = "*" + target.text;
            }
        }

        assigned.push_back (std::move (target));
    };



    while (i < text.size())
    {
        char  ch   = text[i];
        char  next = (i + 1 < text.size()) ? text[i + 1] : '\0';
        char  prev = (i > 0) ? text[i - 1] : '\0';



        if (ch == '/' && next == '/')
        {
            break;
        }

        if (ch == '/' && next == '*')
        {
            i = text.find ("*/", i + 2);
            i = (i == std::string::npos) ? text.size() : i + 2;
            continue;
        }

        if (ch == '"' || ch == '\'')
        {
            i++;

            while (i < text.size() && text[i] != ch)
            {
                i += (text[i] == '\\') ? 2 : 1;
            }

            i++;
            continue;
        }

        if (ch == '=')
        {
            size_t  opStart = i;



            if (next == '=')
            {
                i += 2;
                continue;
            }

            if (std::strchr ("!<>", prev) != nullptr && prev != '\0')
            {
                bool  isShift = i >= 2 && (prev == '<' || prev == '>') && text[i - 2] == prev;



                if (!isShift)
                {
                    i++;
                    continue;
                }

                opStart = i - 2;
            }
            else if (prev != '\0' && std::strchr ("+-*/%&|^", prev) != nullptr)
            {
                opStart = i - 1;
            }

            add (findEnding (skipBack (opStart)));
            i++;
            continue;
        }

        if ((ch == '+' || ch == '-') && next == ch)
        {
            size_t  after = text.find_first_not_of (' ', i + 2);
            size_t  back  = skipBack (i);



            if (after != std::string::npos && findStarting (after) != nullptr)
            {
                add (findStarting (after));
            }
            else
            {
                add (findEnding (back));
            }

            i += 2;
            continue;
        }

        i++;
    }

    return assigned;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder::GetIdentifiers
//
////////////////////////////////////////////////////////////////////////////////

std::set<std::string> AutoWatchBuilder::GetIdentifiers (const std::string & text)
{
    std::set<std::string>  names;
    size_t                 i = 0;



    while (i < text.size())
    {
        char  ch = text[i];



        if (ch == '/' && i + 1 < text.size() && text[i + 1] == '/')
        {
            break;
        }

        if (ch == '/' && i + 1 < text.size() && text[i + 1] == '*')
        {
            i = text.find ("*/", i + 2);
            i = (i == std::string::npos) ? text.size() : i + 2;
            continue;
        }

        if (ch == '"' || ch == '\'')
        {
            i++;

            while (i < text.size() && text[i] != ch)
            {
                i += (text[i] == '\\') ? 2 : 1;
            }

            i++;
            continue;
        }

        if (std::isalpha ((unsigned char) ch) || ch == '_')
        {
            size_t  start    = i;
            size_t  before   = start;
            bool    isMember = false;



            while (i < text.size() && (std::isalnum ((unsigned char) text[i]) || text[i] == '_'))
            {
                i++;
            }

            while (before > 0 && text[before - 1] == ' ')
            {
                before--;
            }

            isMember = (before > 0 && text[before - 1] == '.') ||
                       (before > 1 && text[before - 1] == '>' && text[before - 2] == '-');

            if (!isMember)
            {
                names.insert (text.substr (start, i - start));
            }

            continue;
        }

        if (std::isdigit ((unsigned char) ch))
        {
            while (i < text.size() && (std::isalnum ((unsigned char) text[i]) || text[i] == '.'))
            {
                i++;
            }

            continue;
        }

        i++;
    }

    return names;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder::IsSameRegisters
//
////////////////////////////////////////////////////////////////////////////////

bool AutoWatchBuilder::IsSameRegisters (const Cpu6502Registers & left, const Cpu6502Registers & right)
{
    return left.pc == right.pc && left.a == right.a && left.x == right.x &&
           left.y  == right.y  && left.sp == right.sp && left.p == right.p;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder::AddAutoWatches
//
//  Each register, flag and address the instruction touches, with what it holds
//  NOW. Something already listed for the current instruction is not listed
//  again for the previous one. An address in a bank that isn't mapped now has
//  the bank ahead of it and that bank's byte.
//
////////////////////////////////////////////////////////////////////////////////

void AutoWatchBuilder::AddAutoWatches (DebugSession & session, const InstructionTouches::Result & touches,
                                       const Cpu6502Registers & now, bool isPrevious,
                                       std::vector<DebuggerViewSnapshot::AutoWatchLine> & lines)
{
    static constexpr std::pair<char, Byte>  kFlagBits[] =
    {
        { 'C', 0x01 }, { 'Z', 0x02 }, { 'I', 0x04 }, { 'D', 0x08 }, { 'V', 0x40 }, { 'N', 0x80 },
    };



    for (const InstructionTouches::Item & item : touches.items)
    {
        DebuggerViewSnapshot::AutoWatchLine  line;
        std::string                          symbol;
        SymbolTableId                        table    = SymbolTableId::Main;
        MemoryRegion                         region   = MemoryRegion::MainRam;
        Byte                                 value    = 0;
        bool                                 isMapped = item.at.IsCurrentView() || item.at == session.GetTarget().ResolveCurrentView (item.address);
        std::string                          space    = isMapped ? std::string() : item.at.GetWord();
        Word                                 address  = isMapped ? item.address : item.at.GetAddress();
        std::string                          listed   = space.empty() ? std::format ("${:04X}", address) : std::format ("{}:${:04X}", space, address);



        line.isRead     = item.isRead;
        line.isWrite    = item.isWrite;
        line.isPrevious = isPrevious;

        if (item.kind == InstructionTouches::Kind::Register)
        {
            Byte  held = CodeAnnotations::GetRegisterByte (item.name, now);

            line.key   = "R:" + item.name;
            line.label = item.name;
            line.value = std::format ("{:02X}", held);
        }
        else if (item.kind == InstructionTouches::Kind::Flag)
        {
            line.key   = "F:" + item.name;
            line.label = item.name;

            for (const auto & [letter, bit] : kFlagBits)
            {
                if (item.name[0] == letter)
                {
                    line.value = (now.p & bit) ? "1" : "0";
                }
            }
        }
        else
        {
            session.GetSymbols().TryFindAccessName (item.address, item.at, symbol, table);

            line.key   = "M:" + BankList::GetAddressText (space, address);
            line.label = symbol.empty() ? listed : symbol + " " + listed;

            //  A soft switch has no value to read without operating it.
            if (space.empty())
            {
                line.value = (session.GetTarget().GetRegion (address) == MemoryRegion::Io || !session.TryPeek (address, value))
                             ? std::string ("--") : std::format ("{:02X}", value);
            }
            else
            {
                line.value = (!session.GetTarget().TryGetRegion (item.at, region) || region == MemoryRegion::Io || !session.GetTarget().TryPeek (item.at, value))
                             ? std::string ("--") : std::format ("{:02X}", value);
            }
        }

        AddUnlisted (std::move (line), lines);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder::AddZ80AutoWatches
//
//  The addresses are the Z80's, with its prefix, and their symbols are too.
//
////////////////////////////////////////////////////////////////////////////////

void AutoWatchBuilder::AddZ80AutoWatches (DebugSession & session, const Z80InstructionTouches::Result & touches, const Z80Registers & now,
                                          bool isPrevious, std::vector<DebuggerViewSnapshot::AutoWatchLine> & lines)
{
    using                                Set    = Z80InstructionSemantics;
    const std::string                    prefix = DebugProcessorText::GetPrefix (DebugProcessor::Z80);
    DebuggerViewSnapshot::AutoWatchLine  line;
    std::string                          symbol;
    SymbolTableId                        table  = SymbolTableId::Main;
    Word                                 apple  = 0;
    Byte                                 value  = 0;



    line.isPrevious = isPrevious;
    line.processor  = DebugProcessor::Z80;

    for (const Set::Name & each : Set::GetNames (touches.use.readsRegisters | touches.use.writesRegisters))
    {
        line.isRead  = (touches.use.readsRegisters  & each.bits) != 0;
        line.isWrite = (touches.use.writesRegisters & each.bits) != 0;
        line.key     = "R:" + prefix + each.name;
        line.label   = each.name;
        line.value   = Z80CodeAnnotations::FormatRegister (now, each.name);
        AddUnlisted (DebuggerViewSnapshot::AutoWatchLine (line), lines);
    }

    for (const auto & [name, bit] : Z80CodeAnnotations::kFlags)
    {
        line.isRead  = (touches.use.readsFlags  & bit) != 0;
        line.isWrite = (touches.use.writesFlags & bit) != 0;
        line.key     = "F:" + prefix + name;
        line.label   = name;
        line.value   = (now.af & bit) != 0 ? "1" : "0";

        if (line.isRead || line.isWrite)
        {
            AddUnlisted (DebuggerViewSnapshot::AutoWatchLine (line), lines);
        }
    }

    for (const Z80InstructionTouches::Address & touched : touches.addresses)
    {
        bool  isInApple = session.GetTarget().TryGet6502Address (touched.address, apple);
        bool  isIo      = isInApple && session.GetTarget().GetRegion (apple) == MemoryRegion::Io;
        bool  isNamed   = session.GetSymbols (DebugProcessor::Z80).TryFindName (touched.address, symbol, table);



        line.isRead  = touched.isRead;
        line.isWrite = touched.isWrite;
        line.memory  = isInApple ? std::optional<Word> (apple) : std::nullopt;
        line.key     = std::format ("M:{}{:04X}", prefix, touched.address);
        line.label   = std::format ("{}{}{}${:04X}", isNamed ? symbol : "", isNamed ? " " : "", prefix, touched.address);
        line.value   = (isIo || !session.TryPeek (DebugProcessor::Z80, touched.address, value)) ? std::string ("--") : std::format ("{:02X}", value);
        AddUnlisted (DebuggerViewSnapshot::AutoWatchLine (line), lines);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoWatchBuilder::AddUnlisted
//
////////////////////////////////////////////////////////////////////////////////

void AutoWatchBuilder::AddUnlisted (DebuggerViewSnapshot::AutoWatchLine && line, std::vector<DebuggerViewSnapshot::AutoWatchLine> & lines)
{
    if (!std::ranges::contains (lines, line.key, &DebuggerViewSnapshot::AutoWatchLine::key))
    {
        lines.push_back (std::move (line));
    }
}
