#include "Pch.h"

#include "Ui/Debugger/PascalAutoWatches.h"

#include "Debugger/DebugSession.h"
#include "Debugger/Pascal/PCodeEffectText.h"
#include "Debugger/Pascal/PascalView.h"
#include "Debugger/Pascal/PascalWatchContext.h"
#include "Debugger/Pascal/PascalWatchRows.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalAutoWatches::Build
//
////////////////////////////////////////////////////////////////////////////////

void PascalAutoWatches::Build (DebugSession & session, DebuggerViewSnapshot & snapshot)
{
    std::shared_ptr<const PascalSourceList>  sources = session.GetPascalSources();
    uint64_t                                 cycles  = session.GetTarget().GetCycleCount();



    if (snapshot.pascalView == nullptr || snapshot.pascalFrame >= snapshot.pascalView->frames.size())
    {
        m_lastLine        = {};
        m_lastInstruction = {};
        return;
    }

    PascalWatchContext  context (*snapshot.pascalView, snapshot.pascalFrame, *sources, session.GetTarget());

    BuildLine        (context, cycles, *sources, snapshot);
    BuildInstruction (context, cycles, snapshot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalAutoWatches::BuildLine
//
//  The line of the last stop in this call of the procedure is the one that ran
//  before this one, as a loop's first line is after its last. With no such stop it
//  is the line above that has code. What a line assigns is worked out at its stop,
//  so an element is the one the line wrote, whatever its index is later.
//
////////////////////////////////////////////////////////////////////////////////

void PascalAutoWatches::BuildLine (const PascalWatchContext & context, uint64_t cycles, const PascalSourceList & sources, DebuggerViewSnapshot & snapshot)
{
    const PascalFrameView         & frame   = snapshot.pascalView->frames[snapshot.pascalFrame];
    const PascalLineRange         * range   = nullptr;
    const PascalSource            * source  = PascalSources::Find (sources, frame.position, &range);
    bool                            isInner = snapshot.pascalFrame == 0;
    bool                            isSame  = false;
    std::string                     text;
    std::vector<PascalReference>    assigned;



    if (source == nullptr || context.GetScope() < 0)
    {
        m_lastLine = isInner ? LastLine() : m_lastLine;
        return;
    }

    text                    = GetLine (*source, range->line);
    snapshot.isAtSourceLine = true;

    if (isInner && (!m_lastLine.isValid || m_lastLine.cycles != cycles))
    {
        isSame = m_lastLine.isValid && m_lastLine.mp == frame.frame.mp && m_lastLine.position.segmentHash == frame.position.segmentHash &&
                 m_lastLine.position.procedure == frame.position.procedure;

        //  Another stop in the line, as a step by p-code makes, is not a line that ran.
        if (!isSame || m_lastLine.line != range->line)
        {
            m_lastLine.hasBefore = isSame;
            m_lastLine.previous  = isSame ? std::move (m_lastLine.assigned) : std::vector<PascalReference>();
            m_lastLine.assigned  = GetAssigned (context, text);
        }

        m_lastLine.cycles   = cycles;
        m_lastLine.mp       = frame.frame.mp;
        m_lastLine.position = frame.position;
        m_lastLine.line     = range->line;
        m_lastLine.isValid  = true;
    }

    assigned = (isInner && m_lastLine.hasBefore) ? m_lastLine.previous : GetAssignedAbove (context, *source, frame.position, range->line);

    for (const PascalReference & reference : PascalLineReferences::Get (text))
    {
        if (IsVariable (context, reference.root))
        {
            AddReference (context, reference.root, false, "", snapshot.cAutoWatches);
            AddReference (context, reference.text, true,  "", snapshot.cAutoWatches);
        }
    }

    for (const PascalReference & reference : assigned)
    {
        AddReference (context, reference.root, false, reference.text, snapshot.cAutoWatches);
        AddReference (context, reference.text, true,  reference.text, snapshot.cAutoWatches);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalAutoWatches::GetLine
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalAutoWatches::GetLine (const PascalSource & source, int line)
{
    size_t  at = 0;



    for (int i = 1; i < line && at < source.text.size(); i++)
    {
        at = (std::min) (source.text.find ('\n', at), source.text.size() - 1) + 1;
    }

    return source.text.substr (at, source.text.find ('\n', at) - at);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalAutoWatches::GetAssigned
//
////////////////////////////////////////////////////////////////////////////////

std::vector<PascalReference> PascalAutoWatches::GetAssigned (const PascalWatchContext & context, const std::string & text)
{
    std::vector<PascalReference>  assigned;
    PascalWatchRows               rows (context);



    for (PascalReference & reference : PascalLineReferences::Get (text))
    {
        if (reference.isAssigned && IsVariable (context, reference.root))
        {
            reference.text = PascalLineReferences::ResolveIndexes (reference.text, [&rows] (const std::string & index)
            {
                std::vector<CWatchRow>  value = rows.GetExpressionRows (index);

                return value.front().isError ? std::nullopt : std::optional<std::string> (value.front().value);
            });

            assigned.push_back (std::move (reference));
        }
    }

    return assigned;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalAutoWatches::GetAssignedAbove
//
//  The nearest line above with a start in the same procedure.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<PascalReference> PascalAutoWatches::GetAssignedAbove (const PascalWatchContext & context, const PascalSource & source, const PascalPosition & position, int line)
{
    int  above = 0;



    for (const PascalLineRange & range : source.map.GetRanges())
    {
        bool  isProcedure = range.first.segmentHash == position.segmentHash && range.first.procedure == position.procedure;



        above = (isProcedure && range.isStart && range.line < line) ? (std::max) (above, range.line) : above;
    }

    return (above > 0) ? GetAssigned (context, GetLine (source, above)) : std::vector<PascalReference>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalAutoWatches::IsVariable
//
////////////////////////////////////////////////////////////////////////////////

bool PascalAutoWatches::IsVariable (const PascalWatchContext & context, const std::string & identifier)
{
    return context.GetDeclarations()->FindVariable (context.GetScope(), identifier).has_value();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalAutoWatches::AddReference
//
//  A variable is listed whatever its value is, as Locals lists it. A part of one
//  that has no value, as with a NIL pointer, is left out. A variable that is
//  listed already is marked when a part of it was assigned.
//
////////////////////////////////////////////////////////////////////////////////

void PascalAutoWatches::AddReference (const PascalWatchContext & context, const std::string & text, bool isPart, const std::string & assigned, Autos & ioAutos)
{
    std::string             key   = PascalTokenizer::GetKey (text);
    auto                    found = std::ranges::find_if (ioAutos, [&key] (const DebuggerViewSnapshot::CAutoWatch & each) { return PascalTokenizer::GetKey (each.key) == key; });
    std::vector<CWatchRow>  rows;



    if (found != ioAutos.end())
    {
        if (!assigned.empty() && PascalTokenizer::GetKey (assigned) != key)
        {
            MarkAssigned (assigned, *found);
        }

        return;
    }

    rows = isPart ? PascalWatchRows (context).GetExpressionRows (text) : PascalWatchRows (context).GetVariableRows (text);

    if (rows.empty() || (isPart && rows.front().isError))
    {
        return;
    }

    ioAutos.push_back ({ text, std::move (rows) });

    if (!assigned.empty())
    {
        MarkAssigned (assigned, ioAutos.back());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalAutoWatches::MarkAssigned
//
////////////////////////////////////////////////////////////////////////////////

void PascalAutoWatches::MarkAssigned (const std::string & assigned, DebuggerViewSnapshot::CAutoWatch & ioWatch)
{
    ioWatch.isPrevious = true;

    for (const CWatchRow & row : ioWatch.rows)
    {
        if (PascalLineReferences::IsOnPath (row.path, assigned))
        {
            ioWatch.assignedPaths.insert (row.path);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalAutoWatches::BuildInstruction
//
//  The instruction at the last stop ran just before this one when it leads here in
//  the same call, with as many words on the stack. Then what it wrote and the
//  words it pushed are listed too.
//
////////////////////////////////////////////////////////////////////////////////

void PascalAutoWatches::BuildInstruction (const PascalWatchContext & context, uint64_t cycles, DebuggerViewSnapshot & snapshot)
{
    const PascalView                     & view    = *snapshot.pascalView;
    const PascalFrameView                & frame   = view.frames[snapshot.pascalFrame];
    bool                                   isInner = snapshot.pascalFrame == 0;
    bool                                   isNext  = false;
    std::optional<PCodeTouches::Result>    here;
    std::optional<PCodeEffect::Result>     effect;
    PCodeTouches::ReadWord                 readWord = [&context] (Word address, Word & outValue) { return context.TryReadWord (address, outValue); };



    here = PCodeTouches::Find (view, snapshot.pascalFrame, readWord);

    if (!here.has_value())
    {
        m_lastInstruction = isInner ? LastInstruction() : m_lastInstruction;
        return;
    }

    snapshot.isAtPCode = true;

    if (isInner)
    {
        effect = PCodeEffect::Find (view, readWord);
    }

    if (isInner && (!m_lastInstruction.isValid || m_lastInstruction.cycles != cycles))
    {
        isNext = m_lastInstruction.isValid && view.isAtFetch && m_lastInstruction.mp == frame.frame.mp &&
                 m_lastInstruction.position.segmentHash == frame.position.segmentHash && m_lastInstruction.position.procedure == frame.position.procedure &&
                 m_lastInstruction.here.IsBefore (frame.position.offset, (int) view.stack.size());

        m_lastInstruction.jumpedFrom = (isNext && IsJumpTo (m_lastInstruction.here, frame.position.offset)) ? std::optional<int> (m_lastInstruction.position.offset) : std::nullopt;

        m_lastInstruction.before   = isNext ? std::optional<PCodeTouches::Result> (std::move (m_lastInstruction.here)) : std::nullopt;
        m_lastInstruction.cycles   = cycles;
        m_lastInstruction.mp       = frame.frame.mp;
        m_lastInstruction.position = frame.position;
        m_lastInstruction.here     = *here;
        m_lastInstruction.isValid  = true;
    }

    if (effect.has_value())
    {
        snapshot.pcodeValues = std::make_shared<const DebuggerViewSnapshot::PCodeValues> (DebuggerViewSnapshot::PCodeValues {
            .inputs     = PCodeEffectText::FormatInputs (context, *effect),
            .result     = PCodeEffectText::FormatResult (context, *effect),
            .target     = effect->target.has_value() ? effect->target : effect->passedTarget,
            .isTaken    = effect->target.has_value(),
            .jumpedFrom = m_lastInstruction.jumpedFrom });
    }

    for (const PCodeTouches::Item & item : here->items)
    {
        AddTouched (context, view, snapshot.pascalFrame, item, false, snapshot.pcodeAutoWatches);
    }

    if (!isInner || !m_lastInstruction.before.has_value())
    {
        return;
    }

    for (const PCodeTouches::Item & item : m_lastInstruction.before->items)
    {
        if (item.isWrite)
        {
            AddTouched (context, view, snapshot.pascalFrame, item, true, snapshot.pcodeAutoWatches);
        }
    }

    for (int i = 0; i < (std::min) (m_lastInstruction.before->pushed, (int) view.stack.size()); i++)
    {
        AddTouched (context, view, snapshot.pascalFrame, { .kind = PCodeTouches::Item::Kind::Stack, .number = i, .address = view.stack[(size_t) i].address }, true, snapshot.pcodeAutoWatches);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalAutoWatches::IsJumpTo
//
//  The places an instruction can lead to have the instruction after it last, and
//  each other one is a jump's target.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalAutoWatches::IsJumpTo (const PCodeTouches::Result & from, int offset)
{
    return from.next.size() > 1 && offset != from.next.back();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalAutoWatches::AddTouched
//
//  A variable with the address in it, whole, or else the word.
//
////////////////////////////////////////////////////////////////////////////////

void PascalAutoWatches::AddTouched (const PascalWatchContext & context, const PascalView & view, size_t frame, const PCodeTouches::Item & item, bool isPrevious, Autos & ioAutos)
{
    std::string             identifier = (item.kind == PCodeTouches::Item::Kind::Stack) ? std::string() : context.FindIdentifierAt (item.address);
    std::vector<CWatchRow>  rows;
    auto                    found      = ioAutos.end();



    if (identifier.empty() && item.isVariableOnly)
    {
        return;
    }

    rows  = identifier.empty() ? std::vector<CWatchRow> { MakeWordRow (context, view, frame, item) } : PascalWatchRows (context).GetVariableRows (identifier);
    found = std::ranges::find (ioAutos, rows.front().path, &DebuggerViewSnapshot::CAutoWatch::key);

    if (found == ioAutos.end())
    {
        ioAutos.push_back ({ rows.front().path, std::move (rows) });
        found = ioAutos.end() - 1;
    }

    if (isPrevious)
    {
        found->isPrevious = true;
        found->assignedPaths.insert (found->key);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalAutoWatches::MakeWordRow
//
//  A word with no variable, by its number in the frame or on the stack as the
//  Locals and Pascal stack panes number them, or by its address.
//
////////////////////////////////////////////////////////////////////////////////

CWatchRow PascalAutoWatches::MakeWordRow (const PascalWatchContext & context, const PascalView & view, size_t frame, const PCodeTouches::Item & item)
{
    const std::vector<PascalFrameWord>  & words  = view.frames[frame].words;
    auto                                  word   = std::ranges::find (words, item.number, &PascalFrameWord::number);
    bool                                  isRead = true;
    Word                                  value  = 0;
    CWatchRow                             row;



    //  The stack is the 6502's, in memory of the interpreter and not of the
    //  variables.
    if (item.kind == PCodeTouches::Item::Kind::Stack)
    {
        value = view.stack[(size_t) item.number].value;
    }
    else
    {
        isRead = context.TryReadWord (item.address, value);
    }

    switch (item.kind)
    {
        case PCodeTouches::Item::Kind::Stack:
            row.path     = std::format ("stack {}", item.number);
            row.typeName = "Stack";
            break;

        case PCodeTouches::Item::Kind::Local:
            row.path     = std::format ("word {}", item.number);
            row.typeName = (word != words.end() && word->isParameter) ? "Parameter" : "Local";
            break;

        case PCodeTouches::Item::Kind::Global:
            row.path     = std::format ("global {}", item.number);
            row.typeName = "Global";
            break;

        default:
            row.path     = std::format ("${:04X}", item.address);
            row.typeName = "Memory";
            break;
    }

    row.name    = row.path;
    row.isError = !isRead;
    row.value   = !isRead     ? std::string ("Memory here can't be read.")
                : item.isByte ? std::format ("{} (${:02X})", value & 0xFF, value & 0xFF)
                :               std::format ("{} (${:04X})", (int16_t) value, value);

    return row;
}
