#include "Pch.h"

#include "Ui/Debugger/DebuggerViewState.h"
#include "Ui/Debugger/CodeAnnotations.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/InstructionLookup.h"
#include "Ui/Debugger/PascalSourcePlaces.h"
#include "Ui/Debugger/SoftRegisterRows.h"

#include "Debugger/Basic/ApplesoftProgram.h"
#include "Debugger/Basic/BasicProgramFactory.h"
#include "Debugger/Basic/BasicStopMonitor.h"
#include "Debugger/Basic/BusinessBasicProgram.h"
#include "Debugger/Pascal/PascalSources.h"
#include "Debugger/Pascal/PascalView.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CSoftRegisters.h"
#include "Debugger/DebugSession.h"
#include "Debugger/DiskValueSymbols.h"
#include "Debugger/Source/SourcePathList.h"
#include "Debugger/ReplyJson.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/Handlers/RegisterHandlers.h"
#include "Debugger/Handlers/WatchHandlers.h"
#include "Debugger/Handlers/TraceHandlers.h"
#include "Debugger/TraceLookahead.h"
#include "Core/IParallelRunner.h"
#include "Machines/Apple2/Common/VideoTiming.h"
#include "Utils.h"
#include "Z80/Z80RegisterNames.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::IsBuildDue
//
//  A change between running and paused is due at once: a breakpoint that just
//  stopped the machine has to show where it stopped. A stopped machine changes
//  only when someone acts, which is what marks the view dirty, so time alone
//  never rebuilds it.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerViewState::IsBuildDue (bool isDirty, bool isPaused, bool wasPaused, uint64_t nowMs, uint64_t builtAtMs)
{
    return IsBuildDue (isDirty, isPaused, wasPaused, true, nowMs, builtAtMs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::IsBuildDue
//
//  A snapshot the window has yet to take would only be replaced unseen, so
//  time alone builds no other until it is taken; the window takes one each
//  time it paints, so the machine builds no more than the window shows.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerViewState::IsBuildDue (bool isDirty, bool isPaused, bool wasPaused, bool isTaken, uint64_t nowMs, uint64_t builtAtMs)
{
    return isDirty                 ||
           isPaused != wasPaused   ||
           (!isPaused && isTaken && nowMs - builtAtMs >= kBuildIntervalMs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::Build
//
////////////////////////////////////////////////////////////////////////////////

DebuggerViewSnapshot DebuggerViewState::Build (DebugSession & session, bool isPaused) const
{
    DebuggerViewSnapshot  snapshot = BuildCaptured (session, isPaused);



    BuildLive (session, snapshot, isPaused);
    return snapshot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::BuildCaptured
//
//  Every read is a direct call on the session and its target, never a
//  command, so the session may be one over a capture on another thread. The
//  panes that only read are built at once on the runner given, or one after
//  another without one. A pane reading a memory space selects it on the
//  target, which the panes share, so they are built one after another while
//  any of them does.
//
////////////////////////////////////////////////////////////////////////////////

DebuggerViewSnapshot DebuggerViewState::BuildCaptured (DebugSession & session, bool isPaused, IParallelRunner * runner) const
{
    DebuggerViewSnapshot        snapshot;
    const VideoPosition         video       = session.GetTarget().GetVideoPosition();
    const DebugMachineInfo      machineInfo = session.GetTarget().GetMachineInfo();
    const bool                  isZ80       = session.GetProcessor() == DebugProcessor::Z80;
    const StackData             stack       = isZ80 ? RegisterHandlers::MakeZ80StackData (session.GetTarget()) : RegisterHandlers::MakeStackData (session.GetTarget());
    BreakpointListData          breakpoints;
    InlineParallelRunner        inlineRunner;
    bool                        isShared    = m_codeViews.HasCodeSpace() || m_memoryWindows.HasSpace();
    IParallelRunner           & run         = (runner != nullptr && !isShared) ? *runner : inlineRunner;
    const IParallelRunner::Job  jobs[]      = { [this, &session, &snapshot] { m_codeViews.BuildCodeViews       (session, snapshot); },
                                                [this, &session, &snapshot] { m_memoryWindows.BuildMemoryPanes (session, snapshot); },
                                                [this, &session, &snapshot] { BuildTrace                       (session, snapshot); } };
    DebugDiskState              diskState;



    m_codeViews.SelectProcessor (session.GetProcessor());

    snapshot.isPaused       = isPaused;
    snapshot.isAssembling   = session.GetInterpreter().IsAssembling();
    snapshot.stopReason     = session.GetLastStopReason();
    snapshot.stopBreakpoint = session.GetLastStopBreakpoint();
    snapshot.stopText       = DebuggerStatusText::GetStopText (session.GetLastStopReason(), session.GetLastStopText());
    snapshot.runNotice      = session.GetRunNotice();
    snapshot.mode           = session.GetMode();
    snapshot.processor      = session.GetProcessor();
    snapshot.hasZ80         = session.GetTarget().HasZ80();
    snapshot.nextProcessor  = session.GetTarget().GetNextProcessor();
    snapshot.name6502       = Disassembler::IsCmos (session.GetTarget().GetInstructionSet()) ? "65C02" : "6502";
    m_commands.AddRequests (snapshot);

    snapshot.machine         = machineInfo.name;
    snapshot.hasBankedMemory = machineInfo.hasBankedMemory;
    snapshot.ioRegisters     = machineInfo.ioRegisters;
    snapshot.slotCards       = machineInfo.slotCards;
    snapshot.machineId       = machineInfo.machineId;
    snapshot.symbolSources   = DescribeSymbolSources (session.GetSymbols());
    snapshot.heatMapSymbols  = m_heatMap.GetHeatMapSymbols (session, DebugProcessor::M6502);

    snapshot.processorPcs[(size_t) DebugProcessor::M6502] = session.GetTarget().GetRegisters().pc;

    if (snapshot.hasZ80)
    {
        snapshot.processorPcs[(size_t) DebugProcessor::Z80] = session.GetTarget().GetZ80Registers().pc;
        snapshot.heatMapSymbolsZ80 = m_heatMap.GetHeatMapSymbols (session, DebugProcessor::Z80);
    }

    snapshot.pc        = session.GetProcessorPc();
    snapshot.cycles    = session.GetTarget().GetCycleCount();
    AddRegisters     (session, snapshot);
    AddSoftRegisters (session, snapshot);
    snapshot.cInfo      = session.GetFiles().GetCDebugInfo();
    snapshot.stepUnit   = session.GetFiles().GetStepUnit();
    snapshot.pascalView = session.GetPascalView();
    snapshot.hasPascal  = session.HasPascal();

    {
        Word  from = 0;
        Word  to   = 0;

        snapshot.lastBranchFrom = session.GetTarget().TryGetLastBranch (from)     ? std::optional<Word> (from) : std::nullopt;
        snapshot.lastBranchTo   = session.GetTarget().TryGetLastBranchTarget (to) ? std::optional<Word> (to)   : std::nullopt;
    }

    snapshot.beam = DebuggerViewSnapshot::BeamState { video.scanline, video.cycleInLine };

    BreakpointHandlers::ListAll (session, breakpoints);
    snapshot.nextBreakpointId   = session.GetNextId();
    snapshot.hasUnstableOpcodes = session.GetStops().HasUnstableOpcodes();

    //  An RWTS or driver breakpoint is listed at the routine it resolved to.
    for (const BreakpointInfo & info : breakpoints.breakpoints)
    {
        Word  address = info.resolved.value_or (info.address);



        snapshot.breakpoints.push_back ({ info.id, address,
                                          std::format ("#{} {}${:04X}{}", info.id, DebugProcessorText::GetPrefix (info.processor), address, info.enabled ? "" : " (off)"),
                                          info.enabled, info });

        session.GetSymbols (info.processor).TryFindRoutineAccessName (address, DebugAddress::MakeInSpace (info.space, address), snapshot.breakpoints.back().label);
    }

    AddSessionStops (session, snapshot);

    snapshot.diskSlots = DiskValueSymbols::GetCardSlots (session.GetTarget());

    if (session.GetTarget().TryGetDiskState (IDebugTarget::kMainDiskBay, diskState))
    {
        snapshot.diskDriveCount = diskState.driveCount;
    }

    //  Before the code views, which mark the line a step just ran.
    if (isPaused)
    {
        m_autoWatches.UpdateLastStop (session, snapshot);
    }

    snapshot.callStack      = session.GetCallStack();

    //  A C program that just loaded has the PC in the middle of the view that
    //  follows it.
    m_codeViews.CenterOnLoad (snapshot.cInfo);

    //  The line list takes the call stack's JSRs as known starts, so it is
    //  built once the call stack is read and before the code views are.
    m_codeViews.RefreshLineList (session, isPaused, snapshot.callStack);
    snapshot.codeFind = m_codeViews.GetFindLines (isPaused);

    //  The code views, the memory panes and the trace each read the machine
    //  and write only their own part of the snapshot, so they are built at
    //  once. What follows reads the code views and the call record.
    run.RunAll (jobs);

    snapshot.code       = snapshot.codeViews[0];
    snapshot.followView = m_codeViews.GetFollowView();

    for (const StackEntry & entry : stack.entries)
    {
        Word  apple    = entry.address;
        bool  isMapped = !isZ80 || session.GetTarget().TryGet6502Address (entry.address, apple);

        snapshot.stack.push_back ({ entry.address, entry.value, isZ80, isMapped ? std::optional<Word> (apple) : std::nullopt });
    }

    //  The newest is last, as the 6502's is.
    if (isZ80)
    {
        std::ranges::reverse (snapshot.stack);
    }

    snapshot.instructionSet   = session.GetTarget().GetInstructionSet();
    snapshot.instructionTable = session.GetTarget().GetInstructionTable();
    snapshot.hasBanks         = HasBanks (session);

    if (snapshot.hasBanks)
    {
        session.GetTarget().GetMemorySpaces (snapshot.spaces);

        for (size_t block = 0; block < snapshot.mappedSpaces.size(); block++)
        {
            snapshot.mappedSpaces[block] = session.GetTarget().ResolveCurrentView ((Word) (block << DebuggerViewSnapshot::kMapBlockShift));
        }
    }

    snapshot.searchHits    = session.GetSearchResults();
    snapshot.searchSerial  = session.GetSearchSerial();
    snapshot.comparison    = session.GetCompareResults();
    snapshot.compareSerial = session.GetCompareSerial();

    if (isPaused && session.GetTarget().GetCycleCount() != m_cFrameCycle)
    {
        m_cFrame      = 0;
        m_cFrameCycle = session.GetTarget().GetCycleCount();
    }

    snapshot.pascalFrame = (isPaused && snapshot.pascalView != nullptr && m_cFrame < snapshot.pascalView->frames.size()) ? m_cFrame : 0;
    session.SetPascalFrame (snapshot.pascalFrame);

    BuildWatches (session, snapshot);
    BuildSymbols (session, snapshot);

    if (isPaused)
    {
        m_autoWatches.BuildAutoWatches (session, snapshot);
    }

    if (isPaused && !isZ80)
    {
        m_autoWatches.BuildCWatches          (session, m_cFrame, snapshot);
        m_autoWatches.BuildPascalWatches     (session, snapshot);
        m_autoWatches.BuildCAutoWatches      (session, snapshot);
        m_autoWatches.BuildPascalAutoWatches (session, snapshot);
    }

    BuildSource     (session, snapshot);
    AddPascalSource (session, snapshot);
    snapshot.pascalNotice   = session.GetPascalNotice();
    snapshot.staleFileNames = session.GetFiles().GetStaleFileNames();
    std::ranges::move (session.GetFiles (DebugProcessor::Z80).GetStaleFileNames(), std::back_inserter (snapshot.staleFileNames));

    //  A stopped machine's program is read whatever is on screen: its
    //  variables are in the Watches pane and its frames in the Call stack.
    if (m_isBasicShown || isPaused)
    {
        snapshot.basic = ReadBasic (session, isPaused);
        MarkAbsentBasicLines (snapshot);
    }

    //  A BASIC watch's value is read with the program's, once the machine is
    //  stopped in it.
    for (DebuggerViewSnapshot::WatchLine & watch : snapshot.watches)
    {
        if (!watch.basicName.empty())
        {
            watch.value = (snapshot.basic.has_value() && snapshot.basic->hasValues) ? WatchHandlers::ReadBasicValue (session, watch.basicName).value_or ("--")
                                                                                    : std::string ("--");
        }
    }

    return snapshot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::AddRegisters
//
//  The current processor's registers and flags, then the cycles since power-on, as
//  other emulators' register views have them; a replay or a seek restores the
//  count with the machine. The last branch is the 6502's.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerViewState::AddRegisters (DebugSession & session, DebuggerViewSnapshot & snapshot)
{
    static constexpr char              kFlagNames[] = "NV-BDIZC";
    static constexpr const char *      kZ80Words[]  = { "AF", "BC", "DE", "HL", "AF'", "BC'", "DE'", "HL'", "IX", "IY", "SP", "PC" };
    static constexpr const char *      kZ80Bytes[]  = { "I", "R" };
    static constexpr const char *      kZ80Modes[]  = { "IM", "IFF1", "IFF2" };
    const Cpu6502Registers             r            = session.GetTarget().GetRegisters();
    const Z80Registers                 z80          = session.GetTarget().GetZ80Registers();
    uint64_t                           cycles       = session.GetTarget().GetCycleCount();
    Word                               value        = 0;
    bool                               isZ80        = session.GetProcessor() == DebugProcessor::Z80;
    std::vector<DebugMachineRegister>  machineRegisters;
    auto                               add          = [&] (const char * name, int digits)
    {
        bool  isKnown = Z80RegisterNames::TryGet (z80, name, value);

        IGNORE_RETURN_VALUE (isKnown, true);
        snapshot.registers.push_back ({ name, std::format ("{:0{}X}", value, digits), digits == 4 });
    };



    if (isZ80)
    {
        std::ranges::for_each (kZ80Words, [&] (const char * name) { add (name, 4); });
        std::ranges::for_each (kZ80Bytes, [&] (const char * name) { add (name, 2); });
        std::ranges::for_each (kZ80Modes, [&] (const char * name) { add (name, 1); });
        snapshot.flags = Z80RegisterNames::FormatFlags ((Byte) z80.af);
    }
    else
    {
        snapshot.registers = { { "A",  std::format ("{:02X}", r.a) },
                               { "X",  std::format ("{:02X}", r.x) },
                               { "Y",  std::format ("{:02X}", r.y) },
                               { "P",  std::format ("{:02X}", r.p) },
                               { "S",  std::format ("{:02X}", r.sp) },
                               { "PC", std::format ("{:04X}", r.pc), true } };

        for (int bit = 7; bit >= 0; bit--)
        {
            snapshot.flags += ((r.p >> bit) & 1) ? kFlagNames[7 - bit] : '.';
        }

        //  The machine's registers outside the CPU, as the Apple ///'s E, B
        //  and Z, after the 6502's.
        session.GetTarget().GetMachineRegisters (machineRegisters);

        for (const DebugMachineRegister & reg : machineRegisters)
        {
            snapshot.registers.push_back ({ reg.name, std::format ("{:02X}", reg.value), false, reg.bits });
        }
    }

    snapshot.registers.push_back ({ std::string (kCyclesRegister), std::format ("{}", cycles) });
    snapshot.registers.push_back ({ std::string (kTripRegister),   std::format ("{}", session.GetTripCycles (cycles)) });

    if (!isZ80)
    {
        snapshot.registers.push_back ({ std::string (kLastBranchRegister), std::string() });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::AddSoftRegisters
//
//  RC0-RC31 and RS0-RS15 for the Imaginary registers pane, while llvm-mos
//  debug info is loaded and the zero page can be read.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerViewState::AddSoftRegisters (DebugSession & session, DebuggerViewSnapshot & snapshot)
{
    std::shared_ptr<const CDebugInfo>  info  = session.GetFiles().GetCDebugInfo();
    CSoftRegisters::Bytes              bytes = {};



    if (info != nullptr && CSoftRegisters::TryRead (session.GetTarget(), info->registerMap, bytes))
    {
        SoftRegisterRows::AddRows (bytes, snapshot.softRegisters);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::BuildWatches
//
//  The manual watches, the zero-page pointers with the bytes each points to,
//  and the bookmarks.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerViewState::BuildWatches (DebugSession & session, DebuggerViewSnapshot & snapshot) const
{
    const WatchListData  watches    = WatchHandlers::MakeList (session, WatchListKind::Watch, false);
    const WatchListData  pointers   = WatchHandlers::MakeList (session, WatchListKind::ZeroPage);
    const WatchListData  bookmarks  = WatchHandlers::MakeList (session, WatchListKind::Bookmark);
    auto                 findMemory = [&session] (const WatchEntry & entry)
    {
        Word  apple    = entry.address;
        bool  isMapped = entry.processor == DebugProcessor::M6502 || session.GetTarget().TryGet6502Address (entry.address, apple);

        return isMapped ? std::optional<Word> (apple) : std::nullopt;
    };



    for (const WatchEntry & entry : watches.entries)
    {
        std::string  value = entry.valueText.has_value() ? *entry.valueText
                           : entry.value.has_value()     ? std::format ("{:04X}", *entry.value)
                           :                               std::string ("--");

        snapshot.watches.push_back ({ entry.id, entry.address, value, entry.enabled, entry.basicName, entry.expression,
                                      entry.isValueEditable, entry.error, entry.isRegister, entry.level, entry.cRows, entry.space, entry.processor, findMemory (entry) });
    }

    for (const WatchEntry & entry : pointers.entries)
    {
        constexpr int  kPointedBytes = 4;
        std::string    text          = "--";
        Byte           value         = 0;

        if (entry.value.has_value())
        {
            text = std::format ("${:04X}:", *entry.value);

            for (int i = 0; i < kPointedBytes; i++)
            {
                text += session.GetTarget().TryPeek ((Word) (*entry.value + i), value) ? std::format (" {:02X}", value) : std::string (" ??");
            }
        }

        snapshot.zeroPagePointers.push_back ({ entry.id, entry.address, text, entry.enabled });
        snapshot.zeroPagePointers.back().level = entry.level;
    }

    for (const WatchEntry & entry : bookmarks.entries)
    {
        snapshot.bookmarks.push_back ({ entry.id, entry.address, std::string(), entry.enabled });
        snapshot.bookmarks.back().space     = entry.space;
        snapshot.bookmarks.back().level     = entry.level;
        snapshot.bookmarks.back().processor = entry.processor;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::BuildSymbols
//
//  The symbol tables and their symbols, read again only when they have
//  changed, then the bytes under the symbols.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerViewState::BuildSymbols (DebugSession & session, DebuggerViewSnapshot & snapshot) const
{
    snapshot.symbols    = RefreshSymbols (session.GetSymbols (DebugProcessor::M6502), DebugProcessor::M6502, m_symbols);
    snapshot.symbolsZ80 = session.GetTarget().HasZ80() ? RefreshSymbols (session.GetSymbols (DebugProcessor::Z80), DebugProcessor::Z80, m_symbolsZ80) : nullptr;

    BuildSymbolBytes (session, snapshot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::RefreshSymbols
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const DebuggerViewSnapshot::SymbolsState> DebuggerViewState::RefreshSymbols (const SymbolTable & symbols, DebugProcessor processor, ReadSymbols & read)
{
    if (read.state == nullptr || read.revision != symbols.GetRevision())
    {
        auto  state = std::make_shared<DebuggerViewSnapshot::SymbolsState>();



        for (int each = 0; each < SymbolTable::kTableCount; each++)
        {
            SymbolTableId  table = (SymbolTableId) each;

            state->tables.push_back ({ ReplyJson::GetSymbolTableName (table), symbols.GetCount (table), symbols.IsEnabled (table), table, symbols.GetOrigins (table), processor });
            symbols.GetAll (symbols.GetTableAt (each), state->symbols);
        }

        state->lookup = std::make_shared<const SymbolTable> (symbols);
        read.state    = state;
        read.revision = symbols.GetRevision();
    }

    return read.state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::MarkAbsentBasicLines
//
//  Only once a program is read: with no Applesoft, or no program, the lines
//  there will be are not known.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerViewState::MarkAbsentBasicLines (DebuggerViewSnapshot & snapshot)
{
    if (!snapshot.basic.has_value() || !snapshot.basic->isApplesoft || !snapshot.basic->hasProgram)
    {
        return;
    }

    for (DebuggerViewSnapshot::BreakpointLine & bp : snapshot.breakpoints)
    {
        if (bp.info.kind == BreakpointKind::BasicLine)
        {
            bp.isAbsent = std::ranges::none_of (snapshot.basic->lines, [&bp] (const BasicLine & line) { return line.number == bp.info.address; });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::ReadBasic
//
//  Every read is a peek. A real is written by the ROM's own FOUT, run on an
//  overlay, which costs a few hundred instructions a value, so the values
//  are read only while the machine is stopped or at the prompt, where they
//  do not change, and only with a program, since with none the variable
//  table's pointers can span most of memory. After a run ends the values
//  stay in memory until RUN, NEW or CLEAR, so they are read at the prompt.
//  While the language card banks RAM over Applesoft, as during ProDOS's
//  calls, Applesoft is found in the ROM image and the program is listed,
//  but no values are read, since FOUT would run whatever the RAM contains.
//  The text pointer is the statement's first token: at a statement's start
//  the loop has moved TXTPTR onto it, and elsewhere TXTPTR is on the byte
//  before it.
//
////////////////////////////////////////////////////////////////////////////////

DebuggerViewSnapshot::BasicState DebuggerViewState::ReadBasic (DebugSession & session, bool isPaused)
{
    DebuggerViewSnapshot::BasicState  state;
    std::string                       reason;
    std::unique_ptr<IBasicProgram>    program   = BasicProgramFactory::Create (session.GetContext (DebugProcessor::M6502), reason);
    bool                              isVisible = program != nullptr;
    Cpu6502Registers                  registers = session.GetTarget().GetRegisters();



    if (!isVisible && BasicStopMonitor::IsApplesoftInRom (session.GetTarget()))
    {
        program = std::make_unique<ApplesoftProgram> ([&session] (Word address) { Byte value = 0; session.GetTarget().TryPeek (address, value); return value; });
    }

    state.isApplesoft = program != nullptr;

    if (!state.isApplesoft)
    {
        state.reason = (reason == BasicProgramFactory::kNoBusinessBasic) ? reason : std::string();
        return state;
    }

    state.dialect      = program->GetDialectName();
    state.hasLongNames = program->HasLongNames();
    state.numberColumn = (state.dialect == "Business BASIC") ? BusinessBasicProgram::kListColumn : 0;

    state.hasProgram  = program->TryGetListing (state.lines);
    state.line        = program->IsAtPrompt (registers.sp) ? std::nullopt : program->GetCurrentLine();
    state.textPointer = program->GetTextPointer (registers.pc == program->GetStatementAddress());
    state.hasValues   = (isPaused || !state.line.has_value()) && isVisible && state.hasProgram && program->HasTables();

    if (state.hasValues)
    {
        program->GetVariables (state.variables);
        program->GetArrays    (state.arrays);
        program->GetFrames    (state.frames);
    }

    return state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::BuildLive
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerViewState::BuildLive (DebugSession & session, DebuggerViewSnapshot & snapshot, bool isPaused) const
{
    m_panels.BuildPanels   (session, snapshot);
    m_heatMap.BuildHeatMap (session, snapshot, isPaused);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::HasBanks
//
//  Whether the machine lists a bank among its memory spaces: the Apple ///
//  does, and the //e's AUX and the Language Card's spaces are not banks.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerViewState::HasBanks (DebugSession & session)
{
    std::vector<DebugMemorySpace>  spaces;



    session.GetTarget().GetMemorySpaces (spaces);

    return std::ranges::any_of (spaces, [] (const DebugMemorySpace & space) { return space.word.starts_with (DebugAddress::kBankWord); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::BuildSymbolBytes
//
//  The bytes at each symbol's address, read without side effects; an I/O
//  switch is skipped, since reading one would change the machine.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerViewState::BuildSymbolBytes (DebugSession & session, DebuggerViewSnapshot & snapshot)
{
    if (snapshot.symbols == nullptr)
    {
        return;
    }

    snapshot.symbolBytes.reserve (snapshot.symbols->symbols.size());

    for (const SymbolInfo & symbol : snapshot.symbols->symbols)
    {
        DebuggerViewSnapshot::SymbolBytes  read;
        size_t                             wanted = std::clamp<size_t> (symbol.size, 1, DebuggerViewSnapshot::kMaxSymbolBytes);



        if (symbol.isConstant || session.GetTarget().GetRegion (symbol.address) == MemoryRegion::Io)
        {
            continue;
        }

        read.address = symbol.address;

        while (read.count < wanted && session.GetTarget().TryPeek ((Word) (symbol.address + read.count), read.bytes[read.count]))
        {
            read.count++;
        }

        if (read.count > 0)
        {
            snapshot.symbolBytes.push_back (read);
        }
    }

    //  One entry for an address, the one with the most bytes.
    std::ranges::sort (snapshot.symbolBytes, [] (const auto & left, const auto & right)
    {
        return (left.address != right.address) ? left.address < right.address : left.count > right.count;
    });

    snapshot.symbolBytes.erase (std::unique (snapshot.symbolBytes.begin(), snapshot.symbolBytes.end(),
                                             [] (const auto & left, const auto & right) { return left.address == right.address; }),
                                snapshot.symbolBytes.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::BuildTrace
//
//  The trace pane is the window HISTORY first count would report, around
//  where the pane is scrolled; the trace size only says where it starts.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerViewState::BuildTrace (DebugSession & session, DebuggerViewSnapshot & snapshot) const
{
    uint64_t   total = session.GetTarget().GetTraceSize();
    uint64_t   first = GetTraceWindowFirst (total, m_traceTop, kTraceRows);
    TraceData  data  = TraceHandlers::MakeWindow (session, (size_t) first, kTraceRows);



    snapshot.trace.isOn         = data.isOn;
    snapshot.trace.total        = data.total;
    snapshot.trace.entryCount   = data.total;
    snapshot.trace.first        = first;
    snapshot.trace.entries      = std::move (data.entries);
    snapshot.trace.markStart    = session.GetTraceMarks().start;
    snapshot.trace.markEnd      = session.GetTraceMarks().end;
    snapshot.trace.runStart     = session.GetLastRunStart();
    snapshot.trace.runStartTime = session.GetLastRunStartTime();

    if (snapshot.isPaused && (data.isOn || data.total > 0))
    {
        BuildTraceNext (session, snapshot);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::BuildTraceNext
//
//  The instructions the stopped machine runs next, described as trace entries
//  are, so the pane shows them in the same columns.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerViewState::BuildTraceNext (DebugSession & session, DebuggerViewSnapshot & snapshot) const
{
    IDebugTarget                          & target    = session.GetTarget();
    Cpu6502Registers                        registers = target.GetRegisters();
    std::vector<DisassembledInstruction>    next;
    DebugProcessor                          processor = target.GetNextProcessor();



    if (processor == DebugProcessor::Z80)
    {
        next = TraceLookahead::FindNextZ80 (target.GetZ80Registers(),
                                            [&target] (Word address, Byte & value) { return target.TryPeekZ80 (address, value); },
                                            kTraceNextRows);
    }
    else
    {
        next = TraceLookahead::FindNext (target.GetInstructionSet(), registers.pc, registers.p,
                                         [&target] (Word address, Byte & value) { return target.TryPeek (address, value); },
                                         kTraceNextRows);
    }

    for (const DisassembledInstruction & instruction : next)
    {
        TraceRecord  record;



        record.pc     = instruction.address;
        record.opcode = instruction.bytes.empty()    ? (Byte) 0 : instruction.bytes[0];
        record.op1    = instruction.bytes.size() > 1 ? instruction.bytes[1] : (Byte) 0;
        record.op2    = instruction.bytes.size() > 2 ? instruction.bytes[2] : (Byte) 0;
        record.op3    = instruction.bytes.size() > 3 ? instruction.bytes[3] : (Byte) 0;

        record.processor = processor;
        snapshot.trace.next.push_back (record);
    }

    TraceHandlers::Describe (session, snapshot.trace.next);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::GetTraceWindowFirst
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DebuggerViewState::GetTraceWindowFirst (uint64_t total, std::optional<uint64_t> top, int rows)
{
    uint64_t  last = (total > (uint64_t) rows) ? total - (uint64_t) rows : 0;



    return top.has_value() ? std::min (*top, last) : last;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::BuildSource
//
//  The source pane's share of the snapshot, when a debug file is loaded: the
//  line at PC at both ends of any macro nesting, the source line of each code
//  row, the breakpoints that sit on lines, and the map from lines to
//  addresses, which is rebuilt only when another debug file is loaded or the
//  same one is loaded at another offset.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerViewState::BuildSource (DebugSession & session, DebuggerViewSnapshot & snapshot) const
{
    const LineTable                       & table = session.GetFiles().GetLineTable();
    const DebugFile                       & file  = session.GetFiles().GetDebugFile();
    const bool                              isZ80 = snapshot.processor == DebugProcessor::Z80;
    const std::vector<SourcePosition>       atPc  = isZ80 ? std::vector<SourcePosition>() : table.GetPositionsAt (snapshot.pc);
    const SourcePosition                  * body  = isZ80 ? nullptr : table.GetInnermostAt (snapshot.pc);
    DebuggerViewSnapshot::SourceState       state;
    std::string                             key;



    if (!session.GetFiles().HasDebugFile())
    {
        return;
    }

    //  The same file loaded at another offset has the same text, so the key
    //  holds where each segment was placed too.
    key = session.GetFiles().GetDebugFileKey() + SourcePathList::WideToUtf8 (session.GetFiles().GetDebugFilePath());

    for (const DebugSegment & segment : file.segments)
    {
        key += std::format (":{:X}", segment.start);
    }

    if (m_lineAddresses == nullptr || key != m_lineAddressesKey)
    {
        auto  addresses = std::make_shared<std::map<std::pair<int, int>, Word>>();
        auto  ranges    = std::make_shared<std::map<std::pair<int, int>, std::pair<Word, Word>>>();
        auto  more      = std::make_shared<std::map<std::pair<int, int>, std::vector<std::pair<Word, Word>>>>();

        for (const DebugLine & line : file.lines)
        {
            std::pair<int, int>                  place = { line.file, line.line };
            std::vector<std::pair<Word, Word>>   lineRanges;

            if (addresses->contains (place))
            {
                continue;
            }

            lineRanges = table.GetRanges (line.file, line.line);
            std::ranges::sort (lineRanges);

            if (lineRanges.empty())
            {
                continue;
            }

            (*addresses)[place] = lineRanges.front().first;
            (*ranges)[place]    = lineRanges.front();

            if (lineRanges.size() > 1)
            {
                (*more)[place] = std::vector<std::pair<Word, Word>> (lineRanges.begin() + 1, lineRanges.end());
            }
        }

        m_lineAddresses    = addresses;
        m_lineRanges       = ranges;
        m_lineMoreRanges   = more;
        m_lineAddressesKey = key;
    }

    state.debugFilePath  = session.GetFiles().GetDebugFilePath();
    state.programKey     = SourcePathList::WideToUtf8 (session.GetFiles().GetDebugFilePath());
    state.contentKey     = session.GetFiles().GetDebugFileKey();
    state.files          = file.files;
    state.hasCSymbols    = file.hasCSymbols;
    state.stepBySource   = session.GetFiles().IsStepBySource();
    state.lineAddresses  = m_lineAddresses;
    state.lineRanges     = m_lineRanges;
    state.lineMoreRanges = m_lineMoreRanges;
    state.isStale        = session.GetFiles().IsDebugFileStale();

    if (m_heatMap.IsHeatColumnsShown())
    {
        state.unmatchedLines = std::make_shared<const std::set<std::pair<int, int>>> (session.GetFiles().GetUnmatchedSourceLines());
    }

    //  Over a program that isn't the file's, the documents are open but
    //  none of their lines maps to an address.
    if (state.isStale)
    {
        static const auto  s_kNoAddresses = std::make_shared<const std::map<std::pair<int, int>, Word>>();
        static const auto  s_kNoRanges    = std::make_shared<const std::map<std::pair<int, int>, std::pair<Word, Word>>>();
        static const auto  s_kNoMore      = std::make_shared<const std::map<std::pair<int, int>, std::vector<std::pair<Word, Word>>>>();

        state.lineAddresses  = s_kNoAddresses;
        state.lineRanges     = s_kNoRanges;
        state.lineMoreRanges = s_kNoMore;
        snapshot.source     = std::move (state);
        return;
    }

    if (body != nullptr && session.GetFiles().IsInDebugFileBank (snapshot.pc))
    {
        state.fileId     = atPc.front().file;
        state.line       = atPc.front().line;
        state.bodyFileId = body->file;
        state.bodyLine   = body->line;
        state.depth      = body->depth;

        //  A C line has no levels under it: the assembly a compiler wrote for
        //  it isn't a macro body.
        for (const SourcePosition & position : atPc)
        {
            state.places.push_back ({ position.file, position.line });

            if (&position == body)
            {
                break;
            }
        }
    }

    //  Each line's operand in the files the PC is in, read as the disassembly
    //  pane reads its rows' operands, and what the line at PC leaves. Only
    //  those files, since each line runs its instruction through the core.
    if (snapshot.isPaused && !isZ80)
    {
        auto                            operands = std::make_shared<DebuggerViewSnapshot::LineOperands>();
        const Cpu6502Registers        & now      = session.GetTarget().GetRegisters();
        std::optional<DisassemblyLine>  atPcLine = InstructionLookup::GetInstructionAt (session, snapshot.pc);
        InstructionTouches::Result      touches;

        for (const auto & [place, first] : *m_lineAddresses)
        {
            std::optional<DisassemblyLine>  line;
            std::string                     effect;

            if (place.first != state.fileId && place.first != state.bodyFileId)
            {
                continue;
            }

            line = InstructionLookup::GetInstructionAt (session, first);

            if (!line.has_value())
            {
                continue;
            }

            touches = InstructionTouches::FindInSession (session, now, first, (Word) line->instruction.bytes.size());

            if (first == snapshot.pc)
            {
                effect = CodeAnnotations::GetEffect (session, now, touches, (Word) (first + line->instruction.bytes.size()));
            }

            (*operands)[place] = { CodeAnnotations::GetAnnotation (session, *line, now, touches), effect };
        }

        if (m_lineOperands == nullptr || *m_lineOperands != *operands)
        {
            m_lineOperands = operands;
        }

        //  The instructions in every range each of those lines produced.
        if (atPcLine.has_value() && atPcLine->instruction.hasTarget)
        {
            touches = InstructionTouches::FindInSession (session, now, snapshot.pc, (Word) atPcLine->instruction.bytes.size());

            state.pcTarget        = atPcLine->instruction.target;
            state.isPcTargetTaken = !touches.isKnown || touches.after.pc == atPcLine->instruction.target;
        }

        state.branchedFrom = snapshot.branchedFrom;
    }

    state.lineOperands = (snapshot.isPaused && !isZ80) ? m_lineOperands : nullptr;

    //  Every view's rows, as the window paints them, and the copy in `code`.
    //  A file bound to a bank has the source of that bank's rows alone.
    for (int view = -1; view < kMaxCodeViews && !isZ80; view++)
    {
        for (DebuggerViewSnapshot::CodeLine & row : view < 0 ? snapshot.code : snapshot.codeViews[(size_t) view])
        {
            const std::vector<SourcePosition>  & at       = table.GetPositionsAt (row.address);
            bool                                 isInFile = row.isMapped ? session.GetFiles().IsInDebugFileBank (row.address)
                                                                         : row.space.IsSameSpace (session.GetFiles().GetDebugFileBank());

            if (!at.empty() && isInFile)
            {
                row.sourceFileId = at.front().file;
                row.sourceLine   = at.front().line;
            }
        }
    }

    for (const DebuggerViewSnapshot::BreakpointLine & bp : snapshot.breakpoints)
    {
        if (bp.info.kind != BreakpointKind::Address || bp.info.processor != DebugProcessor::M6502)
        {
            continue;
        }

        for (const SourcePosition & position : table.GetPositionsAt (bp.address))
        {
            state.breakpointLines.emplace_back (position.file, position.line, bp.id);
        }
    }

    snapshot.source = std::move (state);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::AddPascalSource
//
//  The Pascal listings' share of the source state, after the debug file's. The
//  line at PC is that of the selected Pascal frame, unless the PC is on a line of
//  the debug file, which an assembly procedure is.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerViewState::AddPascalSource (DebugSession & session, DebuggerViewSnapshot & snapshot) const
{
    std::shared_ptr<const PascalSourceList>   sources = session.GetPascalSources();
    const PascalView                        * view    = snapshot.pascalView.get();
    const PascalSource                      * source  = nullptr;
    const PascalLineRange                   * range   = nullptr;



    if (sources == nullptr || sources->empty())
    {
        return;
    }

    if (sources != m_pascalSources)
    {
        DebuggerViewSnapshot::SourceState  state;

        PascalSourcePlaces::SetSources (sources, state);

        m_pascalSources = sources;
        m_pascalText    = state.pascalText;
        m_pascalLines   = state.pascalLines;
    }

    if (!snapshot.source.has_value())
    {
        snapshot.source.emplace();
        snapshot.source->contentKey   = "pascal";
        snapshot.source->stepBySource = session.GetFiles().IsStepBySource();
    }

    snapshot.source->pascalText    = m_pascalText;
    snapshot.source->pascalLines   = m_pascalLines;
    snapshot.source->pascalSources = m_pascalSources;

    PascalSourcePlaces::AddFiles (*sources, *snapshot.source);

    if (snapshot.source->line == 0 && view != nullptr && snapshot.pascalFrame < view->frames.size())
    {
        source = PascalSources::Find (*sources, view->frames[snapshot.pascalFrame].position, &range);
    }

    if (source != nullptr)
    {
        snapshot.source->fileId = DebuggerViewSnapshot::SourceState::kFirstPascalFileId + source->id;
        snapshot.source->line   = range->line;
    }

    for (const DebuggerViewSnapshot::BreakpointLine & bp : snapshot.breakpoints)
    {
        std::shared_ptr<const PascalSource>  file;
        PascalBreakSpec                      spec = bp.info.pascalSpec.value_or (PascalBreakSpec());

        if (spec.kind == PascalBreakSpec::Kind::Line)
        {
            file = PascalSources::FindFile (*sources, spec.file);
        }

        if (file != nullptr)
        {
            snapshot.source->breakpointLines.emplace_back (DebuggerViewSnapshot::SourceState::kFirstPascalFileId + file->id, spec.line, bp.id);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::DescribeSymbolSources
//
//  Main, Basic, DOS 3.3 and ProDOS come filled with the ROM's and the
//  systems' entry points; any other table is filled from a file or by hand.
//  A table turned off says so.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> DebuggerViewState::DescribeSymbolSources (const SymbolTable & symbols)
{
    std::vector<std::string>  lines;



    for (int i = 0; i < SymbolTable::kTableCount; i++)
    {
        SymbolTableId                     table   = (SymbolTableId) i;
        size_t                            count   = symbols.GetCount (table);
        const std::vector<std::string>  & origins = symbols.GetOrigins (table);
        std::string                       name    = SymbolTable::ToUpper (ReplyJson::GetSymbolTableName (table));
        std::string                       off     = symbols.IsEnabled (table) ? "" : ", turned off";

        if (count == 0)
        {
            continue;
        }

        if (origins.empty())
        {
            lines.push_back (std::format ("Built-in {} table, {} {}{}", name, count, Utils::GetSingularOrPluralForm ((long long) count, "symbol", "symbols"), off));
            continue;
        }

        for (const std::string & origin : origins)
        {
            lines.push_back (std::format ("{}, in the {} table{}", origin, name, off));
        }
    }

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerViewState::AddSessionStops
//
//  The session's own stops after the table's breakpoints: a read before
//  written, which counts only once the heat map is tracking writes, the
//  unstable opcodes, a video scanline range, and a beam position, each with
//  no id.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerViewState::AddSessionStops (DebugSession & session, DebuggerViewSnapshot & snapshot)
{
    std::optional<std::pair<uint32_t, uint32_t>>  video = session.GetStops().GetBeamBreaks().GetVideoBreak();
    std::optional<uint32_t>                       beam  = session.GetStops().GetBeamBreaks().GetBeamBreak();
    BreakpointInfo                                info;



    info.id      = -1;
    info.enabled = true;

    if (session.GetStops().HasUnwrittenBreak())
    {
        info.kind       = BreakpointKind::UnwrittenRead;
        info.isTracking = session.GetTarget().GetUnwrittenStatus().isTracking;
        snapshot.breakpoints.push_back ({ -1, 0, std::string(), true, info });
    }

    if (session.GetStops().HasUnstableBreak())
    {
        info.kind = BreakpointKind::UnstableOpcode;
        snapshot.breakpoints.push_back ({ -1, 0, std::string(), true, info });
    }

    if (video.has_value())
    {
        info.kind    = BreakpointKind::VideoLine;
        info.address = (Word) video->first;
        info.last    = (Word) video->second;
        snapshot.breakpoints.push_back ({ -1, 0, std::string(), true, info });
    }

    if (beam.has_value())
    {
        info.kind    = BreakpointKind::Beam;
        info.address = (Word) (*beam / VideoTiming::kCyclesPerScanline);
        info.last    = (Word) (*beam % VideoTiming::kCyclesPerScanline);
        snapshot.breakpoints.push_back ({ -1, 0, std::string(), true, info });
    }
}
