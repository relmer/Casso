#pragma once

#include "Debugger/DebugExpressionEvaluator.h"
#include "Debugger/DiskBreakSpec.h"
#include "Debugger/Pascal/PascalBreakSpec.h"
#include "Debugger/ProjectLevel.h"
#include "Debugger/RegisterChangeSpec.h"
#include "Debugger/StepUnit.h"
#include "Debugger/TraceColumns.h"
#include "Debugger/TraceSkip.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommandMode
//
////////////////////////////////////////////////////////////////////////////////

enum class CommandMode
{
    AppleWin,
    Monitor,
    GSSquared,
    WinDbg,
    Casso,      // Casso's complete native set: AppleWin's names and Casso's own
};





////////////////////////////////////////////////////////////////////////////////
//
//  OutputFormat
//
//  How replies are written, separate from the mode lines are read in.
//  Changing the mode sets the format to that mode's own; OUTPUT changes the
//  format alone.
//
////////////////////////////////////////////////////////////////////////////////

enum class OutputFormat
{
    AppleWin,
    Monitor,
    GSSquared,
    WinDbg,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DebugVerb
//
//  Every operation the engine performs. Both command modes parse to these, so
//  an AppleWin name and a Monitor form with the same effect share one verb.
//  Count closes the list so sweeps can cover it.
//
////////////////////////////////////////////////////////////////////////////////

enum class DebugVerb
{
    None,

    // Execution
    Go,
    GoFullSpeed,
    StepInto,
    StepOver,
    StepOut,
    Trace,
    TraceToFile,
    SetProgramCounter,
    CallSubroutine,
    WriteNop,
    InjectKey,
    ShowBranchRecord,
    Profile,
    Stopwatch,
    VideoLog,
    SoundLog,
    ShowCycles,
    ResetCycles,
    BreakOnVideoLine,
    BreakOnBeam,
    RunFrame,
    ShowVideoInfo,
    Pause,
    SetBudget,
    StepBack,
    StepBackOver,
    StepBackOut,
    ReverseGo,
    GoLive,
    Seek,
    SaveState,
    LoadState,
    Project,
    ResetMachine,
    PasteText,
    ShowScreen,
    SaveScreenshot,
    ExitCasso,

    // Breakpoints and watchpoints
    SetBreakpoint,
    SetConditionalBreakpoint,
    SetRegisterBreakpoint,
    SetBreakpointAndWatchpoint,
    SetMemoryWatchpoint,
    SetReadWatchpoint,
    SetWriteWatchpoint,
    SetValueBreakpoint,
    BreakOnBrk,
    BreakOnOpcode,
    BreakOnInterrupt,
    BreakOnUnwrittenRead,
    BreakOnUnstableOpcode,
    SetDiskBreakpoint,
    SetBasicLineBreakpoint,
    SetPascalBreakpoint,
    SetBasicVariableBreakpoint,
    BreakOnBasicError,
    SetRegisterChangeBreakpoint,
    ClearBreakpoint,
    DisableBreakpoint,
    EnableBreakpoint,
    ListBreakpoints,
    EditBreakpoint,
    ChangeBreakpoint,
    SaveBreakpoints,
    LoadBreakpoints,
    SetBreakpointName,
    SetBreakpointLog,
    ListBreakpointLogs,
    GroupBreakpoints,

    // Registers and stack
    ShowRegisters,
    SetRegister,
    ClearFlag,
    SetFlag,
    PopStack,
    PopStackWord,
    PushStack,
    ShowStack,

    // Memory
    DumpMemory,
    EnterBytes,
    EnterWords,
    PatchBytes,
    MoveMemory,
    CompareMemory,
    FillMemory,
    SearchMemory,
    SearchHex,
    ShowSearchResults,
    LoadBinary,
    SaveBinary,
    SaveText,
    ReadIo,
    WriteIo,
    ShowSwitches,
    ShowMemoryMap,

    // Disassembly and data directives
    Disassemble,
    DefineBytes,
    DefineWords,
    DefineAddress,
    DefineText,
    DefineFloat,
    RemoveData,
    ListData,
    EnterAssembler,

    // Watches, zero-page pointers and bookmarks
    AddWatch,
    ClearWatch,
    DisableWatch,
    EnableWatch,
    ListWatches,
    SaveWatches,
    AddZeroPagePointer,
    ClearZeroPagePointer,
    DisableZeroPagePointer,
    EnableZeroPagePointer,
    ListZeroPagePointers,
    SaveZeroPagePointers,
    AddBookmark,
    ClearBookmark,
    ListBookmarks,
    GoToBookmark,
    SaveBookmarks,

    // Symbols
    LoadSymbols,
    SaveSymbols,
    ClearSymbols,
    EnableSymbols,
    LookupSymbol,
    AddSymbol,
    RemoveSymbol,
    ShowSymbolInfo,
    ListSymbols,

    // Configuration and output
    PrintDirectory,
    ChangeDirectory,
    LoadConfig,
    SaveConfig,
    RunStartup,
    RunScript,
    DiskCommand,
    TapeCommand,
    Log,
    Echo,
    Print,
    PrintFormatted,
    Calculate,
    Help,
    ShowVersion,
    ShowMessageOfTheDay,

    // Monitor
    Examine,
    Deposit,
    List,
    Verify,
    Arithmetic,
    SetInverse,
    SetNormal,
    SetInputSlot,
    SetOutputSlot,
    BasicColdStart,
    BasicWarmStart,
    UserVector,
    ShowRegistersForEdit,
    EditRegisters,
    ReadFile,
    WriteFile,

    // Casso engine
    SetMode,
    ShowMode,
    SetProcessor,
    ShowProcessor,
    ShowSource,
    SetSourceStepping,
    SetSourceBreakpoint,
    ListStepFilter,
    AddStepFilter,
    RemoveStepFilter,
    ClearStepFilter,
    ShowCallStack,
    SetCallStackMode,

    // Applesoft
    BasicStep,
    BasicStepLine,
    BasicStepOut,
    ShowBasicVariables,
    ShowBasicStack,
    LoadBasic,
    SaveBasic,
    ClearBasic,

    // Apple Pascal: Pascal reads, and WritePascal changes a register or a
    // word of the evaluation stack.
    Pascal,
    WritePascal,
    ShowHistory,
    SetHistory,
    SaveHistory,
    FindHistory,
    MarkHistory,
    ListPanels,
    OpenPanel,
    ClosePanel,
    ShowPanel,
    ShowOutputFormat,
    SetOutputFormat,

    // Window-only views, carried by name
    View,

    Count,
};





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryRange
//
//  HISTORY SAVE: how the saved instructions are chosen when the command has
//  no cycle span. Hits is between the last two hits of a breakpoint, Frames
//  and Count are the newest video frames or instructions, and Marks is
//  between the start and end marks.
//
////////////////////////////////////////////////////////////////////////////////

enum class HistoryRange
{
    None,
    Hits,
    Frames,
    Count,
    Marks,
};





////////////////////////////////////////////////////////////////////////////////
//
//  TraceCycleColumn
//
//  The cycle column of a saved trace line: the machine's cycle count, none,
//  or the count from the first line saved.
//
////////////////////////////////////////////////////////////////////////////////

enum class TraceCycleColumn
{
    Absolute,
    Off,
    FromFirstLine,
};





////////////////////////////////////////////////////////////////////////////////
//
//  HistoryMark
//
//  HISTORY MARK: which mark the command sets, or that it clears both.
//
////////////////////////////////////////////////////////////////////////////////

enum class HistoryMark
{
    Start,
    End,
    Clear,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DebugCommand
//
//  One parsed command. sourceName is the name as typed, for replies and
//  errors. symbolTable is the table a symbol command acts on, as a bare name
//  such as USER, and is empty for every enabled table. A budget, when present, applies to the run this command starts.
//
////////////////////////////////////////////////////////////////////////////////

struct DebugCommand
{
    DebugVerb                verb     = DebugVerb::None;
    std::string              sourceName;

    Word                     a1       = 0;
    Word                     a2       = 0;
    Word                     a3       = 0;
    bool                     hasA1    = false;
    bool                     hasA2    = false;
    bool                     hasA3    = false;

    std::vector<Byte>        values;
    std::vector<Byte>        mask;   // per byte of values: bits a search must match
    std::vector<Word>        moreAddresses;   // BP: the addresses after a1, for one breakpoint at each
    Expression               expression;
    std::string              text;
    std::string              symbolTable;
    std::string              symbol;   // BP: the symbol its address was given as
    std::string              space;    // the memory space a bank prefix selected ("AUX"), or empty for the current view
    bool                     isTypedWatch       = false;   // W: text is the watch as typed, resolved once to its kind
    bool                     isDuplicateAllowed = false;   // BP: set even over the same breakpoint, for an undo's rebuild
    bool                     isSourceList       = false;   // WinDbg's lsa alone: the source around the PC's line
    uint32_t                 count              = 0;
    std::optional<uint64_t>  budget;
    std::optional<uint64_t>  fromCycle;   // HISTORY: the window starts at the first entry at or after this cycle
    std::optional<uint64_t>  toCycle;     // HISTORY SAVE: the span ends before the first entry at or after this cycle
    bool                     isFromLastStop     = false;   // HISTORY SAVE: the span is from the stop before the last to now
    bool                     isCollapsed        = false;   // HISTORY SAVE: a loop's repeats are written once, with a count
    bool                     isBackward         = false;   // HISTORY FIND: toward older entries
    bool                     isCaseMatched      = false;   // HISTORY FIND: case matters
    std::optional<uint32_t>  timeLimit;                    // HISTORY FIND: the most seconds to search for
    std::optional<uint64_t>  firstEntry;                   // HISTORY AT: the index of the first entry listed, 0 for the oldest
    std::optional<Word>      writeAddress;                 // HISTORY FIND: the address whose writes are found, in place of text
    HistoryRange             historyRange       = HistoryRange::None;           // HISTORY SAVE: how the span is chosen, in place of a cycle span
    std::optional<uint64_t>  rangeArgument;                                     // HISTORY SAVE: the breakpoint number, frame count or instruction count
    TraceCycleColumn         cycleColumn        = TraceCycleColumn::Absolute;   // HISTORY SAVE: the cycle column is the count, absent, or from the first line
    TraceColumns             columns;                                           // HISTORY SAVE: the columns written, and their order, with hasColumns
    bool                     hasColumns         = false;                        // HISTORY SAVE: false for the machine's default columns
    TraceSkip                traceSkip;                                         // HISTORY SAVE: the routines whose instructions are skipped
    HistoryMark              historyMark        = HistoryMark::Clear;           // HISTORY MARK: the mark to set, or both to clear
    CommandMode              mode               = CommandMode::AppleWin;
    OutputFormat             output             = OutputFormat::AppleWin;

    std::optional<DiskBreakSpec>       disk;             // BPDISK
    std::optional<PascalBreakSpec>     pascalSpec;       // BP PASCAL
    std::optional<StepUnit>            stepUnit;         // SRC and PASCAL STEP
    std::optional<RegisterChangeSpec>  registerChange;   // BPREG
    std::optional<ProjectLevel>        level;            // the debug project level the item goes to; absent for the default

    //  BPEDIT from the debugger window: the breakpoint's new definition as
    //  the command that would set it, in place of text to parse.
    std::shared_ptr<const DebugCommand>  definition;
};
