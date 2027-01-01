#include "Pch.h"

#include "Debugger/Basic/BasicStopMonitor.h"
#include "Debugger/Basic/BasicProgramFactory.h"
#include "Debugger/Basic/BusinessBasicRelease.h"
#include "Debugger/BreakpointTable.h"
#include "Debugger/IDebugExpressionContext.h"
#include "Debugger/IDebugTarget.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BasicStopMonitor::IsApplesoftVisible
//
////////////////////////////////////////////////////////////////////////////////

bool BasicStopMonitor::IsApplesoftVisible (const IDebugExpressionContext & context)
{
    return IsApplesoftIn (MakePeek (context));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicStopMonitor::IsApplesoftInRom
//
////////////////////////////////////////////////////////////////////////////////

bool BasicStopMonitor::IsApplesoftInRom (const IDebugTarget & target)
{
    return IsApplesoftIn ([&target] (Word address)
    {
        Byte  value = 0;



        target.TryPeekRom (address, value);
        return value;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicStopMonitor::IsApplesoftIn
//
//  JSR CHRGET, JSR the statement dispatcher, at the statement entry.
//
////////////////////////////////////////////////////////////////////////////////

bool BasicStopMonitor::IsApplesoftIn (const Peek & peek)
{
    static constexpr Byte  kEntry[] = { 0x20, 0xB1, 0x00, 0x20, 0x28, 0xD8 };
    bool                   isSame   = true;



    for (size_t i = 0; i < std::size (kEntry) && isSame; i++)
    {
        isSame = peek ((Word) (kSignature + i)) == kEntry[i];
    }

    return isSame;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicStopMonitor::ForgetDisabledValues
//
//  A disabled variable breakpoint is not polled, so the value taken for it
//  goes stale; it is dropped, and once enabled again the entry starts from
//  the value at the next boundary.
//
////////////////////////////////////////////////////////////////////////////////

void BasicStopMonitor::ForgetDisabledValues()
{
    std::erase_if (m_values, [this] (const auto & value)
    {
        Breakpoint  entry;



        return !m_table.TryFind (value.first, entry) || !entry.enabled;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicStopMonitor::MarkPages
//
//  The pages of every Business BASIC release, since an entry can be added
//  before the interpreter is loaded.
//
////////////////////////////////////////////////////////////////////////////////

void BasicStopMonitor::MarkPages (DebugHookFilter::Table & pages) const
{
    for (const Breakpoint & entry : m_table.GetAll())
    {
        if (!entry.enabled || !entry.IsBasic())
        {
            continue;
        }

        if (entry.kind == BreakpointKind::BasicError)
        {
            pages[ApplesoftProgram::kError >> 8] = true;
        }
        else
        {
            pages[ApplesoftProgram::kStatement  >> 8] = true;
            pages[ApplesoftProgram::kProgramEnd >> 8] = true;
        }

        for (const BusinessBasicRelease & release : BusinessBasicRelease::GetAll())
        {
            if (entry.kind == BreakpointKind::BasicError)
            {
                pages[release.GetErrorAddress() >> 8] = true;
            }
            else
            {
                pages[release.GetStatementAddress()  >> 8] = true;
                pages[release.GetProgramEndAddress() >> 8] = true;
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////





////////////////////////////////////////////////////////////////////////////////
//
//  BasicStopMonitor::TryBeginStep
//
//  Out takes the newest GOSUB frame now on the stack; the step ends at the
//  first statement that begins once it has been taken off.
//
////////////////////////////////////////////////////////////////////////////////

bool BasicStopMonitor::TryBeginStep (BasicStepKind kind, const IDebugExpressionContext & context, std::string & error)
{
    std::unique_ptr<IBasicProgram>  program = m_create (context, error);
    std::vector<BasicFrame>         frames;
    Step                            step    = { kind, 0 };



    if (program == nullptr)
    {
        return false;
    }

    if (kind == BasicStepKind::Out)
    {
        auto  found = frames.end();



        program->GetFrames (frames);
        found = std::ranges::find_if (frames, [] (const BasicFrame & frame) { return frame.kind == BasicFrameKind::Gosub; });

        if (found == frames.end())
        {
            error = "No GOSUB is active, so there is nothing to step out of.";
            return false;
        }

        step.frame = found->address;
    }

    m_step = step;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicStopMonitor::Rebase
//
////////////////////////////////////////////////////////////////////////////////

void BasicStopMonitor::Rebase()
{
    m_values.clear();
    m_wasProgram = false;
    m_lastLine.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicStopMonitor::TakeValues
//
////////////////////////////////////////////////////////////////////////////////

void BasicStopMonitor::TakeValues (const IDebugExpressionContext & context)
{
    std::string                     reason;
    std::unique_ptr<IBasicProgram>  program = m_create (context, reason);



    Rebase();

    if (program == nullptr)
    {
        return;
    }

    for (const Breakpoint & entry : m_table.GetAll())
    {
        BasicReference  reference;



        if (entry.enabled && entry.kind == BreakpointKind::BasicVariable && program->ParseReference (entry.basicName, reference))
        {
            m_values[entry.id] = program->GetValueBytes (reference);
        }
    }

    m_lastLine   = program->GetCurrentLine();
    m_wasProgram = m_lastLine.has_value();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicStopMonitor::Poll
//
//  The addresses of Applesoft and of every Business BASIC release are
//  tested first, so other code costs only those comparisons.
//
////////////////////////////////////////////////////////////////////////////////

bool BasicStopMonitor::Poll (Word pc, const IDebugExpressionContext & context)
{
    std::string                     reason;
    std::unique_ptr<IBasicProgram>  program;
    bool                            isApplesoft = pc == ApplesoftProgram::kStatement || pc == ApplesoftProgram::kProgramEnd || pc == ApplesoftProgram::kError;
    auto                            isStop      = [pc] (const BusinessBasicRelease & release) { return release.IsStopAddress (pc); };



    if (!isApplesoft && std::ranges::none_of (BusinessBasicRelease::GetAll(), isStop))
    {
        return false;
    }

    program = m_create (context, reason);

    if (program == nullptr)
    {
        return false;
    }

    if (pc == program->GetErrorAddress())
    {
        return PollError (*program, context);
    }

    if (pc == program->GetStatementAddress() || pc == program->GetProgramEndAddress())
    {
        return PollBoundary (pc, *program, context);
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicStopMonitor::PollBoundary
//
//  Each variable entry's value is taken at every boundary; one that differs
//  from the last boundary's, both in the program, stops. A line entry stops
//  as its line begins, and a step ends at a statement of the program.
//
////////////////////////////////////////////////////////////////////////////////

bool BasicStopMonitor::PollBoundary (Word pc, const IBasicProgram & program, const IDebugExpressionContext & context)
{
    using Change = std::pair<std::string, std::string>;

    std::optional<Word>      line        = program.GetCurrentLine();
    std::optional<Word>      changeLine  = m_lastLine;
    bool                     isProgram   = line.has_value();
    bool                     isStatement = pc == program.GetStatementAddress();
    bool                     isLine      = isStatement && isProgram && program.IsAtLineStart (*line);
    std::map<int, Change>    changes;
    int                      hitId       = -1;
    bool                     isHit       = false;
    auto                     isMatch     = [&] (const Breakpoint & entry)
    {
        return (entry.kind == BreakpointKind::BasicLine     && isLine && entry.first == *line) ||
               (entry.kind == BreakpointKind::BasicVariable && changes.contains (entry.id));
    };



    for (const Breakpoint & entry : m_table.GetAll())
    {
        BasicReference     reference;
        std::vector<Byte>  bytes;
        auto               found = m_values.find (entry.id);



        if (!entry.enabled || entry.kind != BreakpointKind::BasicVariable || !program.ParseReference (entry.basicName, reference))
        {
            continue;
        }

        bytes = program.GetValueBytes (reference);

        if (isProgram && m_wasProgram && found != m_values.end() && found->second != bytes)
        {
            changes[entry.id] = { program.FormatValueBytes (reference.type, found->second), program.FormatValueBytes (reference.type, bytes) };
        }

        m_values[entry.id] = bytes;
    }

    m_wasProgram = isProgram;
    m_lastLine   = line;

    if (m_isReplay)
    {
        return m_table.IsInterpreterStop (isMatch, context);
    }

    isHit = m_table.TryMatchInterpreter (isMatch, context, hitId);

    if (isHit)
    {
        Breakpoint  entry;



        m_table.TryFind (hitId, entry);
        m_stop = BasicStop { StopReason::Breakpoint, hitId, { line } };

        if (changes.contains (hitId))
        {
            m_stop->report.variable   = entry.basicName;
            m_stop->report.changeLine = changeLine;
            m_stop->report.previous   = changes[hitId].first;
            m_stop->report.value      = changes[hitId].second;
        }

        return true;
    }

    if (isStatement && isProgram && IsStepDone (isLine, program))
    {
        m_stop = BasicStop { StopReason::BasicStep, std::nullopt, { line } };
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicStopMonitor::PollError
//
//  The stop is at ERROR's first instruction, before ON ERR's handler
//  runs.
//
////////////////////////////////////////////////////////////////////////////////

bool BasicStopMonitor::PollError (const IBasicProgram & program, const IDebugExpressionContext & context)
{
    Word  code    = 0;
    int   hitId   = -1;
    auto  isMatch = [] (const Breakpoint & entry) { return entry.kind == BreakpointKind::BasicError; };



    if (m_isReplay)
    {
        return m_table.IsInterpreterStop (isMatch, context);
    }

    if (!m_table.TryMatchInterpreter (isMatch, context, hitId))
    {
        return false;
    }

    context.TryGetRegister ("X", code);

    m_stop                     = BasicStop { StopReason::BasicError, hitId, { program.GetCurrentLine() } };
    m_stop->report.errorCode   = (Byte) code;
    m_stop->report.error       = program.GetErrorMessage ((Byte) code);
    m_stop->report.isHandled   = program.IsErrorHandled();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicStopMonitor::IsStepDone
//
//  A GOSUB frame has been taken off once the statement's newest frame
//  starts past the frame's first byte.
//
////////////////////////////////////////////////////////////////////////////////

bool BasicStopMonitor::IsStepDone (bool isLine, const IBasicProgram & program) const
{
    if (!m_step.has_value())
    {
        return false;
    }

    switch (m_step->kind)
    {
    case BasicStepKind::Line:
        return isLine;

    case BasicStepKind::Out:
        return program.GetStatementStack() > m_step->frame;

    default:
        return true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicStopMonitor::MakePeek
//
////////////////////////////////////////////////////////////////////////////////

BasicStopMonitor::Peek BasicStopMonitor::MakePeek (const IDebugExpressionContext & context)
{
    return [&context] (Word address)
    {
        Byte  value = 0;



        context.TryPeek (address, value);
        return value;
    };
}
