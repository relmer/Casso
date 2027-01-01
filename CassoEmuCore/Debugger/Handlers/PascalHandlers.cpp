#include "Pch.h"

#include "Debugger/Handlers/PascalHandlers.h"
#include "Config/IFileSystem.h"

#include "Debugger/AppleWinArgumentForms.h"
#include "Core/TextEncoding.h"
#include "Debugger/AppleWinText.h"
#include "Debugger/DebugSession.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/Handlers/PascalLabelCommands.h"
#include "Debugger/Pascal/PascalDebugger.h"
#include "Debugger/Pascal/PascalReplyText.h"
#include "Debugger/Pascal/PascalSessionWatches.h"
#include "Debugger/Pascal/PascalWatchRows.h"





static constexpr const char * s_kNoPascal = "No Apple Pascal program is in memory.";





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::TryExecute
//
////////////////////////////////////////////////////////////////////////////////

bool PascalHandlers::TryExecute (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    switch (command.verb)
    {
    case DebugVerb::Pascal:              Query         (session, command, reply); return true;
    case DebugVerb::WritePascal:         Write         (session, command, reply); return true;
    case DebugVerb::SetPascalBreakpoint: SetBreakpoint (session, command, reply); return true;
    default:                             return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::Query
//
////////////////////////////////////////////////////////////////////////////////

void PascalHandlers::Query (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    Tokens       tokens = AppleWinText::Split (command.text);
    std::string  word   = tokens.empty() ? std::string() : AppleWinText::ToUpper (tokens[0]);
    PascalData   data;
    std::string  error;



    if (word == "STEP")
    {
        SetStepUnit (session, tokens, reply);
        return;
    }

    if (word == "PROFILE")
    {
        SetProfile (session, tokens, reply);
        return;
    }

    if (word == "LISTING")
    {
        LoadListing (session, command.text, reply);
        return;
    }

    if (word == "LABEL")
    {
        PascalLabelCommands::Label (session, command.text, reply);
        return;
    }

    if (word == "UNLABEL")
    {
        PascalLabelCommands::Unlabel (session, command.text, reply);
        return;
    }

    if (word == "SEGMENTS")
    {
        data.part = PascalData::Part::Segments;
    }
    else if (word == "REGISTERS")
    {
        data.part = PascalData::Part::Registers;
    }
    else if (word == "STACK")
    {
        data.part = PascalData::Part::Stack;
    }
    else if (word == "PCODE")
    {
        data.part = PascalData::Part::PCode;
    }
    else if (word == "DECOMPILE")
    {
        data.part = PascalData::Part::Decompiled;
    }
    else if (word == "VARIABLES")
    {
        ListVariables (session, tokens, reply);
        return;
    }
    else if (!word.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments",
                        "There is no PASCAL command with that name. HELP PASCAL lists them.");
        return;
    }

    data.view     = session.GetPascal().MakeView();
    data.stepUnit = session.GetFiles().GetStepUnit();

    if (data.part == PascalData::Part::PCode && !TryListPCode (session, tokens, data, error))
    {
        reply.SetError (CommandStatus::Error, "no p-code", error);
        return;
    }

    if (data.part == PascalData::Part::Decompiled && !TryDecompile (session, tokens, data, error))
    {
        reply.SetError (CommandStatus::Error, "no Pascal text", error);
        return;
    }

    if (data.view == nullptr && !data.IsOfCodeFile())
    {
        reply.SetError (CommandStatus::NotAvailable, "no Pascal", s_kNoPascal);
        return;
    }

    reply.data = std::move (data);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::TryFindProcedure
//
//  With no segment and procedure, the ones that are running. A segment can be
//  found on a mounted disk with no program in memory.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalHandlers::TryFindProcedure (DebugSession & session, const Tokens & tokens, PascalData & ioData, std::shared_ptr<const PascalCodeSegment> & outCode, std::string & outError)
{
    constexpr size_t             kArguments     = 3;
    PascalDebugger             & pascalDebugger = session.GetPascal();
    const PascalCodeProcedure  * procedure      = nullptr;



    if (tokens.size() == 1)
    {
        if (ioData.view == nullptr || ioData.view->frames.empty())
        {
            outError = s_kNoPascal;
            return false;
        }

        ioData.position = ioData.view->frames.front().position;
    }
    else if (tokens.size() != kArguments || !TryParseNumber (tokens[2], ioData.position.procedure))
    {
        outError = std::format ("PASCAL {} takes a segment, by name or number, and a procedure number.", AppleWinText::ToUpper (tokens[0]));
        return false;
    }
    else if (!TryParseNumber (tokens[1], ioData.position.segment) && !pascalDebugger.TryFindSegment (tokens[1], ioData.position.segment, ioData.position.segmentHash))
    {
        outError = std::format ("No segment {} is in memory or on a mounted disk.", tokens[1]);
        return false;
    }

    outCode   = pascalDebugger.FindCode (ioData.position.segment, ioData.position.segmentHash);
    procedure = (outCode != nullptr) ? outCode->FindProcedure (ioData.position.procedure) : nullptr;

    if (procedure == nullptr)
    {
        outError = std::format ("No segment {} with a procedure {} is in memory or on a mounted disk.", ioData.position.segment, ioData.position.procedure);
        return false;
    }

    ioData.position.segmentHash = outCode->hash;
    ioData.segmentName          = pascalDebugger.GetSegmentName (ioData.position.segment, outCode->hash);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::TryListPCode
//
////////////////////////////////////////////////////////////////////////////////

bool PascalHandlers::TryListPCode (DebugSession & session, const Tokens & tokens, PascalData & ioData, std::string & outError)
{
    std::shared_ptr<const PascalCodeSegment>    code;
    const PascalCodeProcedure                 * procedure = nullptr;



    if (!TryFindProcedure (session, tokens, ioData, code, outError))
    {
        return false;
    }

    procedure = code->FindProcedure (ioData.position.procedure);

    if (procedure->isAssembly || procedure->isDamaged)
    {
        outError = std::format ("Procedure {} of segment {} {}.", ioData.position.procedure, ioData.position.segment,
                                procedure->isAssembly ? "is 6502 code, not p-code" : "is damaged");
        return false;
    }

    code->GetInstructions (ioData.position.procedure, ioData.code);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::TryDecompile
//
//  A procedure's lines, or all of a code file's by its path. The lines of the
//  procedures inside a procedure are with it.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalHandlers::TryDecompile (DebugSession & session, const Tokens & tokens, PascalData & ioData, std::string & outError)
{
    constexpr size_t                            kFileArguments = 2;
    std::shared_ptr<const PascalCodeSegment>    code;
    std::shared_ptr<const PascalSource>         source;
    std::istringstream                          text;
    std::string                                 line;
    bool                                        isFile         = tokens.size() == kFileArguments;
    int                                         number         = 0;
    int                                         first          = 1;
    int                                         last           = INT_MAX;



    if (!isFile && !TryFindProcedure (session, tokens, ioData, code, outError))
    {
        return false;
    }

    source = isFile ? session.GetPascal().Decompile (tokens[1]) : session.GetPascal().Decompile (ioData.position.segment, ioData.position.segmentHash);

    if (source == nullptr)
    {
        outError = isFile ? std::format ("No mounted Pascal disk has a code file {}.", tokens[1]) : std::format ("No mounted disk has the code file of segment {}.", ioData.position.segment);
        return false;
    }

    if (!isFile)
    {
        std::tie (first, last) = source->FindLines (ioData.position.segment, ioData.position.procedure);
    }

    ioData.file      = source->path;
    ioData.firstLine = first;
    ioData.nextLine  = (ioData.view != nullptr && !ioData.view->frames.empty() && ioData.view->frames.front().file == source->file) ? ioData.view->frames.front().line : 0;
    text.str (source->text);

    while (std::getline (text, line))
    {
        number++;

        if (number >= first && number <= last)
        {
            ioData.lines.push_back (line);
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::LoadListing
//
////////////////////////////////////////////////////////////////////////////////

void PascalHandlers::LoadListing (DebugSession & session, const std::string & arguments, Reply & reply)
{
    IFileSystem  * files = session.GetHostFiles().GetFileSystem();
    std::string    path  = GetPath (arguments);
    std::string    text;
    HRESULT        hr    = S_OK;



    if (path.empty())
    {
        ListListings (session, reply);
        return;
    }

    if (files == nullptr)
    {
        reply.SetError (CommandStatus::Error, "no file access", "This session cannot read or write host files.");
        return;
    }

    hr = files->ReadAllText (session.GetHostFiles().ResolvePath (path), text);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "file not found", std::format ("{} could not be read.", session.GetHostFiles().GetFullPath (path)));
        return;
    }

    LoadListing (session, path, text, reply);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::LoadListing
//
//  A listing of a program that isn't on a mounted disk or in memory is loaded,
//  and is compared with the code once the program is found.
//
////////////////////////////////////////////////////////////////////////////////

void PascalHandlers::LoadListing (DebugSession & session, const std::string & path, const std::string & text, Reply & reply)
{
    std::wstring              full  = session.GetHostFiles().ResolvePath (path);
    PascalDebugger          & owner = session.GetPascal();
    std::string               error;
    std::vector<std::string>  lines;
    HRESULT                   hr    = owner.LoadListing (TextEncoding::WideToUtf8 (full), text, error);



    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "not a Pascal listing", error);
        return;
    }

    const PascalLoadedListing & loaded = *owner.GetSources().FindListing (TextEncoding::WideToUtf8 (full));

    if (loaded.state == PascalLoadedListing::State::OtherVersion)
    {
        lines = { PascalSources::DescribeOther (loaded), std::format ("The first difference: {}.", loaded.reason) };
    }
    else
    {
        lines.push_back (std::format ("Loaded the Pascal listing {}{}.", loaded.source->file, loaded.codeFile.empty() ? std::string() : " of " + loaded.codeFile));
    }

    session.GetFiles().NotePascalListing (full, session.GetLevels().GetSymbolLevel());
    session.OnStopConditionsChanged();

    reply.data = MessageData { lines };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::GetPath
//
//  What follows the word LISTING, without the quotes around it.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalHandlers::GetPath (const std::string & arguments)
{
    static constexpr const char  * kBlanks = " \t";
    size_t                         word    = arguments.find_first_not_of (kBlanks);
    size_t                         space   = arguments.find_first_of (kBlanks, word);
    size_t                         first   = arguments.find_first_not_of (kBlanks, space);
    size_t                         last    = arguments.find_last_not_of (kBlanks);



    if (space == std::string::npos || first == std::string::npos)
    {
        return std::string();
    }

    if (last > first && arguments[first] == '"' && arguments[last] == '"')
    {
        first++;
        last--;
    }

    return arguments.substr (first, last - first + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::ListListings
//
////////////////////////////////////////////////////////////////////////////////

void PascalHandlers::ListListings (DebugSession & session, Reply & reply)
{
    static constexpr const char  * kStates[] = { "its program is not found yet", "in use", "of another version of its program" };
    std::vector<std::string>       lines;



    for (const PascalLoadedListing & listing : session.GetPascal().GetSources().GetListings())
    {
        lines.push_back (std::format ("{}: {}", listing.source->path, session.GetPascal().GetSources().IsReplaced (listing) ? "not used, since a listing of its program was loaded" : kStates[(int) listing.state]));

        if (listing.state == PascalLoadedListing::State::OtherVersion)
        {
            lines.push_back (std::format ("  The first difference: {}.", listing.reason));
        }
    }

    if (lines.empty())
    {
        lines.push_back ("No Pascal listing is loaded. PASCAL LISTING path loads one.");
    }

    reply.data = MessageData { lines };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::SetProfile
//
////////////////////////////////////////////////////////////////////////////////

void PascalHandlers::SetProfile (DebugSession & session, const Tokens & tokens, Reply & reply)
{
    constexpr size_t  kArguments = 2;
    std::string       word       = (tokens.size() == kArguments) ? AppleWinText::ToUpper (tokens[1]) : std::string();



    if (word != "PROCEDURES" && word != "6502")
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "PASCAL PROFILE takes PROCEDURES or 6502.");
        return;
    }

    session.GetPascal().SetProfileByProcedure (word == "PROCEDURES");
    reply.data = MessageData { { session.GetPascal().IsProfileByProcedure() ? "The profile of a Pascal program is by Pascal procedure." : "The profile of a Pascal program is by 6502 routine." } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::SetStepUnit
//
////////////////////////////////////////////////////////////////////////////////

void PascalHandlers::SetStepUnit (DebugSession & session, const Tokens & tokens, Reply & reply)
{
    constexpr size_t  kArguments = 2;
    std::string       word       = (tokens.size() == kArguments) ? AppleWinText::ToUpper (tokens[1]) : std::string();
    DebugCommand      command;



    if (word != "6502" && word != "PCODE" && word != "LINE")
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "PASCAL STEP takes 6502, PCODE, or LINE.");
        return;
    }

    command.verb     = DebugVerb::SetSourceStepping;
    command.stepUnit = (word == "PCODE") ? StepUnit::PCode
                     : (word == "LINE")  ? StepUnit::SourceLine
                     :                     StepUnit::Instruction;
    command.count    = (*command.stepUnit == StepUnit::SourceLine) ? 1 : 0;

    session.GetFiles().ExecuteSource (command, session.GetTarget().GetRegisters().pc, reply);

    //  A Pascal program has source lines without a debug file.
    if (session.GetPascal().MakeView() != nullptr)
    {
        reply.data = MessageData { { std::format ("Steps go by {}.", PascalReplyText::GetStepUnitText (*command.stepUnit)) } };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::Write
//
////////////////////////////////////////////////////////////////////////////////

void PascalHandlers::Write (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    constexpr size_t  kArguments = 3;
    Tokens            tokens     = AppleWinText::Split (command.text);
    bool              isStack    = !tokens.empty() && AppleWinText::ToUpper (tokens[0]) == "STACK";



    if (tokens.size() < kArguments || (isStack && tokens.size() > kArguments))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments",
                        isStack ? "PASCAL STACK takes a word's index, 0 for the top, and its new value." : "PASCAL SET takes a variable, or a register, IPC, SP, MP, BASE, SEG, JTAB, NP, or KP, and its new value.");
        return;
    }

    if (!session.GetPascal().Refresh())
    {
        reply.SetError (CommandStatus::NotAvailable, "no Pascal", s_kNoPascal);
        return;
    }

    if (isStack)
    {
        SetStackWord (session, tokens, reply);
    }
    else if (tokens.size() == kArguments && FindRegister (tokens[1]).has_value())
    {
        SetRegister (session, tokens, reply);
    }
    else
    {
        SetVariable (session, command.text, reply);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::FindRegister
//
////////////////////////////////////////////////////////////////////////////////

std::optional<PascalRegister> PascalHandlers::FindRegister (const std::string & name)
{
    std::string                    upper = AppleWinText::ToUpper (name);
    std::optional<PascalRegister>  which;



    for (int i = 0; i < (int) PascalRegister::Count_; i++)
    {
        if (upper == PascalMachine::GetName ((PascalRegister) i))
        {
            which = (PascalRegister) i;
        }
    }

    return which;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::ListVariables
//
////////////////////////////////////////////////////////////////////////////////

void PascalHandlers::ListVariables (DebugSession & session, const Tokens & tokens, Reply & reply)
{
    constexpr size_t  kMaxTokens = 2;
    PascalData        data;
    int               frame      = 0;



    if (tokens.size() > kMaxTokens || (tokens.size() == kMaxTokens && !TryParseNumber (tokens[1], frame)))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "PASCAL VARIABLES takes a frame of the call stack, 0 for the running procedure.");
        return;
    }

    data.part     = PascalData::Part::Variables;
    data.view     = session.GetPascalView();
    data.stepUnit = session.GetFiles().GetStepUnit();
    data.frame    = (size_t) frame;

    if (data.view == nullptr)
    {
        reply.SetError (CommandStatus::NotAvailable, "no Pascal", s_kNoPascal);
        return;
    }

    if (data.frame >= data.view->frames.size())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", std::format ("The Pascal call stack has no frame {}.", frame));
        return;
    }

    data.variables = PascalSessionWatches::GetFrameRows (session, data.frame);
    reply.data     = std::move (data);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::SetVariable
//
//  The variable ends at a `:=`, or with none at the first blank outside its
//  brackets.
//
////////////////////////////////////////////////////////////////////////////////

void PascalHandlers::SetVariable (DebugSession & session, const std::string & arguments, Reply & reply)
{
    static constexpr std::string_view             kAssign  = ":=";
    std::string                                   text     = arguments.substr ((std::min) (arguments.find_first_not_of (" \t") + std::string_view ("SET").size(), arguments.size()));
    size_t                                        assign   = text.find (kAssign);
    size_t                                        first    = (std::min) (text.find_first_not_of (" \t"), text.size());
    size_t                                        end      = first;
    size_t                                        value    = 0;
    int                                           brackets = 0;
    std::string                                   variable;
    std::string                                   error;
    std::vector<CWatchRow>                        rows;
    std::vector<std::pair<CByteTarget, Byte>>     writes;
    PascalData                                    data;



    while (end < text.size() && end != assign && (brackets > 0 || (text[end] != ' ' && text[end] != '\t')))
    {
        brackets += (text[end] == '[') ? 1 : (text[end] == ']') ? -1 : 0;
        end++;
    }

    variable = text.substr (first, end - first);
    value    = (assign != std::string::npos && text.find_first_not_of (" \t", end) == assign) ? assign + kAssign.size() : end;
    rows     = PascalSessionWatches::Evaluate (session, variable, session.GetPascalFrame());

    if (rows.front().isError)
    {
        reply.SetError (CommandStatus::Error, "not a variable", rows.front().value);
        return;
    }

    if (!PascalWatchRows::TryMakeEdit (rows.front(), text.substr (value), writes, error))
    {
        reply.SetError (CommandStatus::Error, "not a value", error);
        return;
    }

    for (const auto & [target, byte] : writes)
    {
        bool  isWritten = session.GetTarget().TrySelectMemorySpace (target.space) && session.GetTarget().TryPoke (target.address, byte);



        session.GetTarget().TrySelectMemorySpace ({});

        if (!isWritten)
        {
            reply.SetError (CommandStatus::Error, "not written", std::format ("${:04X} can't be written.", target.address));
            return;
        }
    }

    data.part      = PascalData::Part::Variables;
    data.view      = session.GetPascalView();
    data.stepUnit  = session.GetFiles().GetStepUnit();
    data.frame     = session.GetPascalFrame();
    data.variables = PascalSessionWatches::Evaluate (session, variable, data.frame);
    reply.data     = std::move (data);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::SetRegister
//
////////////////////////////////////////////////////////////////////////////////

void PascalHandlers::SetRegister (DebugSession & session, const Tokens & tokens, Reply & reply)
{
    std::string                    name  = AppleWinText::ToUpper (tokens[1]);
    std::optional<PascalRegister>  which = FindRegister (tokens[1]);
    Word                           value = 0;
    std::string                    error;
    PascalData                     data;



    if (!AppleWinArgumentForms::TryEvaluate (tokens[2], session, value, error))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", error);
        return;
    }

    if (!session.GetPascal().GetMachine().TrySetRegister (*which, value))
    {
        reply.SetError (CommandStatus::Error, "not written", std::format ("{} can't be set to ${:04X}.", name, value));
        return;
    }

    data.part     = PascalData::Part::Registers;
    data.view     = session.GetPascal().MakeView();
    data.stepUnit = session.GetFiles().GetStepUnit();
    reply.data    = std::move (data);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::SetStackWord
//
////////////////////////////////////////////////////////////////////////////////

void PascalHandlers::SetStackWord (DebugSession & session, const Tokens & tokens, Reply & reply)
{
    int          index = 0;
    Word         value = 0;
    std::string  error;
    PascalData   data;



    if (!TryParseNumber (tokens[1], index))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", std::format ("{} is not a word's index.", tokens[1]));
        return;
    }

    if (!AppleWinArgumentForms::TryEvaluate (tokens[2], session, value, error))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", error);
        return;
    }

    if (!session.GetPascal().GetMachine().TrySetStackWord ((size_t) index, value))
    {
        reply.SetError (CommandStatus::Error, "not written", std::format ("The Pascal stack has no word {}.", index));
        return;
    }

    data.part     = PascalData::Part::Stack;
    data.view     = session.GetPascal().MakeView();
    data.stepUnit = session.GetFiles().GetStepUnit();
    reply.data    = std::move (data);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::TryValidateCondition
//
//  A Pascal expression has a value only where the breakpoint stops, and its program
//  may not be found yet.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalHandlers::TryValidateCondition (DebugSession & session, const Expression & condition, Reply & reply)
{
    bool  isPascal = condition.isPascal || session.GetPascal().GetMonitor().IsExpression (condition.text);



    return isPascal || BreakpointHandlers::TryValidateCondition (session, condition, false, false, reply);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::SetBreakpoint
//
////////////////////////////////////////////////////////////////////////////////

void PascalHandlers::SetBreakpoint (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    Breakpoint   made;
    Breakpoint   entry;
    std::string  error;
    int          id = 0;



    if (!TryMakeBreakpoint (session, command, made, error))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", error);
        return;
    }

    if (!TryValidateCondition (session, command.expression, reply))
    {
        return;
    }

    id = session.GetBreakpoints().AddPascal (*made.pascalSpec);
    session.GetBreakpoints().TrySetCondition (id, command.expression);
    session.OnStopConditionsChanged();
    session.GetBreakpoints().TryFind (id, entry);
    reply.data = BreakpointSetData { BreakpointHandlers::MakeInfo (entry) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::TakeSourceLine
//
////////////////////////////////////////////////////////////////////////////////

void PascalHandlers::TakeSourceLine (DebugSession & session, DebugCommand & ioCommand)
{
    bool             isInDebugFile = false;
    PascalBreakSpec  spec;



    if (ioCommand.verb != DebugVerb::SetSourceBreakpoint || ioCommand.count > (uint32_t) INT_MAX)
    {
        return;
    }

    isInDebugFile = session.GetFiles().HasDebugFile() && BreakpointHandlers::FindSourceFile (session.GetFiles().GetDebugFile().files, ioCommand.text).has_value();

    if (isInDebugFile || PascalSources::FindFile (*session.GetPascalSources(), ioCommand.text) == nullptr)
    {
        return;
    }

    spec.kind            = PascalBreakSpec::Kind::Line;
    spec.file            = ioCommand.text;
    spec.line            = (int) ioCommand.count;
    ioCommand.verb       = DebugVerb::SetPascalBreakpoint;
    ioCommand.pascalSpec = spec;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::TryMakeBreakpoint
//
////////////////////////////////////////////////////////////////////////////////

bool PascalHandlers::TryMakeBreakpoint (DebugSession & session, const DebugCommand & definition, Breakpoint & outEntry, std::string & outError)
{
    static constexpr BreakpointKind  kKinds[] = { BreakpointKind::PascalCode, BreakpointKind::PascalLine, BreakpointKind::PascalChange, BreakpointKind::PascalError };
    PascalBreakSpec                  spec     = definition.pascalSpec.value_or (PascalBreakSpec());



    if (!definition.pascalSpec.has_value() || !TryResolve (session, spec, outError))
    {
        return false;
    }

    outEntry.kind      = kKinds[(int) spec.kind];
    outEntry.pascalSpec    = spec;
    outEntry.condition = definition.expression;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::TryResolve
//
//  The segment's number and hash are looked up now, so the breakpoint stops in
//  that program only. A segment by number that is neither in memory nor on a
//  mounted disk has no hash, and the breakpoint stops in any with the number.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalHandlers::TryResolve (DebugSession & session, PascalBreakSpec & ioSpec, std::string & outError)
{
    PascalDebugger                            & pascalDebugger = session.GetPascal();
    std::shared_ptr<const PascalCodeSegment>    code;
    const PascalCodeProcedure                 * procedure      = nullptr;



    if (ioSpec.kind == PascalBreakSpec::Kind::Line)
    {
        return pascalDebugger.TryResolveLine (ioSpec, outError);
    }

    if (ioSpec.kind == PascalBreakSpec::Kind::Change)
    {
        return pascalDebugger.TryResolveChange (ioSpec, session.GetPascalFrame(), outError);
    }

    if (!ioSpec.hasPosition)
    {
        return true;
    }

    if (!ioSpec.segmentName.empty() && !pascalDebugger.TryFindSegment (ioSpec.segmentName, ioSpec.position.segment, ioSpec.position.segmentHash))
    {
        outError = std::format ("No segment {} is in memory or on a mounted disk.", ioSpec.segmentName);
        return false;
    }

    ioSpec.segmentName.clear();

    if (ioSpec.position.segmentHash.empty())
    {
        ioSpec.position.segmentHash = pascalDebugger.FindHash (ioSpec.position.segment);
    }

    if (ioSpec.position.segmentHash.empty())
    {
        return true;
    }

    code = pascalDebugger.FindCode (ioSpec.position.segment, ioSpec.position.segmentHash);

    if (code == nullptr)
    {
        return true;
    }

    procedure = code->FindProcedure (ioSpec.position.procedure);

    if (procedure == nullptr || procedure->isAssembly || procedure->isDamaged)
    {
        outError = std::format ("Segment {} has no p-code procedure {}.", ioSpec.position.segment, ioSpec.position.procedure);
        return false;
    }

    if (ioSpec.position.offset >= (int) (procedure->end - procedure->enter))
    {
        outError = std::format ("Offset {} is past the end of procedure {}.", ioSpec.position.offset, ioSpec.position.procedure);
        return false;
    }

    ioSpec.position.offset = code->GetInstructionAt (ioSpec.position.procedure, ioSpec.position.offset);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers::TryParseNumber
//
////////////////////////////////////////////////////////////////////////////////

bool PascalHandlers::TryParseNumber (const std::string & text, int & outValue)
{
    std::from_chars_result  result = std::from_chars (text.data(), text.data() + text.size(), outValue);



    return !text.empty() && result.ec == std::errc() && result.ptr == text.data() + text.size() && outValue >= 0;
}
