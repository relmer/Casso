#include "Pch.h"

#include "Debugger/DebugSession.h"
#include "Debugger/CpmSymbols.h"

#include "Disassembler.h"
#include "Debugger/AppleWinFormatter.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CDebug/CExpressionParser.h"
#include "Debugger/CSessionWatches.h"
#include "Debugger/CSoftRegisters.h"
#include "Debugger/CommandModeHelp.h"
#include "Debugger/CommandModeNames.h"
#include "Debugger/DiskCallVector.h"
#include "Debugger/DiskValueSymbols.h"
#include "Debugger/GSSquaredFormatter.h"
#include "Debugger/IDebugCommandHandler.h"
#include "Debugger/IDebugNotificationSink.h"
#include "Debugger/IInstructionObserver.h"
#include "Debugger/MonitorFormatter.h"
#include "Debugger/MonitorRun.h"
#include "Debugger/RomSymbols.h"
#include "Debugger/RunStopHook.h"
#include "Debugger/WinDbgFormatter.h"
#include "Z80/Z80RegisterNames.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::DebugSession
//
//  A batch session starts paused; an emulator session starts in whichever
//  state the machine is in when the debugger opens. The session installs
//  itself as the target's stop conditions and run observer, and the
//  watchpoint table as both the source of the target's watch mask and the
//  sink every access to a watched page is reported to.
//
////////////////////////////////////////////////////////////////////////////////

DebugSession::DebugSession (IDebugTarget & target, IDebugNotificationSink & sink, RunState initialState) :
    m_target (target),
    m_sink   (sink),
    m_parts  (std::make_unique<Parts> (target, *this)),
    m_state  (initialState)
{
    //  A machine already running when the debugger opens is in a run that
    //  began, as far as the debugger knows, here.
    if (initialState != RunState::Paused)
    {
        m_runStartCycle = m_target.GetHistoryCycleCount();
    GetLocalTime (&m_runStartTime);
        GetLocalTime (&m_runStartTime);
    }

    SetFilter (&m_parts->hookFilter);

    m_target.SetStopConditions               (this);
    m_target.SetRunObserver                  (this);
    m_target.SetWatchSink                    (&m_parts->watchpoints);
    m_parts->watchpoints.SetContext          (&m_parts->context6502);
    m_parts->watchpoints.SetZ80Context       (&m_parts->contextZ80);
    m_parts->breakpoints.SetZ80Context       (&m_parts->contextZ80);
    m_parts->watchpoints.SetValueBreakpoints (&m_parts->breakpoints);
    m_parts->watchpoints.SetTarget           (&m_target);
    m_parts->breakpoints.SetTarget           (&m_target);
    m_parts->diskMonitor.SetNotice           ([this] (const std::string & line) { m_sink.OnDiskNotice (line); });
    m_parts->watchpoints.SetVectorWriteSink  ([this] { ResolveDiskCalls(); });
    m_parts->callRecords.SetSoftStackLocator ([this] { return m_parts->files.GetSoftStackAddress(); });
    m_parts->symbols.SetViewResolver         ([this] (Word address) { return m_target.ResolveSelectedView (address); });
    m_parts->dataBlocks.SetViewResolver      ([this] (Word address) { return m_target.ResolveSelectedView (address); });
    RefreshHookFilter();
    LoadRomSymbols();
    UpdateProcessor();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::LoadRomSymbols
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::LoadRomSymbols()
{
    m_isApple2Emulation = m_target.IsApple2Emulation();

    for (SymbolTableId table : { SymbolTableId::Main, SymbolTableId::Basic, SymbolTableId::Dos33, SymbolTableId::ProDos })
    {
        LoadBuiltInTable (table);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::LoadBuiltInTable
//
//  Applesoft's table is empty on a machine without it, since other code has
//  its addresses there.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::LoadBuiltInTable (SymbolTableId table)
{
    SymbolTable  & symbols = m_parts->symbols;
    std::string    machine = m_target.GetMachineInfo().name;
    const char   * content = nullptr;
    const char   * romOnly = nullptr;
    std::string    error;
    size_t         loaded  = 0;
    HRESULT        hr      = S_OK;



    switch (table)
    {
    case SymbolTableId::Main:
        content = RomSymbols::GetMain    (machine);
        romOnly = RomSymbols::GetRomOnly (machine);
        break;

    case SymbolTableId::Basic:  content = RomSymbols::IsApple3 (machine) ? nullptr : RomSymbols::GetBasic(); break;
    case SymbolTableId::Dos33:  content = RomSymbols::GetDos33();                                            break;
    case SymbolTableId::ProDos: content = RomSymbols::GetProDos();                                           break;
    default:                                                                                                 break;
    }

    symbols.Clear (table);

    if (content != nullptr)
    {
        hr = symbols.LoadFrom (table, content, 0, loaded, error);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    if (romOnly != nullptr)
    {
        hr = symbols.AddFrom (table, romOnly, DebugAddress::MakeRom (0), error);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::FollowEmulationMode
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::FollowEmulationMode()
{
    if (m_target.IsApple2Emulation() == m_isApple2Emulation)
    {
        return;
    }

    m_isApple2Emulation = !m_isApple2Emulation;

    ReloadBuiltInTable (SymbolTableId::Main);
    ReloadBuiltInTable (SymbolTableId::Basic);
    ResolveDiskCalls();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::ReloadBuiltInTable
//
//  The symbols the user added to the table are added again. A table loaded
//  from a file is the user's, and isn't replaced.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::ReloadBuiltInTable (SymbolTableId table)
{
    std::vector<SymbolInfo>  added;
    SymbolInfo               symbol;



    if (!m_parts->symbols.GetOrigins (table).empty())
    {
        return;
    }

    for (const DebugProgramFiles::AddedSymbol & each : m_parts->files.GetAddedSymbols())
    {
        if (each.table == table && m_parts->symbols.TryFindSymbolIn (table, each.name, symbol))
        {
            added.push_back (symbol);
        }
    }

    LoadBuiltInTable (table);

    for (const SymbolInfo & each : added)
    {
        m_parts->symbols.Add (table, each.name, each.space, each.isConstant, each.size);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::UpdateCpmSymbols
//
//  Page zero's symbols are the same in every CP/M, and the BIOS entries are
//  added while a BIOS is in memory.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::UpdateCpmSymbols()
{
    bool                 hasZ80 = m_target.HasZ80();
    std::optional<Word>  bios;



    if (!hasZ80)
    {
        if (m_hasCpmSymbols)
        {
            m_parts->symbolsZ80.Clear (SymbolTableId::Main);
        }

        m_hasCpmSymbols = false;
        return;
    }

    bios = CpmSymbols::FindBios ([this] (Word address, Byte & value) { return m_target.TryPeekZ80 (address, value); });

    if (!m_hasCpmSymbols || bios != m_cpmBios)
    {
        CpmSymbols::Fill (m_parts->symbolsZ80, bios);
        m_hasCpmSymbols = true;
        m_cpmBios       = bios;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::TryFindData
//
//  A data directive's block first, then the debug file's, which counts only
//  while the program in memory is the file's.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::TryFindData (Word address, DataBlockEntry & block, DataOrigin & origin) const
{
    origin = DataOrigin::None;

    if (m_parts->dataBlocks.TryFindAt (address, block))
    {
        origin = DataOrigin::Marked;
    }
    else if (m_parts->files.TryFindDebugFileData (address, block))
    {
        origin = DataOrigin::DebugFile;
    }

    return origin != DataOrigin::None;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::RemoveData
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::RemoveData (const DebugAddress & first, Word last)
{
    m_parts->dataBlocks.Remove (first, last);
    m_parts->files.RemoveDebugFileData (first.GetAddress(), last);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::SetDebugFileCheck
//
//  The check runs at once while the machine is paused, and otherwise at the
//  next stop.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::SetDebugFileCheck (std::vector<ProgramCheck::Entry> entries)
{
    m_parts->files.SetDebugFileCheck (std::move (entries));

    if (m_state == RunState::Paused)
    {
        m_parts->files.CheckProgram();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::SetLabelCheck
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::SetLabelCheck (SymbolTableId table)
{
    DebugProgramFiles  & files = GetFiles (GetProcessor());



    files.SetLabelCheck (table);

    if (m_state == RunState::Paused)
    {
        files.CheckProgram();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::~DebugSession
//
////////////////////////////////////////////////////////////////////////////////

DebugSession::~DebugSession()
{
    m_parts->watchpoints.SetTarget (nullptr);
    m_parts->breakpoints.SetTarget (nullptr);
    m_target.SetWatchSink          (nullptr);
    m_target.SetStopConditions     (nullptr);
    m_target.SetRunObserver        (nullptr);
    m_target.SetHookInstalled      (false);
    m_target.SetOpcodeWatch        (nullptr, nullptr);
    m_target.SetZ80Watcher         (nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::Execute
//
//  The session's own commands first, then each registered family in turn.
//  A verb nobody handles leaves the session unchanged and says so.
//
////////////////////////////////////////////////////////////////////////////////

Reply DebugSession::Execute (const DebugCommand & command)
{
    Reply  reply;



    reply.command = command.sourceName;
    reply.verb    = command.verb;

    if (command.verb == DebugVerb::None)
    {
        SetError (reply, CommandStatus::Unknown, "unknown command",
                  std::format ("{} is not a command.", command.sourceName));
        return reply;
    }

    return ExecuteForProcessor (command, reply);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::ExecuteForProcessor
//
//  A command with a bank prefix is for the prefix's processor, and any other
//  for the current one. While that is the Z80, a memory command with no prefix
//  uses the Z80's addresses.
//
////////////////////////////////////////////////////////////////////////////////

Reply DebugSession::ExecuteForProcessor (const DebugCommand & command, Reply & reply)
{
    std::optional<DebugProcessor>  prefix      = FindSpaceProcessor (command.space);
    DebugProcessor                 processor   = prefix.value_or (GetProcessor());
    bool                           isZ80       = processor == DebugProcessor::Z80;
    bool                           is6502Stop  = Is6502StopVerb (command.verb);
    bool                           isMemory    = IsMemoryVerb (command.verb);
    DebugAddress                   fixed;
    HRESULT                        parsed      = DebugAddress::Parse (command.space + DebugAddress::kColon + '0', DebugAddress::kColon, fixed);
    bool                           isStored    = IsAddressVerb (command.verb) && SUCCEEDED (parsed);
    bool                           isMain      = command.space == DebugMemorySpace::kpszMain && IsBreakpointVerb (command.verb);
    bool                           isMark      = command.verb == DebugVerb::AddWatch || command.verb == DebugVerb::AddBookmark;
    bool                           isPlain     = command.space.empty() || command.space == DebugMemorySpace::kpszZ80 || command.space == DebugMemorySpace::kpszM6502;
    std::optional<DebugProcessor>  outer;
    DebugCommand                   inner       = command;
    RunKind                        kind        = RunKind::Go;
    bool                           isRun       = TryGetRunKind (command.verb, kind);
    bool                           isWriteFind = command.verb == DebugVerb::FindHistory && command.writeAddress.has_value();



    if (isZ80 && !m_target.HasZ80())
    {
        SetError (reply, CommandStatus::Error, "no Z80", "This machine doesn't have a Z80 card.");
        return reply;
    }

    if (isZ80 && Is6502Verb (command.verb))
    {
        SetError (reply, CommandStatus::Error, "6502 only",
                  std::format ("{} works only with the 6502. Use {} 6502 to change the current processor.",
                               command.sourceName, CommandModeHelp::GetTypedName (GetLineMode(), "CPU")));
        return reply;
    }

    //  CP/M may have started since the last stop.
    if (isZ80)
    {
        UpdateCpmSymbols();
    }

    outer = m_lineProcessor;

    if (prefix.has_value() || is6502Stop)
    {
        SetLineProcessor (is6502Stop ? DebugProcessor::M6502 : prefix);
    }

    if ((isMemory && (isZ80 || !command.space.empty())) || isStored)
    {
        inner.space = isZ80 ? DebugMemorySpace::kpszZ80 : command.space;
        reply       = ExecuteInSpace (inner, reply);
        SetDataProcessor (reply, processor);

        //  The rows a deposit or a fill prints are in the bank it wrote.
        if (auto * memory = std::get_if<MemoryData> (&reply.data); memory != nullptr && !isPlain)
        {
            memory->space = command.space;
        }
    }
    else if (command.space.empty() || isMain || (isPlain && (isRun || isWriteFind || IsRegisterVerb (command.verb) || IsBreakpointVerb (command.verb) || IsSymbolVerb (command.verb) || isMark)))
    {
        reply = ExecuteInView (command, reply);
    }
    else
    {
        SetError (reply, CommandStatus::Error, "illegal address", std::format ("A bank prefix works only in memory commands, not {}.", command.sourceName));
    }

    SetLineProcessor (outer);
    return reply;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::ExecuteInView
//
//  The command, with the memory the target has selected.
//
////////////////////////////////////////////////////////////////////////////////

Reply DebugSession::ExecuteInView (const DebugCommand & command, Reply & reply)
{
    uint64_t  failuresBefore = m_parts->hostFiles.GetHostAccessFailures();



    //  A step moves a stopped machine from where it stands, so a running one
    //  has nothing to step from. During a debugger run the run's own refusal
    //  applies, which says how to stop it.
    if (IsStepVerb (command.verb) && m_state == RunState::FreeRunning)
    {
        SetError (reply, CommandStatus::Error, "machine running",
                  std::format ("{} steps a paused machine. Pause the machine first.", command.sourceName));
        return reply;
    }

    if (TryExecuteEngineCommand (command, reply))
    {
        return reply;
    }

    //  Registers and memory are changed only with the machine stopped: a
    //  running program would overwrite the change, or be changed under the
    //  code using it. A step in the emulator is still running until it stops.
    //  A Monitor deposit's source is only a colon, which does not start a
    //  sentence, so the error says "This command" for it.
    if (IsMachineWrite (command.verb) && m_state != RunState::Paused)
    {
        SetError (reply, CommandStatus::Error, "machine running",
                  std::format ("{} changes registers or memory. Pause the machine first.",
                               command.sourceName == ":" ? std::string ("This command") : command.sourceName));
        return reply;
    }

    //  Behind live the change would discard recorded history: the host asks
    //  the user first, and runs the command again on a yes. The question
    //  and its result are on screen, so only a channel client has a reply.
    if (IsMachineWrite (command.verb) && m_parts->historyGuard && !m_parts->historyGuard (command))
    {
        if (IsClientLine())
        {
            SetError (reply, CommandStatus::Error, "answer needed",
                      "This change discards the history after this point. Answer the question in Casso to make the change.");
        }

        return reply;
    }

    for (IDebugCommandHandler * handler : m_handlers)
    {
        if (handler->TryExecute (*this, command, reply))
        {
            m_parts->hostFiles.ApplyHostAccessFailure (failuresBefore, reply);
            m_parts->levels.Assign (*this, &command);

            if (IsMachineWrite (command.verb))
            {
                ResolveDiskCalls();
                m_parts->basicMonitor.TakeValues (*this);
                m_parts->pascalDebugger.GetMonitor().Rebase();
            }

            //  A command during a run can start the trace, the stopwatch or
            //  the keys, which need every instruction from here on.
            if (IsInDebuggerRun())
            {
                RefreshHookFilter();
            }

            return reply;
        }
    }

    SetError (reply, CommandStatus::NotAvailable, "command not available",
              std::format ("{} is not available yet.", command.sourceName));
    return reply;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::IsMachineWrite
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::IsMachineWrite (DebugVerb verb)
{
    switch (verb)
    {
    case DebugVerb::SetProgramCounter:
    case DebugVerb::CallSubroutine:
    case DebugVerb::WriteNop:
    case DebugVerb::SetRegister:
    case DebugVerb::ClearFlag:
    case DebugVerb::SetFlag:
    case DebugVerb::PopStack:
    case DebugVerb::PopStackWord:
    case DebugVerb::PushStack:
    case DebugVerb::EnterBytes:
    case DebugVerb::EnterWords:
    case DebugVerb::PatchBytes:
    case DebugVerb::MoveMemory:
    case DebugVerb::FillMemory:
    case DebugVerb::LoadBinary:
    case DebugVerb::ReadIo:
    case DebugVerb::WriteIo:
    case DebugVerb::Deposit:
    case DebugVerb::EditRegisters:
    case DebugVerb::ReadFile:
    case DebugVerb::EnterAssembler:
    case DebugVerb::SetInverse:
    case DebugVerb::SetNormal:
    case DebugVerb::SetInputSlot:
    case DebugVerb::SetOutputSlot:
    case DebugVerb::WritePascal:
        return true;

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::IsStepVerb
//
//  Run to cursor has no verb of its own: it is G with a stop address, a run,
//  and a run stays usable while the machine runs. The steps back are refused
//  by their own handler, which says why in history's terms.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::IsStepVerb (DebugVerb verb)
{
    switch (verb)
    {
    case DebugVerb::StepInto:
    case DebugVerb::StepOver:
    case DebugVerb::StepOut:
    case DebugVerb::RunFrame:
    case DebugVerb::BasicStep:
    case DebugVerb::BasicStepLine:
    case DebugVerb::BasicStepOut:
        return true;

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::AddHandler
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::AddHandler (IDebugCommandHandler * handler)
{
    m_handlers.push_back (handler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::GetPrompt
//
////////////////////////////////////////////////////////////////////////////////

const char * DebugSession::GetPrompt (CommandMode mode)
{
    return mode == CommandMode::Monitor ? "*"
         : mode == CommandMode::WinDbg  ? "0:000> "
         :                                ">";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::GetSeparator
//
//  The character between a space word and an address in the line's mode:
//  `/` in the Monitor and GSSquared modes, where `:` is the deposit
//  command, and `:` in the others.
//
////////////////////////////////////////////////////////////////////////////////

char DebugSession::GetSeparator() const
{
    CommandMode  mode = GetLineMode();



    return (mode == CommandMode::Monitor || mode == CommandMode::GSSquared) ? DebugAddress::kSlash : DebugAddress::kColon;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::FormatReply
//
//  In the session's output format, which MODE sets and OUTPUT changes.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::FormatReply (Reply & reply) const
{
    RenderReply (reply, m_outputFormat);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::FormatReply
//
//  For a line run in a given mode. A line in the session's own mode renders
//  in the session's output format; a line a client ran in another mode, for
//  itself alone, renders in that mode's own format.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::FormatReply (Reply & reply, CommandMode mode) const
{
    RenderReply (reply, mode == m_mode ? m_outputFormat : CommandModeNames::GetOutputFormat (mode));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::RenderReply
//
//  Each format renders what it has a layout for and keeps the AppleWin text
//  for the rest.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::RenderReply (Reply & reply, OutputFormat format)
{
    if (reply.isFormatted)
    {
        return;
    }

    switch (format)
    {
    case OutputFormat::Monitor:    MonitorFormatter::Format   (reply); break;
    case OutputFormat::GSSquared:  GSSquaredFormatter::Format (reply); break;
    case OutputFormat::WinDbg:     WinDbgFormatter::Format    (reply); break;
    default:                       AppleWinFormatter::Format  (reply); break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::OnStopConditionsChanged
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::OnStopConditionsChanged()
{
    m_parts->watchpoints.RefreshWatchedPages();
    UpdateHookInstalled();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::ClearAllBreakpoints
//
//  With both tables empty no id is live, so numbering starts over, which
//  lets a saved breakpoint script address its entries by number. The video,
//  beam and read before written breaks go too.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::ClearAllBreakpoints()
{
    m_parts->breakpoints.ClearAll();
    m_parts->watchpoints.ClearAll();
    m_parts->nextId = 0;

    m_parts->stops.ClearBreaks();
    UpdateHookInstalled();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::OnInstruction
//
//  Every instruction about to execute. The address is what a watchpoint hit
//  during the instruction reports as its access PC: recorded here rather
//  than only in ShouldStopBefore, because the first instruction of a run is
//  never asked whether to stop, and a read it makes was reported from $0000.
//  Recording runs only during a run the debugger started, and profiling in
//  any run.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::OnInstruction (Word pc)
{
    bool  isDebuggerRun = m_state == RunState::DebugRun || m_state == RunState::Stepping || IsProfiling();



    m_parts->watchpoints.SetAccessPc (pc);

    if (m_parts->watchpoints.HasEnabled())
    {
        m_parts->stops.NoteCpuOwnReads (pc);
    }

    if (isDebuggerRun && m_instructionObserver != nullptr)
    {
        m_instructionObserver->OnInstruction (*this, pc);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::OnInterrupt
//
//  An interrupt dispatched in place of the instruction at pc. Its pushes are
//  reported from pc, as the instruction's own accesses would have been, but
//  it fetches none of the instruction's bytes, and the instruction itself
//  runs only after the return.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::OnInterrupt (Word pc)
{
    bool  isDebuggerRun = m_state == RunState::DebugRun || m_state == RunState::Stepping || IsProfiling();



    m_parts->watchpoints.SetAccessPc (pc);

    if (m_parts->watchpoints.HasEnabled())
    {
        m_parts->watchpoints.SetCpuOwnReads (pc, 0, std::nullopt);
    }

    if (isDebuggerRun && m_instructionObserver != nullptr)
    {
        m_instructionObserver->OnInterrupt (*this, pc);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::OnMachineChanged
//
//  A different machine makes every address meaningless, so breakpoints,
//  watchpoints, the trace and the profile go and the call record starts
//  over. Watches and bookmarks are only labels and stay. With no breakpoint
//  id left live, numbering starts over as it does after BPC *. An A block
//  ends, since its opcodes were the old CPU's, and so does what is left of a
//  counted step. The new machine is paused or running as the caller says.
//
//  In a state loaded into the same kind of machine the addresses mean what
//  they did, so with isKeepingStops the breakpoints and watchpoints stay,
//  with their ids, and only what the old run built starts over.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::OnMachineChanged (const std::string & machineName, bool isPaused, bool isKeepingStops)
{
    if (!isKeepingStops)
    {
        m_parts->breakpoints.ClearAll();
        m_parts->watchpoints.ClearAll();
        m_parts->nextId = 0;
    }

    m_parts->stops.OnMachineChanged (isKeepingStops);
    m_parts->interpreter.EndAssembly();
    m_parts->countedSteps.Reset();
    m_state = isPaused ? RunState::Paused : RunState::FreeRunning;
    m_target.ClearTrace();
    m_target.ClearHeatMap();

    //  The new machine's bus has no watch sink.
    m_target.SetWatchSink (&m_parts->watchpoints);

    m_parts->callRecords.OnMachineChanged();

    if (m_instructionObserver != nullptr)
    {
        m_instructionObserver->OnMachineChanged (*this);
    }

    UpdateHookInstalled();
    LoadRomSymbols();

    if (isKeepingStops)
    {
        OnStopConditionsChanged();
    }

    m_processor = DebugProcessor::M6502;
    UpdateProcessor();

    m_sink.OnMachineChanged (machineName);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::OnReset
//
//  The call record starts over from the reset, and the stop at a Monitor
//  `G`'s return is disarmed.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::OnReset (bool isPowerCycle)
{
    m_parts->stops.OnReset();
    UpdateHookInstalled();
    m_parts->callRecords.OnReset (isPowerCycle);
    UpdateProcessor();
    m_sink.OnReset (isPowerCycle);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::OnUserPaused
//
//  The user paused the machine in Casso. A client is told the same way it is
//  told about any other stop, so it can read where the machine is without
//  knowing who stopped it.
//
//  A machine that was already paused announces nothing: the stop a client last
//  heard about is still the true one.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::OnUserPaused()
{
    StopEvent  stop;



    if (m_state == RunState::Paused)
    {
        return;
    }

    m_state     = RunState::Paused;
    m_processor = m_target.GetActiveProcessor();
    UpdateProcessor();
    UpdateHookInstalled();
    m_parts->callRecords.Settle();

    stop.reason    = StopReason::Pause;
    stop.registers = m_target.GetRegisters();
    stop.pc        = stop.registers.pc;
    SetStopProcessor (stop);

    if (stop.processor == DebugProcessor::M6502)
    {
        m_parts->files.TryGetSourceLine (stop.pc, stop.sourceFile, stop.sourceLine);
        stop.frames       = CSessionWatches::GetStopFrames (*this);
        stop.pascalReport = m_parts->pascalDebugger.MakeReport();
    }

    NoteLastStop (stop);
    m_sink.OnStopped (stop);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::NoteLastStop
//
//  The status bar has the first line of the stop's text.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::NoteLastStop (const StopEvent & stop)
{
    m_lastStopReason     = stop.reason;
    m_lastStopBreakpoint = stop.breakpointId;
    m_lastStopText       = AppleWinFormatter::FormatStop (stop);
    m_lastStopText       = m_lastStopText.substr (0, m_lastStopText.find ('\n'));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::AttachSymbol
//
//  The symbol where the machine stopped, for a breakpoint on an address or a
//  range of them, or the symbol of the one address in memory a breakpoint is
//  on, in the breakpoint's bank.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::AttachSymbol (StopEvent & stop) const
{
    bool           isCode   = stop.breakpoint.has_value() && stop.breakpoint->kind == BreakpointKind::Address;
    bool           isMemory = stop.breakpoint.has_value() && stop.breakpoint->last <= stop.breakpoint->address &&
                              (stop.breakpoint->kind == BreakpointKind::Memory || stop.breakpoint->kind == BreakpointKind::MemoryValue);
    std::string    name;
    Word           address  = 0;
    DebugAddress   at;



    if (!isCode && !isMemory)
    {
        return;
    }

    address = isCode ? stop.pc : stop.breakpoint->address;
    at      = isCode ? DebugAddress (address) : DebugAddress::MakeInSpace (stop.breakpoint->space, address);

    if (GetSymbols (stop.breakpoint->processor).TryFindRoutineAccessName (address, at, name))
    {
        stop.breakpoint->symbol = name;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::OnUserResumed
//
//  The user resumed the machine in Casso: it runs freely, and the stop
//  conditions stay armed.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::OnUserResumed()
{
    if (m_state == RunState::FreeRunning)
    {
        return;
    }

    m_state         = RunState::FreeRunning;
    m_runStartCycle = m_target.GetHistoryCycleCount();
    GetLocalTime (&m_runStartTime);
    UpdateHookInstalled();
    m_sink.OnResumed();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::SetAttached
//
//  The bus reports to the watchpoints while the debugger is detached, so a
//  pending hit is dropped on either change.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::SetAttached (bool isAttached)
{
    m_isAttached = isAttached;
    m_parts->watchpoints.ClearPending();
    UpdateHookInstalled();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::OnFreeRunSlice
//
//  A slice of a free run has executed without stopping. What waits on the
//  guest, such as queued keys, is fed here, since no run reports its
//  instructions.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::OnFreeRunSlice()
{
    if (m_instructionObserver != nullptr)
    {
        m_instructionObserver->OnFreeRunSlice (*this);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::OnStopped
//
//  Every stop, whether it ends a debugger run or interrupts a free-running
//  machine, pauses the session and is announced, with the cause
//  DebugStopMonitor stored.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::OnStopped (const StopEvent & stop)
{
    StopEvent  event = stop;



    if (m_parts->countedSteps.TryContinue (event))
    {
        return;
    }

    FollowEmulationMode();
    SetStopProcessor          (event);
    m_parts->stops.ReportStop (event);
    m_parts->files.CheckProgram();
    m_parts->filesZ80.CheckProgram();
    UpdateCpmSymbols();
    event.notes = m_parts->files.TakeNotices();

    if (m_parts->pascalDebugger.TakeUnrecognized())
    {
        event.notes.push_back ("Casso doesn't recognize this Pascal interpreter, so the Pascal panes are empty.");
    }

    if (event.processor == DebugProcessor::M6502)
    {
        m_parts->files.TryGetSourceLine (event.pc, event.sourceFile, event.sourceLine);
    }

    AttachSymbol                    (event);

    NoteLastStop                    (event);
    m_parts->callRecords.NoteStopPc (event.registers.pc);

    m_parts->stops.OnStopped();
    m_state = RunState::Paused;
    m_processor = event.processor;

    m_parts->callRecords.OnStopped();
    m_parts->stops.ClearTemporary (event);
    UpdateHookInstalled();

    if (m_instructionObserver != nullptr)
    {
        m_instructionObserver->OnRunStopped (*this, event);
    }

    if (event.processor == DebugProcessor::M6502)
    {
        event.frames = CSessionWatches::GetStopFrames (*this);
    }

    m_sink.OnStopped (event);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::PauseForNextStep
//
//  ICountedStepOwner: between the steps of a count, the machine is paused,
//  so the next step's run starts as a run from a stop does.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::PauseForNextStep()
{
    m_state = RunState::Paused;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::StartStep
//
//  ICountedStepOwner: the count's next step, run as its command would be.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::StartStep (const DebugCommand & step)
{
    Reply                          next;
    std::optional<DebugProcessor>  outer = SetLineProcessor (m_stepProcessor);



    ExecuteRun       (step, next);
    SetLineProcessor (outer);
    return next.status == CommandStatus::Ok;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::DeliverStop
//
//  ICountedStepOwner: the stop that ends a count whose next step didn't
//  start.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::DeliverStop (const StopEvent & stop)
{
    OnStopped (stop);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::ExecuteBasicStep
//
//  BASICSTEP, BASICLINE and BASICOUT run as G does, the step armed, and stop
//  where it ends unless something else stops the run first.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::ExecuteBasicStep (const DebugCommand & command, Reply & reply)
{
    DebugCommand   run   = command;
    BasicStepKind  kind  = (command.verb == DebugVerb::BasicStepLine) ? BasicStepKind::Line
                         : (command.verb == DebugVerb::BasicStepOut)  ? BasicStepKind::Out
                         :                                              BasicStepKind::Statement;
    std::string    error;



    run.verb  = DebugVerb::Go;
    run.hasA1 = false;
    run.hasA2 = false;
    run.hasA3 = false;
    run.count = 0;

    //  During a run, G's error is returned, with how to stop the run.
    if (m_state != RunState::DebugRun && m_state != RunState::Stepping && !m_parts->basicMonitor.TryBeginStep (kind, *this, error))
    {
        SetError (reply, CommandStatus::Error, "cannot step", error);
        return;
    }

    ExecuteRun (run, reply);

    if (reply.status != CommandStatus::Ok)
    {
        m_parts->basicMonitor.EndStep();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::TryBeginPascalStep
//
//  A step while the step unit is a p-code instruction or a Pascal line and
//  Pascal runs is a G that the Pascal monitor ends. False for a step that goes
//  by 6502 instruction or by the lines of a debug file.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::TryBeginPascalStep (const DebugCommand & command, DebugCommand & outRun)
{
    PascalStepKind  kind      = (command.verb == DebugVerb::StepOver) ? PascalStepKind::Over
                              : (command.verb == DebugVerb::StepOut)  ? PascalStepKind::Out
                              :                                         PascalStepKind::Into;
    bool            isStep    = command.verb == DebugVerb::StepInto || command.verb == DebugVerb::StepOver || command.verb == DebugVerb::StepOut;
    bool            isStopped = m_state != RunState::DebugRun && m_state != RunState::Stepping && GetProcessor() == DebugProcessor::M6502;
    bool            isReturn  = false;
    std::string     error;



    //  In an assembly procedure, the frame is that of the Pascal procedure that
    //  called it, so a step out, or a step past its return, is one over in that
    //  frame.
    if (isStep && isStopped && m_parts->files.GetStepUnit() != StepUnit::Instruction)
    {
        PascalStopMonitor  & monitor = m_parts->pascalDebugger.GetMonitor();



        isReturn = (command.verb == DebugVerb::StepOut) ? monitor.IsInAssembly() : monitor.IsLeavingAssembly();
        kind     = isReturn ? PascalStepKind::Over : kind;
    }

    if (!isStep || !isStopped || command.hasA1 || !(isReturn || IsPascalStep()) ||
        !m_parts->pascalDebugger.GetMonitor().TryBeginStep (kind, command.count, m_parts->files.GetStepUnit() == StepUnit::SourceLine, error))
    {
        return false;
    }

    outRun.verb  = DebugVerb::Go;
    outRun.count = 0;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::IsPascalStep
//
//  Whether a step goes by p-code instruction or by Pascal line, when Pascal is
//  running. An assembly procedure is stepped by 6502 instruction, or by the lines
//  of a debug file that has its source.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::IsPascalStep() const
{
    StepUnit  unit    = m_parts->files.GetStepUnit();
    bool      hasLine = m_parts->files.HasDebugFile() && !m_parts->files.GetLineTable().GetPositionsAt (m_parts->target.GetRegisters().pc).empty();



    return GetProcessor() == DebugProcessor::M6502 &&
           (unit == StepUnit::PCode || (unit == StepUnit::SourceLine && !hasLine)) &&
           !m_parts->pascalDebugger.GetMonitor().IsInAssembly();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::SetReversePending
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::SetReversePending (bool isPending)
{
    m_isReversePending = isPending;

    if (!isPending)
    {
        m_parts->pascalDebugger.SetBackStep (std::nullopt);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::TryResolveDiskCall
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> DebugSession::TryResolveDiskCall (const Breakpoint & entry, int slot) const
{
    bool  hasVectors = entry.IsDiskCall() && !RomSymbols::IsApple3 (m_target.GetMachineInfo().name);



    return hasVectors ? DiskCallVector::TryResolve (*entry.disk, slot, *this) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::ResolveDiskCalls
//
//  A machine with no Disk II controller resolves a driver breakpoint as
//  slot 6's. SOS has other code and data at the vectors' addresses, so on
//  an Apple /// they are resolved only in its Apple II emulation.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::ResolveDiskCalls()
{
    static constexpr int  kDefaultSlot = 6;
    DebugDiskState        state;
    std::vector<Word>     bytes;
    std::vector<int>      ids;
    int                   slot         = m_target.TryGetDiskState (IDebugTarget::kMainDiskBay, state) ? state.slot : kDefaultSlot;



    m_parts->breakpoints.SetMainDiskSlot (slot);

    for (const Breakpoint & entry : m_parts->breakpoints.GetAll())
    {
        if (entry.IsDiskCall())
        {
            ids.push_back (entry.id);
            DiskCallVector::AddVectorBytes (*entry.disk, slot, bytes);
        }
    }

    for (int id : ids)
    {
        Breakpoint  entry;



        m_parts->breakpoints.TryFind (id, entry);
        m_parts->breakpoints.TrySetResolved (id, TryResolveDiskCall (entry, slot));
    }

    std::ranges::sort (bytes);
    bytes.erase (std::unique (bytes.begin(), bytes.end()), bytes.end());
    m_parts->watchpoints.SetVectorBytes (bytes);
    RefreshHookFilter();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::TryGetRegister
//
//  RC0-RC31 and RS0-RS15 are registers while llvm-mos debug info is loaded.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::TryGetRegister (const std::string & name, Word & value) const
{
    return TryGetRegister (GetProcessor(), name, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::TryGetRegister (processor)
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::TryGetRegister (DebugProcessor processor, const std::string & name, Word & value) const
{
    Cpu6502Registers                   registers = m_target.GetRegisters();
    std::shared_ptr<const CDebugInfo>  info      = m_parts->files.GetCDebugInfo();
    bool                               isKnown   = true;



    if (processor == DebugProcessor::Z80)
    {
        return Z80RegisterNames::TryGet (m_target.GetZ80Registers(), name, value);
    }

    if      (name == "A")  { value = registers.a;  }
    else if (name == "X")  { value = registers.x;  }
    else if (name == "Y")  { value = registers.y;  }
    else if (name == "P")  { value = registers.p;  }
    else if (name == "S")  { value = registers.sp; }
    else if (name == "PC") { value = registers.pc; }
    else                   { isKnown = info != nullptr && CSoftRegisters::TryReadNamed (m_target, info->registerMap, name, value); }

    return isKnown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::TryPeek
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::TryPeek (Word address, Byte & value) const
{
    return TryPeek (GetProcessor(), address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::TryPeek (processor)
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::TryPeek (DebugProcessor processor, Word address, Byte & value) const
{
    return (processor == DebugProcessor::Z80) ? m_target.TryPeekZ80 (address, value) : m_target.TryPeek (address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::TryPeekBank
//
//  A bank's first byte is at $2000 of the 64K view.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::TryPeekBank (Byte bank, Word address, Byte & value) const
{
    DebugAddress  at = (bank == kSystemBank) ? DebugAddress::MakeSystem (address)
                                             : DebugAddress::MakeBank   (bank, static_cast<Word> (DebugAddress::kFirstBanked + address));



    return m_target.TryPeek (at, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::TryPeekIo
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::TryPeekIo (Word address, Byte & value) const
{
    return TryPeekIo (GetProcessor(), address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::TryPeekIo (processor)
//
//  On a SoftCard or a Z-RAM the Z80 accesses the 6502's switches, at its
//  addresses for them.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::TryPeekIo (DebugProcessor processor, Word address, Byte & value) const
{
    Word  apple = address;



    return (processor == DebugProcessor::M6502 || m_target.TryGet6502Address (address, apple)) && m_target.TryPeekIo (apple, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::GetNumberSyntax
//
//  The console's mode, so a value typed in a dialog reads as it would in the
//  console.
//
////////////////////////////////////////////////////////////////////////////////

NumberSyntax DebugSession::GetNumberSyntax() const
{
    return CommandModeHelp::GetNumberSyntax (GetLineMode());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::TryResolveSymbol
//
//  The disk values come first, ahead of any program symbol with the same
//  name, and are unknown on a machine with no Disk II. P.C, P.Z, P.I, P.D,
//  P.B, P.V and P.N are P's flags, 0 or 1. @n is the nth search result,
//  counted from 1; any other name is looked up in the enabled symbol
//  tables.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::TryResolveSymbol (const std::string & name, Word & address) const
{
    return TryResolveSymbol (GetProcessor(), name, address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::TryResolveSymbol (processor)
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::TryResolveSymbol (DebugProcessor processor, const std::string & name, Word & address) const
{
    size_t         index = 0;
    SymbolTableId  table = SymbolTableId::Main;
    Byte           mask  = 0;
    Word           p     = 0;



    if (DiskValueSymbols::IsDiskValue (name))
    {
        return DiskValueSymbols::TryResolve (name, m_target, IDebugTarget::kMainDiskBay, address);
    }

    if (TryGetFlagMask (name, mask))
    {
        if (!TryGetRegister (processor, "P", p))
        {
            return false;
        }

        address = (p & mask) != 0 ? 1 : 0;
        return true;
    }

    if (name.size() < 2 || name[0] != '@' || name.find_first_not_of ("0123456789", 1) != std::string::npos)
    {
        return GetSymbols (processor).TryResolve (name, address, table);
    }

    auto [end, error] = std::from_chars (name.data() + 1, name.data() + name.size(), index);

    if (error != std::errc() || index == 0 || index > m_searchResults.size())
    {
        return false;
    }

    address = m_searchResults[index - 1];
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::TryGetFlagMask
//
//  P's bit for a flag's name, P.C through P.N, in any case.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::TryGetFlagMask (const std::string & name, Byte & mask)
{
    static constexpr std::pair<char, Byte>  kFlags[] =
    {
        { 'C', 0x01 }, { 'Z', 0x02 }, { 'I', 0x04 }, { 'D', 0x08 }, { 'B', 0x10 }, { 'V', 0x40 }, { 'N', 0x80 },
    };



    if (name.size() != 3 || std::toupper ((unsigned char) name[0]) != 'P' || name[1] != '.')
    {
        return false;
    }

    for (const auto & [letter, bit] : kFlags)
    {
        if (std::toupper ((unsigned char) name[2]) == letter)
        {
            mask = bit;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::IsCExpression
//
//  A breakpoint's condition is tested at every pass through its address,
//  and the answer for a text changes only with the debug files. It is
//  worked out once per text, and again after the files change.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::IsCExpression (const std::string & text) const
{
    uint64_t                           revision = GetFiles().GetFilesRevision();
    std::shared_ptr<const CDebugInfo>  info;
    auto                               found    = m_cExpressions.end();



    if (revision != m_cExpressionsRevision || m_cExpressions.size() >= kCExpressionLimit)
    {
        m_cExpressions.clear();
        m_cExpressionsRevision = revision;
    }

    found = m_cExpressions.find (text);

    if (found == m_cExpressions.end())
    {
        info  = GetFiles().GetCDebugInfo();
        found = m_cExpressions.emplace (text, info != nullptr && CExpressionParser::IsCCondition (*info, text)).first;
    }

    return found->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::EvaluateC
//
//  At the innermost frame, at the live PC.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DebugSession::EvaluateC (const std::string & text, int32_t & value, std::string & error) const
{
    return CSessionWatches::EvaluateNumber (*this, m_target, text, value, error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::IsPascalExpression
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::IsPascalExpression (const std::string & text) const
{
    std::shared_ptr<const PascalSourceList>    sources     = GetPascalSources();
    const PascalSyntax                       * syntax      = sources->empty() ? nullptr : m_pascalExpressions.Find (sources, text);
    std::vector<std::string>                   identifiers;



    if (syntax == nullptr)
    {
        return false;
    }

    syntax->AddIdentifiers (identifiers);

    return std::ranges::none_of (identifiers, [this] (const std::string & each)
    {
        Word  address = 0;



        return DebugExpressionEvaluator::IsRegisterLetter (each) || TryResolveSymbol (each, address);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::TestPascal
//
//  In the procedure that is running.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DebugSession::TestPascal (const std::string & text, bool & isTrue, std::string & error) const
{
    return m_parts->pascalDebugger.GetMonitor().TryTest (text, isTrue, error) ? S_OK : E_FAIL;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::GetSymbolRevision
//
//  A disk value or a search result is worked out at each lookup; any other
//  name changes only with the symbol tables.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DebugSession::GetSymbolRevision (const std::string & name) const
{
    return GetSymbolRevision (GetProcessor(), name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::GetSymbolRevision (processor)
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DebugSession::GetSymbolRevision (DebugProcessor processor, const std::string & name) const
{
    Byte  mask = 0;



    if (DiskValueSymbols::IsDiskValue (name) || name.starts_with ('@') || TryGetFlagMask (name, mask))
    {
        return 0;
    }

    return GetSymbols (processor).GetRevision();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::TryExecuteEngineCommand
//
//  The commands that change the session itself: mode, budget, pause, and
//  starting a run.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::TryExecuteEngineCommand (const DebugCommand & command, Reply & reply)
{
    RunKind  kind = RunKind::Go;



    switch (command.verb)
    {
    case DebugVerb::SetMode:
        m_mode         = command.mode;
        m_outputFormat = CommandModeNames::GetOutputFormat (m_mode);
        reply.data     = ModeData { m_mode };
        m_sink.OnModeChanged (m_mode);
        return true;

    case DebugVerb::ShowMode:
        reply.data = ModeData { m_mode };
        return true;

    case DebugVerb::ShowProcessor:
    case DebugVerb::SetProcessor:
        ExecuteProcessor (command, reply);
        return true;

    case DebugVerb::SetBudget:
        m_budget   = (command.count == 0) ? std::nullopt : std::optional<uint64_t> (command.count);
        reply.data = MessageData { { m_budget.has_value() ? std::format ("Budget set to {} cycles.", *m_budget) : std::string ("Budget removed.") } };
        return true;

    case DebugVerb::Pause:
        m_target.RequestPause();

        //  A run ends through its driver, which reports the stop. A machine
        //  running freely has no run to end: it is stopped where it is, and
        //  that is announced here, as a pause from the main window is. A
        //  pause that lands later in the frame is announced by the driver
        //  when it does.
        if (m_state == RunState::FreeRunning && !m_target.IsPausePending())
        {
            OnUserPaused();
        }

        return true;

    case DebugVerb::ShowSource:
    case DebugVerb::SetSourceStepping:
        m_parts->files.ExecuteSource (command, m_target.GetRegisters().pc, reply);
        return true;

    case DebugVerb::ListStepFilter:
    case DebugVerb::AddStepFilter:
    case DebugVerb::RemoveStepFilter:
    case DebugVerb::ClearStepFilter:
        ExecuteStepFilter (command, reply);
        return true;

    case DebugVerb::BasicStep:
    case DebugVerb::BasicStepLine:
    case DebugVerb::BasicStepOut:
        ExecuteBasicStep (command, reply);
        return true;

    case DebugVerb::Project:
        if (!m_parts->projectRequester)
        {
            SetError (reply, CommandStatus::NotAvailable, "no debug projects", "Only the emulator's debugger has debug projects.");
            return true;
        }

        m_parts->projectRequester (command.text, reply);
        return true;

    default:
        break;
    }

    if (TryGetRunKind (command.verb, kind))
    {
        DebugCommand  run      = command;
        bool          isPascal = TryBeginPascalStep (command, run);



        ExecuteRun (run, reply);

        if (isPascal && reply.status != CommandStatus::Ok)
        {
            m_parts->pascalDebugger.GetMonitor().EndStep();
        }

        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::ExecuteStepFilter
//
//  SKIP and its forms. Each replies with the list as it stands afterward.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::ExecuteStepFilter (const DebugCommand & command, Reply & reply)
{
    std::optional<std::pair<Word, Word>>  range;



    switch (command.verb)
    {
    case DebugVerb::AddStepFilter:
        m_parts->stepFilter.Add (command.text, command.a1, command.a2, command.level.value_or (m_parts->levels.GetNewItemLevel()));
        break;

    case DebugVerb::RemoveStepFilter:
        if (command.hasA1)
        {
            range = std::pair<Word, Word> (command.a1, command.a2);
        }

        if (!m_parts->stepFilter.TryRemove (command.text, range))
        {
            SetError (reply, CommandStatus::Error, "not in the step filter",
                      std::format ("{} is not in the step filter. Use SKIP to list the filter.", command.text));
            return;
        }

        break;

    case DebugVerb::ClearStepFilter:
        m_parts->stepFilter.Clear();
        break;

    default:
        break;
    }

    reply.data = StepFilterData { m_parts->stepFilter.GetEntries() };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::ExecuteRun
//
//  A run while one is in progress is an error. A run on a free-running
//  machine adopts it. The state is set before the run starts because a
//  synchronous target delivers the stop before StartRun returns.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::ExecuteRun (const DebugCommand & command, Reply & reply)
{
    RunRequest          request;
    MonitorRun::Pushed  monitorReturn;
    HRESULT             hr     = S_OK;
    bool                isStep = false;



    if (!TryPrepareRun (command, request, isStep, reply))
    {
        return;
    }

    SetRunStart (command, request, isStep, monitorReturn);

    if (command.mode == CommandMode::Monitor && request.kind == RunKind::StepInto)
    {
        reply.data = MonitorRun::GetStepLine (m_target, GetProcessor());
    }

    FillRunRequest (command, isStep, request, reply);

    m_parts->stops.OnRunStarting();

    m_state         = isStep ? RunState::Stepping : RunState::DebugRun;
    m_runStartCycle = m_target.GetHistoryCycleCount();
    GetLocalTime (&m_runStartTime);
    UpdateHookInstalled();

    hr = m_parts->countedSteps.Begin (m_target, request);

    if (FAILED (hr))
    {
        MonitorRun::Undo (m_target, m_parts->stops, monitorReturn);

        m_state = RunState::Paused;
        UpdateHookInstalled();
        SetError (reply, CommandStatus::Error, "run failed", "The machine could not start the run.");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::TryPrepareRun
//
//  The run's kind from the command, and the errors that stop it before it
//  starts: a run while one is in progress, and a run from an address while
//  the machine runs, since setting the program counter, like any register
//  change, waits for the machine to stop. G with a stop address runs to it.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::TryPrepareRun (
    const DebugCommand  & command,
    RunRequest          & request,
    bool                & outIsStep,
    Reply               & reply)
{
    if (m_state == RunState::DebugRun || m_state == RunState::Stepping)
    {
        //  PAUSE as the line's mode types it: /PAUSE in Monitor mode, !PAUSE in
        //  WinDbg mode.
        SetError (reply, CommandStatus::Error, "already running",
                  std::format ("A run is in progress. Use {} to stop it.", CommandModeHelp::GetTypedName (command.mode, "PAUSE")));
        return false;
    }

    TryGetRunKind (command.verb, request.kind);

    if (request.kind == RunKind::Go && command.hasA1)
    {
        request.kind = RunKind::RunTo;
    }

    outIsStep = request.kind != RunKind::Go && request.kind != RunKind::RunTo;

    if (m_state != RunState::Paused &&
        ((request.kind == RunKind::Go && command.hasA3 && !command.hasA2) || (outIsStep && command.hasA1)))
    {
        SetError (reply, CommandStatus::Error, "machine running",
                  std::format ("{} from an address sets the program counter. Pause the machine first.", command.sourceName));
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::SetRunStart
//
//  addrG sets the program counter first. A Monitor `G` leaves the Monitor's
//  return address on the stack before it, so a program ending in RTS comes
//  back rather than running on into whatever follows it; outReturn has what
//  the push replaced, for MonitorRun::Undo. The Monitor's `300S` and `300T`
//  step and trace FROM an address, where AppleWin's T and P take a count and
//  never an address. Keying on the address being present is what lets one
//  run path serve both.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::SetRunStart (
    const DebugCommand  & command,
    const RunRequest    & request,
    bool                  isStep,
    MonitorRun::Pushed  & outReturn)
{
    if (request.kind == RunKind::Go && command.hasA3 && !command.hasA2)
    {
        if (command.mode == CommandMode::Monitor && GetProcessor() == DebugProcessor::M6502)
        {
            outReturn = MonitorRun::Push (m_target, m_parts->stops);
            RefreshHookFilter();
        }

        SetProcessorPc (command.a3);
    }

    if (isStep && command.hasA1)
    {
        SetProcessorPc (command.a1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::SetProcessorPc
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::SetProcessorPc (Word pc)
{
    Cpu6502Registers  registers = m_target.GetRegisters();
    Z80Registers      z80       = m_target.GetZ80Registers();



    if (GetProcessor() == DebugProcessor::Z80)
    {
        z80.pc = pc;
        m_target.SetZ80Registers (z80);
        return;
    }

    registers.pc = pc;
    m_target.SetRegisters (registers);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::FillRunRequest
//
//  The run's stop address, skip range, count, budget, line table and step
//  filter. The Monitor's T traces until a stop or the budget: no count is no
//  end. A step out looks up its frame, and adds a notice when there is no
//  frame to step out to. The source lines, the filter and the frames are the
//  6502's.
//  A count of steps CountedStepRunner runs one at a time goes to it.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::FillRunRequest (
    const DebugCommand  & command,
    bool                  isStep,
    RunRequest          & request,
    Reply               & reply)
{
    bool  isZ80 = GetProcessor() == DebugProcessor::Z80;



    request.processor  = GetProcessor();
    request.fullSpeed  = command.verb == DebugVerb::GoFullSpeed;
    request.hasUntilPc = command.hasA1 && request.kind == RunKind::RunTo;
    request.untilPc    = command.a1;
    request.hasSkip    = command.hasA2 && command.hasA3 && !isStep;
    request.skipFirst  = command.a2;
    request.skipLast   = command.a3;
    request.count      = (command.count != 0) ? command.count : (request.kind == RunKind::Trace) ? UINT32_MAX : 1;
    request.budget     = command.budget.has_value() ? command.budget : m_budget;
    request.lineTable  = (isStep && !isZ80) ? m_parts->files.GetSteppingLineTable() : nullptr;
    request.stepFilter = (isStep && !isZ80 && !m_parts->stepFilter.IsEmpty()) ? &m_parts->stepFilter : nullptr;

    if (request.lineTable != nullptr && !m_parts->files.GetDebugFileBank().IsCurrentView())
    {
        request.isInLineBank = [this] (Word pc) { return m_parts->files.IsInDebugFileBank (pc); };
    }

    m_runNotice.clear();

    m_stepProcessor = request.processor;

    if (!isZ80 && request.kind == RunKind::StepOut && !RunStopHook::IsInlineStepOut (request, m_target.GetRegisters().pc))
    {
        m_parts->callRecords.SetStepOutFrame (request, m_runNotice);

        if (!m_runNotice.empty())
        {
            reply.text.push_back (m_runNotice);
            reply.hasNotice = true;
        }
    }

    m_parts->countedSteps.Arm (command, request);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::GetCallStack
//
//  With a debug file loaded, the walk keeps only calls to a routine entry,
//  which is any address a label in the file has.
//
////////////////////////////////////////////////////////////////////////////////

CallStackData DebugSession::GetCallStack()
{
    CallStackData   data;
    std::set<Word>  entries;
    bool            hasFile = m_parts->files.HasCurrentFile();



    if (hasFile)
    {
        m_parts->files.GetRoutineEntries (entries);
    }

    data            = m_parts->callRecords.GetCallStack (GetProcessor(), { m_parts->symbols, m_parts->symbolsZ80, hasFile ? &entries : nullptr });
    data.pascalView = (GetProcessor() == DebugProcessor::M6502) ? GetPascalView() : nullptr;
    return data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::TakePendingScript
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::TakePendingScript (PendingScript & outScript)
{
    if (m_pendingScripts.empty())
    {
        return false;
    }

    outScript = std::move (m_pendingScripts.front());
    m_pendingScripts.erase (m_pendingScripts.begin());
    m_pendingInsertAt = 0;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::SetPendingScript
//
//  The scripts set aside while one runs go ahead of those already waiting,
//  in the order they were set aside: an inner script's rest, then the rest
//  of the script that ran it.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::SetPendingScript (PendingScript script)
{
    size_t  at = std::min (m_pendingInsertAt, m_pendingScripts.size());



    script.owner = m_scriptOwner;
    m_pendingScripts.insert (m_pendingScripts.begin() + (ptrdiff_t) at, std::move (script));
    m_pendingInsertAt = at + 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::IsScriptPendingFor
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::IsScriptPendingFor (uint64_t owner) const
{
    return std::ranges::any_of (m_pendingScripts, [owner] (const PendingScript & each) { return each.owner == owner; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::TakeHitLogs
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> DebugSession::TakeHitLogs()
{
    std::vector<std::string>  logs    = m_parts->breakpoints.TakeLogs();
    std::vector<std::string>  watches = m_parts->watchpoints.TakeLogs();



    std::ranges::copy (watches, std::back_inserter (logs));

    for (const std::string & log : logs)
    {
        m_parts->recentHitLogs.push_back (log);
    }

    while (m_parts->recentHitLogs.size() > kRecentHitLogs)
    {
        m_parts->recentHitLogs.pop_front();
    }

    return logs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::GetRecentHitLogs
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> DebugSession::GetRecentHitLogs (size_t count) const
{
    std::vector<std::string>  all (m_parts->recentHitLogs.begin(), m_parts->recentHitLogs.end());



    std::ranges::copy (m_parts->breakpoints.GetLogs(), std::back_inserter (all));
    std::ranges::copy (m_parts->watchpoints.GetLogs(), std::back_inserter (all));

    if (all.size() > count)
    {
        all.erase (all.begin(), all.end() - (ptrdiff_t) count);
    }

    return all;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::TakeView
//
//  Copies only what is small or has changed: the symbols and the debug file
//  already in out are kept while their revisions match, so taking a view
//  copies them once per change rather than once per frame.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::TakeView (DebugSessionView & out)
{
    FollowEmulationMode();
    m_parts->callRecords.Settle();

    out.breakpoints      = m_parts->breakpoints.GetAll();
    out.watchpoints      = m_parts->watchpoints.GetAll();
    out.watches          = m_parts->watches;
    out.zeroPage         = m_parts->zeroPage;
    out.bookmarks        = m_parts->bookmarks;
    out.dataBlocks       = m_parts->dataBlocks;
    out.mode             = m_mode;
    out.processor        = GetProcessor();
    out.assemblyAddress  = m_parts->interpreter.GetAssemblyAddress();
    out.cycleMarker      = m_cycleMarker;
    out.lastStopReason     = m_lastStopReason;
    out.lastStopBreakpoint = m_lastStopBreakpoint;
    out.lastStopText       = m_lastStopText;
    out.runNotice          = m_runNotice;
    out.pascalView         = GetPascalView();
    out.hasPascal          = HasPascal();
    out.pascalSources      = GetPascalSources();
    out.pascalNotice       = GetPascalNotice();
    out.traceMarkStart   = m_traceMarks.start;
    out.traceMarkEnd     = m_traceMarks.end;
    out.runStartCycle    = m_runStartCycle;
    out.runStartTime     = m_runStartTime;
    out.searchResults    = m_searchResults;
    out.searchRegions    = m_searchRegions;
    out.searchSerial     = m_searchSerial;
    out.compareResults   = m_compareResults;
    out.compareSerial    = m_compareSerial;
    out.fileSystem       = m_parts->hostFiles.GetFileSystem();
    out.currentDirectory = m_parts->hostFiles.GetCurrentDirectory();
    out.nextId           = m_parts->nextId;
    out.videoBreak       = m_parts->stops.GetBeamBreaks().GetVideoBreak();
    out.beamBreak        = m_parts->stops.GetBeamBreaks().GetBeamBreak();
    out.isUnwrittenBreak = m_parts->stops.HasUnwrittenBreak();
    out.isUnstableBreak  = m_parts->stops.HasUnstableBreak();

    m_parts->callRecords.TakeView (out);

    if (out.symbols == nullptr || out.symbols->GetRevision() != m_parts->symbols.GetRevision())
    {
        out.symbols = std::make_shared<const SymbolTable> (m_parts->symbols);
    }

    if (out.symbolsZ80 == nullptr || out.symbolsZ80->GetRevision() != m_parts->symbolsZ80.GetRevision())
    {
        out.symbolsZ80 = std::make_shared<const SymbolTable> (m_parts->symbolsZ80);
    }

    m_parts->files.TakeView    (out);
    m_parts->filesZ80.TakeView (out);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::GetPascalView
//
//  Read from memory while the machine is paused. A session that only builds the
//  panes has the one that was installed.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const PascalView> DebugSession::GetPascalView()
{
    if (m_installedPascal.has_value())
    {
        return m_installedPascal->view;
    }

    return (m_state == RunState::Paused) ? m_parts->pascalDebugger.MakeView() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::GetPascalSources
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const PascalSourceList> DebugSession::GetPascalSources() const
{
    return m_installedPascal.has_value() ? m_installedPascal->sources : m_parts->pascalDebugger.GetSources().GetAll();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::GetPascalNotice
//
////////////////////////////////////////////////////////////////////////////////

std::string DebugSession::GetPascalNotice() const
{
    return m_installedPascal.has_value() ? m_installedPascal->notice : m_parts->pascalDebugger.GetNotice();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::HasPascal
//
//  Whether the last look at memory found the interpreter. GetPascalView looks,
//  so it goes first.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::HasPascal()
{
    return m_installedPascal.has_value() ? m_installedPascal->isRunning : m_parts->pascalDebugger.GetMachine().HasInterpreter();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::InstallView
//
//  For a session that only builds the panes: its tables become the copy's,
//  each entry keeping its id. The symbols and the debug file are copied in
//  only when their revisions differ from the ones this session already has.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::InstallView (const DebugSessionView & view)
{
    bool  isAdopted = false;



    m_parts->breakpoints.ClearAll();

    for (const Breakpoint & entry : view.breakpoints)
    {
        isAdopted = m_parts->breakpoints.TryAdopt (entry);
        IGNORE_RETURN_VALUE (isAdopted, false);
    }

    m_parts->watchpoints.ClearAll();

    for (const Watchpoint & entry : view.watchpoints)
    {
        isAdopted = m_parts->watchpoints.TryAdopt (entry);
        IGNORE_RETURN_VALUE (isAdopted, false);
    }

    m_parts->stops.ClearBreaks();
    m_parts->stops.SetUnwrittenBreak (view.isUnwrittenBreak);
    m_parts->stops.SetUnstableBreak  (view.isUnstableBreak);

    if (view.videoBreak.has_value())
    {
        m_parts->stops.GetBeamBreaks().SetVideoBreak (view.videoBreak->first, view.videoBreak->second);
    }

    if (view.beamBreak.has_value())
    {
        m_parts->stops.GetBeamBreaks().SetBeamBreak (*view.beamBreak, 1, false);
    }

    m_parts->watches          = view.watches;
    m_parts->zeroPage         = view.zeroPage;
    m_parts->bookmarks        = view.bookmarks;
    m_parts->dataBlocks       = view.dataBlocks;
    m_mode             = view.mode;
    m_processor        = view.processor;
    m_cycleMarker      = view.cycleMarker;
    m_lastStopReason     = view.lastStopReason;
    m_lastStopBreakpoint = view.lastStopBreakpoint;
    m_lastStopText       = view.lastStopText;
    m_runNotice          = view.runNotice;
    m_installedPascal    = InstalledPascal { view.hasPascal, view.pascalView, view.pascalSources, view.pascalNotice };
    m_traceMarks.start = view.traceMarkStart;
    m_traceMarks.end   = view.traceMarkEnd;
    m_runStartCycle    = view.runStartCycle;
    m_runStartTime     = view.runStartTime;
    m_searchResults    = view.searchResults;
    m_searchRegions    = view.searchRegions;
    m_searchSerial     = view.searchSerial;
    m_compareResults   = view.compareResults;
    m_compareSerial    = view.compareSerial;
    m_parts->nextId           = view.nextId;

    m_parts->interpreter.SetAssemblyAddress (view.assemblyAddress);
    m_parts->hostFiles.SetFileSystem        (view.fileSystem);
    m_parts->hostFiles.SetCurrentDirectory  (view.currentDirectory);
    m_parts->callRecords.InstallView        (view);

    if (view.symbols != nullptr && view.symbols->GetRevision() != m_parts->symbols.GetRevision())
    {
        m_parts->symbols = *view.symbols;
    }

    if (view.symbolsZ80 != nullptr && view.symbolsZ80->GetRevision() != m_parts->symbolsZ80.GetRevision())
    {
        m_parts->symbolsZ80 = *view.symbolsZ80;
    }

    m_parts->files.InstallView    (view);
    m_parts->filesZ80.InstallView (view);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::UpdateHookInstalled
//
//  The hook is installed while the debugger is attached and any enabled stop
//  condition exists, a run is active or profiling is on, and removed
//  otherwise, so a machine with no debugger interest pays only the null test.
//  The call record is fed without it: the CPU reports the instructions the
//  record uses (CallRecordKeeper::OnWatchedFetch).
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::UpdateHookInstalled()
{
    bool  shouldInstall = m_isAttached && (m_parts->stops.HasStopConditions() || m_state == RunState::DebugRun || m_state == RunState::Stepping || IsProfiling());



    m_parts->diskMonitor.Refresh();
    m_parts->diskMonitor.SetPaused (m_state == RunState::Paused);
    m_parts->stops.RefreshRegisterChanges();
    ResolveDiskCalls();

    if (shouldInstall != m_hookInstalled)
    {
        m_hookInstalled = shouldInstall;
        m_target.SetHookInstalled (shouldInstall);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::RefreshHookFilter
//
//  Every instruction while profiling is on, or during a run the debugger
//  started while the observer needs each one; otherwise the ones
//  DebugStopMonitor::BuildHookFilter marks.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::RefreshHookFilter()
{
    bool  isNeeded = IsInDebuggerRun() && m_instructionObserver != nullptr && m_instructionObserver->IsInstructionNeeded();



    m_parts->stops.BuildHookFilter (m_parts->hookFilter, isNeeded || IsProfiling());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::IsProfiling
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::IsProfiling() const
{
    return m_instructionObserver != nullptr && m_instructionObserver->IsProfiling();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::TryGetRunKind
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::TryGetRunKind (DebugVerb verb, RunKind & kind)
{
    bool  isRun = true;



    switch (verb)
    {
    case DebugVerb::Go:
    case DebugVerb::GoFullSpeed: kind = RunKind::Go;       break;
    case DebugVerb::StepInto:    kind = RunKind::StepInto; break;
    case DebugVerb::StepOver:    kind = RunKind::StepOver; break;
    case DebugVerb::StepOut:     kind = RunKind::StepOut;  break;
    case DebugVerb::Trace:       kind = RunKind::Trace;    break;
    default:                     isRun = false;            break;
    }

    return isRun;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::SetError
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::SetError (
    Reply              & reply,
    CommandStatus        status,
    const std::string  & label,
    const std::string  & detail)
{
    reply.status       = status;
    reply.error.label  = label;
    reply.error.detail = detail;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::ExecuteInSpace
//
//  A memory command with a bank prefix runs with the target reading and
//  writing that space, then the target returns to the current view. A
//  command that stores an address, such as a breakpoint or a bookmark, with
//  an Apple /// space stores the address in that space. The prefix is an
//  illegal address on a machine without the space, and outside the space's
//  ranges.
//
////////////////////////////////////////////////////////////////////////////////

Reply DebugSession::ExecuteInSpace (const DebugCommand & command, Reply & reply)
{
    std::vector<DebugMemorySpace>  spaces;
    DebugCommand                   inner     = command;
    DebugAddress                   fixed;
    HRESULT                        parsed    = S_OK;
    bool                           isKnown   = false;
    bool                           isAddress = false;



    m_target.GetMemorySpaces (spaces);
    isKnown   = std::ranges::any_of (spaces, [&] (const DebugMemorySpace & space) { return space.word == command.space; });
    parsed    = DebugAddress::Parse (command.space + DebugAddress::kColon + '0', DebugAddress::kColon, fixed);
    isAddress = IsAddressVerb (command.verb) && SUCCEEDED (parsed);

    if (isAddress && isKnown && (!command.hasA1 || IsInSpace (spaces, command.space, command.a1)) && (!command.hasA2 || IsInSpace (spaces, command.space, command.a2)))
    {
        inner.space    = std::string();
        m_commandSpace = fixed;
        reply          = Execute (inner);
        m_commandSpace = DebugAddress();
    }
    else if (!isKnown)
    {
        SetError (reply, CommandStatus::Error, "illegal address", std::format ("This machine doesn't have {} memory.", command.space));
    }
    else if ((command.hasA1 && !IsInSpace (spaces, command.space, command.a1)) || (command.hasA2 && !IsInSpace (spaces, command.space, command.a2)))
    {
        SetError (reply, CommandStatus::Error, "illegal address", std::format ("{} covers {}.", command.space, DescribeSpace (spaces, command.space)));
    }
    else
    {
        inner.space   = std::string();
        m_memorySpace = command.space;
        (void) m_target.TrySelectMemorySpace (command.space);
        reply = ExecuteInView (inner, reply);
        (void) m_target.TrySelectMemorySpace (std::string());
        m_memorySpace = std::string();
    }

    return reply;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::IsMemoryVerb
//
//  The commands a bank prefix applies to: they read, write or disassemble
//  memory at the addresses typed.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::IsMemoryVerb (DebugVerb verb)
{
    switch (verb)
    {
    case DebugVerb::DumpMemory:
    case DebugVerb::EnterBytes:
    case DebugVerb::EnterWords:
    case DebugVerb::PatchBytes:
    case DebugVerb::MoveMemory:
    case DebugVerb::CompareMemory:
    case DebugVerb::FillMemory:
    case DebugVerb::SearchMemory:
    case DebugVerb::SearchHex:
    case DebugVerb::LoadBinary:
    case DebugVerb::SaveBinary:
    case DebugVerb::Examine:
    case DebugVerb::Deposit:
    case DebugVerb::Verify:
    case DebugVerb::ReadFile:
    case DebugVerb::WriteFile:
    case DebugVerb::Disassemble:
    case DebugVerb::List:
        return true;

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::IsAddressVerb
//
//  The commands that store the address typed, which a bank prefix puts in
//  that bank: breakpoints, watches, bookmarks, symbols and data blocks, and
//  a symbol load's offset, which binds a debug file to the bank.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::IsAddressVerb (DebugVerb verb)
{
    switch (verb)
    {
    case DebugVerb::SetBreakpoint:
    case DebugVerb::SetConditionalBreakpoint:
    case DebugVerb::SetBreakpointAndWatchpoint:
    case DebugVerb::SetMemoryWatchpoint:
    case DebugVerb::SetReadWatchpoint:
    case DebugVerb::SetWriteWatchpoint:
    case DebugVerb::SetValueBreakpoint:
    case DebugVerb::AddWatch:
    case DebugVerb::AddBookmark:
    case DebugVerb::AddSymbol:
    case DebugVerb::LoadSymbols:
    case DebugVerb::DefineBytes:
    case DebugVerb::DefineWords:
    case DebugVerb::DefineAddress:
    case DebugVerb::DefineText:
    case DebugVerb::DefineFloat:
    case DebugVerb::RemoveData:
        return true;

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::IsRegisterVerb
//
//  The other commands that are for one processor: they read or write its
//  registers, or evaluate an expression that can have them.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::IsRegisterVerb (DebugVerb verb)
{
    switch (verb)
    {
    case DebugVerb::ShowRegisters:
    case DebugVerb::ShowRegistersForEdit:
    case DebugVerb::SetRegister:
    case DebugVerb::SetFlag:
    case DebugVerb::ClearFlag:
    case DebugVerb::SetProgramCounter:
    case DebugVerb::ShowStack:
    case DebugVerb::Calculate:
    case DebugVerb::Print:
    case DebugVerb::PrintFormatted:
        return true;

    default:
        return Is6502Verb (verb);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::IsBreakpointVerb
//
//  The breakpoint commands that a processor prefix selects the breakpoint's
//  processor in.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::IsBreakpointVerb (DebugVerb verb)
{
    switch (verb)
    {
    case DebugVerb::SetBreakpoint:
    case DebugVerb::SetConditionalBreakpoint:
    case DebugVerb::SetRegisterBreakpoint:
    case DebugVerb::SetBreakpointAndWatchpoint:
    case DebugVerb::SetMemoryWatchpoint:
    case DebugVerb::SetReadWatchpoint:
    case DebugVerb::SetWriteWatchpoint:
    case DebugVerb::SetValueBreakpoint:
    case DebugVerb::BreakOnOpcode:
    case DebugVerb::EditBreakpoint:
        return true;

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::IsSymbolVerb
//
//  The commands that a processor prefix selects the symbols of. PROJECT KEEP
//  can be for a symbol file.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::IsSymbolVerb (DebugVerb verb)
{
    switch (verb)
    {
    case DebugVerb::LoadSymbols:
    case DebugVerb::SaveSymbols:
    case DebugVerb::ClearSymbols:
    case DebugVerb::EnableSymbols:
    case DebugVerb::LookupSymbol:
    case DebugVerb::AddSymbol:
    case DebugVerb::RemoveSymbol:
    case DebugVerb::ShowSymbolInfo:
    case DebugVerb::ListSymbols:
    case DebugVerb::Project:
        return true;

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::Is6502StopVerb
//
//  The breakpoints that are always the 6502's, whose conditions use its
//  registers whichever processor is current.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::Is6502StopVerb (DebugVerb verb)
{
    switch (verb)
    {
    case DebugVerb::SetSourceBreakpoint:
    case DebugVerb::SetDiskBreakpoint:
    case DebugVerb::SetBasicLineBreakpoint:
    case DebugVerb::SetBasicVariableBreakpoint:
    case DebugVerb::BreakOnBrk:
    case DebugVerb::BreakOnInterrupt:
        return true;

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::Is6502Verb
//
//  The commands that write 6502 code, or use the 6502's stack or registers in
//  a way that the Z80 has no equal of.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::Is6502Verb (DebugVerb verb)
{
    switch (verb)
    {
    case DebugVerb::EnterAssembler:
    case DebugVerb::CallSubroutine:
    case DebugVerb::WriteNop:
    case DebugVerb::PopStack:
    case DebugVerb::PopStackWord:
    case DebugVerb::PushStack:
    case DebugVerb::EditRegisters:
        return true;

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::SetDataProcessor
//
//  The processor whose addresses a memory command's reply has.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::SetDataProcessor (Reply & reply, DebugProcessor processor)
{
    std::visit ([processor] (auto & data)
    {
        if constexpr (requires { data.processor = processor; })
        {
            data.processor = processor;
        }
    }, reply.data);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::GetProcessor
//
////////////////////////////////////////////////////////////////////////////////

DebugProcessor DebugSession::GetProcessor() const
{
    return m_target.HasZ80() ? m_lineProcessor.value_or (m_scriptProcessor.value_or (m_processor)) : DebugProcessor::M6502;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::GetProcessorPc
//
//  The current processor's PC.
//
////////////////////////////////////////////////////////////////////////////////

Word DebugSession::GetProcessorPc() const
{
    return (GetProcessor() == DebugProcessor::Z80) ? m_target.GetZ80Registers().pc : m_target.GetRegisters().pc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::UpdateProcessor
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::UpdateProcessor()
{
    if (!m_target.HasZ80())
    {
        m_processor = DebugProcessor::M6502;
    }
    else if (m_target.IsZ80Exclusive())
    {
        m_processor = m_target.GetNextProcessor();
    }

    UpdateCpmSymbols();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::SetStopProcessor
//
//  The processor a stop is for: the one with control, or when both run, the one
//  whose breakpoint it is or that made the access. A pause is for the active
//  one, and any other stop is for the current one.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::SetStopProcessor (StopEvent & stop) const
{
    const std::optional<WatchHit>  & hit          = m_parts->watchpoints.GetPendingHit();
    bool                             isWatch      = stop.reason == StopReason::Watchpoint && hit.has_value();
    bool                             isBreakpoint = stop.reason == StopReason::Breakpoint;
    bool                             isRunEnd     = stop.reason == StopReason::Step || stop.reason == StopReason::RunTo;



    if (!m_target.HasZ80())
    {
        stop.processor = DebugProcessor::M6502;
    }
    else if (m_target.IsZ80Exclusive())
    {
        stop.processor = m_target.GetNextProcessor();
    }
    else if (stop.reason == StopReason::Pause)
    {
        stop.processor = m_target.GetActiveProcessor();
    }
    else if (!isBreakpoint && !isRunEnd)
    {
        stop.processor = isWatch ? hit->processor : m_processor;
    }

    if (stop.processor == DebugProcessor::Z80)
    {
        stop.z80 = m_target.GetZ80Registers();
        stop.pc  = stop.z80->pc;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::SetLineProcessor
//
////////////////////////////////////////////////////////////////////////////////

std::optional<DebugProcessor> DebugSession::SetLineProcessor (std::optional<DebugProcessor> processor)
{
    return std::exchange (m_lineProcessor, processor);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::FindSpaceProcessor
//
//  Every bank but the Z80's is addressed as the 6502 addresses it.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<DebugProcessor> DebugSession::FindSpaceProcessor (const std::string & space)
{
    if (space.empty())
    {
        return std::nullopt;
    }

    return (space == DebugMemorySpace::kpszZ80) ? DebugProcessor::Z80 : DebugProcessor::M6502;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::ExecuteProcessor
//
//  CPU alone returns the current processor, and CPU 6502 and CPU Z80 change it.
//
////////////////////////////////////////////////////////////////////////////////

void DebugSession::ExecuteProcessor (const DebugCommand & command, Reply & reply)
{
    bool  isZ80 = command.text == "Z80";



    if (isZ80 && !m_target.HasZ80())
    {
        SetError (reply, CommandStatus::Error, "no Z80", "This machine doesn't have a Z80 card.");
        return;
    }

    if (command.verb == DebugVerb::SetProcessor)
    {
        m_processor     = isZ80 ? DebugProcessor::Z80 : DebugProcessor::M6502;
        m_lineProcessor = m_processor;

        if (m_scriptProcessor.has_value())
        {
            m_scriptProcessor = m_processor;
        }
    }

    switch (GetCurrentCpuKind())
    {
    case DebugCpuKind::Z80:     reply.data = ProcessorData { "Z80" };   break;
    case DebugCpuKind::M65C02:  reply.data = ProcessorData { "65C02" }; break;
    default:                    reply.data = ProcessorData { "6502" };  break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::IsInSpace
//
////////////////////////////////////////////////////////////////////////////////

bool DebugSession::IsInSpace (const std::vector<DebugMemorySpace> & spaces, const std::string & word, Word address)
{
    return std::ranges::any_of (spaces, [&] (const DebugMemorySpace & space) { return space.word == word && address >= space.first && address <= space.last; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession::DescribeSpace
//
//  The space's ranges, as "$0000-$BFFF" or "$0000-$1FFF and $A000-$FFFF".
//
////////////////////////////////////////////////////////////////////////////////

std::string DebugSession::DescribeSpace (const std::vector<DebugMemorySpace> & spaces, const std::string & word)
{
    std::string  text;



    for (const DebugMemorySpace & space : spaces)
    {
        if (space.word == word)
        {
            text += std::format ("{}${:04X}-${:04X}", text.empty() ? "" : " and ", space.first, space.last);
        }
    }

    return text;
}
