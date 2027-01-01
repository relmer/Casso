#include "Pch.h"

#include "Ui/Debugger/Panes/ProfilerPane.h"
#include "Ui/Debugger/SymbolComments.h"
#include "Ui/Debugger/Panes/PaneMenuRows.h"
#include "Ui/Debugger/PascalSourcePlaces.h"
#include "Ui/Debugger/SessionActions.h"

#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"
#include "Debugger/SymbolTable.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerMenuCommand.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/Panes/AddSymbolDialog.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/FlameGraphView.h"
#include "Ui/Debugger/Panes/LogOverview.h"
#include "Ui/Debugger/Panes/ProfileProgress.h"
#include "Ui/Debugger/Panes/ProfileTimeline.h"
#include "Ui/Debugger/ToolbarLabelEntry.h"





//  The profiler bar's entries.
static constexpr int  s_kProfileReset  = 2;
static constexpr int  s_kProfileSave   = 3;
static constexpr int  s_kProfileView   = ProfilerPane::kViewCommand;
static constexpr int  s_kProfilePeriod = ProfilerPane::kPeriodCommand;
static constexpr int  s_kZoomToRegion  = ProfilerPane::kRegionCommand;    // and the next one
static constexpr int  s_kProfileBy     = ProfilerPane::kByCommand;





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::ProfilerPane
//
////////////////////////////////////////////////////////////////////////////////

ProfilerPane::ProfilerPane (const DebuggerPaneParts & parts) :
    ToolListPane     (parts, DebuggerLayout::kProfiler, L"Profiler"),
    m_windowHost     (parts.windowHost),
    m_paneWindow     (parts.window),
    m_paneDialogs    (parts.dialogs),
    m_paneLayout     (parts.layout),
    m_paneRouting    (parts.routing),
    m_paneNavigator  (parts.navigator),
    m_paneCommands   (parts.commands),
    m_paneFocus      (parts.focus),
    m_symbolComments (parts.symbolComments),
    m_latest         (parts.latest),
    m_bar            (parts, DebuggerLayout::kProfiler, L"Profiler commands"),
    m_navigator      (parts, *this)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::~ProfilerPane
//
////////////////////////////////////////////////////////////////////////////////

ProfilerPane::~ProfilerPane() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::GetTimelineRect
//
//  Empty while the timeline isn't drawn.
//
////////////////////////////////////////////////////////////////////////////////

RECT ProfilerPane::GetTimelineRect() const
{
    return (m_timeline != nullptr && m_timeline->IsVisible()) ? m_timeline->GetBounds() : RECT {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::CreateControls
//
//  The list, the timeline and the strip over it, the totals and the flame
//  graph, then the progress bar over them, then the bar, which paints over them all.
//
////////////////////////////////////////////////////////////////////////////////

void ProfilerPane::CreateControls()
{
    ToolListPane::CreateControls();

    m_overview   = m_paneWindow.CreateChild<LogOverview>();
    m_timeline   = m_paneWindow.CreateChild<ProfileTimeline>();
    m_totals     = m_paneWindow.CreateChild<DxuiLabel>();
    m_flameGraph = m_paneWindow.CreateChild<FlameGraphView>();
    m_timeline  ->SetTipFn ([this] (POINT clientPx, DxuiTip & tip) { return TryGetTipAt (clientPx, tip); });
    m_flameGraph->SetTipFn ([this] (POINT clientPx, DxuiTip & tip) { return TryGetTipAt (clientPx, tip); });
    m_flameGraph->SetTipHead ([this] (const ProfileRoutineEntry & routine) { return GetTipHeadWithComment (routine); });
    m_progress   = m_paneWindow.CreateChild<ProfileProgress>();
    m_bar.Create();

    m_totals->SetTextRole  (DxuiTextRole::Muted);
    m_totals->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

    m_flameGraph->SetOnActivate ([this] (const DebugAddress & at) { m_paneNavigator.GoToCodeInBank (at, DebugProcessor::M6502); });
    m_flameGraph->SetOnActivateProcedure ([this] (const PascalPosition & procedure) { ShowProcedure (procedure); });
    m_flameGraph->SetOnSelect   ([this] (size_t routine)  { m_selectedRoutine = routine; });
    m_flameGraph->SetOnZoom     ([this] (size_t node)   { m_navigator.OnFlameZoom (node); });

    m_navigator.SetControls (m_overview, m_timeline, m_flameGraph);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::Configure
//
////////////////////////////////////////////////////////////////////////////////

void ProfilerPane::Configure()
{
    m_list->SetActivateOnDoubleClick (true);
    m_list->SetOnSortColumn          ([this] (int column) { SortBy (column); });

    m_list->SetOnActivateRow ([this] (int row)
    {
        int                                    entry     = (row >= 0 && (size_t) row < m_order.size()) ? (int) m_order[(size_t) row] : row;
        std::shared_ptr<const PascalPosition>  procedure = ProfileRows::GetRowProcedure (m_navigator.GetLists().byOpcode, m_view, entry);
        std::optional<DebugAddress>            address   = ProfileRows::GetRowAddress ((m_view == ProfileRows::View::Addresses) ? m_navigator.GetLists().byAddress : m_navigator.GetLists().byOpcode, m_view, entry);



        if (address.has_value())
        {
            m_paneNavigator.GoToCodeInBank (*address, DebugProcessor::M6502);
        }
        else if (procedure != nullptr)
        {
            ShowProcedure (*procedure);
        }
    });

    SetView (ProfileRows::View::Routines);

    m_bar.Configure();
    m_bar.SetOnPress ([this] { SetViewMenu(); });
    SetBarEntries();
    SetViewMenu();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::AddToDock
//
//  Its bar, in a place the bar is laid out over, over its timeline, over the
//  totals line, over its list or, in the flame graph view, its flame graph.
//  The progress bar is drawn centered over the list or the flame graph while
//  a profile is built, and moves nothing.
//
////////////////////////////////////////////////////////////////////////////////

void ProfilerPane::AddToDock (DxuiDockSite & dock)
{
    auto  isFlame = [this] { return m_view == ProfileRows::View::Flame; };



    m_frame = std::make_unique<DebuggerPaneFrame> (m_title);
    m_frame->AddPart (m_bar.GetSlot(), PaneBarSlot::GetHeightPx);
    m_frame->AddPart (m_overview,      [] (int, const DxuiDpiScaler & scaler) { return scaler.ToPx (LogOverview::kHeightDip); });
    m_frame->AddPart (m_timeline,      [] (int, const DxuiDpiScaler & scaler) { return scaler.ToPx (ProfileTimeline::kHeightDip); });
    m_frame->AddPart (m_totals,        [] (int, const DxuiDpiScaler & scaler) { return scaler.ToPx (kTotalsHeightDip); },
                      [this] { return !m_totals->GetText().empty(); });
    m_frame->AddPart (m_list,          nullptr, [isFlame] { return !isFlame(); });
    m_frame->AddPart (m_flameGraph,    nullptr, isFlame);
    m_frame->AddOverlay (m_progress, kProgressWidthDip, [] (int, const DxuiDpiScaler & scaler) { return scaler.ToPx (ProfileProgress::kHeightDip); },
                         [this] { return m_isBarShown; });

    m_progress->SetDimArea ([this]
    {
        RECT  area = m_overview->GetBounds();

        area.bottom = (m_view == ProfileRows::View::Flame) ? m_flameGraph->GetBounds().bottom : m_list->GetBounds().bottom;
        return (m_isPeriodDue && m_isBarShown) ? std::optional<RECT> (area) : std::nullopt;
    });
    m_frame->SetPartTextAligned (m_totals);
    m_frame->SetPartInsetDip (m_overview,   4);
    m_frame->SetPartInsetDip (m_timeline,   4);
    m_frame->SetPartInsetDip (m_flameGraph, 4);

    dock.AddPane (m_id, m_title, m_frame.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::GetControls
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> ProfilerPane::GetControls() const
{
    return { m_bar.GetSlot(), m_overview, m_timeline, m_totals, m_list, m_flameGraph, m_progress, m_bar.GetBar() };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::SetView
//
//  The flame graph view has no list, so the columns are left as they are.
//
////////////////////////////////////////////////////////////////////////////////

void ProfilerPane::SetView (ProfileRows::View view)
{
    m_view = view;

    //  The flame graph and the list take turns in the pane, so it is laid
    //  out again.
    if (m_frame != nullptr)
    {
        m_frame->Relayout();
        m_paneLayout.Repaint();
    }

    switch (view)
    {
    case ProfileRows::View::Addresses:
        m_list->SetColumns ({ { L"Address", 0, false, DxuiTextHAlign::Left,  true, L"The address of an instruction that ran" },
                              { L"Symbol",  0, false, DxuiTextHAlign::Left,  true, L"The symbol at the address, or the nearest one before it" },
                              { L"Cycles",  0, false, DxuiTextHAlign::Right, true, L"The cycles the instructions at the address took during the period" } });
        break;

    case ProfileRows::View::Routines:
        m_list->SetColumns ({ { L"Routine",  0, false, DxuiTextHAlign::Left,  true, ProfileRows::GetRoutineTip() },
                              { L"Self",     0, false, DxuiTextHAlign::Right, true, ProfileRows::GetSelfTip() },
                              { L"Self %",   0, false, DxuiTextHAlign::Right, true, L"Self as a share of the profile's cycles" },
                              { L"Total",    0, false, DxuiTextHAlign::Right, true, ProfileRows::GetTotalTip() },
                              { L"Total %",  0, false, DxuiTextHAlign::Right, true, L"Total as a share of the profile's cycles" },
                              { L"Calls",    0, false, DxuiTextHAlign::Right, true, ProfileRows::GetCallsTip() },
                              { L"Per call", 0, false, DxuiTextHAlign::Right, true, L"Total divided by calls: the cycles one call takes on average" } });
        break;

    case ProfileRows::View::Tree:
        m_list->SetColumns ({ { L"Routine", 0, false, DxuiTextHAlign::Left,  true, L"Each routine under the routine that called it" },
                              { L"Self",    0, false, DxuiTextHAlign::Right, true, ProfileRows::GetSelfTip() },
                              { L"Total",   0, false, DxuiTextHAlign::Right, true, ProfileRows::GetTotalTip() },
                              { L"Total %", 0, false, DxuiTextHAlign::Right, true, L"Total as a share of the profile's cycles" },
                              { L"Calls",   0, false, DxuiTextHAlign::Right, true, ProfileRows::GetCallsTip() } });
        break;

    case ProfileRows::View::Flame:
        break;

    default:
        m_list->SetColumns ({ { L"Opcode", 0, false, DxuiTextHAlign::Left,  true, L"The instruction's mnemonic" },
                              { L"Mode",   0, false, DxuiTextHAlign::Left,  true, L"The instruction's addressing mode" },
                              { L"Count",  0, false, DxuiTextHAlign::Right, true, L"The times the instruction ran during the period" },
                              { L"Cycles", 0, false, DxuiTextHAlign::Right, true, L"The cycles the instruction took during the period" } });
        break;
    }

    Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::SortBy
//
//  A click on the sorted column turns its order around; a click on another
//  sorts by it, text A first and numbers most first.
//
////////////////////////////////////////////////////////////////////////////////

void ProfilerPane::SortBy (int column)
{
    ProfileRows::Sort  & sort = m_sorts[(size_t) m_view];



    sort.descending = (column == sort.column) ? !sort.descending : !ProfileRows::IsTextColumn (m_view, column);
    sort.column     = column;

    Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::Apply
//
//  A snapshot of a running machine has no profile; the last one read stays.
//  A paused one has the last profile built, which goes where the zoom
//  routes it.
//
////////////////////////////////////////////////////////////////////////////////

void ProfilerPane::Apply (const DebuggerViewSnapshot & snapshot)
{
    ProfileZoom::Target  target    = ProfileZoom::Target::None;
    bool                 isChanged = false;



    m_isBuilding = snapshot.profileProgress.has_value();
    m_progress->SetShare (snapshot.profileProgress.value_or (0.0));

    if (ApplySample (snapshot))
    {
        return;
    }

    isChanged = ApplyPascal (snapshot);

    if (!IsStale (snapshot))
    {
        target = m_navigator.TakeSnapshotProfile (GetProfile (snapshot), (snapshot.profile.has_value() || snapshot.builtProfile == nullptr) ? snapshot.profileByAddress : snapshot.builtProfile->byAddress);
    }

    UpdateBar();

    //  The snapshot's profile has the current symbols; the ones taken before
    //  don't.
    if (snapshot.symbols != nullptr && snapshot.symbols->lookup != nullptr && snapshot.symbols->lookup->GetRevision() != m_symbolRevision)
    {
        m_symbolRevision = snapshot.symbols->lookup->GetRevision();
        m_navigator.SetSymbols (*snapshot.symbols->lookup);
        Refresh();
    }

    if (HasProcedures() != m_hasProcedures)
    {
        m_hasProcedures = !m_hasProcedures;
        SetBarEntries();
        SetViewMenu();
        m_paneLayout.Repaint();
    }

    if (target != ProfileZoom::Target::None || snapshot.isProfiling != m_isOn || isChanged)
    {
        m_isOn = snapshot.isProfiling;
        Refresh();
    }

    m_isPaused  = snapshot.isPaused;
    m_stopCycle = snapshot.history.hasHistory ? std::optional<uint64_t> (snapshot.history.cycle) : std::nullopt;
    BuildIfDue();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::ApplySample
//
//  A walkthrough's sample in place of the machine's profile, with no build
//  requested while it is on screen. The machine's profile is built again after
//  it. Returns whether the snapshot has a sample.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfilerPane::ApplySample (const DebuggerViewSnapshot & snapshot)
{
    if (snapshot.isSampleProfile == m_isSample)
    {
        return m_isSample;
    }

    m_isSample = snapshot.isSampleProfile;
    m_builtCycle.reset();

    if (m_isSample)
    {
        m_navigator.ShowSample (snapshot.profile, snapshot.profileByAddress);
    }
    else
    {
        m_navigator.Clear();
    }

    Refresh();
    return m_isSample;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::GetByLabel
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * ProfilerPane::GetByLabel (bool isByProcedure)
{
    return isByProcedure ? L"Pascal procedures" : L"6502 routines";
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::HasProcedures
//
////////////////////////////////////////////////////////////////////////////////

bool ProfilerPane::HasProcedures() const
{
    return m_navigator.GetLists().byOpcode.has_value() && m_navigator.GetLists().byOpcode->others.has_value();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::ApplyPascal
//
//  The choice between procedures and routines, the identifiers of a listing that was
//  loaded since, and the text of a procedure the user went to. Returns whether the
//  lists changed.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfilerPane::ApplyPascal (const DebuggerViewSnapshot & snapshot)
{
    bool  isChanged = snapshot.isProfileByProcedure != m_isByProcedure;



    if (isChanged)
    {
        m_isByProcedure = snapshot.isProfileByProcedure;
        m_navigator.SetByProcedure (m_isByProcedure);
    }

    if (snapshot.source.has_value() && snapshot.source->pascalSources != m_pascalSources)
    {
        m_pascalSources = snapshot.source->pascalSources;
        m_navigator.SetProcedureNames ([&snapshot] (const PascalPosition & procedure) { return PascalSourcePlaces::FindProcedure (snapshot, procedure).value_or (std::string()); });
        isChanged = true;
    }

    if (m_dueProcedure.has_value() && (ShowSource (*m_dueProcedure) || (int64_t) GetTickCount64() > m_dueUntilMs))
    {
        m_dueProcedure.reset();
    }

    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::ChooseBy
//
////////////////////////////////////////////////////////////////////////////////

void ProfilerPane::ChooseBy (bool isByProcedure)
{
    m_paneCommands.RunAction (SessionActions::GetPascalCommand (isByProcedure ? "PROFILE PROCEDURES" : "PROFILE 6502", m_latest.GetMode()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::ShowSource
//
////////////////////////////////////////////////////////////////////////////////

bool ProfilerPane::ShowSource (const PascalPosition & procedure)
{
    std::optional<PascalSourcePlaces::Line>  line;



    if (m_latest.Get() != nullptr)
    {
        line = PascalSourcePlaces::FindLine (*m_latest.Get(), procedure);
    }

    if (line.has_value())
    {
        m_paneNavigator.OpenSource (line->file, line->line);
    }

    return line.has_value();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::ShowProcedure
//
//  A program with no listing that wasn't stopped in is decompiled first, which the
//  command does.
//
////////////////////////////////////////////////////////////////////////////////

void ProfilerPane::ShowProcedure (const PascalPosition & procedure)
{
    m_dueProcedure.reset();

    if (!ShowSource (procedure))
    {
        m_dueProcedure = procedure;
        m_dueUntilMs   = (int64_t) GetTickCount64() + kSourceWaitMs;
        m_paneCommands.RunAction (SessionActions::GetPascalCommand (std::format ("DECOMPILE {} {}", procedure.segment, procedure.procedure), m_latest.GetMode()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::AddProcedureItem
//
////////////////////////////////////////////////////////////////////////////////

void ProfilerPane::AddProcedureItem (const std::shared_ptr<const PascalPosition> & procedure, PaneMenuItems & items)
{
    if (procedure != nullptr)
    {
        items.push_back ({ L"Go to Pascal source", [this, procedure] { ShowProcedure (*procedure); } });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::IsOfPeriod
//
//  A period longer than history before the build starts at cycle 0, as all of
//  history does.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfilerPane::IsOfPeriod (const CycleRange & range, size_t period)
{
    std::string  argument = std::string (GetPeriods()[period].words).substr (std::size ("HISTORY ") - 1);
    double       seconds  = std::atof (argument.c_str());
    uint64_t     length   = (seconds > 0.0) ? (uint64_t) (seconds * HistoryStatus::kCyclesPerSecond) : UINT64_MAX;



    return range.first == range.second - std::min (range.second, length);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::GetProfile
//
////////////////////////////////////////////////////////////////////////////////

const std::optional<ProfileData> & ProfilerPane::GetProfile (const DebuggerViewSnapshot & snapshot)
{
    return (snapshot.profile.has_value() || snapshot.builtProfile == nullptr) ? snapshot.profile : snapshot.builtProfile->byOpcode;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::IsStale
//
//  Whether a chosen period's profile is due and the snapshot has another's: the
//  one on screen, or a build that ended after the choice and before the chosen
//  period's build began. Once no build has run for a while the snapshot's is
//  taken, so a profile built from the console during the wait is displayed.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfilerPane::IsStale (const DebuggerViewSnapshot & snapshot)
{
    int64_t                             now      = (int64_t) GetTickCount64();
    const std::optional<ProfileData>  & profile  = GetProfile (snapshot);
    bool                                isLatest = profile.has_value() && profile->historyRange.has_value() && !m_navigator.IsTaken (*profile) &&
                                                   (m_cycles.has_value() ? profile->historyRange == m_cycles : IsOfPeriod (*profile->historyRange, m_period));



    if (snapshot.profileProgress.has_value())
    {
        m_lastBuildingMs = now;
    }

    if (!m_isPeriodDue || (!isLatest && now - m_lastBuildingMs < kNoBuildMs))
    {
        return m_isPeriodDue;
    }

    m_isPeriodDue = false;
    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::UpdateBar
//
//  The progress bar comes and goes with a build, or a chosen period's wait for
//  one, that takes kBarDelayMs or more; it is laid out again over the list.
//
////////////////////////////////////////////////////////////////////////////////

void ProfilerPane::UpdateBar()
{
    int64_t  now       = (int64_t) GetTickCount64();
    bool     isWaiting = m_isBuilding || m_isPeriodDue;
    bool     isShown   = false;



    m_waitSinceMs = isWaiting ? m_waitSinceMs.value_or (now) : std::optional<int64_t>();
    isShown       = isWaiting && now - *m_waitSinceMs >= kBarDelayMs;

    if (isShown == m_isBarShown)
    {
        return;
    }

    m_isBarShown = isShown;

    if (m_frame != nullptr)
    {
        m_frame->Relayout();
    }

    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::BuildIfDue
//
//  The chosen period's profile, built at a stop while the pane is open on a
//  stopped machine with history, so the profile appears without the period
//  being chosen again. A stop less than kRebuildCycles from the last build,
//  as a step is, doesn't rebuild the profile. Nothing is built while a
//  walkthrough's sample or the profile of a log's region is on screen.
//
////////////////////////////////////////////////////////////////////////////////

void ProfilerPane::BuildIfDue()
{
    bool      isOpen   = m_frame != nullptr && m_frame->IsVisible();
    uint64_t  distance = 0;



    if (!isOpen || !m_isPaused || m_isBuilding || m_isSample || m_cycles.has_value() || !m_stopCycle.has_value())
    {
        return;
    }

    if (m_builtCycle.has_value())
    {
        distance = (*m_stopCycle > *m_builtCycle) ? *m_stopCycle - *m_builtCycle : *m_builtCycle - *m_stopCycle;

        if (distance < kRebuildCycles)
        {
            return;
        }
    }

    if (!m_isPeriodRead)
    {
        IDebuggerWindowHost  * host = m_windowHost;



        m_period       = GetPeriodIndex ((host != nullptr) ? host->GetDebuggerProfilerPeriod() : std::string());
        m_isPeriodRead = true;
    }

    ShowPeriod (m_period);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::Refresh
//
////////////////////////////////////////////////////////////////////////////////

void ProfilerPane::Refresh()
{
    const std::optional<ProfileData>              & profile  = (m_view == ProfileRows::View::Addresses) ? m_navigator.GetLists().byAddress : m_navigator.GetLists().byOpcode;
    const ProfileRows::Sort                       & sort     = m_sorts[(size_t) m_view];
    bool                                            wasShown = !m_totals->GetText().empty();
    std::vector<std::vector<DxuiListView::Cell>>    cells    = ProfileRows::GetCells (profile, m_view, m_isOn, [this] (const ProfileRoutineEntry & routine) { return GetTipHeadWithComment (routine); });
    std::vector<std::vector<DxuiListView::Cell>>    sorted;



    m_order.clear();

    if (profile.has_value() && m_view != ProfileRows::View::Flame)
    {
        m_order = ProfileRows::GetOrder (*profile, m_view, sort.column, sort.descending);
    }

    if (!m_order.empty() && m_order.size() == cells.size())
    {
        for (size_t entry : m_order)
        {
            sorted.push_back (std::move (cells[entry]));
        }

        cells = std::move (sorted);
    }

    m_list->SetSortIndicator (m_order.empty() ? -1 : sort.column, sort.descending);
    m_list->SetRows          (std::move (cells));

    //  The routine selected in the flame graph is selected once in the
    //  routines or the call tree, at its first node there, the next time
    //  the view is one of those; a row chosen in the list after that stays
    //  chosen.
    for (size_t row = 0; m_selectedRoutine.has_value() && profile.has_value() && row < m_order.size(); row++)
    {
        size_t  entry   = m_order[row];
        bool    isMatch = (m_view == ProfileRows::View::Routines) ? entry == *m_selectedRoutine
                                                     : m_view == ProfileRows::View::Tree && profile->tree[entry].routine == *m_selectedRoutine;

        if (isMatch)
        {
            m_list->SetSelectedRow ((int) row);
            m_selectedRoutine.reset();
            break;
        }
    }

    m_totals->SetText (ProfileRows::GetTotalsText (m_navigator.GetLists().byOpcode));

    if (wasShown != !m_totals->GetText().empty() && m_frame != nullptr)
    {
        m_frame->Relayout();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::RunProfile
//
////////////////////////////////////////////////////////////////////////////////

void ProfilerPane::RunProfile (const char * words)
{
    m_paneCommands.RunAction (SessionActions::GetProfile (words, m_latest.GetMode()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::Save
//
////////////////////////////////////////////////////////////////////////////////

void ProfilerPane::Save()
{
    std::wstring  path = PickSaveFile (L"Text files", L"*.txt", L"txt", L"Profile.txt");



    if (!path.empty())
    {
        RunProfile (std::format ("SAVE \"{}\"", TextEncoding::WideToNarrow (path)).c_str());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::SetBarEntries
//
//  The period drop-down builds the profile of a period of history, Reset
//  starts the counts over, Save writes them to a text file, two buttons zoom to
//  the timeline's region and clear it, and the view drop-down chooses opcodes,
//  addresses, routines, the call tree or the flame graph. All but the
//  drop-downs are glyphs.
//
////////////////////////////////////////////////////////////////////////////////

void ProfilerPane::SetBarEntries()
{
    std::vector<DxuiToolbar::Entry>  entries;
    auto                             add = [this, &entries] (int id, const wchar_t * label, const wchar_t * tip, DxuiToolbar::Kind kind, int group, std::function<void()> dispatch,
                                                             const wchar_t * glyph = nullptr)
    {
        std::shared_ptr<DxuiCommand>  command = std::make_shared<DxuiCommand>();
        DxuiToolbar::Entry            entry;

        command->id       = id;
        command->label    = label;
        command->tip      = tip;
        command->glyph    = glyph;
        command->dispatch = std::move (dispatch);

        entry.command  = command;
        entry.kind     = kind;
        entry.group    = group;
        entry.iconOnly = glyph != nullptr;

        m_commands.push_back (command);
        entries.push_back (std::move (entry));

        return command;
    };
    std::shared_ptr<DxuiCommand>     command;



    m_commands.clear();

    m_showLabel = std::make_unique<ToolbarLabelEntry> (L"Show:");

    {
        DxuiToolbar::Entry  label;

        label.command       = m_showLabel->GetCommand();
        label.custom        = m_showLabel.get();
        label.pinned        = true;
        entries.push_back (std::move (label));
    }

    command            = add (s_kProfilePeriod, L"Last 5 s", L"Build the profile of a period of history", DxuiToolbar::Kind::DropDown, 0, [] {});
    command->labelText = [this] { return m_cycles.has_value() ? std::wstring (L"Region from a log") : std::wstring (GetPeriods()[m_period].label); };

    add (s_kProfileReset, L"Reset",   L"Start the counts over",           DxuiToolbar::Kind::Command, 0, [this] { RunProfile ("RESET"); }, s_kpszMdl2Refresh);
    add (s_kProfileSave,  L"Save...", L"Save the profile to a text file", DxuiToolbar::Kind::Command, 0, [this] { Save(); },            s_kpszMdl2Save);

    command            = add (s_kZoomToRegion, L"Zoom to region", L"Zoom the timeline to the selected region", DxuiToolbar::Kind::Command, 1, [this] { (void) m_navigator.ZoomToRegion(); }, s_kpszMdl2FitPage);
    command->isEnabled = [this] { return m_navigator.GetRegion().has_value(); };

    command            = add (s_kZoomToRegion + 1, L"Clear region", L"Clear the region selected on the timeline", DxuiToolbar::Kind::Command, 1, [this] { (void) m_navigator.ClearRegion(); }, s_kpszMdl2ClearSel);
    command->isEnabled = [this] { return m_navigator.GetRegion().has_value(); };

    command            = add (s_kProfileView, L"Routines", L"Choose the profile's view: routines, the call tree, a flame graph, addresses, or opcodes", DxuiToolbar::Kind::DropDown, 2, [] {});
    command->labelText = [this] { return std::wstring (ProfileRows::GetViewLabel (m_view)); };


    if (m_hasProcedures)
    {
        command            = add (s_kProfileBy, L"Pascal procedures", L"List Pascal procedures or the interpreter's 6502 routines", DxuiToolbar::Kind::DropDown, 2, [] {});
        command->labelText = [this] { return std::wstring (GetByLabel (m_isByProcedure)); };
    }

    m_bar.GetBar()->SetEntries (std::move (entries));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::SetViewMenu
//
//  Built again before the drop-down opens, since the rows have the checks
//  they were built with.
//
////////////////////////////////////////////////////////////////////////////////

void ProfilerPane::SetViewMenu()
{
    std::vector<DxuiPopupMenuItem>  views;



    for (int view = 0; view < ProfileRows::kViewCount; view++)
    {
        views.push_back (DxuiPopupMenuItem::ForCommand (DebuggerMenuCommand::Make (ProfileRows::GetViewLabel ((ProfileRows::View) view), (int) m_view == view,
                                                                                  [this, view] { SetView ((ProfileRows::View) view); })));
    }

    m_bar.GetBar()->SetDropDownItems (s_kProfileView, std::move (views));

    views.clear();

    for (size_t period = 0; period < GetPeriods().size(); period++)
    {
        views.push_back (DxuiPopupMenuItem::ForCommand (DebuggerMenuCommand::Make (GetPeriods()[period].label, m_period == period,
                                                                                  [this, period] { ChoosePeriod (period); })));
    }

    m_bar.GetBar()->SetDropDownItems (s_kProfilePeriod, std::move (views));

    if (m_hasProcedures)
    {
        views.clear();

        for (bool isByProcedure : { true, false })
        {
            views.push_back (DxuiPopupMenuItem::ForCommand (DebuggerMenuCommand::Make (GetByLabel (isByProcedure), m_isByProcedure == isByProcedure,
                                                                                      [this, isByProcedure] { ChooseBy (isByProcedure); })));
        }

        m_bar.GetBar()->SetDropDownItems (s_kProfileBy, std::move (views));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::GetPeriods
//
////////////////////////////////////////////////////////////////////////////////

const std::vector<ProfilerPane::Period> & ProfilerPane::GetPeriods()
{
    static const std::vector<Period>  periods =
    {
        { "HISTORY 5",   L"Last 5 s"            },
        { "HISTORY 10",  L"Last 10 s"           },
        { "HISTORY 60",  L"Last 60 s"           },
        { "HISTORY 300", L"Last 5 min"          },
        { "HISTORY ALL", L"Since history start" },
    };



    return periods;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::GetPeriodIndex
//
//  The period whose HISTORY argument is `argument`, or the first, the last
//  5 seconds, for an empty or unknown one.
//
////////////////////////////////////////////////////////////////////////////////

size_t ProfilerPane::GetPeriodIndex (const std::string & argument)
{
    const std::vector<Period>  & periods = GetPeriods();
    std::string                  words   = "HISTORY " + argument;



    for (size_t period = 0; period < periods.size(); period++)
    {
        if (words == periods[period].words)
        {
            return period;
        }
    }

    return 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::ChoosePeriod
//
//  The user's choice from the period menu, saved for the next session.
//
////////////////////////////////////////////////////////////////////////////////

void ProfilerPane::ChoosePeriod (size_t period)
{
    IDebuggerWindowHost  * host = m_windowHost;



    //  With no history nothing is built, so the profile stays as it is.
    m_isPeriodDue    = m_stopCycle.has_value();
    m_lastBuildingMs = (int64_t) GetTickCount64();

    ShowPeriod (period);

    if (host != nullptr)
    {
        host->SetDebuggerProfilerPeriod (std::string (GetPeriods()[m_period].words).substr (std::size ("HISTORY ") - 1));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::ShowPeriod
//
//  The profile of the period, built from history in the background; the
//  progress bar is up until it is in.
//
////////////////////////////////////////////////////////////////////////////////

void ProfilerPane::ShowPeriod (size_t period)
{
    m_cycles.reset();
    m_period     = std::min (period, GetPeriods().size() - 1);
    m_builtCycle = m_stopCycle;
    m_navigator.Reset();
    RunProfile (GetPeriods()[m_period].words);
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::ShowCycles
//
////////////////////////////////////////////////////////////////////////////////

void ProfilerPane::ShowCycles (uint64_t first, uint64_t last)
{
    m_cycles         = CycleRange { first, last };
    m_isPeriodDue    = m_stopCycle.has_value();
    m_lastBuildingMs = (int64_t) GetTickCount64();
    m_builtCycle     = m_stopCycle;

    m_navigator.Reset();
    RunProfile (std::format ("HISTORY CYCLES {} {}", first, last).c_str());
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::RouteContentMouse
//
//  The timeline takes a drag, which selects a region, and the flame graph a
//  drag, which pans it, and a click on a bar, to zoom or to go to its routine. A
//  press on either, or on the strip over the timeline, focuses it, for its keys.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfilerPane::RouteContentMouse (const DxuiMouseEvent & ev)
{
    bool  isUsed = false;
    bool  isOver = ev.kind != DxuiMouseEventKind::Leave && m_navigator.IsOverTimeline (ev.positionDip);



    //  This is called for every mouse event in the window, so the line at
    //  the pointer is cleared once the pointer is off the timeline. A move is
    //  not consumed, so the tip is drawn too.
    if (m_paneRouting.IsRoutable (m_timeline) && m_timeline->SetPointer (isOver ? std::optional<int> (ev.positionDip.x) : std::nullopt))
    {
        m_paneLayout.Repaint();
    }

    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left && (isOver || m_navigator.IsOverFlameGraph (ev.positionDip)))
    {
        m_paneFocus.FocusControl (isOver ? static_cast<IDxuiControl *> (m_timeline) : m_flameGraph);
    }

    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left && m_navigator.IsOverOverview (ev.positionDip))
    {
        m_paneFocus.FocusControl (m_overview);
    }

    if (m_paneRouting.IsRoutable (m_overview) && m_overview->OnMouse (ev))
    {
        return true;
    }

    if (m_navigator.RouteDrag (ev) || m_navigator.RoutePan (ev))
    {
        return true;
    }

    if (!m_paneRouting.IsRoutable (m_flameGraph) || !m_flameGraph->IsVisible() || !DxuiDockSite::Contains (m_flameGraph->GetBounds(), ev.positionDip))
    {
        return false;
    }

    isUsed = m_flameGraph->OnMouse (ev);

    if (isUsed)
    {
        m_paneLayout.Repaint();
    }

    return isUsed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::Tick
//
//  The profile of a zoomed view or a region is built once it stops changing, and the
//  flame graph's clicked bar marches.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfilerPane::Tick (int64_t nowMs)
{
    bool  isWaiting  = m_navigator.Tick (nowMs);
    bool  isMarching = m_flameGraph != nullptr && m_paneRouting.IsRoutable (m_flameGraph) && m_flameGraph->Animate (nowMs);



    return isWaiting || isMarching;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::RouteEarlyMouse
//
//  The wheel over the timeline or its strip zooms it, with Ctrl or without, rather than
//  the panes' text, and Ctrl+wheel over the flame graph zooms the graph;
//  the mouse's back and forward buttons over the pane move
//  through the zoom's states.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfilerPane::RouteEarlyMouse (const DxuiMouseEvent & ev)
{
    bool  isBackOrForward = ev.kind == DxuiMouseEventKind::Up && (ev.button == DxuiMouseButton::Back || ev.button == DxuiMouseButton::Forward);
    bool  isFlameWheel    = ev.kind == DxuiMouseEventKind::Wheel && (ev.ctrl || ev.shift || ev.wheelHorizontal);



    if (ev.kind == DxuiMouseEventKind::Wheel && (m_navigator.IsOverTimeline (ev.positionDip) || m_navigator.IsOverOverview (ev.positionDip)))
    {
        return m_navigator.ZoomAt (ev);
    }

    if (isFlameWheel && m_navigator.IsOverFlameGraph (ev.positionDip))
    {
        m_navigator.ZoomFlameAt (ev);
        return true;
    }

    if (!isBackOrForward || m_frame == nullptr || !m_paneRouting.IsRoutable (m_timeline) || !m_frame->IsVisible() ||
        !DxuiDockSite::Contains (m_frame->GetBounds(), ev.positionDip))
    {
        return false;
    }

    (void) ((ev.button == DxuiMouseButton::Back) ? m_navigator.GoBack() : m_navigator.GoForward());
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::RouteEditKey
//
//  The keys of the timeline and the flame graph, while a control of the pane has
//  the focus.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfilerPane::RouteEditKey (const DxuiKeyEvent & ev, IDxuiControl * focused)
{
    std::vector<IDxuiControl *>  controls = GetControls();



    return ev.kind == DxuiKeyEventKind::Down && focused != nullptr && std::ranges::contains (controls, focused) && m_navigator.RouteKey (ev, focused);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::TryGetTipAt
//
//  Over the timeline, the frame there; over the flame graph, the routine;
//  each after the hover delay and following the pointer.
//
////////////////////////////////////////////////////////////////////////////////

bool ProfilerPane::TryGetTipAt (POINT clientPx, DxuiTip & tip)
{
    tip.placement = DxuiTip::Placement::FollowPointer;
    tip.isDelayed = true;

    if (m_paneRouting.IsRoutable (m_timeline) && m_timeline->TryGetTipAt (clientPx, tip.text, tip.lineSwatches))
    {
        return true;
    }

    return m_paneRouting.IsRoutable (m_flameGraph) && m_flameGraph->TryGetTipAt (clientPx, tip.text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::AddMenuItems
//
////////////////////////////////////////////////////////////////////////////////

bool ProfilerPane::AddMenuItems (DxuiListView * list, int row, PaneMenuItems & items)
{
    int                          entry   = (row >= 0 && (size_t) row < m_order.size()) ? (int) m_order[(size_t) row] : row;
    std::optional<DebugAddress>  address;



    if (list != m_list)
    {
        return false;
    }

    address = ProfileRows::GetRowAddress ((m_view == ProfileRows::View::Addresses) ? m_navigator.GetLists().byAddress : m_navigator.GetLists().byOpcode, m_view, entry);

    if (address.has_value())
    {
        items.push_back ({ L"Add symbol here...", [this, at = *address] { AddSymbolDialog::Run (m_paneDialogs, m_paneCommands, m_latest.GetMode(), at.GetAddress(), GetSymbolSpace (at)); } });
        PaneMenuRows::AddBookmark (m_latest, m_paneCommands, address->GetAddress(), items);
    }

    AddProcedureItem (ProfileRows::GetRowProcedure (m_navigator.GetLists().byOpcode, m_view, entry), items);
    items.push_back ({ m_isOn ? L"Stop profiling" : L"Start profiling", [this, on = m_isOn] { RunProfile (on ? "OFF" : "ON"); } });
    items.push_back ({ L"Reset",   [this] { RunProfile ("RESET"); } });
    items.push_back ({ L"Save...", [this] { Save(); } });
    AddCopyItem (items);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::AddContentMenuItems
//
//  Over a flame graph bar, Add symbol here... for its routine; Top level
//  has no address to name.
//
////////////////////////////////////////////////////////////////////////////////

void ProfilerPane::AddContentMenuItems (POINT clientPx, PaneMenuItems & items)
{
    std::optional<size_t>  routine;



    if (!m_paneRouting.IsRoutable (m_flameGraph) || !m_flameGraph->IsVisible() || !m_navigator.GetLists().byOpcode.has_value())
    {
        return;
    }

    routine = m_flameGraph->FindRoutineAt (clientPx);

    if (routine.has_value() && *routine < m_navigator.GetLists().byOpcode->routines.size() && m_navigator.GetLists().byOpcode->routines[*routine].procedure != nullptr)
    {
        AddProcedureItem (m_navigator.GetLists().byOpcode->routines[*routine].procedure, items);
    }
    else if (routine.has_value() && *routine < m_navigator.GetLists().byOpcode->routines.size() && m_navigator.GetLists().byOpcode->routines[*routine].kind != RoutineKind::Top)
    {
        items.push_back ({ L"Add symbol here...", [this, at = m_navigator.GetLists().byOpcode->routines[*routine].GetAt()] { AddSymbolDialog::Run (m_paneDialogs, m_paneCommands, m_latest.GetMode(), at.GetAddress(), GetSymbolSpace (at)); } });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::GetSymbolSpace
//
//  The bank a symbol added at an address is in, empty for one that every bank
//  has.
//
////////////////////////////////////////////////////////////////////////////////

std::string ProfilerPane::GetSymbolSpace (const DebugAddress & at)
{
    return (at.GetSpace() == DebugAddressSpace::Bank) ? at.GetWord() : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane::GetTipHeadWithComment
//
////////////////////////////////////////////////////////////////////////////////

std::string ProfilerPane::GetTipHeadWithComment (const ProfileRoutineEntry & routine) const
{
    std::string  head    = routine.GetTipHead();
    std::string  comment = (routine.kind != RoutineKind::Top && routine.procedure == nullptr && !routine.symbol.empty()) ? m_symbolComments.GetComment (m_latest.Get(), m_windowHost, routine.address, routine.symbol) : std::string();



    return comment.empty() ? head : head + "\n" + comment;
}
