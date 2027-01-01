#pragma once

#include "Cpu.h"
#include "Debugger/Basic/BasicStopMonitor.h"
#include "Debugger/BreakpointTable.h"
#include "Debugger/CallRecordKeeper.h"
#include "Debugger/CallStack.h"
#include "Debugger/CountedStepRunner.h"
#include "Debugger/DataBlockTable.h"
#include "Debugger/DebugHook.h"
#include "Debugger/DebugHostFiles.h"
#include "Debugger/DebugLineInterpreter.h"
#include "Debugger/DebugProgramFiles.h"
#include "Debugger/DebugSessionView.h"
#include "Debugger/DebugStopMonitor.h"
#include "Debugger/DiskBreakpointMonitor.h"
#include "Debugger/IDebugExpressionContext.h"
#include "Debugger/IDebugTarget.h"
#include "Debugger/IRunObserver.h"
#include "Debugger/LineTable.h"
#include "Debugger/MonitorRun.h"
#include "Debugger/MonitorState.h"
#include "Debugger/Pascal/PascalDebugger.h"
#include "Debugger/ProcessorContext.h"
#include "Debugger/ProjectItemLevels.h"
#include "Debugger/StepFilter.h"
#include "Debugger/SymbolTable.h"
#include "Debugger/WatchTable.h"
#include "Debugger/WatchpointTable.h"
#include "Debugger/Reverse/ReverseCommand.h"

class HostAccessGuard;
class IDebugCommandHandler;
class IDebugNotificationSink;
class IFileSystem;
class IInstructionObserver;
class IIoEventSource;
class IMachineControl;
class ITapeControl;
class TraceFindProgress;
class TraceSaveProgress;
struct DebugSessionView;
enum class HostAccess;





////////////////////////////////////////////////////////////////////////////////
//
//  RunState
//
////////////////////////////////////////////////////////////////////////////////

enum class RunState
{
    FreeRunning,
    Paused,
    DebugRun,
    Stepping,
};

// LOG: which notifications batch mode and the channel print. Error is
// stops only; Info adds resumed, reset, machine and mode changes; All adds
// every reply's text.
enum class LogLevel
{
    Error,
    Info,
    All,
};

// SAVESTATE and LOADSTATE: which way a state file goes.
enum class StateFileRequest
{
    Save,
    Load,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DebugSession
//
//  The debugger's attachment to one machine. It executes commands against
//  the target, owns the breakpoint, watchpoint and watch tables, and tracks
//  whether the machine is running freely, paused, or in a run the debugger
//  started.
//
//  The session is also the target's stop-conditions hook, its run observer,
//  and the context expressions are evaluated in. Its parts are components:
//  DebugLineInterpreter parses and runs command lines, DebugStopMonitor
//  tests the stop conditions and reports a stop's cause, CallRecordKeeper
//  has the call-stack record, DebugProgramFiles the loaded debug and symbol
//  files, and DebugHostFiles the paths to host files.
//
////////////////////////////////////////////////////////////////////////////////

class DebugSession : public DebugHook,
                     public IRunObserver,
                     public IDebugExpressionContext,
                     private ICountedStepOwner
{
public:
    DebugSession (IDebugTarget & target, IDebugNotificationSink & sink, RunState initialState);
    ~DebugSession() override;

    DebugSession             (const DebugSession &) = delete;
    DebugSession & operator= (const DebugSession &) = delete;

    Reply  Execute               (const DebugCommand & command);
    void   AddHandler            (IDebugCommandHandler * handler);

    // One line in the session's mode, parsed and executed; the reply echoes
    // the line. FormatReply renders a reply's text in the session's mode.
    Reply  ExecuteLine           (const std::string & line) { return ExecuteLine (line, m_mode); }

    // The same, in a mode the caller chose for this one line. The session's
    // own mode is left as it was, so a channel request naming a mode does not
    // switch the mode every other client is using.
    Reply  ExecuteLine           (const std::string & line, CommandMode mode) { FollowEmulationMode(); return m_parts->interpreter.ExecuteLine (line, mode); }

    //  A command that changes registers or memory, refused while the machine runs.
    static bool  IsMachineWrite  (DebugVerb verb);

    //  A step forward, refused while the machine runs.
    static bool  IsStepVerb  (DebugVerb verb);
    void         FormatReply (Reply & reply) const;
    void         FormatReply (Reply & reply, CommandMode mode) const;

    // A reply's text in a given output format, whatever the session's is.
    static void  RenderReply     (Reply & reply, OutputFormat format);

    // Sets the cycle budget later runs get, as `BUDGET` does; empty for none.
    void   SetBudget             (std::optional<uint64_t> budget) { m_budget = budget; }

    // Called by command handlers after they change a table.
    void  OnStopConditionsChanged ();
    void  ClearAllBreakpoints     ();

    // Machine events the host reports.
    void   OnMachineChanged      (const std::string & machineName, bool isPaused = true, bool isKeepingStops = false);
    void   OnReset               (bool isPowerCycle);

    //  Takes each RWTS and driver breakpoint's routine from its vector again,
    //  for a machine whose memory changed other than by the CPU: a move
    //  through history or a keyframe loaded under it.
    void   ResolveDiskCalls      ();

    //  The routine an RWTS or driver breakpoint stops at, from its vector.
    std::optional<Word>  TryResolveDiskCall (const Breakpoint & entry, int slot) const;

    //  Takes the values the Applesoft variable breakpoints compare against
    //  from memory as it is now, for a machine that moved through history.
    void   TakeBasicValues       () { m_parts->basicMonitor.TakeValues (*this); }

    PascalDebugger           & GetPascal      ()       { return m_parts->pascalDebugger; }

    //  What the Pascal panes list, null while the machine runs or with no
    //  Pascal interpreter; and whether one was in memory at the last stop.
    std::shared_ptr<const PascalView>  GetPascalView ();
    bool                               HasPascal     ();
    bool                               IsPascalStep  () const;

    //  The Pascal frame a watch is read in: the one the Call stack pane
    //  selected, in the session that builds the panes.
    size_t                             GetPascalFrame () const       { return m_pascalFrame; }
    void                               SetPascalFrame (size_t frame) { m_pascalFrame = frame; }

    //  The Pascal listings that were loaded, whether or not Pascal is running.
    std::shared_ptr<const PascalSourceList>  GetPascalSources () const;
    std::string                              GetPascalNotice  () const;

    void   OnUserPaused          ();
    void   OnUserResumed         ();

    // Detach takes the CPU hook off the machine, so it runs untouched, and
    // keeps every table; attaching again puts the hook back for them.
    void   SetAttached           (bool isAttached);
    bool   IsAttached            () const { return m_isAttached; }

    //  The current processor: the one a command, a register, and an address
    //  with no prefix are for. It is always the 6502 on a machine with no
    //  Z80. At a stop it becomes the one that has control, when only one of
    //  the two runs at a time. When both run, only the CPU command changes it.
    //  During a line with a Z80: or an Apple bank prefix, it is the prefix's.
    DebugProcessor  GetProcessor      () const;
    void            SetProcessor      (DebugProcessor processor) { m_processor = processor; }

    //  The processor that a script's or a project's commands are for when they
    //  have no prefix, whichever is current. Returns the one before.
    std::optional<DebugProcessor>  SetScriptProcessor (std::optional<DebugProcessor> processor) { return std::exchange (m_scriptProcessor, processor); }
    void                           UpdateProcessor    ();
    Word                           GetProcessorPc     () const;
    DebugCpuKind                   GetCurrentCpuKind  () const { return GetProcessor() == DebugProcessor::Z80 ? DebugCpuKind::Z80 : m_target.GetCpuKind(); }

    //  The processor for one line, from its prefix, or empty for the current
    //  one. Returns what it was, for the caller to put back after the line.
    std::optional<DebugProcessor>         SetLineProcessor   (std::optional<DebugProcessor> processor);
    static std::optional<DebugProcessor>  FindSpaceProcessor (const std::string & space);

    // What each mode prints before a command line: `>`, the Monitor's `*`,
    // and WinDbg's `0:000>`.
    static const char *     GetPrompt      (CommandMode mode);

    RunState                GetRunState    () const { return m_state; }
    CommandMode             GetMode        () const { return m_mode; }

    // The mode of the line being run, which a pipe request sets for itself;
    // the session's mode outside a line.
    CommandMode                GetLineMode     () const { return m_parts->interpreter.GetLineMode().value_or (m_mode); }
    char                       GetSeparator    () const;
    OutputFormat               GetOutputFormat () const { return m_outputFormat; }
    void                       SetOutputFormat (OutputFormat format) { m_outputFormat = format; }
    std::optional<uint64_t>    GetBudget       () const { return m_budget; }
    LogLevel                   GetLogLevel     () const { return m_logLevel; }
    void                       SetLogLevel     (LogLevel level) { m_logLevel = level; }
    IDebugTarget             & GetTarget       ()       { return m_target; }
    BreakpointTable          & GetBreakpoints  ()       { return m_parts->breakpoints; }
    WatchpointTable          & GetWatchpoints  ()       { return m_parts->watchpoints; }
    WatchTable               & GetWatches      ()       { return m_parts->watches; }
    WatchTable               & GetZeroPage     ()       { return m_parts->zeroPage; }
    WatchTable               & GetBookmarks    ()       { return m_parts->bookmarks; }
    DataBlockTable           & GetDataBlocks   ()       { return m_parts->dataBlocks; }

    //  The blocks the debug file's data directives laid down. They are data
    //  while the file matches memory and no data directive covers them; after
    //  X over one, its bytes are disassembled as code until the file loads
    //  again.
    bool                 TryFindData      (Word address, DataBlockEntry & block, DataOrigin & origin) const;
    void                 RemoveData       (const DebugAddress & first, Word last);
    //  Each processor's symbols are for its addresses. With no argument, the
    //  current processor's.
    SymbolTable        & GetSymbols       ()       { return GetSymbols (GetProcessor()); }
    const SymbolTable  & GetSymbols       () const { return GetSymbols (GetProcessor()); }
    SymbolTable        & GetSymbols       (DebugProcessor processor)       { return processor == DebugProcessor::Z80 ? m_parts->symbolsZ80 : m_parts->symbols; }
    const SymbolTable  & GetSymbols       (DebugProcessor processor) const { return processor == DebugProcessor::Z80 ? m_parts->symbolsZ80 : m_parts->symbols; }

    //  The session's parts: the program's debug files and symbol loads, the
    //  call-stack record, the host file rules for paths typed to commands,
    //  the command line interpreter, and the stop monitor.
    DebugProgramFiles        & GetFiles       ()       { return m_parts->files; }
    const DebugProgramFiles  & GetFiles       () const { return m_parts->files; }
    //  The Z80's have only its symbol files, because a debug file is for a
    //  6502 program.
    DebugProgramFiles        & GetFiles       (DebugProcessor processor)       { return processor == DebugProcessor::Z80 ? m_parts->filesZ80 : m_parts->files; }
    const DebugProgramFiles  & GetFiles       (DebugProcessor processor) const { return processor == DebugProcessor::Z80 ? m_parts->filesZ80 : m_parts->files; }
    CallRecordKeeper         & GetCallRecords ()       { return m_parts->callRecords; }
    const CallRecordKeeper   & GetCallRecords () const { return m_parts->callRecords; }
    DebugHostFiles           & GetHostFiles   ()       { return m_parts->hostFiles; }
    const DebugHostFiles     & GetHostFiles   () const { return m_parts->hostFiles; }
    DebugLineInterpreter     & GetInterpreter ()       { return m_parts->interpreter; }
    const DebugStopMonitor   & GetStops       () const { return m_parts->stops; }

    // Whether the program in memory is the one each loaded file was made for
    // (ProgramCheck), checked at each stop and when a check is set while
    // the machine is paused. While the debug file's doesn't match, the session
    // has no source lines, and while a file's doesn't match, its table is
    // hidden. A debug file's check is set after it loads; a table's after a
    // symbol file without lines loads into it.
    void                  SetDebugFileCheck (std::vector<ProgramCheck::Entry> entries);
    void                  SetLabelCheck     (SymbolTableId table);

    // The messages logging breakpoints and watchpoints wrote at their hits
    // since the last call, in that order. The debugger window and the batch
    // runner print them.
    std::vector<std::string>                  TakeHitLogs       ();

    // The last count messages, oldest first, of the last kRecentHitLogs
    // written: the ones taken and the ones not taken yet. BPLOGS lists them,
    // for a client that doesn't receive them as they are written.
    static constexpr size_t                   kRecentHitLogs    = 1000;
    std::vector<std::string>                  GetRecentHitLogs  (size_t count) const;

    //  The cycle count RCC last reset the trip count at: CYCLES PART and the
    //  Registers pane's Trip row count from it.
    uint64_t              GetCycleMarker  () const        { return m_cycleMarker; }

    //  The id the next breakpoint or watchpoint takes; the two share ids.
    int                   GetNextId       () const        { return m_parts->nextId; }
    void                  SetNextId       (int nextId)    { m_parts->nextId = nextId; }
    void                  SetCycleMarker  (uint64_t cycle) { m_cycleMarker = cycle; }
    uint64_t              GetTripCycles   (uint64_t total) const { return (total >= m_cycleMarker) ? total - m_cycleMarker : total; }

    // The routines a step into runs as a step over, in every dialect.
    const StepFilter    & GetStepFilter  () const { return m_parts->stepFilter; }
    StepFilter          & GetStepFilter  ()       { return m_parts->stepFilter; }

    // The debug project level each new item goes to.
    ProjectItemLevels        & GetLevels ()       { return m_parts->levels; }
    const ProjectItemLevels  & GetLevels () const { return m_parts->levels; }

    //  Each symbol or debug file loaded, with the table and the offset, for
    //  a debug project to load again (DebugProgramFiles::SymbolLoad).
    using SymbolLoad = DebugProgramFiles::SymbolLoad;


    //  Each symbol the user added, for a debug project to add again after
    //  its symbol files load (DebugProgramFiles::AddedSymbol).
    using AddedSymbol = DebugProgramFiles::AddedSymbol;


    // CALLS and the call-stack pane: the chain to PC by the chosen mechanism,
    // each frame's target named from the symbol tables.
    CallStackData         GetCallStack     ();

    // What the debugger's panes read, copied for a second session that builds
    // them on another thread, and that copy installed into the second session.
    void                  TakeView         (DebugSessionView & out);
    void                  InstallView      (const DebugSessionView & view);

    // The shipped tables for the target's machine into Main, Basic, Dos33
    // and ProDos; the constructor and a machine switch do this.
    void   LoadRomSymbols        ();
    void   LoadBuiltInTable      (SymbolTableId table);

    //  An Apple ///'s symbols are an Apple II's while it is in Apple II
    //  emulation. Its program, a reset, a loaded state or a seek in history
    //  changes the mode, so it is checked at each stop, command and view.
    void   FollowEmulationMode   ();
    void   ReloadBuiltInTable    (SymbolTableId table);
    // Fills the Z80's Main with CP/M's symbols, when CP/M has moved or gone.
    void   UpdateCpmSymbols      ();

    // The video and sound logs VIDEOLOG and SOUNDLOG list; only the debugger
    // window's shell and a batch run have them, and without them both
    // commands are not available.
    void                  SetIoEventSource     (IIoEventSource * source)          { m_ioEventSource = source; }
    IIoEventSource      * GetIoEventSource     () const                           { return m_ioEventSource; }

    // The cassette deck's keys in the emulator (ITapeControl); null in a batch
    // run, where TAPE calls the deck directly.
    void                  SetTapeControl       (ITapeControl * control)           { m_tapeControl = control; }
    ITapeControl        * GetTapeControl       () const                           { return m_tapeControl; }

    // RESET, PASTE, the disk commands, SCREEN, SCREENSHOT and EXIT in the
    // emulator (IMachineControl); null in a batch run, where they are not
    // available.
    void                  SetMachineControl    (IMachineControl * control)        { m_machineControl = control; }
    IMachineControl     * GetMachineControl    () const                           { return m_machineControl; }

    // The last S or SH results, reachable as @1, @2 and so on, and the
    // processor whose addresses they are.
    DebugProcessor                     GetSearchProcessor () const { return m_searchProcessor; }
    const std::vector<Word>          & GetSearchResults   () const  { return m_searchResults; }
    const std::vector<MemoryRegion>  & GetSearchRegions   () const  { return m_searchRegions; }
    void                               SetSearchResults (std::vector<Word> results, std::vector<MemoryRegion> regions = {})
                                                                  { m_searchResults = std::move (results); m_searchRegions = std::move (regions); m_searchProcessor = GetProcessor(); m_searchSerial++; }
    uint64_t                           GetSearchSerial  () const  { return m_searchSerial; }

    //  The last MC's differences, numbered as the searches are, for a Memory
    //  pane's comparison.
    const std::vector<CompareDifference>  & GetCompareResults () const              { return m_compareResults; }
    void                                    SetCompareResults (std::vector<CompareDifference> differences) { m_compareResults = std::move (differences); m_compareSerial++; }
    uint64_t                                GetCompareSerial  () const                           { return m_compareSerial; }

    //  Why the machine last stopped, and at which breakpoint, if one.
    StopReason          GetLastStopReason     () const { return m_lastStopReason; }
    std::optional<int>  GetLastStopBreakpoint () const { return m_lastStopBreakpoint; }
    const std::string & GetLastStopText       () const { return m_lastStopText; }

    //  The cycle on history's clock the last run, or the one under way,
    //  began at; 0 before any.
    uint64_t            GetLastRunStart       () const { return m_runStartCycle; }

    //  The local time the last run began at.
    const SYSTEMTIME  & GetLastRunStartTime   () const { return m_runStartTime; }

    //  The cycles HISTORY MARK START and END set, which HISTORY SAVE MARKS
    //  spans; either is absent until set.
    struct TraceMarks
    {
        std::optional<uint64_t>  start;
        std::optional<uint64_t>  end;
    };

    TraceMarks        & GetTraceMarks       ()       { return m_traceMarks; }
    const TraceMarks  & GetTraceMarks       () const { return m_traceMarks; }

    //  A line about how the last run was made, such as a step out with no
    //  call on record to return from, empty when there is nothing to report.
    //  The next run clears it.
    const std::string &  GetRunNotice         () const { return m_runNotice; }
    void                 ClearRunNotice       ()       { m_runNotice.clear(); }


    void   SetInstructionObserver (IInstructionObserver * observer) { m_instructionObserver = observer; }

    // RUN, LOAD and STARTUP run each script line through the runner when one
    // is set, in the mode the script's command gives, so the debugger window
    // runs them as it runs a typed line. The runner's replies come back
    // formatted.
    using ScriptLineRunner = std::function<Reply (const std::string &, CommandMode)>;

    void                       SetScriptLineRunner (ScriptLineRunner runner)       { m_parts->scriptLineRunner = std::move (runner); }
    const ScriptLineRunner   & GetScriptLineRunner () const                        { return m_parts->scriptLineRunner; }

    // HISTORY FIND reports how far it is and checks for a cancel through the
    // progress when one is set, as the window's console sets it, and runs with
    // no time limit unless LIMIT is given. Without one, as for MCP, it stops at
    // its time limit.
    void                       SetFindProgress     (TraceFindProgress * progress)      { m_findProgress = progress; }
    TraceFindProgress        * GetFindProgress     () const                            { return m_findProgress; }
    void                       SetSaveProgress     (TraceSaveProgress * progress)      { m_saveProgress = progress; }
    TraceSaveProgress        * GetSaveProgress     () const                            { return m_saveProgress; }

    // The rest of a script whose line started a run that goes on after the
    // line returns, as G does in the window: the host runs it once the
    // machine stops. TakePendingScript returns false with no script waiting.
    //
    // `owner` is the script owner in force when the script was set aside: 0
    // for a script the window ran, else the number of the channel client's
    // line, and the rest runs under that client's file access policy.
    struct PendingScript
    {
        std::string                 content;
        std::optional<CommandMode>  mode;
        uint64_t                    owner = 0;
    };

    //
    // More than one can wait: a script run by another script sets its rest
    // aside first, and the outer script's rest runs after it.
    void      SetPendingScript      (PendingScript script);
    void      SetScriptOwner        (uint64_t owner)                { m_scriptOwner = owner; }
    bool      IsClientLine          () const                        { return m_scriptOwner != 0; }
    uint64_t  GetPendingScriptOwner () const                        { return m_pendingScripts.empty() ? 0 : m_pendingScripts.front().owner; }
    bool      IsScriptPendingFor    (uint64_t owner) const;
    bool      TakePendingScript     (PendingScript & outScript);
    bool      HasPendingScript      () const                        { return !m_pendingScripts.empty(); }

    // A state file load the host took has not run yet. A script waits on it
    // as it waits on a run, so its next lines run in the loaded machine.
    void      SetStateLoadPending   (bool isPending)                { m_isStateLoadPending = isPending; }
    bool      IsStateLoadPending    () const                        { return m_isStateLoadPending; }

    // Whether a script's next line waits: for a run to stop, a move through
    // history to land, or a state file to load.
    bool      IsScriptHeld          () const                        { return GetRunState() != RunState::Paused || m_isReversePending || m_isStateLoadPending; }

    // Reverse execution, where the host records the machine's history: the
    // requester carries a reverse command to the machine and returns whether
    // it was taken. Empty where nothing is recorded.
    using ReverseRequester = std::function<bool (ReverseCommand, uint64_t)>;

    void                       SetReverseRequester (ReverseRequester requester)    { m_parts->reverseRequester = std::move (requester); }
    const ReverseRequester   & GetReverseRequester () const                        { return m_parts->reverseRequester; }

    // A reverse command the requester took has not run yet. The machine is
    // paused all the while, so a script waits on this as it waits on a run.
    void                       SetReversePending   (bool isPending);

    //  The processor a reverse command is for: the one of the line that ran it,
    //  or the current one for a command that didn't come from a line. Taking it
    //  resets it, because the command runs after its line ends.
    void                       SetReverseProcessor  (DebugProcessor processor)      { m_reverseProcessor = processor; }
    DebugProcessor             TakeReverseProcessor ()                              { return std::exchange (m_reverseProcessor, std::nullopt).value_or (GetProcessor()); }

    //  The addresses executed branches, jumps and calls go to, sorted, as
    //  the debugger window last found them. A listing starts a row at each.
    void                       SetBranchTargets    (std::vector<Word> targets)     { m_branchTargets = std::move (targets); }
    bool                       IsBranchTarget      (Word address) const            { return std::ranges::binary_search (m_branchTargets, address); }

    // SAVESTATE and LOADSTATE: the host saves the whole machine to a state
    // file, or replaces it with one, as File > Save state and Load state do,
    // and returns whether it took the request. Empty where there is no host.
    //  Returns false for a request that isn't started, with the reason in the
    //  last argument, or nothing in it when there is no machine.
    using StateFileRequester = std::function<bool (StateFileRequest, const std::wstring &, std::string &)>;

    void                       SetStateFileRequester (StateFileRequester requester) { m_parts->stateFileRequester = std::move (requester); }
    const StateFileRequester & GetStateFileRequester () const                       { return m_parts->stateFileRequester; }

    // PROJECT: the host's debug projects, given the words after PROJECT and
    // the reply to fill. Empty where there is no host, and PROJECT is then
    // not available.
    using ProjectRequester = std::function<void (const std::string &, Reply &)>;

    void                       SetProjectRequester   (ProjectRequester requester)   { m_parts->projectRequester = std::move (requester); }

    // Behind live, an edit of registers or memory discards recorded history,
    // so the guard is asked first with the line the edit came from, and the
    // edit is made only when it returns true. Empty where nothing is recorded.
    using HistoryGuard = std::function<bool (const DebugCommand &)>;

    void                       SetHistoryGuard     (HistoryGuard guard)            { m_parts->historyGuard = std::move (guard); }
    // BPV: stop when the video scanline enters the range, once.
    void   SetVideoBreak         (uint32_t first, uint32_t last) { m_parts->stops.GetBeamBreaks().SetVideoBreak (first, last); UpdateHookInstalled(); }
    void   ClearVideoBreak       ()       { m_parts->stops.GetBeamBreaks().ClearVideoBreak(); UpdateHookInstalled(); }

    // BPBEAM and FRAME: stop when the beam reaches a place in the frame,
    // given as the cycle within it, after passing it `passes - 1` times.
    // A break for one run goes at the run's stop, whatever stopped it.
    void   SetBeamBreak          (uint32_t cycleInFrame, uint32_t passes = 1, bool isForOneRun = false) { m_parts->stops.GetBeamBreaks().SetBeamBreak (cycleInFrame, passes, isForOneRun); UpdateHookInstalled(); }
    void   ClearBeamBreak        (bool isForOneRun = false) { m_parts->stops.GetBeamBreaks().ClearBeamBreak (isForOneRun); UpdateHookInstalled(); }

    // BRKUNINIT: stop after a read of RAM nothing has written since power-on,
    // reported as a watchpoint hit is, with the address and the instruction.
    void   SetUnwrittenBreak     (bool isOn) { m_parts->stops.SetUnwrittenBreak (isOn); UpdateHookInstalled(); }

    // BRKUNSTABLE: stop before an unstable undocumented opcode of the 6502.
    void   SetUnstableBreak      (bool isOn) { m_parts->stops.SetUnstableBreak (isOn); UpdateHookInstalled(); }

    // DebugHook: the stop conditions consulted before each instruction.
    // None is pending while the debugger is detached, which a run's stop
    // conditions must not pause the machine for.
    bool   ShouldStopBefore         (Word pc) override { return m_parts->stops.ShouldStopBefore (pc); }
    bool   HasPendingStop           () const override  { return m_isAttached && m_parts->stops.HasPendingStop(); }
    void   OnInstruction            (Word pc) override;
    void   OnInterrupt              (Word pc) override;
    bool   ShouldStopAtRunStart     (Word pc) override { return m_parts->stops.ShouldStopAtRunStart (pc); }
    bool   ShouldStopBeforeZ80      (Word pc) override { return m_parts->stops.ShouldStopBeforeZ80 (pc); }
    void   OnZ80Instruction         (Word pc) override { m_parts->stops.OnZ80Instruction (pc); }
    bool   ShouldStopAtZ80RunStart  (Word pc) override { return m_parts->stops.ShouldStopAtZ80RunStart (pc); }
    bool   ShouldStopAfterInterrupt (Word pc) override { return m_parts->stops.ShouldStopAfterInterrupt (pc); }

    //  An address a command typed, in the Apple /// space its bank prefix
    //  selects, or in the current view without one.
    DebugAddress  MakeCommandAddress (Word address) const { return DebugAddress::MakeInSpace (m_commandSpace, address); }

    //  The word of the bank the running memory command's prefix selects, or
    //  empty for the current view.
    const std::string & GetMemorySpace () const { return m_memorySpace; }

    //  Whether a bank prefix works on the command.
    static bool   CanTakeSpace       (DebugVerb verb) { return IsMemoryVerb (verb) || IsAddressVerb (verb); }

    // IRunObserver
    void  OnStopped      (const StopEvent & stop) override;
    void  OnFreeRunSlice () override;

    // IDebugExpressionContext
    bool                             TryGetRegister    (const std::string & name, Word & value) const override;
    bool                             TryPeek           (Word address, Byte & value) const override;
    bool                             TryPeekBank       (Byte bank, Word address, Byte & value) const override;
    bool                             TryPeekIo         (Word address, Byte & value) const override;
    bool                             IsApple2Emulation () const override { return m_target.IsApple2Emulation(); }
    bool                             TryResolveSymbol  (const std::string & name, Word & address) const override;
    NumberSyntax                     GetNumberSyntax   () const override;
    uint64_t                         GetSymbolRevision (const std::string & name) const override;
    const IDebugExpressionContext  & GetContext        (DebugProcessor processor) const override { return processor == DebugProcessor::Z80 ? m_parts->contextZ80 : m_parts->context6502; }
    bool                             IsCExpression     (const std::string & text) const override;
    HRESULT                          EvaluateC         (const std::string & text, int32_t & value, std::string & error) const override;
    bool                             IsZ80             () const override { return GetProcessor() == DebugProcessor::Z80; }

    //  The same for a processor that may not be the current one.
    bool          TryGetRegister    (DebugProcessor processor, const std::string & name, Word & value) const;
    bool          TryPeek           (DebugProcessor processor, Word address, Byte & value) const;
    bool          TryPeekIo         (DebugProcessor processor, Word address, Byte & value) const;
    bool          TryResolveSymbol  (DebugProcessor processor, const std::string & name, Word & address) const;
    uint64_t      GetSymbolRevision (DebugProcessor processor, const std::string & name) const;

    //  For a breakpoint that isn't Pascal's. A register or a symbol is
    //  never the Pascal variable with the same identifier.
    bool          IsPascalExpression (const std::string & text) const override;
    HRESULT       TestPascal         (const std::string & text, bool & isTrue, std::string & error) const override;

private:
    Reply    ExecuteForProcessor     (const DebugCommand & command, Reply & reply);
    Reply    ExecuteInView           (const DebugCommand & command, Reply & reply);
    void     ExecuteProcessor        (const DebugCommand & command, Reply & reply);
    bool     TryExecuteEngineCommand (const DebugCommand & command, Reply & reply);
    Reply    ExecuteInSpace          (const DebugCommand & command, Reply & reply);

    static bool         IsMemoryVerb     (DebugVerb verb);
    static bool         IsAddressVerb    (DebugVerb verb);
    static bool         IsRegisterVerb   (DebugVerb verb);
    static bool         IsBreakpointVerb (DebugVerb verb);
    static bool         IsSymbolVerb     (DebugVerb verb);
    static bool         Is6502StopVerb   (DebugVerb verb);
    void                SetStopProcessor (StopEvent & stop) const;
    static bool         Is6502Verb       (DebugVerb verb);
    static void         SetDataProcessor (Reply & reply, DebugProcessor processor);
    static bool         IsInSpace        (const std::vector<DebugMemorySpace> & spaces, const std::string & word, Word address);
    static std::string  DescribeSpace    (const std::vector<DebugMemorySpace> & spaces, const std::string & word);

    void     ExecuteRun              (const DebugCommand & command, Reply & reply);
    bool     TryPrepareRun           (const DebugCommand & command, RunRequest & request, bool & outIsStep, Reply & reply);
    void     SetRunStart             (const DebugCommand & command, const RunRequest & request, bool isStep, MonitorRun::Pushed & outReturn);
    void     SetProcessorPc          (Word pc);
    void     FillRunRequest          (const DebugCommand & command, bool isStep, RunRequest & request, Reply & reply);
    void     ExecuteStepFilter       (const DebugCommand & command, Reply & reply);
    void     ExecuteBasicStep        (const DebugCommand & command, Reply & reply);
    bool     TryBeginPascalStep      (const DebugCommand & command, DebugCommand & outRun);
    void     NoteLastStop            (const StopEvent & stop);
    void     AttachSymbol            (StopEvent & stop) const;
    void     UpdateHookInstalled     ();
    void     RefreshHookFilter       ();
    bool     IsProfiling             () const;
    bool     IsInDebuggerRun         () const { return m_state == RunState::DebugRun || m_state == RunState::Stepping; }
    void     PauseForNextStep        () override;
    bool     StartStep               (const DebugCommand & step) override;
    void     DeliverStop             (const StopEvent & stop) override;

    static bool         TryGetRunKind          (DebugVerb verb, RunKind & kind);
    static bool         TryGetFlagMask         (const std::string & name, Byte & mask);
    static void         SetError               (Reply & reply, CommandStatus status, const std::string & label, const std::string & detail);

    //  The session's tables, monitors and runners, on the heap so a session
    //  built as a local stays small (C6262).
    struct Parts
    {
        IDebugTarget             & target;
        DebugSession             & session;
        DebugHostFiles             hostFiles;
        int                        nextId             = 0;
        BreakpointTable            breakpoints        { nextId };
        WatchpointTable            watchpoints        { nextId };
        DiskBreakpointMonitor      diskMonitor        { breakpoints, target };
        BasicStopMonitor           basicMonitor       { breakpoints };
        PascalDebugger             pascalDebugger     { target, breakpoints };
        ProcessorContext           context6502        { session, DebugProcessor::M6502 };
        ProcessorContext           contextZ80         { session, DebugProcessor::Z80 };
        DebugStopMonitor           stops              { target, context6502, contextZ80, breakpoints, watchpoints, diskMonitor, basicMonitor, pascalDebugger };
        WatchTable                 watches;
        WatchTable                 zeroPage;
        WatchTable                 bookmarks;
        DataBlockTable             dataBlocks;
        SymbolTable                symbols;
        DebugProgramFiles          files              { target, symbols };
        SymbolTable                symbolsZ80         { SymbolTable::Order::MainLast };
        DebugProgramFiles          filesZ80           { target, symbolsZ80, DebugProcessor::Z80 };
        std::deque<std::string>    recentHitLogs;
        StepFilter                 stepFilter;
        ProjectItemLevels          levels;
        CallRecordKeeper           callRecords        { target, watchpoints };
        DebugHookFilter            hookFilter;
        DebugLineInterpreter       interpreter        { session };
        ScriptLineRunner           scriptLineRunner;
        ReverseRequester           reverseRequester;
        StateFileRequester         stateFileRequester;
        ProjectRequester           projectRequester;
        HistoryGuard               historyGuard;
        CountedStepRunner          countedSteps       { session };

        Parts (IDebugTarget & debugTarget, DebugSession & owner) : target (debugTarget), session (owner) {}
    };

    IDebugTarget                        & m_target;
    IDebugNotificationSink              & m_sink;
    std::unique_ptr<Parts>                m_parts;
    std::vector<IDebugCommandHandler *>   m_handlers;
    IInstructionObserver                * m_instructionObserver = nullptr;
    IIoEventSource                      * m_ioEventSource       = nullptr;
    std::optional<Word>                   m_cpmBios;                         // the BIOS jump table in the Z80's symbols
    bool                                  m_hasCpmSymbols       = false;
    ITapeControl                        * m_tapeControl         = nullptr;
    IMachineControl                     * m_machineControl      = nullptr;
    DebugAddress                          m_commandSpace;
    std::string                           m_memorySpace;

    uint64_t                        m_cycleMarker     = 0;
    std::vector<Word>               m_searchResults;
    std::vector<MemoryRegion>       m_searchRegions;
    DebugProcessor                  m_searchProcessor = DebugProcessor::M6502;
    uint64_t                        m_searchSerial    = 0;
    std::vector<CompareDifference>  m_compareResults;
    uint64_t                        m_compareSerial   = 0;

    RunState                              m_state         = RunState::Paused;
    DebugProcessor                        m_processor     = DebugProcessor::M6502;
    std::optional<DebugProcessor>         m_lineProcessor;
    std::optional<DebugProcessor>         m_scriptProcessor;
    DebugProcessor                        m_stepProcessor = DebugProcessor::M6502;    // of the last run, for the rest of a counted step
    CommandMode                           m_mode          = CommandMode::AppleWin;
    OutputFormat                          m_outputFormat  = OutputFormat::AppleWin;
    LogLevel                              m_logLevel      = LogLevel::Info;
    std::optional<uint64_t>               m_budget;
    bool                                  m_hookInstalled = false;
    bool                                  m_isAttached    = true;

    //  The mode the Main table's symbols are for.
    bool                                  m_isApple2Emulation = false;

    //  Why the machine last stopped.
    StopReason                            m_lastStopReason    = StopReason::Pause;
    std::optional<int>                    m_lastStopBreakpoint;
    std::string                           m_lastStopText;      // the last stop's reason, as the console reports it
    uint64_t                              m_runStartCycle     = 0;
    SYSTEMTIME                            m_runStartTime      = {};
    TraceMarks                            m_traceMarks;

    std::vector<PendingScript>     m_pendingScripts;
    size_t                         m_pendingInsertAt    = 0;
    bool                           m_isStateLoadPending = false;
    uint64_t                       m_scriptOwner        = 0;
    bool                           m_isReversePending   = false;
    std::optional<DebugProcessor>  m_reverseProcessor;
    std::vector<Word>              m_branchTargets;

    //  IsCExpression's answer for each text so far, for the debug files at
    //  m_cExpressionsRevision.
    static constexpr size_t                        kCExpressionLimit      = 256;
    mutable std::unordered_map<std::string, bool>  m_cExpressions;
    mutable uint64_t                               m_cExpressionsRevision = 0;
    mutable PascalExpressionCache                  m_pascalExpressions;

    TraceFindProgress   * m_findProgress = nullptr;
    TraceSaveProgress   * m_saveProgress = nullptr;

    //  A counted step over, step out or source step runs as that many single
    //  steps: the one to start after each step completes, how many are left,
    //  and the cycles the steps before it took.
    std::string                           m_runNotice;

    //  A copy's Pascal view, in place of the machine's.
    struct InstalledPascal
    {
        bool                                     isRunning = false;
        std::shared_ptr<const PascalView>        view;
        std::shared_ptr<const PascalSourceList>  sources;
        std::string                              notice;
    };

    std::optional<InstalledPascal>        m_installedPascal;
    size_t                                m_pascalFrame = 0;
};
