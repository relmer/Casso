#include "Pch.h"

#include "Debugger/AppleWinArgumentForms.h"
#include "Debugger/AppleWinMemoryParser.h"
#include "Debugger/AppleWinRunParser.h"
#include "Debugger/AppleWinViewParser.h"
#include "Debugger/CDebug/CRegisterMap.h"

#include "Debugger/AppleWinBreakpointParser.h"
#include "Debugger/AppleWinText.h"
#include "Debugger/CommandModeNames.h"
#include "Debugger/DebugExpressionEvaluator.h"
#include "Debugger/IDebugExpressionContext.h"
#include "Debugger/AppleWinCommandTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinRunParser::TryParseRunArguments
//
//  G and GG take a stop address and a skip range; T, TL, P and RTS a count;
//  R shows or sets a register; =, JSR and IN an address; OUT an address and
//  a value; KEY and PUSH values; TF a file.
//
////////////////////////////////////////////////////////////////////////////////

bool AppleWinRunParser::TryParseRunArguments (const AppleWinArguments & args, DebugCommand & command, std::string & error)
{
    DebugCommand  skip;
    Word          value = 0;



    switch (command.verb)
    {
    case DebugVerb::Go:
    case DebugVerb::GoFullSpeed:
        if (!args.tokens.empty() && !AppleWinArgumentForms::TryEvaluate (args.tokens[0], *args.context, command.a1, error)) { return false; }
        command.hasA1 = !args.tokens.empty();
        if (args.tokens.size() > 1 && !AppleWinArgumentForms::TryParseRange (args.tokens[1], *args.context, skip, error))   { return false; }
        command.a2    = skip.a1;
        command.a3    = skip.hasA2 ? skip.a2 : skip.a1;

        if (command.a3 < command.a2)
        {
            error = "The skip range ends before it starts.";
            return false;
        }

        command.hasA2 = args.tokens.size() > 1;
        command.hasA3 = command.hasA2;
        return true;

    case DebugVerb::StepInto:
    case DebugVerb::StepOver:
    case DebugVerb::StepOut:
        if (!args.tokens.empty() && !AppleWinArgumentForms::TryEvaluate (args.tokens[0], *args.context, value, error)) { return false; }
        command.count = args.tokens.empty() ? 1 : value;
        return true;

    case DebugVerb::ShowRegisters:
        return TryParseRegisterArguments (args, command, error);

    case DebugVerb::Disassemble:
        return args.tokens.empty() || AppleWinArgumentForms::TryParseRange (args.tokens[0], *args.context, command, error);

    case DebugVerb::SetProgramCounter:
    case DebugVerb::CallSubroutine:
    case DebugVerb::ReadIo:
        command.hasA1 = !args.tokens.empty();
        return args.tokens.empty() || AppleWinArgumentForms::TryEvaluate (args.tokens[0], *args.context, command.a1, error);

    case DebugVerb::WriteIo:
        command.hasA1 = !args.tokens.empty();

        if (!command.hasA1)
        {
            error = "OUT needs an address and one or more values.";
            return false;
        }

        return AppleWinArgumentForms::TryEvaluate (args.tokens[0], *args.context, command.a1, error) &&
               AppleWinArgumentForms::TryParseValues (args.tokens, 1, AppleWinArgumentForms::ValueWidth::Bytes, *args.context, command, error);

    case DebugVerb::InjectKey:
    case DebugVerb::PushStack:
        return AppleWinArgumentForms::TryParseValues (args.tokens, 0, AppleWinArgumentForms::ValueWidth::Bytes, *args.context, command, error);

    //  NOP acts on the instruction at PC; it has no address to take.
    case DebugVerb::WriteNop:
        if (!args.tokens.empty())
        {
            error = std::format ("{} takes no arguments. It replaces the instruction at PC.", AppleWinText::ToUpper (command.sourceName));
            return false;
        }

        return true;

    default:
        command.text = args.rest;
        return true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinRunParser::TryParseRegisterArguments
//
//  R alone shows the registers. `R A 41`, `R A=41` and `R PC = FA62` set one.
//  RC0-RC31 and RS0-RS15 are accepted too; the session takes them only while
//  llvm-mos debug info is loaded.
//
////////////////////////////////////////////////////////////////////////////////

bool AppleWinRunParser::TryParseRegisterArguments (const AppleWinArguments & args, DebugCommand & command, std::string & error)
{
    static constexpr const char * kRegisters[] = { "A", "X", "Y", "P", "S", "PC" };
    std::string  joined = args.rest;
    size_t       split  = 0;
    std::string  name;
    std::string  value;
    CRegister    soft;



    if (args.tokens.empty())
    {
        return true;
    }

    std::replace (joined.begin(), joined.end(), '=', ' ');
    split = joined.find_first_of (" \t");
    name  = AppleWinText::ToUpper (joined.substr (0, split));
    value = (split == std::string::npos) ? std::string() : joined.substr (split);

    if (name.empty())
    {
        error = "R takes a register and a value. The registers are A, X, Y, P, S, and PC.";
        return false;
    }

    if (std::find (std::begin (kRegisters), std::end (kRegisters), name) == std::end (kRegisters) && !CRegisterMap::TryParseName (name, soft))
    {
        error = std::format ("{} is not a register. The registers are A, X, Y, P, S, and PC.", name);
        return false;
    }

    command.verb  = DebugVerb::SetRegister;
    command.text  = name;
    command.hasA1 = true;
    return AppleWinArgumentForms::TryEvaluate (value, *args.context, command.a1, error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinRunParser::TryParseFlagArguments
//
//  CLC and SEC carry the flag in the name, RC and SC likewise; CL and SE
//  take it as an argument.
//
////////////////////////////////////////////////////////////////////////////////

bool AppleWinRunParser::TryParseFlagArguments (const AppleWinArguments & args, DebugCommand & command, std::string & error)
{
    static constexpr std::string_view  kFlagLetters = "CZIDBRVN";
    std::string  name = AppleWinText::ToUpper (command.sourceName);



    command.text = (name.size() == 2 && args.entry->aliasOf == nullptr)
                 ? (args.tokens.empty() ? std::string() : AppleWinText::ToUpper (args.tokens[0]))
                 : name.substr (name.size() - 1);

    if (command.text.size() != 1 || kFlagLetters.find (command.text[0]) == std::string_view::npos)
    {
        error = "A flag is one of C, Z, I, D, B, R, V, or N.";
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinRunParser::TryParseEngineArguments
//
//  MODE [APPLEWIN | MONITOR | GSSQUARED | WINDBG | CASSO], OUTPUT with the
//  same names, and BUDGET n with n in decimal, as --max-cycles takes it.
//  PATCH takes its arguments as ME does, and PROFILE, STOPWATCH, VIDEOLOG and
//  SOUNDLOG their arguments as text.
//
////////////////////////////////////////////////////////////////////////////////

bool AppleWinRunParser::TryParseEngineArguments (const AppleWinArguments & args, DebugCommand & command, std::string & error)
{
    std::string  mode;



    if (command.verb == DebugVerb::ListStepFilter)
    {
        return TryParseSkipArguments (args, command, error);
    }

    if (command.verb == DebugVerb::ShowCallStack)
    {
        return TryParseCallsArguments (args, command, error);
    }

    if (command.verb == DebugVerb::ShowHistory)
    {
        return TryParseHistoryArguments (args, command, error);
    }

    if (command.verb == DebugVerb::ListPanels)
    {
        return AppleWinViewParser::TryParsePanelArguments (args, command, error);
    }

    if (command.verb == DebugVerb::PatchBytes)
    {
        return AppleWinMemoryParser::TryParseMemoryArguments (args, command, error);
    }

    //  PROJECT's subcommand and file name, the name's case as typed, and the
    //  machine commands' text, which PASTE types and SCREENSHOT saves to.
    if (command.verb == DebugVerb::Project        || command.verb == DebugVerb::ResetMachine   ||
        command.verb == DebugVerb::PasteText      || command.verb == DebugVerb::ShowScreen     ||
        command.verb == DebugVerb::SaveScreenshot || command.verb == DebugVerb::ExitCasso)
    {
        command.text = args.rest;
        return true;
    }

    //  A file name keeps its case.
    if (command.verb == DebugVerb::SaveState || command.verb == DebugVerb::LoadState ||
        command.verb == DebugVerb::LoadBasic || command.verb == DebugVerb::SaveBasic)
    {
        command.text = args.rest;

        if (command.text.empty())
        {
            error = std::format ("{} needs a file name.", AppleWinText::ToUpper (command.sourceName));
            return false;
        }

        return true;
    }

    if (command.verb == DebugVerb::Profile  || command.verb == DebugVerb::Stopwatch ||
        command.verb == DebugVerb::VideoLog || command.verb == DebugVerb::SoundLog  ||
        command.verb == DebugVerb::Seek     || command.verb == DebugVerb::ListBreakpointLogs)
    {
        command.text = args.rest;
        return true;
    }

    if (command.verb == DebugVerb::ShowMode && !args.tokens.empty())
    {
        if (!CommandModeNames::TryParse (args.tokens[0], command.mode))
        {
            error = std::format ("The modes are {}.", CommandModeNames::GetList (true));
            return false;
        }

        command.verb = DebugVerb::SetMode;
        return true;
    }

    if (command.verb == DebugVerb::ShowOutputFormat && !args.tokens.empty())
    {
        if (!CommandModeNames::TryParse (args.tokens[0], command.output))
        {
            error = std::format ("The output formats are {}.", CommandModeNames::GetList (true));
            return false;
        }

        command.verb = DebugVerb::SetOutputFormat;
        return true;
    }

    if (command.verb == DebugVerb::ShowSource && !args.tokens.empty())
    {
        mode = AppleWinText::ToUpper (args.tokens[0]);

        //  SRC CLEAR unloads the debug file.
        if (mode == "CLEAR")
        {
            command.text = mode;
            return true;
        }

        if (mode != "ON" && mode != "OFF")
        {
            error = "Use SRC ON for source mode, SRC OFF for disassembly mode, SRC CLEAR to unload the debug file, or SRC alone for the line at PC.";
            return false;
        }

        command.verb  = DebugVerb::SetSourceStepping;
        command.count = (mode == "ON") ? 1 : 0;
        return true;
    }

    if (command.verb == DebugVerb::SetBudget)
    {
        if (args.tokens.empty() || !AppleWinArgumentForms::TryParseCount (args.tokens[0], command.count, args.context->GetNumberSyntax()))
        {
            error = "BUDGET takes a number of cycles in decimal, up to 4294967295. Use BUDGET 0 to remove the budget.";
            return false;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinRunParser::TryParseCallsArguments
//
//  CALLS shows the chain; CALLS MODE reports the mechanism, and CALLS MODE
//  RECORDED|WALK|HYBRID chooses it. The text carries the name chosen, and is
//  empty for the report.
//
////////////////////////////////////////////////////////////////////////////////

bool AppleWinRunParser::TryParseCallsArguments (const AppleWinArguments & args, DebugCommand & command, std::string & error)
{
    std::string  mechanism;



    if (args.tokens.empty())
    {
        return true;
    }

    if (AppleWinText::ToUpper (args.tokens[0]) != "MODE" || args.tokens.size() > 2)
    {
        error = "Use CALLS to show the call stack, or CALLS MODE RECORDED|WALK|HYBRID to choose how it is found.";
        return false;
    }

    command.verb = DebugVerb::SetCallStackMode;

    if (args.tokens.size() == 1)
    {
        return true;
    }

    mechanism = AppleWinText::ToUpper (args.tokens[1]);

    if (mechanism != "RECORDED" && mechanism != "WALK" && mechanism != "HYBRID")
    {
        error = "The call-stack mechanisms are RECORDED, WALK and HYBRID.";
        return false;
    }

    command.text = mechanism;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinRunParser::TryParseHistoryArguments
//
//  HISTORY ON and HISTORY OFF switch the trace; HISTORY SAVE file [span]
//  [CYCLES OFF|FROM0] [COLUMNS list] writes it; HISTORY MARK START|END
//  [cycle] and HISTORY MARK CLEAR set the marks a save can span; HISTORY
//  cycle [count] lists count entries from the first at or after the cycle,
//  HISTORY AT index [count] from an index, and HISTORY LAST [count] or a
//  bare HISTORY the newest. The numbers are decimal, since a cycle count
//  runs past what a 16-bit expression has room for.
//
////////////////////////////////////////////////////////////////////////////////

bool AppleWinRunParser::TryParseHistoryArguments (const AppleWinArguments & args, DebugCommand & command, std::string & error)
{
    NumberSyntax  syntax = args.context->GetNumberSyntax();
    std::string   first;



    if (args.tokens.empty())
    {
        return true;
    }

    first = AppleWinText::ToUpper (args.tokens[0]);

    if ((first == "ON" || first == "OFF") && args.tokens.size() == 1)
    {
        command.verb  = DebugVerb::SetHistory;
        command.count = (first == "ON") ? 1 : 0;
        return true;
    }

    if (first == "SAVE")
    {
        command.verb = DebugVerb::SaveHistory;
        command.text = AppleWinArgumentForms::GetTextAfterFirstWord (args);

        if (command.text.empty())
        {
            error = "HISTORY SAVE needs a file name.";
            return false;
        }

        return TryParseSaveFilter (command, syntax, error) && TryParseSaveSpan (command, *args.context, error);
    }

    if (first == "MARK")
    {
        command.verb = DebugVerb::MarkHistory;
        return TryParseMarkArguments (args, command, syntax, error);
    }

    if (first == "FIND")
    {
        command.verb = DebugVerb::FindHistory;
        command.text = AppleWinArgumentForms::GetTextAfterFirstWord (args);

        return TryParseFindOptions (command, *args.context, error);
    }

    return TryParseWindowArguments (args, command, syntax, error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinRunParser::TryParseWindowArguments
//
//  The entries HISTORY lists: from a cycle, AT an index, or the LAST ones,
//  each with a count after it.
//
////////////////////////////////////////////////////////////////////////////////

bool AppleWinRunParser::TryParseWindowArguments (const AppleWinArguments & args, DebugCommand & command, NumberSyntax syntax, std::string & error)
{
    static constexpr const char * kUsage = "Use HISTORY with ON, OFF, MARK, SAVE file, FIND text, LAST [count], AT index [count], or cycle [count]. Numbers are decimal.";
    std::string                   first  = AppleWinText::ToUpper (args.tokens[0]);
    bool                          isLast = first == "LAST";
    size_t                        used   = (first == "AT") ? 1 : 0;
    uint64_t                      value  = 0;



    if (!isLast)
    {
        if (args.tokens.size() <= used || !AppleWinArgumentForms::TryParseDecimal (args.tokens[used], value, syntax))
        {
            error = kUsage;
            return false;
        }

        (used == 0 ? command.fromCycle : command.firstEntry) = value;
    }

    used++;

    if (args.tokens.size() > used)
    {
        if (args.tokens.size() > used + 1 || !AppleWinArgumentForms::TryParseDecimal (args.tokens[used], value, syntax) || value == 0 || value > UINT32_MAX)
        {
            error = kUsage;
            return false;
        }

        command.count = (uint32_t) value;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinRunParser::TryParseFindOptions
//
//  HISTORY FIND's words ahead of the text: BACK, CASE, FROM cycle, MAX count
//  and LIMIT seconds, in any order, the numbers in decimal. The rest is the
//  text to find, taken off them. WRITE and an address take the place of the
//  text, and options can follow them; WRITE alone is text.
//
////////////////////////////////////////////////////////////////////////////////

bool AppleWinRunParser::TryParseFindOptions (DebugCommand & command, const IDebugExpressionContext & context, std::string & error)
{
    static constexpr const char * kUsage    = "Use HISTORY FIND [BACK] [CASE] [FROM cycle] [MAX count] [LIMIT seconds] and then text or WRITE address.";
    static constexpr uint64_t     kMaxCount = 100;
    static constexpr uint64_t     kMaxLimit = 3600;
    NumberSyntax                  syntax    = context.GetNumberSyntax();
    std::string                   rest      = command.text;
    std::string                   word;
    std::string                   number;
    uint64_t                      value     = 0;
    Word                          address   = 0;
    bool                          isNumber  = false;



    for (;;)
    {
        std::string  remaining = rest;



        word = AppleWinText::ToUpper (TakeWord (remaining));

        if (word == "BACK" || word == "CASE")
        {
            command.isBackward    = command.isBackward    || word == "BACK";
            command.isCaseMatched = command.isCaseMatched || word == "CASE";
            rest                  = remaining;
            continue;
        }

        if (word == "WRITE" && !remaining.empty() && !command.writeAddress.has_value())
        {
            if (!AppleWinArgumentForms::TryEvaluate (TakeWord (remaining), context, address, error))
            {
                return false;
            }

            command.writeAddress = address;
            rest                 = remaining;
            continue;
        }

        if (word != "FROM" && word != "MAX" && word != "LIMIT")
        {
            break;
        }

        number   = TakeWord (remaining);
        isNumber = AppleWinArgumentForms::TryParseDecimal (number, value, syntax);

        if (!isNumber || (word == "MAX" && (value == 0 || value > kMaxCount)) || (word == "LIMIT" && value > kMaxLimit))
        {
            error = std::format ("{} MAX is 1 to {}, and LIMIT is 0 to {} seconds.", kUsage, kMaxCount, kMaxLimit);
            return false;
        }

        if (word == "FROM")
        {
            command.fromCycle = value;
        }
        else if (word == "MAX")
        {
            command.count = (uint32_t) value;
        }
        else
        {
            command.timeLimit = (uint32_t) value;
        }

        rest = remaining;
    }

    if (rest.empty() != command.writeAddress.has_value())
    {
        error = kUsage;
        return false;
    }

    command.text = rest;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinRunParser::TakeWord
//
//  The first word of text, taken off it with the blanks after it.
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinRunParser::TakeWord (std::string & text)
{
    size_t       end   = text.find_first_of (" \t");
    std::string  word  = text.substr (0, end);
    size_t       next  = (end == std::string::npos) ? std::string::npos : text.find_first_not_of (" \t", end);



    text = (next == std::string::npos) ? std::string() : text.substr (next);
    return word;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinRunParser::TryParseSaveFilter
//
//  HISTORY SAVE's IF expression: the text after the last IF word that
//  follows the file name is a condition, parsed as a breakpoint's is and
//  taken off the file name.
//
////////////////////////////////////////////////////////////////////////////////

bool AppleWinRunParser::TryParseSaveFilter (DebugCommand & command, NumberSyntax syntax, std::string & error)
{
    HRESULT      hr       = S_OK;
    std::string  upper    = AppleWinText::ToUpper (command.text);
    size_t       at       = upper.rfind (" IF ");
    std::string  name;
    std::string  condition;
    bool         hasParts = false;



    if (at == std::string::npos)
    {
        return true;
    }

    name      = command.text.substr (0, command.text.find_last_not_of (" \t", at) + 1);
    condition = command.text.substr (at + 4);

    hasParts = !name.empty() && condition.find_first_not_of (" \t") != std::string::npos;
    CBRF (hasParts, error = "HISTORY SAVE's IF needs a file name before it and a condition after it.");

    hr = DebugExpressionEvaluator::ParseCondition (condition, command.expression, error, syntax);
    CHR (hr);

    command.text = name;

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinRunParser::TryParseSaveSpan
//
//  HISTORY SAVE's last word after the file name, when it is a span: from:to,
//  two cycles in decimal, either one left out for the start or the end of
//  history, or LAST, from the last stop to now. The span is taken off the
//  file name. A file name of one word is never a span. The options of
//  TryParseSaveOptions are taken off first, and when one of them chooses the
//  span, no cycle span follows it.
//
////////////////////////////////////////////////////////////////////////////////

bool AppleWinRunParser::TryParseSaveSpan (DebugCommand & command, const IDebugExpressionContext & context, std::string & error)
{
    NumberSyntax             syntax  = context.GetNumberSyntax();
    size_t                   space   = std::string::npos;
    std::string              word;
    size_t                   colon   = std::string::npos;
    std::optional<uint64_t>  from;
    std::optional<uint64_t>  to;
    uint64_t                 value   = 0;
    bool                     isSpan  = false;
    bool                     isRange = false;



    if (!TryParseSaveOptions (command, context, isRange, error))
    {
        return false;
    }

    if (isRange)
    {
        return true;
    }

    space = command.text.find_last_of (" \t");

    if (space == std::string::npos)
    {
        return true;
    }

    word  = command.text.substr (space + 1);
    colon = word.find (':');

    if (AppleWinText::ToUpper (word) == "LAST")
    {
        command.isFromLastStop = true;
        isSpan                 = true;
    }
    else if (colon != std::string::npos && word.size() > 1)
    {
        isSpan = true;

        if (colon > 0)
        {
            isSpan = AppleWinArgumentForms::TryParseDecimal (word.substr (0, colon), value, syntax);
            from   = value;
        }

        if (isSpan && colon + 1 < word.size())
        {
            isSpan = AppleWinArgumentForms::TryParseDecimal (word.substr (colon + 1), value, syntax);
            to     = value;
        }
    }

    //  A last word that is not a span is part of the file name.
    if (!isSpan)
    {
        return true;
    }

    if (from.has_value() && to.has_value() && *to <= *from)
    {
        error = "HISTORY SAVE's span must end after it starts.";
        return false;
    }

    command.fromCycle = from;
    command.toCycle   = to;
    command.text      = command.text.substr (0, command.text.find_last_not_of (" \t", space) + 1);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinRunParser::TryParseSaveOptions
//
//  The words HISTORY SAVE takes off the end of the file name: CYCLES OFF or
//  CYCLES FROM0, COLUMNS and a list of them, SKIP and CALLS or a list of
//  routines, COLLAPSE, and one way to choose the span, HITS [breakpoint],
//  FRAMES n, COUNT n or MARKS. Any of them may come last. A file name is at
//  least one word, so a word that is the only one stays part of it, and so
//  does a word after COLUMNS with a period or a quotation mark, or one after
//  SKIP that has either and isn't a range. outIsRange indicates that a way
//  to choose the span was taken.
//
////////////////////////////////////////////////////////////////////////////////

bool AppleWinRunParser::TryParseSaveOptions (DebugCommand & command, const IDebugExpressionContext & context, bool & outIsRange, std::string & error)
{
    HRESULT       hr           = S_OK;
    NumberSyntax  syntax       = context.GetNumberSyntax();
    std::string   rest         = command.text;
    std::string   beforeLast;
    std::string   beforePrev;
    std::string   last;
    std::string   prev;
    uint64_t      value        = 0;
    bool          isTaken      = true;
    bool          isNumber     = false;
    bool          isCounted    = false;
    bool          isZero       = false;
    bool          isListed     = false;
    bool          hasColumn    = false;
    bool          isSkip       = false;
    bool          isFileName   = false;
    std::string   typed;



    outIsRange = false;

    while (isTaken)
    {
        isTaken  = false;
        typed    = GetLastWord (rest, beforeLast);
        last     = AppleWinText::ToUpper (typed);
        prev     = AppleWinText::ToUpper (GetLastWord (beforeLast, beforePrev));
        isNumber = AppleWinArgumentForms::TryParseDecimal (last, value, syntax);

        if (last == "COLLAPSE" && !beforeLast.empty())
        {
            command.isCollapsed = true;
            rest                = beforeLast;
            isTaken             = true;
        }
        else if ((last == "OFF" || last == "FROM0") && prev == "CYCLES" && !beforePrev.empty())
        {
            command.cycleColumn = (last == "OFF") ? TraceCycleColumn::Off : TraceCycleColumn::FromFirstLine;
            rest                = beforePrev;
            isTaken             = true;
        }
        else if (prev == "COLUMNS" && !beforePrev.empty() && last.find_first_of (".\"") == std::string::npos)
        {
            isListed = TraceColumns::TryParseShown (last, command.columns);
            CBRF (isListed, error = "HISTORY SAVE COLUMNS takes a list with commas and no spaces, each column once: CYCLES, PC, BYTES, LABEL, INSTR, REGS, ACCESS, A, X, Y, SP, and FLAGS.");

            rest    = beforePrev;
            isTaken = true;
        }
        else if (prev == "SKIP" && !beforePrev.empty())
        {
            isSkip = TryParseSaveSkip (typed, context, command.traceSkip, isFileName, error);
            CBR (isSkip);

            rest    = isFileName ? rest : beforePrev;
            isTaken = !isFileName;
        }
        else if (!outIsRange && (last == "MARKS" || last == "HITS") && !beforeLast.empty())
        {
            command.historyRange = (last == "MARKS") ? HistoryRange::Marks : HistoryRange::Hits;
            rest                 = beforeLast;
            outIsRange           = true;
            isTaken              = true;
        }
        else if (!outIsRange && isNumber && (prev == "HITS" || prev == "FRAMES" || prev == "COUNT") && !beforePrev.empty())
        {
            command.historyRange  = (prev == "HITS") ? HistoryRange::Hits : (prev == "FRAMES") ? HistoryRange::Frames : HistoryRange::Count;
            command.rangeArgument = value;
            rest                  = beforePrev;
            outIsRange            = true;
            isTaken               = true;
            isCounted             = (prev != "HITS");

            isZero = isCounted && value == 0;
            CBRF (!isZero, error = "HISTORY SAVE FRAMES and COUNT take a number above 0.");
        }
    }

    if (command.cycleColumn == TraceCycleColumn::Off)
    {
        hasColumn = command.columns.GetShown() != std::vector<TraceColumn> { TraceColumn::Cycles };
        CBRF (hasColumn, error = "HISTORY SAVE has no columns left with CYCLES OFF.");
    }

    command.text = rest;

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinRunParser::TryParseSaveSkip
//
//  HISTORY SAVE SKIP's word: CALLS for every routine, or a list with commas
//  of the routines to skip, each a name, an address or first.last.
//  outIsFileName indicates a word that is part of the file name.
//
////////////////////////////////////////////////////////////////////////////////

bool AppleWinRunParser::TryParseSaveSkip (const std::string & list, const IDebugExpressionContext & context, TraceSkip & skip, bool & outIsFileName, std::string & error)
{
    size_t                         start    = 0;
    size_t                         comma    = 0;
    std::string                    item;
    std::string                    problem;
    std::vector<TraceSkip::Range>  routines;



    outIsFileName = false;

    if (AppleWinText::ToUpper (list) == "CALLS")
    {
        skip.areCallsSkipped = true;
        return true;
    }

    while (start != std::string::npos)
    {
        DebugCommand  range;



        comma = list.find (',', start);
        item  = list.substr (start, (comma == std::string::npos) ? std::string::npos : comma - start);
        start = (comma == std::string::npos) ? std::string::npos : comma + 1;

        if (item.empty() || !TryParseSkipRange (item, context, range, problem))
        {
            outIsFileName = item.find_first_of (".\"") != std::string::npos && !AppleWinArgumentForms::IsNumberOrRange (item, context.GetNumberSyntax());

            if (!outIsFileName)
            {
                error = "HISTORY SAVE SKIP takes CALLS, or a list of routines with commas and no spaces, each a name, an address, or first.last.";
            }

            return outIsFileName;
        }

        routines.push_back ({ range.a1, range.a2 });
    }

    skip.routines.insert (skip.routines.end(), routines.begin(), routines.end());
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinRunParser::GetLastWord
//
//  The last word of text, and in outBefore the text up to it, without the
//  blanks between. A text of one word has the word and an empty outBefore.
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinRunParser::GetLastWord (const std::string & text, std::string & outBefore)
{
    size_t       end   = text.find_last_not_of (" \t");
    size_t       space = (end == std::string::npos) ? std::string::npos : text.find_last_of (" \t", end);
    size_t       stop  = (space == std::string::npos) ? std::string::npos : text.find_last_not_of (" \t", space);
    size_t       start = (space == std::string::npos) ? 0 : space + 1;



    if (end == std::string::npos)
    {
        outBefore.clear();
        return std::string();
    }

    outBefore = (stop == std::string::npos) ? std::string() : text.substr (0, stop + 1);

    return text.substr (start, end - start + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinRunParser::TryParseMarkArguments
//
//  HISTORY MARK START [cycle] and HISTORY MARK END [cycle] set the mark at a
//  cycle in decimal, or with none at the newest entry; HISTORY MARK CLEAR
//  clears both.
//
////////////////////////////////////////////////////////////////////////////////

bool AppleWinRunParser::TryParseMarkArguments (const AppleWinArguments & args, DebugCommand & command, NumberSyntax syntax, std::string & error)
{
    HRESULT      hr      = S_OK;
    std::string  which   = (args.tokens.size() > 1) ? AppleWinText::ToUpper (args.tokens[1]) : std::string();
    uint64_t     value   = 0;
    size_t       words   = args.tokens.size();
    bool         isSet   = (which == "START" || which == "END");
    bool         isFit   = false;
    bool         isCycle = false;



    isFit = (isSet && words <= 3) || (which == "CLEAR" && words == 2);
    CBRF (isFit, error = "HISTORY MARK takes START or END and an optional cycle, or CLEAR.");

    command.historyMark = isSet ? ((which == "START") ? HistoryMark::Start : HistoryMark::End) : HistoryMark::Clear;

    if (isSet && words == 3)
    {
        isCycle = AppleWinArgumentForms::TryParseDecimal (args.tokens[2], value, syntax);
        CBRF (isCycle, error = "HISTORY MARK takes a cycle in decimal.");

        command.fromCycle = value;
    }

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinRunParser::TryParseSkipArguments
//
//  SKIP lists the step filter; SKIP name|addr|first.last adds to it; SKIP -
//  name removes one; SKIP CLEAR empties it. A name is resolved here, so one
//  no symbol table holds is an error. The text keeps the name as typed, and
//  is empty for an address or a range.
//
////////////////////////////////////////////////////////////////////////////////

bool AppleWinRunParser::TryParseSkipArguments (const AppleWinArguments & args, DebugCommand & command, std::string & error)
{
    Word         symbol  = 0;
    std::string  first;
    std::string  ignored;



    if (args.tokens.empty())
    {
        return true;
    }

    first = args.tokens[0];

    if (AppleWinText::ToUpper (first) == "CLEAR")
    {
        command.verb = DebugVerb::ClearStepFilter;
        return true;
    }

    if (first.starts_with ('-'))
    {
        command.verb = DebugVerb::RemoveStepFilter;
        command.text = (first.size() > 1) ? first.substr (1) : (args.tokens.size() > 1) ? args.tokens[1] : std::string();

        if (command.text.empty())
        {
            error = "SKIP - takes the name, address or range to remove.";
            return false;
        }

        //  A name whose symbol is gone still removes by name, so a failure to
        //  evaluate here is not an error.
        if (!TryParseSkipRange (command.text, *args.context, command, ignored))
        {
            command.hasA1 = false;
            command.hasA2 = false;
        }

        return true;
    }

    command.verb = DebugVerb::AddStepFilter;

    if (args.context->TryResolveSymbol (first, symbol) || !AppleWinArgumentForms::IsNumberOrRange (first, args.context->GetNumberSyntax()))
    {
        command.text = first;
    }

    return TryParseSkipRange (first, *args.context, command, error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinRunParser::TryParseSkipRange
//
//  `addr` or `first.last`, into a1 and a2; a single address is a range of
//  one.
//
////////////////////////////////////////////////////////////////////////////////

bool AppleWinRunParser::TryParseSkipRange (
    const std::string              & text,
    const IDebugExpressionContext  & context,
    DebugCommand                   & command,
    std::string                    & error)
{
    size_t  period = text.find ('.');



    command.hasA1 = true;
    command.hasA2 = true;

    if (period == std::string::npos)
    {
        if (!AppleWinArgumentForms::TryEvaluate (text, context, command.a1, error))
        {
            return false;
        }

        command.a2 = command.a1;
        return true;
    }

    if (!AppleWinArgumentForms::TryEvaluate (text.substr (0, period), context, command.a1, error) ||
        !AppleWinArgumentForms::TryEvaluate (text.substr (period + 1), context, command.a2, error))
    {
        return false;
    }

    if (command.a2 < command.a1)
    {
        error = std::format ("{} ends before it begins.", text);
        return false;
    }

    return true;
}
