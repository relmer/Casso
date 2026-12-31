#include "Pch.h"

#include "Ui/Debugger/Panes/EventLogControllers.h"

#include "Core/UnicodeSymbols.h"
#include "Debugger/SymbolTable.h"
#include "Ui/AppleKeyText.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerMenuCommand.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/DiskGraphPart.h"
#include "Ui/Debugger/Panes/DiskLogPane.h"
#include "Ui/Debugger/Panes/DiskLogText.h"
#include "Ui/Debugger/Panes/InputLogPane.h"
#include "Ui/Debugger/Panes/IoLogPane.h"
#include "Ui/Debugger/Panes/LogGraphPart.h"
#include "Ui/Debugger/Panes/LogHexPart.h"
#include "Ui/Debugger/Panes/SoundGraphPart.h"
#include "Ui/Debugger/Panes/VideoFrameModes.h"
#include "Ui/Debugger/Panes/VideoGraphPart.h"
#include "Ui/Debugger/ToolbarBoxEntry.h"
#include "Ui/Debugger/DebuggerActions.h"
#include "Ui/Debugger/SessionActions.h"
#include "Core/TextEncoding.h"
#include "Seams/IHostDialogs.h"





//  The event log bars' entries.
static constexpr int  s_kInputPair0        = 8;
static constexpr int  s_kInputPair1        = 9;
static constexpr int  s_kIoLogClear        = 10;
static constexpr int  s_kIoLogSave         = 11;
static constexpr int  s_kVideoRepeats      = 12;
static constexpr int  s_kVideoReads        = 13;
static constexpr int  s_kLogGraph          = 14;
static constexpr int  s_kLogGraphZoomIn    = 15;
static constexpr int  s_kLogGraphZoomOut   = 16;
static constexpr int  s_kLogGraphRegion    = 17;    // and the next one
static constexpr int  s_kLogGraphLanes     = 19;
static constexpr int  s_kLogGraphProfile   = 60;

//  How far a warning or error row's fill is from the list's background
//  toward the theme's warning or error color.
static constexpr float  s_kSeverityTint = 0.25f;

//  The device panels of a machine with a drive the disk log lists.
static constexpr std::string_view  s_kDrivePanels[] = { "disk", "hard-disks", "floppy35", "apple3.disk" };





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::EventLogController
//
////////////////////////////////////////////////////////////////////////////////

EventLogController::EventLogController (const DebuggerPaneParts & parts, std::wstring id, std::wstring title, DebugLogKind kind) :
    m_paneWindow  (parts.window),
    m_paneDialogs (parts.dialogs),
    m_paneLayout  (parts.layout),
    m_paneRouting (parts.routing),
    m_paneNavigator (parts.navigator),
    m_look        (parts.look),
    m_windowHost  (parts.windowHost),
    m_id          (id),
    m_title       (std::move (title)),
    m_kind        (kind),
    m_bar         (parts, std::move (id), L"Event log commands")
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::~EventLogController
//
////////////////////////////////////////////////////////////////////////////////

EventLogController::~EventLogController() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::CreateListAndBar
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::CreateListAndBar()
{
    m_list = m_paneWindow.CreateChild<DxuiListView>();
    m_bar.Create();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::ConfigureColumnFilters
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::ConfigureColumnFilters()
{
    m_list->SetOnHeaderFilter ([this] (int column, RECT chevron)
    {
        RECT  bounds = m_list->GetBounds();



        ShowColumnFilter ((size_t) column, RECT { bounds.left + chevron.left, bounds.top + chevron.top, bounds.left + chevron.right, bounds.top + chevron.bottom });
    });

    ShowFilterState();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::ShowFilterState
//
//  A chevron on each heading that filters, and the funnel on each that does.
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::ShowFilterState()
{
    IEventLogFilter  * filters = GetColumnFilters();



    for (size_t column = 0; filters != nullptr && column < m_list->GetColumnCount(); column++)
    {
        m_list->SetColumnFilter (column, filters->GetFilterKind (column) != IEventLogFilter::Kind::None, filters->IsFiltered (column));
    }

    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::ShowColumnFilter
//
//  Opens the column's filter under its heading's chevron.
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::ShowColumnFilter (size_t column, RECT chevronPx)
{
    std::vector<DxuiPopupMenuItem>  items;



    m_filterCommands.clear();
    items = GetColumnFilterItems (m_list, column, m_filterCommands);

    if (!items.empty() && m_paneWindow.GetPopupHost() != nullptr)
    {
        DxuiContextMenu::ShowUnder (*m_paneWindow.GetPopupHost(), chevronPx, std::move (items));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::GetColumnFilterItems
//
//  A column of values lists each value its events show, checked while the
//  list shows it; a check filters at once and leaves the menu open, as File
//  Explorer's does. A column of numbers offers the comparisons, and one of
//  text the text it contains or doesn't. Clear filter
//  ends the column's filter.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> EventLogController::GetColumnFilterItems (
    DxuiListView                               * list,
    size_t                                       column,
    std::vector<std::shared_ptr<DxuiCommand>>  & commands)
{
    static constexpr std::pair<IEventLogFilter::Op, const wchar_t *>  s_kComparisons[] =
    {
        { IEventLogFilter::Op::Less,    L"Less than..."    },
        { IEventLogFilter::Op::Greater, L"Greater than..." },
        { IEventLogFilter::Op::Equal,   L"Equal to..."     },
        { IEventLogFilter::Op::Between, L"Between..."      },
    };
    IEventLogFilter                 * filters = GetColumnFilters();
    std::vector<DxuiPopupMenuItem>    items;



    if (filters == nullptr || list != m_list)
    {
        return items;
    }

    if (filters->GetFilterKind (column) == IEventLogFilter::Kind::Values)
    {
        for (const std::wstring & value : filters->GetFilterValues (column))
        {
            std::shared_ptr<DxuiCommand>  command = std::make_shared<DxuiCommand>();

            command->label         = value;
            command->keepsMenuOpen = true;
            command->checkBox      = true;
            command->isChecked     = [filters, column, value]() { return filters->IsValueChecked (column, value); };
            command->dispatch      = [this, filters, column, value]()
            {
                filters->ToggleValue (column, value);
                ShowFilterState();
                SaveOptions();
            };

            items.push_back (DxuiPopupMenuItem::ForCommand (command));
            commands.push_back (std::move (command));
        }
    }
    else if (filters->GetFilterKind (column) == IEventLogFilter::Kind::Compare)
    {
        for (const auto & [op, label] : s_kComparisons)
        {
            commands.push_back (DebuggerMenuCommand::Make (label, [this, column, op] { AskComparison (column, op); }));
            items.push_back (DxuiPopupMenuItem::ForCommand (commands.back()));
        }
    }
    else if (filters->GetFilterKind (column) == IEventLogFilter::Kind::Text)
    {
        commands.push_back (DebuggerMenuCommand::Make (L"Contains...", [this, column] { AskTextMatch (column, false); }));
        items.push_back (DxuiPopupMenuItem::ForCommand (commands.back()));
        commands.push_back (DebuggerMenuCommand::Make (L"Doesn't contain...", [this, column] { AskTextMatch (column, true); }));
        items.push_back (DxuiPopupMenuItem::ForCommand (commands.back()));
    }

    if (filters->IsFiltered (column))
    {
        items.push_back (DxuiPopupMenuItem::ForSeparator());
        commands.push_back (DebuggerMenuCommand::Make (L"Clear filter", [this, filters, column]
        {
            filters->ClearFilter (column);
            ShowFilterState();
            SaveOptions();
        }));
        items.push_back (DxuiPopupMenuItem::ForCommand (commands.back()));
    }

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::AskComparison
//
//  The number, or for Between the two, typed as the column shows them.
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::AskComparison (size_t column, IEventLogFilter::Op op)
{
    IEventLogFilter               * filters    = GetColumnFilters();
    std::wstring                    heading    = (column < m_list->GetColumnCount()) ? m_list->GetColumnAt (column).title : std::wstring();
    bool                            isBetween  = op == IEventLogFilter::Op::Between;
    IEventLogFilter::Comparison     comparison;
    std::optional<std::wstring>     typed;
    std::vector<std::wstring>       parts;
    auto                            split      = [] (const std::wstring & text)
    {
        size_t  at = text.find (L" to ");



        return (at == std::wstring::npos) ? std::vector<std::wstring> { text } : std::vector<std::wstring> { text.substr (0, at), text.substr (at + 4) };
    };



    if (filters == nullptr)
    {
        return;
    }

    typed = m_paneDialogs.RunTextDialog (std::format (L"Filter by {}", GetInSentence (heading)), isBetween ? L"From and to" : L"Value",
                                  isBetween ? L"100 to 200" : L"as the column shows it",
                                  [filters, column, isBetween, split] (const std::wstring & text, std::wstring & error)
    {
        std::vector<std::wstring>  each = split (text);
        bool                       isOk = each.size() == (isBetween ? 2u : 1u);



        for (const std::wstring & part : each)
        {
            isOk = isOk && filters->ParseFilterNumber (column, part).has_value();
        }

        error = isOk ? std::wstring() : (isBetween ? L"Type two values as the column shows them, as 100 to 200." : L"Type a value as the column shows it.");
        return isOk;
    });

    if (!typed.has_value())
    {
        return;
    }

    parts            = split (*typed);
    comparison.op    = op;
    comparison.first = filters->ParseFilterNumber (column, parts[0]).value_or (0);
    comparison.last  = isBetween ? filters->ParseFilterNumber (column, parts[1]).value_or (0) : comparison.first;

    if (comparison.last < comparison.first)
    {
        std::swap (comparison.first, comparison.last);
    }

    filters->SetComparison (column, comparison);
    ShowFilterState();
    SaveOptions();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::AskTextMatch
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::AskTextMatch (size_t column, bool isExcluded)
{
    IEventLogFilter              * filters = GetColumnFilters();
    std::wstring                   heading = (column < m_list->GetColumnCount()) ? m_list->GetColumnAt (column).title : std::wstring();
    std::optional<std::wstring>    typed;



    if (filters == nullptr)
    {
        return;
    }

    typed = m_paneDialogs.RunTextDialog (std::format (L"Filter by {}", GetInSentence (heading)), isExcluded ? L"Doesn't contain" : L"Contains", L"any part of the text",
                                         [] (const std::wstring & text, std::wstring & error)
    {
        error = text.empty() ? L"Type the text to look for." : L"";
        return !text.empty();
    });

    if (typed.has_value())
    {
        filters->SetTextMatch (column, { *typed, isExcluded });
        ShowFilterState();
        SaveOptions();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::ConfigureBar
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::ConfigureBar()
{
    m_bar.Configure();
    m_bar.SetOnPress ([this] { SetMenus(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::LoadOptions
//
//  The pane's filters and columns, and whether it was ever opened, from the
//  host's options text.
//
////////////////////////////////////////////////////////////////////////////////

std::string EventLogController::LoadOptions()
{
    IDebuggerWindowHost  * windowHost = GetWindowHost();
    std::string            text       = (windowHost != nullptr) ? windowHost->GetDebuggerEventLogOptions (m_kind) : std::string();



    SetOptionsText (text);
    m_isOpened = text.find ("open=1") != std::string::npos;

    if (m_groups != nullptr)
    {
        m_groups->SetEveryRowShown (text.find (";everyEntry=1") != std::string::npos);
    }

    if (GetColumnFilters() != nullptr)
    {
        GetColumnFilters()->SetFilterText (text);
        ShowFilterState();
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::SaveOptions
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::SaveOptions()
{
    IDebuggerWindowHost  * windowHost = GetWindowHost();



    if (windowHost != nullptr)
    {
        windowHost->SetDebuggerEventLogOptions (m_kind, GetOptionsText() + (GetColumnFilters() != nullptr ? ";" + GetColumnFilters()->GetFilterText() : std::string()) +
                                                        ((m_groups != nullptr && m_groups->IsEveryRowShown()) ? ";everyEntry=1" : "") + (m_isOpened ? ";open=1" : ""));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::AddEntry
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<DxuiCommand> EventLogController::AddEntry (
    std::vector<DxuiToolbar::Entry>  & entries,
    int                                id,
    const wchar_t                    * label,
    const wchar_t                    * tip,
    DxuiToolbar::Kind                  kind,
    int                                group)
{
    std::shared_ptr<DxuiCommand>  command = std::make_shared<DxuiCommand>();
    DxuiToolbar::Entry            entry;



    command->id       = id;
    command->label    = label;
    command->tip      = tip;
    command->dispatch = [] {};

    entry.command = command;
    entry.kind    = kind;
    entry.group   = group;

    m_commands.push_back (command);
    entries.push_back (std::move (entry));

    return command;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::AddHexEntry
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<DxuiCommand> EventLogController::AddHexEntry (std::vector<DxuiToolbar::Entry> & entries)
{
    static constexpr int  kHexEntry = 22;



    return AddEntry (entries, kHexEntry, L"Hex view", L"Show the selected rows' bytes in a hex view under the list", DxuiToolbar::Kind::Toggle, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::ConfigureGroups
//
//  The list is at the same row after one opens or closes, and doesn't move to
//  its end.
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::ConfigureGroups (ILogGroups & groups)
{
    m_groups = &groups;

    m_list->SetOnTreeToggled ([this] (int row, bool isOpen)
    {
        DxuiListView::ScrollPlace  place = m_list->GetScrollPlace();



        m_groups->OpenGroup    (row, isOpen);
        m_groups->Refresh();
        m_list->SetScrollPlace (place);
        m_paneLayout.Repaint();
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::AddGroupEntry
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::AddGroupEntry (std::vector<DxuiToolbar::Entry> & entries)
{
    static constexpr int          kGroupEntry = 25;
    std::shared_ptr<DxuiCommand>  command     = AddEntry (entries, kGroupEntry, L"Group entries", L"Show entries that are parts of one thing on one row",
                                                          DxuiToolbar::Kind::Toggle, 0);



    command->isChecked = [this] { return !m_groups->IsEveryRowShown(); };
    command->isEnabled = [this] { return m_groups->HasGroups(); };
    command->dispatch  = [this]
    {
        m_groups->SetEveryRowShown (!m_groups->IsEveryRowShown());
        m_groups->Refresh();
        SaveOptions();
        m_paneLayout.Repaint();
    };
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::AddGraphEntries
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::AddGraphEntries (std::vector<DxuiToolbar::Entry> & entries, const wchar_t * tip)
{
    std::shared_ptr<DxuiCommand>  command;



    command            = AddEntry (entries, s_kLogGraph, L"Graph", tip, DxuiToolbar::Kind::Toggle, 1);
    command->isChecked = [this] { return m_laneGraph->IsShown(); };
    command->dispatch  = [this]
    {
        m_laneGraph->Show  (!m_laneGraph->IsShown());
        OnGraphChanged();
        m_paneLayout.RelayoutDock();
        m_paneLayout.Repaint();
    };

    command            = AddEntry (entries, s_kLogGraphZoomIn, L"Zoom in", L"Show half as much time", DxuiToolbar::Kind::Command, 1);
    command->glyph     = s_kpszMdl2ZoomIn;
    command->isEnabled = [this] { return m_laneGraph->IsShown(); };
    command->dispatch  = [this] { (void) m_laneGraph->Zoom (true); };
    entries.back().iconOnly = true;

    command            = AddEntry (entries, s_kLogGraphZoomOut, L"Zoom out", L"Show twice as much time", DxuiToolbar::Kind::Command, 1);
    command->glyph     = s_kpszMdl2ZoomOut;
    command->isEnabled = [this] { return m_laneGraph->IsShown(); };
    command->dispatch  = [this] { (void) m_laneGraph->Zoom (false); };
    entries.back().iconOnly = true;

    AddRegionEntries (entries, s_kLogGraphRegion, m_laneGraph->GetNavigator());

    AddLaneEntry (entries, L"Choose the lanes in the graph");
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::AddLaneEntry
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::AddLaneEntry (std::vector<DxuiToolbar::Entry> & entries, const wchar_t * tip)
{
    std::shared_ptr<DxuiCommand>  command = AddEntry (entries, s_kLogGraphLanes, L"Lanes", tip, DxuiToolbar::Kind::DropDown, 1);



    command->isEnabled = [this] { return IsGraphShown(); };
    m_isLaneMenuDue    = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::SetLaneMenu
//
//  A check box for each lane, which doesn't close the menu, Show all lanes, and a
//  check box for each other log, which adds its lanes to the graph.
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::SetLaneMenu()
{
    std::vector<DxuiPopupMenuItem>  items;
    std::shared_ptr<DxuiCommand>    all    = std::make_shared<DxuiCommand>();
    std::vector<std::wstring>       names  = GetMenuLanes();
    SharedLogLanes                * shared = GetSharedLanes();
    auto                            add    = [&items] (std::wstring label, std::function<bool()> isChecked, std::function<void()> dispatch)
    {
        std::shared_ptr<DxuiCommand>  command = std::make_shared<DxuiCommand>();

        command->label         = std::move (label);
        command->keepsMenuOpen = true;
        command->checkBox      = true;
        command->isChecked     = std::move (isChecked);
        command->dispatch      = std::move (dispatch);

        items.push_back (DxuiPopupMenuItem::ForCommand (std::move (command)));
    };



    if (shared == nullptr || (!m_isLaneMenuDue && m_menuLanes == names))
    {
        return;
    }

    m_isLaneMenuDue = false;
    m_menuLanes     = std::move (names);

    for (const std::wstring & name : m_menuLanes)
    {
        add (name, [this, name] { return IsMenuLaneShown (name); }, [this, name] { ShowMenuLane (name, !IsMenuLaneShown (name)); });
    }

    if (!items.empty())
    {
        items.push_back (DxuiPopupMenuItem::ForSeparator());
    }

    all->label         = L"Show all lanes";
    all->keepsMenuOpen = true;
    all->isEnabled     = [this] { return HasHiddenLanes(); };
    all->dispatch      = [this] { ShowAllLanes(); };

    items.push_back (DxuiPopupMenuItem::ForCommand (std::move (all)));
    items.push_back (DxuiPopupMenuItem::ForSeparator());

    for (const ILogLaneSource * source : shared->GetSources())
    {
        add (std::format (L"Lanes from the {} log", source->GetLaneLogTitle()), [shared, source] { return shared->IsAdded (*source); },
             [this, shared, source] { AddLog (*source, !shared->IsAdded (*source)); });
    }

    m_bar.GetBar()->SetDropDownItems (s_kLogGraphLanes, std::move (items));
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::AddContentMenuItems
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::AddContentMenuItems (POINT clientPx, PaneMenuItems & items)
{
    if (m_laneGraph != nullptr)
    {
        m_laneGraph->AddMenuItems (clientPx, items);
        AddProfileItem            (m_laneGraph->GetNavigator(), items);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::AddProfileItem
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::AddProfileItem (const CommGraphNavigator & navigator, PaneMenuItems & items)
{
    std::optional<CommGraphNavigator::Range>  region = navigator.GetRegion();



    if (region.has_value() && IsGraphShown())
    {
        items.emplace_back (L"Show region in Profiler", [this, region] { m_paneNavigator.ShowProfile (region->first, region->second); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController lanes
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring>   EventLogController::GetMenuLanes() const                                          { return (m_laneGraph != nullptr) ? m_laneGraph->GetLaneNames() : std::vector<std::wstring>(); }
bool                        EventLogController::IsMenuLaneShown (const std::wstring & name) const             { return m_laneGraph->IsLaneShown (name); }
void                        EventLogController::ShowMenuLane    (const std::wstring & name, bool isShown)     { m_laneGraph->ShowLane (name, isShown); }
bool                        EventLogController::HasHiddenLanes() const                                        { return m_laneGraph->HasHiddenLanes(); }
void                        EventLogController::ShowAllLanes()                                                { m_laneGraph->ShowAllLanes(); }
void                        EventLogController::AddLog          (const ILogLaneSource & source, bool isAdded) { m_laneGraph->AddLog (source, isAdded); }
SharedLogLanes            * EventLogController::GetSharedLanes() const                                        { return (m_laneGraph != nullptr) ? &m_laneGraph->GetShared() : nullptr; }
bool                        EventLogController::IsGraphShown() const                                          { return m_laneGraph != nullptr && m_laneGraph->IsShown(); }
ILogLaneSource            * EventLogController::GetLaneSource()                                               { return (GetCycles() != nullptr) ? this : nullptr; }
const char                * EventLogController::GetLaneLogName() const                                        { return GetDebugLogName (m_kind); }
uint64_t                    EventLogController::GetLaneRevision() const                                       { return GetCycles()->GetRevision(); }
std::optional<uint64_t>     EventLogController::GetFirstLaneCycle() const                                     { return GetCycles()->GetFirstCycle(); }
void                        EventLogController::RequestLanes    (uint64_t first)                              { GetCycles()->RequestFrom (first); }





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::GetLaneLogTitle
//
//  The log's title in the middle of a sentence: "sound" for "Sound log", and
//  "DOS" for "DOS log".
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EventLogController::GetLaneLogTitle() const
{
    return GetInSentence (m_title.substr (0, m_title.rfind (L' ')));
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::GetInSentence
//
//  A title in the middle of a sentence: its first letter is lowercase unless
//  the title begins with an abbreviation, as PC does.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EventLogController::GetInSentence (std::wstring title)
{
    if (title.size() > 1 && iswlower (title[1]))
    {
        title[0] = (wchar_t) towlower (title[0]);
    }

    return title;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::SetLaneSources
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::SetLaneSources (const std::vector<ILogLaneSource *> & sources)
{
    std::vector<ILogLaneSource *>  others = sources;



    if (GetSharedLanes() != nullptr)
    {
        std::erase (others, static_cast<ILogLaneSource *> (this));
        GetSharedLanes()->SetSources (std::move (others));
        m_isLaneMenuDue = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::UseLanes
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::UseLanes (const void * user, bool isUsed)
{
    if (isUsed)
    {
        m_laneUsers.insert (user);
    }
    else
    {
        m_laneUsers.erase (user);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::UpdateUse
//
////////////////////////////////////////////////////////////////////////////////

bool EventLogController::UpdateUse (bool isWindowVisible, bool isPaneOpen)
{
    if (GetSharedLanes() != nullptr)
    {
        GetSharedLanes()->SetInUse (isWindowVisible && isPaneOpen && IsGraphShown());
    }

    return isWindowVisible && (isPaneOpen || !m_laneUsers.empty());
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::AddRegionEntries
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::AddRegionEntries (std::vector<DxuiToolbar::Entry> & entries, int firstId, CommGraphNavigator & navigator)
{
    std::shared_ptr<DxuiCommand>  command;



    command            = AddEntry (entries, firstId, L"Zoom to region", L"Zoom the graph to the selected region", DxuiToolbar::Kind::Command, 1);
    command->glyph     = s_kpszMdl2FitPage;
    command->isEnabled = [&navigator] { return navigator.GetRegion().has_value(); };
    command->dispatch  = [&navigator] { (void) navigator.ZoomToRegion(); };
    entries.back().iconOnly = true;

    command            = AddEntry (entries, firstId + 1, L"Clear region", L"Clear the region selected on the graph", DxuiToolbar::Kind::Command, 1);
    command->glyph     = s_kpszMdl2ClearSel;
    command->isEnabled = [&navigator] { return navigator.GetRegion().has_value(); };
    command->dispatch  = [&navigator] { (void) navigator.ClearRegion(); };
    entries.back().iconOnly = true;

    command            = AddEntry (entries, s_kLogGraphProfile, L"Show region in Profiler", L"Open the Profiler with the selected region's cycles", DxuiToolbar::Kind::Command, 1);
    command->glyph     = s_kpszMdl2Stopwatch;
    command->isEnabled = [&navigator] { return navigator.GetRegion().has_value(); };
    command->dispatch  = [this, &navigator] { m_paneNavigator.ShowProfile (navigator.GetRegion()->first, navigator.GetRegion()->second); };
    entries.back().iconOnly = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::OnGraphChanged
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::OnGraphChanged()
{
    UpdateMinimum();
    SaveOptions();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::GetMinimumDip
//
////////////////////////////////////////////////////////////////////////////////

int EventLogController::GetMinimumDip() const
{
    return (m_laneGraph != nullptr) ? m_laneGraph->GetMinimumDip() : kMinListDip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::UpdateMinimum
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::UpdateMinimum()
{
    if (m_frame != nullptr)
    {
        m_frame->SetMinFillDip (GetMinimumDip());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::GetGraphOptions
//
////////////////////////////////////////////////////////////////////////////////

std::string EventLogController::GetGraphOptions() const
{
    return (m_laneGraph != nullptr) ? m_laneGraph->GetOptionsText() : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::SetGraphOptions
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::SetGraphOptions (const std::string & text)
{
    if (m_laneGraph != nullptr)
    {
        m_laneGraph->SetOptionsText (text);
        UpdateMinimum();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController mouse and zoom
//
//  A log with no graph here has no use for them.
//
////////////////////////////////////////////////////////////////////////////////

bool EventLogController::RouteEarlyMouse   (const DxuiMouseEvent & ev)            { return m_laneGraph != nullptr && m_laneGraph->RouteEarlyMouse (ev, m_frame.get()); }
bool EventLogController::RouteContentMouse (const DxuiMouseEvent & ev)            { return m_laneGraph != nullptr && m_laneGraph->RouteMouse (ev); }
bool EventLogController::RouteMiddleMouse  (const DxuiMouseEvent & ev)            { return m_laneGraph != nullptr && m_laneGraph->RouteMiddleMouse (ev); }
bool EventLogController::ZoomContent       (float notches, std::optional<POINT>)  { return m_laneGraph != nullptr && m_laneGraph->Zoom (notches > 0.0f); }
bool EventLogController::ResetContentZoom()                                      { return m_laneGraph != nullptr && m_laneGraph->ResetZoom(); }





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::RepaintGroups
//
//  A row already in the list has new text once entries are added to it.
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::RepaintGroups()
{
    if (m_groups != nullptr && m_groups->TakeGroupChange())
    {
        m_paneLayout.Repaint();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::Open
//
//  The pane opened for good, with its options: it comes back open with the
//  window.
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::Open()
{
    if (!m_isOpened)
    {
        m_isOpened = true;
        SaveOptions();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::GetContent
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * EventLogController::GetContent() const
{
    return m_frame.get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::Apply
//
//  What a frame's rows depend on of the machine: the position it has been
//  taken back to, whether it is a //c, and whether it has a disk
//  drive, which a machine with no panel for one has not.
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::Apply (const DebuggerViewSnapshot & snapshot)
{
    m_shownBefore = snapshot.history.isBehindLive ? snapshot.history.position : UINT64_MAX;
    m_isTwoC      = snapshot.machine.find ("2c") != std::string::npos || snapshot.machine.find ("//c") != std::string::npos;
    m_isApple3    = std::ranges::any_of (snapshot.panels, [] (const DebuggerViewSnapshot::PanelInfo & panel) { return panel.id == "apple3.memory"; });
    m_hasDisk     = std::ranges::any_of (snapshot.panels, [] (const DebuggerViewSnapshot::PanelInfo & panel) { return std::ranges::contains (s_kDrivePanels, panel.id); });

    if (snapshot.symbols != nullptr && snapshot.symbols->lookup != m_symbols)
    {
        m_symbols = snapshot.symbols->lookup;
        m_paneLayout.Repaint();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::FindSymbol
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EventLogController::FindSymbol (Word address) const
{
    constexpr Word  kMaxBack = 0xFF;
    std::string     name;



    return (m_symbols != nullptr && m_symbols->TryFindNearestName (address, kMaxBack, name)) ? TextEncoding::NarrowToWide (name) : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::OnProjectSwitched
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::OnProjectSwitched()
{
    (void) LoadOptions();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::OnWindowClose
//
//  The log's column widths, which a drag changes without a notice; and the
//  machine's thread stops sending deltas until the window opens.
//
////////////////////////////////////////////////////////////////////////////////

void EventLogController::OnWindowClose()
{
    SaveOptions();
    SetModelShown (false);
    (void) UpdateUse (false, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::CopyRows
//
//  The log's selected rows, or every row in its list, to the clipboard.
//
////////////////////////////////////////////////////////////////////////////////

bool EventLogController::CopyRows (bool isAll)
{
    DxuiClipboard::SetText (m_paneRouting.GetOwnerHwnd(), AppleKeyText::ToWords (GetModelText (!isAll)));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::RouteEditKey
//
//  Ctrl+C in the log's list copies its selected rows. The graph's keys work
//  from anywhere in the pane.
//
////////////////////////////////////////////////////////////////////////////////

bool EventLogController::RouteEditKey (const DxuiKeyEvent & ev, IDxuiControl * focused)
{
    std::vector<IDxuiControl *>  controls = GetControls();
    bool                         isInPane = focused != nullptr && std::ranges::find (controls, focused) != controls.end();



    if (m_laneGraph != nullptr && isInPane && m_laneGraph->RouteKey (ev, focused))
    {
        return true;
    }

    return ev.kind == DxuiKeyEventKind::Down && ev.ctrl && !ev.alt && !ev.shift && ev.vk == 'C' && focused == m_list && CopyRows (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::AddMenuItems
//
//  Copy for the selected rows, and Copy all rows.
//
////////////////////////////////////////////////////////////////////////////////

bool EventLogController::AddMenuItems (DxuiListView * list, int, PaneMenuItems & items)
{
    if (list != m_list)
    {
        return false;
    }

    items.push_back ({ L"Copy",          [this] { (void) CopyRows (false); } });
    items.push_back ({ L"Copy all rows", [this] { (void) CopyRows (true);  } });
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EventLogController::AddColumnMenuItems
//
//  A check for each column. The text column is always in the list, so its
//  check is dimmed.
//
////////////////////////////////////////////////////////////////////////////////

bool EventLogController::AddColumnMenuItems (DxuiListView * list, std::vector<std::shared_ptr<DxuiCommand>> & commands)
{
    size_t  column = 0;



    if (list != m_list)
    {
        return false;
    }

    for (column = 0; column < list->GetColumnCount(); column++)
    {
        size_t  each = column;

        commands.push_back (DebuggerMenuCommand::Make (list->GetColumnAt (column).title, list->IsColumnVisible (column), [this, list, each]
        {
            list->SetColumnVisible (each, !list->IsColumnVisible (each));
            SaveOptions();
        }));

        if (column == GetTextColumn())
        {
            commands.back()->isEnabled = [] { return false; };
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogController::DiskLogController
//
////////////////////////////////////////////////////////////////////////////////

DiskLogController::DiskLogController (const DebuggerPaneParts & parts) :
    EventLogController (parts, DebuggerLayout::kDiskLog, L"Disk log", DebugLogKind::Disk),
    m_paneWindow (parts.window),
    m_paneBars (parts.bars),
    m_paneRouting (parts.routing),
    m_panePlaces (parts.places),
    m_hex (std::make_unique<LogHexPart> (parts))
{
    std::unique_ptr<DiskGraphPart>  graph = std::make_unique<DiskGraphPart> (parts);



    m_diskGraph = graph.get();
    m_laneGraph = std::move (graph);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogController::~DiskLogController
//
////////////////////////////////////////////////////////////////////////////////

DiskLogController::~DiskLogController() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogController::CreateControls
//
//  The bar before its boxes, so the boxes paint over the strip.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogController::CreateControls()
{
    DxuiPanel  & parent = m_paneWindow;



    CreateListAndBar();

    //  A sector's hex dump in a row's tip lines up in columns.
    m_list->SetMonospaceTips (true);

    m_error = parent.CreateChild<DxuiLabel>();


    m_model = std::make_unique<DiskLogPane> (m_list, [this] (const DebugLogRequest & request)
    {
        if (GetWindowHost() != nullptr)
        {
            GetWindowHost()->SendDebuggerEventLogRequest (DebugLogKind::Disk, request);
        }
    });

    ConfigureGroups (*m_model);
    m_hex->Create   (m_list, kMinListDip, [this] { OnHexChanged(); });

    m_diskGraph->Create  (m_list, m_hex->GetContent(), [this] { return m_hex->GetMinimumDip(); }, [this] { OnGraphChanged(); });
    m_diskGraph->SetLog  (m_model.get());
    m_diskGraph->SetRows (m_model->GetRows().GetRows());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogController::Configure
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogController::Configure()
{
    m_model->Configure();
    m_hex->Configure();
    ConfigureColumnFilters();
    (void) LoadOptions();

    //  The columns' chevrons filter now, so filters an older Casso saved
    //  from the bar show everything.
    for (size_t kind = 0; kind < DiskLogPane::kKindCount; kind++)
    {
        m_model->SetKindShown ((DiskLogPane::Kind) kind, true);
    }

    for (size_t severity = 0; severity < DiskLogPane::kSeverityCount; severity++)
    {
        m_model->SetSeverityShown ((DiskLogPane::Severity) severity, true);
    }

    m_model->SetDrive      (0);
    m_model->SetTrackText  (std::wstring());
    m_model->SetSectorText (std::wstring());

    m_error->SetTextRole  (DxuiTextRole::Muted);
    m_error->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

    ConfigureBar();
    SetBarEntries();
    SetMenus();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogController::AddToDock
//
//  The bar over the rows, and between them a line saying the machine has no
//  disk drive, only when it hasn't.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogController::AddToDock (DxuiDockSite & dock)
{
    m_frame = std::make_unique<DebuggerPaneFrame> (m_title);
    m_frame->SetMinFillDip (GetMinimumDip());
    m_frame->AddPart (m_bar.GetSlot(), PaneBarSlot::GetHeightPx);
    m_frame->AddPart (m_error, [] (int, const DxuiDpiScaler & scaler) { return scaler.ToPx (kErrorDip); },
                      [this] { return !m_error->GetText().empty(); });
    m_frame->SetPartTextAligned (m_error);
    m_frame->AddPart (m_diskGraph->GetContent());

    dock.AddPane (m_id, m_title, m_frame.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogController::GetControls
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> DiskLogController::GetControls() const
{
    std::vector<IDxuiControl *>  controls = { m_bar.GetSlot(), m_error };



    controls.append_range (m_diskGraph->GetControls());
    controls.append_range (std::vector<IDxuiControl *> { m_list, m_hex->GetSplitter(), m_hex->GetView(), m_bar.GetBar() });

    return controls;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogController::SetBarEntries
//
//  The hex view's and the graph's toggles, and Find. The columns' chevrons filter the rows,
//  and the columns are chosen from the heading's menu.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogController::SetBarEntries()
{
    std::vector<DxuiToolbar::Entry>  entries;



    m_commands.clear();
    m_hex->ConfigureToggle (*AddHexEntry (entries));
    AddGraphEntries (entries, L"Show a graph of each drive's activity");
    AddGroupEntry (entries);
    entries.push_back (m_paneBars.GetFindEntry (m_id));
    m_bar.GetBar()->SetEntries (std::move (entries));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogController::AddMenuItems
//
//  On a sector's or a block's row, Copy bytes too, as its hex dump.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskLogController::AddMenuItems (DxuiListView * list, int row, PaneMenuItems & items)
{
    std::shared_ptr<const std::vector<Byte>>  bytes;



    if (!EventLogController::AddMenuItems (list, row, items))
    {
        return false;
    }

    bytes = m_model->GetRowData (row);

    if (bytes != nullptr)
    {
        items.push_back ({ L"Copy bytes", [this, bytes] { DxuiClipboard::SetText (m_paneRouting.GetOwnerHwnd(), DiskLogText::GetHexDump (*bytes)); } });
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogController::ApplyLogDeltas
//
//  Each frame: the deltas the machine's thread sent, whether the pane is
//  open, the machine's position while it is behind live, then the rows,
//  and the request for older rows when the oldest row is in view. The line
//  under the bar indicates a machine with no disk drives.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogController::ApplyLogDeltas (const DebugLogDeltas & deltas, bool isWindowVisible)
{
    const DxuiTheme  * theme   = m_look.GetTheme();
    std::wstring       invalid;



    for (const DiskLogDelta & delta : deltas.disk)
    {
        m_model->Apply (delta);
    }

    m_model->SetShown (UpdateUse (isWindowVisible, m_panePlaces.IsPaneOpen (m_id)));

    if (theme != nullptr)
    {
        uint32_t  row = theme->ContentBackground() | 0xFF000000u;

        m_model->SetSeverityFills (DxuiColor::Mix (row, theme->WarningAccent()   | 0xFF000000u, s_kSeverityTint),
                                   DxuiColor::Mix (row, theme->ErrorForeground() | 0xFF000000u, s_kSeverityTint));
    }

    m_model->SetShownBefore (m_shownBefore);

    m_model->Refresh();
    m_model->FollowScroll();
    m_hex->Update (*m_model);
    m_diskGraph->UpdateDisk (GetRowIndex (m_list->GetSelectedRow()), m_model->GetShownBefore(), m_list->IsAtBottom());
    SetLaneMenu();
    RepaintGroups();

    invalid = m_hasDisk ? std::wstring() : std::wstring (L"This machine has no disk drives");

    if (invalid != m_error->GetText())
    {
        m_error->SetText (invalid);

        if (m_frame != nullptr)
        {
            m_frame->Relayout();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogController::OnHexChanged
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogController::OnHexChanged()
{
    UpdateMinimum();
    m_hex->Update (*m_model);
    SaveOptions();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogController::GetRowIndex
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> DiskLogController::GetRowIndex (int row) const
{
    const std::vector<int>  & view = m_model->GetView();



    return (row >= 0 && (size_t) row < view.size() && view[(size_t) row] >= 0) ? std::optional<size_t> ((size_t) view[(size_t) row]) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogController model access
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLogController::GetModelText (bool isSelectedOnly) const  { return m_model->GetText (isSelectedOnly); }
std::string  DiskLogController::GetOptionsText() const                    { return m_model->GetOptionsText() + m_hex->GetOptionsText() + GetGraphOptions(); }
void         DiskLogController::SetOptionsText (const std::string & text) { m_model->SetOptionsText (text); m_hex->SetOptionsText (text); SetGraphOptions (text); }
void         DiskLogController::SetModelShown (bool isShown)              { m_model->SetShown (isShown); }
size_t       DiskLogController::GetTextColumn() const                     { return DiskLogPane::kDetail; }
void         DiskLogController::SetTextZoom (float zoom)                    { m_hex->SetTextZoom (zoom); }
bool         DiskLogController::Tick (int64_t nowMs)                        { return m_hex->Tick (nowMs); }
bool         DiskLogController::RouteContentMouse (const DxuiMouseEvent & ev) { return m_hex->RouteMouse (ev) || EventLogController::RouteContentMouse (ev); }
void         DiskLogController::AddContentMenuItems (POINT clientPx, PaneMenuItems & items) { m_hex->AddMenuItems (clientPx, items); EventLogController::AddContentMenuItems (clientPx, items); }
ILogCycles * DiskLogController::GetCycles() const                         { return m_model.get(); }
void         DiskLogController::BuildLanes (uint64_t first, uint64_t last, std::vector<CommLane> & outLanes) { m_diskGraph->BuildLanes (m_model->GetShownBefore(), first, last, outLanes); }
IEventLogFilter * DiskLogController::GetColumnFilters() const { return m_model.get(); }





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogController::InputLogController
//
////////////////////////////////////////////////////////////////////////////////

InputLogController::InputLogController (const DebuggerPaneParts & parts) :
    EventLogController (parts, DebuggerLayout::kInputLog, L"Input log", DebugLogKind::Input),
    m_paneBars (parts.bars),
    m_panePlaces (parts.places)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogController::~InputLogController
//
////////////////////////////////////////////////////////////////////////////////

InputLogController::~InputLogController() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogController::CreateControls
//
////////////////////////////////////////////////////////////////////////////////

void InputLogController::CreateControls()
{
    CreateListAndBar();

    m_model = std::make_unique<InputLogPane> (m_list, [this] (const DebugLogRequest & request)
    {
        if (GetWindowHost() != nullptr)
        {
            GetWindowHost()->SendDebuggerEventLogRequest (DebugLogKind::Input, request);
        }
    });

    m_model->SetSymbolFn   ([this] (Word address) { return FindSymbol (address); });
    m_model->SetTextColors ([this] { return m_look.GetTextColors(); });

    ConfigureGroups (*m_model);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogController::Configure
//
////////////////////////////////////////////////////////////////////////////////

void InputLogController::Configure()
{
    m_model->Configure();
    ConfigureColumnFilters();
    (void) LoadOptions();

    //  The Source chevron filters now, so sources an older Casso saved as
    //  hidden show.
    for (size_t lane = 0; lane < InputLogPane::kLaneCount; lane++)
    {
        m_model->SetLaneShown ((InputLogPane::Lane) lane, true);
    }

    ConfigureBar();
    SetBarEntries();
    SetMenus();
}





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogController::AddToDock
//
////////////////////////////////////////////////////////////////////////////////

void InputLogController::AddToDock (DxuiDockSite & dock)
{
    m_frame = std::make_unique<DebuggerPaneFrame> (m_title);
    m_frame->SetMinFillDip (kMinListDip);
    m_frame->AddPart (m_bar.GetSlot(), PaneBarSlot::GetHeightPx);
    m_frame->AddPart (m_list);

    dock.AddPane (m_id, m_title, m_frame.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogController::GetControls
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> InputLogController::GetControls() const
{
    return { m_bar.GetSlot(), m_list, m_bar.GetBar() };
}





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogController::SetBarEntries
//
//  Each pair's view, each drop-down reading the view chosen. The columns,
//  and the guest's and the host's input, are chosen from the headings' menu.
//
////////////////////////////////////////////////////////////////////////////////

void InputLogController::SetBarEntries()
{
    std::vector<DxuiToolbar::Entry>  entries;



    m_commands.clear();

    AddGroupEntry (entries);
    AddEntry (entries, s_kInputPair0, GetPairLabel (0).c_str(), L"View paddles 0 and 1 as joystick 0 or as two paddles", DxuiToolbar::Kind::DropDown, 1);
    AddEntry (entries, s_kInputPair1, GetPairLabel (1).c_str(), L"View paddles 2 and 3 as joystick 1 or as two paddles", DxuiToolbar::Kind::DropDown, 1);

    entries.push_back (m_paneBars.GetFindEntry (m_id));

    m_bar.GetBar()->SetEntries (std::move (entries));
}





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogController::SetMenus
//
////////////////////////////////////////////////////////////////////////////////

void InputLogController::SetMenus()
{
    std::vector<DxuiPopupMenuItem>  pair0;
    std::vector<DxuiPopupMenuItem>  pair1;



    for (int pair = 0; pair < 2; pair++)
    {
        std::vector<DxuiPopupMenuItem>  & menu = (pair == 0) ? pair0 : pair1;

        for (bool isJoystick : { true, false })
        {
            std::wstring  label = isJoystick ? std::format (L"Joystick {}", pair) : std::format (L"Paddles {}, {}", pair * 2, pair * 2 + 1);

            menu.push_back (DxuiPopupMenuItem::ForCommand (DebuggerMenuCommand::Make (label, m_model->IsPairJoystick (pair) == isJoystick, [this, pair, isJoystick]
            {
                m_model->SetPairJoystick (pair, isJoystick);
                SaveOptions();
                SetBarEntries();
            })));
        }
    }

    m_bar.GetBar()->SetDropDownItems (s_kInputPair0, std::move (pair0));
    m_bar.GetBar()->SetDropDownItems (s_kInputPair1, std::move (pair1));
}





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogController::ApplyLogDeltas
//
//  Each frame: the deltas, whether the pane is open, the machine's position
//  while it is behind live, whether $C063 is the //c's mouse button, then
//  the rows.
//
////////////////////////////////////////////////////////////////////////////////

void InputLogController::ApplyLogDeltas (const DebugLogDeltas & deltas, bool isWindowVisible)
{
    for (const InputLogDelta & delta : deltas.input)
    {
        m_model->Apply (delta);
    }

    m_model->SetShown             (isWindowVisible && m_panePlaces.IsPaneOpen (m_id));
    m_model->SetShownBefore       (m_shownBefore);
    m_model->SetMouseButtonAtC063 (m_isTwoC);
    m_model->Refresh();
    m_model->FollowScroll();
    RepaintGroups();
}





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogController::GetPairLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InputLogController::GetPairLabel (int pair) const
{
    return m_model->IsPairJoystick (pair) ? std::format (L"Joystick {}", pair) : std::format (L"Paddles {}, {}", pair * 2, pair * 2 + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InputLogController model access
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InputLogController::GetModelText (bool isSelectedOnly) const  { return m_model->GetText (isSelectedOnly); }
std::string  InputLogController::GetOptionsText() const                    { return m_model->GetOptionsText(); }
void         InputLogController::SetOptionsText (const std::string & text) { m_model->SetOptionsText (text); }
void         InputLogController::SetModelShown (bool isShown)              { m_model->SetShown (isShown); }
size_t       InputLogController::GetTextColumn() const                     { return InputLogPane::kMeaning; }
IEventLogFilter * InputLogController::GetColumnFilters() const { return m_model.get(); }





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController::IoLogController
//
////////////////////////////////////////////////////////////////////////////////

IoLogController::IoLogController (const DebuggerPaneParts & parts, DebugLogKind kind) :
    EventLogController (parts,
                        (kind == DebugLogKind::Video) ? DebuggerLayout::kVideoLog : DebuggerLayout::kSoundLog,
                        (kind == DebugLogKind::Video) ? L"Video log" : L"Sound log",
                        kind),
    m_paneDialogs (parts.dialogs),
    m_paneBars (parts.bars),
    m_paneRouting (parts.routing),
    m_panePlaces (parts.places),
    m_paneCommands (parts.commands),
    m_navigator (parts.navigator),
    m_latest (parts.latest)
{
    if (IsVideo())
    {
        std::unique_ptr<VideoGraphPart>  graph = std::make_unique<VideoGraphPart> (parts);

        m_videoGraph = graph.get();
        m_laneGraph  = std::move (graph);
    }
    else
    {
        std::unique_ptr<SoundGraphPart>  graph = std::make_unique<SoundGraphPart> (parts);

        m_soundGraph = graph.get();
        m_laneGraph  = std::move (graph);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController::~IoLogController
//
////////////////////////////////////////////////////////////////////////////////

IoLogController::~IoLogController() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController::CreateControls
//
////////////////////////////////////////////////////////////////////////////////

void IoLogController::CreateControls()
{
    CreateListAndBar();

    m_model = std::make_unique<IoLogPane> (m_list, [this] (const DebugLogRequest & request)
    {
        if (GetWindowHost() != nullptr)
        {
            GetWindowHost()->SendDebuggerEventLogRequest (m_kind, request);
        }
    }, IsVideo());

    m_model->SetTextColors ([this] { return m_look.GetTextColors(); });

    m_laneGraph->Create (m_list, kMinListDip, [this] { OnGraphChanged(); });
    m_laneGraph->SetLog (m_model.get());

    if (!IsVideo())
    {
        m_soundGraph->SetSounds (m_model->GetSounds());
        ConfigureGroups         (*m_model);
        return;
    }

    m_model->SetSymbolFn      ([this] (Word address)         { return FindSymbol (address); });
    m_videoGraph->SetSymbolFn ([this] (Word address)         { return FindSymbol (address); });
    m_list->SetOnTreeToggled  ([this] (int row, bool isOpen) { OpenRepeats (row, isOpen); });
    m_list->SetOnActivateRow  ([this] (int row)              { GoToRow (row); });
    m_list->SetActivateOnDoubleClick (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController::Configure
//
////////////////////////////////////////////////////////////////////////////////

void IoLogController::Configure()
{
    m_model->Configure();
    ConfigureColumnFilters();
    (void) LoadOptions();

    //  The Source chevron filters now, so sources an older Casso saved as
    //  hidden show.
    for (size_t lane = 0; lane < IoLogPane::kLaneCount; lane++)
    {
        m_model->SetLaneShown ((IoLogPane::Lane) lane, true);
    }

    ConfigureBar();
    SetBarEntries();
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController::AddToDock
//
////////////////////////////////////////////////////////////////////////////////

void IoLogController::AddToDock (DxuiDockSite & dock)
{
    m_frame = std::make_unique<DebuggerPaneFrame> (m_title);
    m_frame->AddPart (m_bar.GetSlot(), PaneBarSlot::GetHeightPx);
    m_frame->AddPart (m_laneGraph->GetContent());
    UpdateMinimum();

    dock.AddPane (m_id, m_title, m_frame.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController::GetControls
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> IoLogController::GetControls() const
{
    std::vector<IDxuiControl *>  controls = { m_bar.GetSlot() };



    controls.append_range (m_laneGraph->GetControls());
    controls.push_back (m_list);
    controls.push_back (m_bar.GetBar());

    return controls;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController::SetBarEntries
//
//  Clear and Save, as glyphs, as the profiler's Reset and Save are.
//
////////////////////////////////////////////////////////////////////////////////

void IoLogController::SetBarEntries()
{
    std::vector<DxuiToolbar::Entry>  entries;
    std::shared_ptr<DxuiCommand>     command;



    m_commands.clear();

    command           = AddEntry (entries, s_kIoLogClear, L"Clear", IsVideo() ? L"Hide the video log's entries up to now"
                                                                              : L"Hide the sound log's entries up to now",
                                  DxuiToolbar::Kind::Command, 0);
    command->glyph    = s_kpszMdl2Broom;
    command->dispatch = [this] { Clear(); };
    entries.back().iconOnly = true;

    command           = AddEntry (entries, s_kIoLogSave, L"Save...", L"Save the log's entries to a text file", DxuiToolbar::Kind::Command, 0);
    command->glyph    = s_kpszMdl2Save;
    command->dispatch = [this] { Save(); };
    entries.back().iconOnly = true;

    if (IsVideo())
    {
        AddGraphEntries (entries, L"Show a graph of the display switches and a picture of one frame");
        AddVideoEntries (entries);
    }
    else
    {
        AddGraphEntries (entries, L"Show a graph of the speaker and each sound channel");
        AddGroupEntry   (entries);
    }

    entries.push_back (m_paneBars.GetFindEntry (m_id));

    m_bar.GetBar()->SetEntries (std::move (entries));
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController::Clear
//
//  As VIDEOLOG or SOUNDLOG CLEAR: the entries until now are hidden from the
//  command and the pane alike, and the pane starts again from here.
//
////////////////////////////////////////////////////////////////////////////////

void IoLogController::Clear()
{
    m_paneCommands.RunAction (SessionActions::GetIoLog (IsVideo(), "CLEAR", m_latest.GetMode()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController::Save
//
//  As VIDEOLOG or SOUNDLOG SAVE, to a file chosen here: the same text the
//  command writes, every entry since the log was cleared.
//
////////////////////////////////////////////////////////////////////////////////

void IoLogController::Save()
{
    HRESULT                hr      = S_OK;
    IHostDialogs         * dialogs = m_paneDialogs.GetHostDialogs();
    FileDialogSpec         spec;
    std::filesystem::path  chosen;
    bool                   picked  = false;



    BAIL_OUT_IF (dialogs == nullptr, S_OK);

    spec.filters          = { { L"Text files", L"*.txt" }, { L"All files", L"*.*" } };
    spec.defaultExtension = L"txt";
    spec.defaultFileName  = IsVideo() ? L"VideoLog.txt" : L"SoundLog.txt";

    hr = dialogs->PickFileToSave (m_paneRouting.GetOwnerHwnd(), spec, chosen, picked);
    CHR (hr);
    BAIL_OUT_IF (!picked, S_OK);

    m_paneCommands.RunAction (SessionActions::GetIoLog (IsVideo(), std::format ("SAVE \"{}\"", TextEncoding::WideToNarrow (chosen.wstring())), m_latest.GetMode()));

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController::ApplyLogDeltas
//
////////////////////////////////////////////////////////////////////////////////

void IoLogController::ApplyLogDeltas (const DebugLogDeltas & deltas, bool isWindowVisible)
{
    for (const IoLogDelta & delta : deltas.GetIo (m_kind))
    {
        m_model->Apply (delta);
    }

    m_model->SetShown       (UpdateUse (isWindowVisible, m_panePlaces.IsPaneOpen (m_id)));
    m_model->SetShownBefore (m_shownBefore);
    m_model->SetIsApple3    (m_isApple3);
    m_model->Refresh();
    m_model->FollowScroll();

    ShowReadsLane();
    m_laneGraph->Update (m_model->GetRows().GetRows(), GetRowIndex (m_list->GetSelectedRow()), m_model->GetShownBefore(), m_list->IsAtBottom());
    SetLaneMenu();

    if (m_model->TakeCountChange())
    {
        m_paneLayout.Repaint();
    }

    RepaintGroups();
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController::AddVideoEntries
//
////////////////////////////////////////////////////////////////////////////////

void IoLogController::AddVideoEntries (std::vector<DxuiToolbar::Entry> & entries)
{
    std::shared_ptr<DxuiCommand>  command;



    command            = AddEntry (entries, s_kVideoRepeats, L"Group entries", L"Show changes that repeat in every frame on one row", DxuiToolbar::Kind::Toggle, 2);
    command->isChecked = [this] { return !m_model->IsRepeatsShown(); };
    command->isEnabled = [this] { return m_model->HasRepeats(); };
    command->dispatch  = [this] { m_model->SetRepeatsShown (!m_model->IsRepeatsShown()); ShowModelRows(); };

    command            = AddEntry (entries, s_kVideoReads, L"Timing reads", L"Show reads of the vertical blanking switch and the floating bus, which programs use for timing", DxuiToolbar::Kind::Toggle, 2);
    command->isChecked = [this] { return m_model->IsReadsShown(); };
    command->dispatch  = [this] { m_model->SetReadsShown (!m_model->IsReadsShown()); ShowReadsLane(); ShowModelRows(); };
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController::ShowReadsLane
//
////////////////////////////////////////////////////////////////////////////////

void IoLogController::ShowReadsLane()
{
    if (IsVideo())
    {
        m_videoGraph->ShowReads (m_model->IsReadsShown());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController::ShowModelRows
//
//  The rows again after an option changed.
//
////////////////////////////////////////////////////////////////////////////////

void IoLogController::ShowModelRows()
{
    m_model->Refresh();
    SaveOptions();
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController::OpenRepeats
//
//  The list is at the same row after it, and doesn't move to its end.
//
////////////////////////////////////////////////////////////////////////////////

void IoLogController::OpenRepeats (int row, bool isOpen)
{
    DxuiListView::ScrollPlace  place = m_list->GetScrollPlace();



    m_model->OpenRepeats   (row, isOpen);
    ShowModelRows();
    m_list->SetScrollPlace (place);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController::GetRowIndex
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> IoLogController::GetRowIndex (int row) const
{
    const std::vector<int>  & view = m_model->GetView();



    if (row < 0 || (size_t) row >= view.size() || view[(size_t) row] < 0)
    {
        return std::nullopt;
    }

    return (size_t) view[(size_t) row];
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController::GoToRow
//
////////////////////////////////////////////////////////////////////////////////

void IoLogController::GoToRow (int row)
{
    std::optional<size_t>  index = GetRowIndex (row);



    if (index.has_value() && VideoFrameModes::IsVideo (m_model->GetRows().GetRows()[*index]))
    {
        m_navigator.GoToHistory (m_model->GetRows().GetRows()[*index].event.cycle + 1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController::AddMenuItems
//
//  A video row's place in history and its instruction, then the rows every log
//  has.
//
////////////////////////////////////////////////////////////////////////////////

bool IoLogController::AddMenuItems (DxuiListView * list, int row, PaneMenuItems & items)
{
    std::optional<size_t>  index;
    Word                   address = 0;



    if (list != m_list)
    {
        return false;
    }

    index = GetRowIndex (row);

    if (IsVideo() && index.has_value() && VideoFrameModes::IsVideo (m_model->GetRows().GetRows()[*index]))
    {
        address = (Word) m_model->GetRows().GetRows()[*index].event.block;

        items.push_back ({ L"Go to this point in history",                              [this, row]     { GoToRow (row); } });
        items.push_back ({ std::format (L"Go to ${:04X} in the disassembly", address), [this, address] { m_navigator.GoToCode (address, DebugProcessor::M6502); } });
    }

    return EventLogController::AddMenuItems (list, row, items);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController::GetOptionsText
//
////////////////////////////////////////////////////////////////////////////////

std::string IoLogController::GetOptionsText() const
{
    return m_model->GetOptionsText() + GetGraphOptions();
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController::SetOptionsText
//
////////////////////////////////////////////////////////////////////////////////

void IoLogController::SetOptionsText (const std::string & text)
{
    m_model->SetOptionsText (text);
    SetGraphOptions         (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController model access
//
////////////////////////////////////////////////////////////////////////////////

std::wstring IoLogController::GetModelText (bool isSelectedOnly) const  { return m_model->GetText (isSelectedOnly); }
void         IoLogController::SetModelShown (bool isShown)              { m_model->SetShown (isShown); }
ILogCycles * IoLogController::GetCycles() const                         { return m_model.get(); }
size_t       IoLogController::GetTextColumn() const                     { return IoLogPane::kEvent; }
IEventLogFilter * IoLogController::GetColumnFilters() const { return m_model.get(); }





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogController::BuildLanes
//
////////////////////////////////////////////////////////////////////////////////

void IoLogController::BuildLanes (uint64_t first, uint64_t last, std::vector<CommLane> & outLanes)
{
    m_laneGraph->BuildLanes (m_model->GetRows().GetRows(), m_model->GetShownBefore(), first, last, outLanes);
}
