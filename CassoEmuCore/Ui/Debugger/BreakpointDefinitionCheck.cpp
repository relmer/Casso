#include "Pch.h"

#include "Ui/Debugger/BreakpointDefinitionCheck.h"
#include "Debugger/AppleWinBreakpointParser.h"
#include "Debugger/Basic/ApplesoftProgram.h"
#include "Debugger/Basic/BasicProgramFactory.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CDebug/CExpressionParser.h"
#include "Debugger/ConditionContext.h"
#include "Debugger/DiskBreakSpecText.h"
#include "Debugger/DiskValueSymbols.h"
#include "Debugger/Handlers/BasicHandlers.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/Pascal/PascalExpressionParser.h"
#include "Debugger/Pascal/PascalSources.h"
#include "Machines/Apple2/Common/VideoTiming.h"
#include "Z80/Z80RegisterNames.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointDefinitionCheck::GetError
//
//  The fields first, then the limits the command's handler checks, then the
//  condition, as the handler would evaluate it once, and last a duplicate. A
//  condition that reads as C, because a name in it is a C variable of the
//  loaded program, is checked by the C parser against the program's types.
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointDefinitionCheck::GetError (const BreakpointDefinition & definition, const DebuggerViewSnapshot & snapshot, std::optional<int> editedId,
                                                 std::optional<DebugProcessor> processor)
{
    DebugProcessor       cpu     = processor.value_or (GetProcessor (snapshot, editedId));
    SnapshotContext      context (snapshot, cpu);
    DebugCommand         command;
    std::string          error;
    bool                 isMade  = AppleWinBreakpointParser::TryMakeBreakpoint (definition, context, command, error);
    bool                 isWatch = command.verb == DebugVerb::SetMemoryWatchpoint || command.verb == DebugVerb::SetReadWatchpoint ||
                                   command.verb == DebugVerb::SetWriteWatchpoint;
    bool                 isValue = command.verb == DebugVerb::SetValueBreakpoint;
    HRESULT              hr      = S_OK;



    if (!isMade)
    {
        return error.empty() ? std::string ("The breakpoint cannot be read.") : error;
    }

    error = GetRangeError (command, snapshot);

    if (!error.empty())
    {
        return error;
    }

    if (!command.expression.IsEmpty())
    {
        hr = ConditionContext::Validate (command.expression, context, isWatch || isValue, isValue || (isWatch && command.text != "BEFORE"), error);

        if (FAILED (hr))
        {
            return error;
        }

        error = GetCError (command.expression, context, snapshot);

        if (!error.empty())
        {
            return error;
        }
    }

    return GetDuplicateError (command, snapshot, editedId, cpu);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointDefinitionCheck::GetConditionError
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointDefinitionCheck::GetConditionError (const std::string & text, const DebuggerViewSnapshot & snapshot)
{
    SnapshotContext  context    (snapshot, DebugProcessor::M6502);
    SnapshotContext  contextZ80 (snapshot, DebugProcessor::Z80);
    std::string      errorZ80;
    Expression       expression;
    std::string      error;
    HRESULT          hr         = S_OK;
    HRESULT          hrZ80      = E_FAIL;



    if (text.find_first_not_of (" \t") == std::string::npos || context.IsPascalExpression (text))
    {
        return std::string();
    }

    hr = DebugExpressionEvaluator::ParseCondition (text, expression, error, context.GetNumberSyntax());

    //  The C parser reads what this grammar can't, such as a number past 32
    //  bits; with no C program loaded that reading is no use.
    if (SUCCEEDED (hr) && expression.isC && snapshot.cInfo == nullptr)
    {
        hr = DebugExpressionEvaluator::Parse (text, expression, error, context.GetNumberSyntax());
    }

    if (SUCCEEDED (hr))
    {
        hr = ConditionContext::Validate (expression, context, false, false, error);

        if (FAILED (hr) && snapshot.hasZ80)
        {
            hrZ80 = ConditionContext::Validate (expression, contextZ80, false, false, errorZ80);
        }
    }

    if (SUCCEEDED (hrZ80))
    {
        return std::string();
    }

    return FAILED (hr) ? error : GetCError (expression, context, snapshot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointDefinitionCheck::GetCError
//
//  Why the C parser can't read a condition that reads as C while debug info is
//  loaded: a syntax error, a call, or an assignment. Empty for any other
//  condition.
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointDefinitionCheck::GetCError (const Expression & condition, const IDebugExpressionContext & context, const DebuggerViewSnapshot & snapshot)
{
    CExpression  parsed;
    std::string  error;
    bool         isC = snapshot.cInfo != nullptr && (condition.isC || context.IsCExpression (condition.text));
    HRESULT      hr  = S_OK;



    if (isC)
    {
        hr = CExpressionParser::Parse (condition.text, snapshot.cInfo.get(), parsed, error);
    }

    return FAILED (hr) ? error : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointDefinitionCheck::ToUpper
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointDefinitionCheck::ToUpper (const std::string & text)
{
    std::string  upper = text;



    std::ranges::transform (upper, upper.begin(), [] (char ch) { return (char) std::toupper ((unsigned char) ch); });
    return upper;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointDefinitionCheck::GetRangeError
//
//  What the handlers check after the parse: a BASIC line number, a BASIC
//  variable's form, a scanline and a cycle inside the frame, and a Disk II
//  logic with the breakpoint's drive for a disk breakpoint.
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointDefinitionCheck::GetRangeError (const DebugCommand & command, const DebuggerViewSnapshot & snapshot)
{
    Word            line      = 0;
    BasicReference  reference;
    bool            isVbl     = command.text == "VBL";
    DiskBreakSpec   disk      = command.disk.value_or (DiskBreakSpec {});
    int             drive     = DiskBreakSpec::GetDriveNumber (disk.drive);



    switch (command.verb)
    {
    case DebugVerb::SetBasicLineBreakpoint:
        return BasicHandlers::TryParseLine (command.text, line) ? std::string() : std::string ("The line number must be 0 to 63999.");

    case DebugVerb::SetBasicVariableBreakpoint:
        return BasicProgramFactory::TryParseReference (command.text, reference) ? std::string()
             : std::string ("The variable must be written as a program writes it: A, B%, C$ or D(3,4).");

    case DebugVerb::BreakOnVideoLine:
        return (command.a1 < VideoTiming::kScanlinesPerFrame) ? std::string()
             : std::format ("Scanline {:X} is past the frame. Scanlines run from 0 to {:X}.", command.a1, VideoTiming::kScanlinesPerFrame - 1);

    case DebugVerb::BreakOnBeam:
        if (!isVbl && command.a1 >= VideoTiming::kScanlinesPerFrame)
        {
            return std::format ("Scanline {:X} is past the frame. Scanlines run from 0 to {:X}.", command.a1, VideoTiming::kScanlinesPerFrame - 1);
        }

        return (isVbl || command.a2 < VideoTiming::kCyclesPerScanline) ? std::string()
             : std::format ("Cycle {:X} is past the scanline. Cycles run from 0 to {:X}.", command.a2, VideoTiming::kCyclesPerScanline - 1);

    case DebugVerb::SetDiskBreakpoint:
        if (snapshot.diskSlots.empty() || (disk.slot.has_value() && !std::ranges::contains (snapshot.diskSlots, *disk.slot)))
        {
            return DiskBreakSpecText::GetNoControllerText (snapshot.diskSlots.empty() ? std::nullopt : disk.slot);
        }

        return (drive <= snapshot.diskDriveCount) ? std::string() : std::format ("This machine has no drive {}.", drive);

    case DebugVerb::SetSourceBreakpoint:
        return GetSourceFileError (command, snapshot);

    default:
        return std::string();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointDefinitionCheck::GetSourceFileError
//
//  A source line breakpoint's file is one of the loaded debug file's, found
//  as the command finds it, so the file the dialog shows is the one checked.
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointDefinitionCheck::GetSourceFileError (const DebugCommand & command, const DebuggerViewSnapshot & snapshot)
{
    bool          hasSource = snapshot.source.has_value();
    bool          isKnown   = hasSource && BreakpointHandlers::FindSourceFile (snapshot.source->files, command.text).has_value();
    std::wstring  debugFile = hasSource ? snapshot.source->debugFilePath : std::wstring();



    return isKnown ? std::string() : BreakpointHandlers::GetUnknownSourceFileError (command.text, debugFile);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointDefinitionCheck::GetDuplicateError
//
//  An execution breakpoint over the same addresses with the same condition
//  as one already set, other than the one being edited.
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointDefinitionCheck::GetDuplicateError (const DebugCommand & command, const DebuggerViewSnapshot & snapshot, std::optional<int> editedId, DebugProcessor processor)
{
    Word  last = command.hasA2 ? command.a2 : command.a1;



    if (command.verb != DebugVerb::SetBreakpoint)
    {
        return std::string();
    }

    for (const DebuggerViewSnapshot::BreakpointLine & bp : snapshot.breakpoints)
    {
        bool  isSame = bp.info.kind == BreakpointKind::Address && bp.info.address == command.a1 && bp.info.last == last &&
                       bp.info.processor == processor && bp.info.condition == command.expression.text && bp.id != editedId.value_or (-1);



        if (isSame)
        {
            return std::format ("Breakpoint #{} is already set at {}${:04X}.", bp.id, DebugProcessorText::GetPrefix (bp.info.processor), command.a1);
        }
    }

    return std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointDefinitionCheck::GetProcessor
//
//  An edited breakpoint's processor, and the current one for a new breakpoint.
//
////////////////////////////////////////////////////////////////////////////////

DebugProcessor BreakpointDefinitionCheck::GetProcessor (const DebuggerViewSnapshot & snapshot, std::optional<int> editedId)
{
    auto  edited = std::ranges::find_if (snapshot.breakpoints, [editedId] (const DebuggerViewSnapshot::BreakpointLine & bp) { return editedId.has_value() && bp.id == *editedId; });



    return (edited == snapshot.breakpoints.end()) ? snapshot.processor : edited->info.processor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointDefinitionCheck::SnapshotContext::TryGetRegister
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointDefinitionCheck::SnapshotContext::TryGetRegister (const std::string & name, Word & value) const
{
    value = 0;

    if (IsZ80())
    {
        return Z80RegisterNames::IsName (name);
    }

    return name == "A" || name == "X" || name == "Y" || name == "P" || name == "S" || name == "PC";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointDefinitionCheck::SnapshotContext::TryPeek
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointDefinitionCheck::SnapshotContext::TryPeek (Word address, Byte & value) const
{
    (void) address;

    value = 0;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointDefinitionCheck::SnapshotContext::IsCExpression
//
//  As DebugSession::IsCExpression, from the snapshot's C debug info.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointDefinitionCheck::SnapshotContext::IsCExpression (const std::string & text) const
{
    return m_snapshot.cInfo != nullptr && CExpressionParser::IsCCondition (*m_snapshot.cInfo, text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointDefinitionCheck::SnapshotContext::IsPascalExpression
//
//  A condition with a variable of the Pascal listings.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointDefinitionCheck::SnapshotContext::IsPascalExpression (const std::string & text) const
{
    PascalSyntax  syntax;
    std::string   error;



    return m_snapshot.source.has_value() && m_snapshot.source->pascalSources != nullptr &&
           PascalExpressionParser::TryParse (text, syntax, error) && PascalSources::HasVariable (*m_snapshot.source->pascalSources, syntax);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointDefinitionCheck::SnapshotContext::TryResolveSymbol
//
//  The disk values on a machine with a Disk II, the flags P.C to P.N, a
//  search result @n, and the processor's symbols.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointDefinitionCheck::SnapshotContext::TryResolveSymbol (const std::string & name, Word & address) const
{
    std::string  upper  = ToUpper (name);
    bool         isFlag = upper.size() == 3 && upper.starts_with ("P.") && std::string_view ("CZIDBVN").find (upper[2]) != std::string_view::npos;
    bool         isHit  = upper.size() >= 2 && upper[0] == '@' && upper.find_first_not_of ("0123456789", 1) == std::string::npos;



    const std::shared_ptr<const DebuggerViewSnapshot::SymbolsState>  & symbols = m_snapshot.GetSymbols (m_processor);



    address = 0;

    if (DiskValueSymbols::IsDiskValue (name))
    {
        return !m_snapshot.diskSlots.empty();
    }

    if (isFlag || isHit)
    {
        return true;
    }

    if (symbols == nullptr)
    {
        return false;
    }

    for (const SymbolInfo & symbol : symbols->symbols)
    {
        if (ToUpper (symbol.name) == upper)
        {
            address = symbol.address;
            return true;
        }
    }

    return false;
}
