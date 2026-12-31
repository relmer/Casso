#include "Pch.h"

#include "Ui/Debugger/Panes/DevicePanelController.h"
#include "Ui/Debugger/SessionActions.h"

#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/PaneBarSlot.h"
#include "Ui/Debugger/Panes/CharacterSetView.h"
#include "Ui/Debugger/Panes/DacMeterView.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/DiagnosticsPane.h"
#include "Ui/Debugger/Panes/DiskHeadView.h"
#include "Ui/Debugger/Panes/MemoryMapBar.h"
#include "Ui/Debugger/Panes/MeterBar.h"
#include "Ui/Debugger/Panes/SoundBoardView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::DevicePanelController
//
////////////////////////////////////////////////////////////////////////////////

DevicePanelController::DevicePanelController (const DebuggerPaneParts & parts, std::string panelId, std::wstring title) :
    m_windowHost   (parts.windowHost),
    m_paneWindow   (parts.window),
    m_paneViews    (parts.views),
    m_paneLayout   (parts.layout),
    m_paneRouting  (parts.routing),
    m_paneTabs     (parts.tabs),
    m_panePlaces   (parts.places),
    m_paneFocus    (parts.focus),
    m_paneCommands (parts.commands),
    m_latest       (parts.latest),
    m_parts        (parts),
    m_look         (parts.look),
    m_panelId      (std::move (panelId)),
    m_id           (DebuggerLayout::GetDiagnosticsPaneId (m_panelId)),
    m_title        (std::move (title))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::~DevicePanelController
//
////////////////////////////////////////////////////////////////////////////////

DevicePanelController::~DevicePanelController() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::GetId
//
////////////////////////////////////////////////////////////////////////////////

const std::wstring & DevicePanelController::GetId() const
{
    return m_id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::CreateControls
//
//  Every part a panel can have; the model makes visible the parts its
//  device has.
//
////////////////////////////////////////////////////////////////////////////////

void DevicePanelController::CreateControls()
{
    DxuiPanel         & parent  = m_paneWindow;
    DxuiListView      * list    = parent.CreateChild<DxuiListView>();
    MemoryMapBar      * map     = parent.CreateChild<MemoryMapBar>();
    DiskHeadView      * head    = parent.CreateChild<DiskHeadView>();
    MeterBar          * meters  = parent.CreateChild<MeterBar>();
    SoundBoardView    * board   = parent.CreateChild<SoundBoardView>();
    CharacterSetView  * charset = parent.CreateChild<CharacterSetView>();
    DacMeterView      * dac     = parent.CreateChild<DacMeterView>();



    m_bar = std::make_unique<PaneBarSlot> (m_parts, GetId(), m_title + L" toolbar");
    m_bar->Create();

    m_model = std::make_unique<DiagnosticsPane> (m_panelId, m_title, list, map, head, meters, board, m_bar->GetSlot(), charset, dac);
    list->SetVisible (false);

    //  A press on a graphic focuses the pane, so Ctrl+Plus, Ctrl+Minus and
    //  Ctrl+0 size its text as Ctrl+wheel does.
    map->SetFocusable     (true);
    head->SetFocusable    (true);
    meters->SetFocusable  (true);
    board->SetFocusable   (true);
    charset->SetFocusable (true);
    dac->SetFocusable     (true);

    board->SetOnMute ([this] (int slot, int channel, bool isMuted)
    {
        if (IDebuggerWindowHost * host = m_windowHost)
        {
            host->SetDebuggerSoundMuted (slot, channel, isMuted);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::Configure
//
////////////////////////////////////////////////////////////////////////////////

void DevicePanelController::Configure()
{
    IDebuggerWindowHost  * host = m_windowHost;



    m_model->Configure();
    m_bar->Configure();

    m_model->GetList()->SetOnTreeToggled         ([this] (int row, bool) { ToggleGroup (row); });
    m_model->GetList()->SetOnActivateRow         ([this] (int row)       { ToggleGroup (row); });
    m_model->GetList()->SetActivateOnDoubleClick (true);

    m_model->GetHead()->SetChoice (GetOfferedChoice (FromText ((host != nullptr) ? host->GetDebuggerDiskDrives() : std::string())));
    SetDriveBarEntries();

    for (IDxuiControl * control : { (IDxuiControl *) m_model->GetMap(),          (IDxuiControl *) m_model->GetHead(), (IDxuiControl *) m_model->GetBoard(),
                                    (IDxuiControl *) m_model->GetCharacterSet(), (IDxuiControl *) m_model->GetDac() })
    {
        if (control != nullptr)
        {
            control->SetTipFn ([this] (POINT clientPx, DxuiTip & tip) { return TryGetTipAt (clientPx, tip); });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::ToggleGroup
//
//  Opens or closes a group, for its chevron, the arrow keys, Enter, or a
//  double-click on its row.
//
////////////////////////////////////////////////////////////////////////////////

void DevicePanelController::ToggleGroup (int row)
{
    if (m_model->ToggleGroup (row))
    {
        m_paneLayout.Repaint();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::SetDriveBarEntries
//
//  The Disk II panel's drives: D1, D2 or both, one of them checked. The
//  Apple /// panel has D1 to D4 and all four.
//
////////////////////////////////////////////////////////////////////////////////

void DevicePanelController::SetDriveBarEntries()
{
    using Choice = DiskHeadView::DriveChoice;
    using Entry  = std::tuple<int, const wchar_t *, const wchar_t *, Choice>;

    static constexpr Entry  s_kDiskIiChoices[] =
    {
        { 1, L"D1",   L"Show drive 1",          Choice::Drive1 },
        { 2, L"D2",   L"Show drive 2",          Choice::Drive2 },
        { 3, L"Both", L"Show both drives",      Choice::Both   },
    };

    static constexpr Entry  s_kApple3Choices[] =
    {
        { 1, L"D1",   L"Show drive 1",          Choice::Drive1 },
        { 2, L"D2",   L"Show drive 2",          Choice::Drive2 },
        { 3, L"D3",   L"Show drive 3",          Choice::Drive3 },
        { 4, L"D4",   L"Show drive 4",          Choice::Drive4 },
        { 5, L"All",  L"Show all four drives",  Choice::All    },
    };

    std::span<const Entry>           choices = IsApple3Disk() ? std::span<const Entry> (s_kApple3Choices) : std::span<const Entry> (s_kDiskIiChoices);
    std::vector<DxuiToolbar::Entry>  entries;



    m_commands.clear();

    for (const auto & [id, label, tip, choice] : choices)
    {
        std::shared_ptr<DxuiCommand>  command = std::make_shared<DxuiCommand>();
        DxuiToolbar::Entry            entry;
        Choice                        each    = choice;

        command->id        = id;
        command->label     = label;
        command->tip       = tip;
        command->isChecked = [this, each] { return m_model->GetHead()->GetChoice() == each; };
        command->dispatch  = [this, each] { SetDrives (each); };

        entry.command = command;
        entry.kind    = DxuiToolbar::Kind::Toggle;

        m_commands.push_back (command);
        entries.push_back (std::move (entry));
    }

    m_bar->GetBar()->SetEntries (std::move (entries));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::SetDrives
//
////////////////////////////////////////////////////////////////////////////////

void DevicePanelController::SetDrives (DiskHeadView::DriveChoice choice)
{
    IDebuggerWindowHost  * host = m_windowHost;



    m_model->GetHead()->SetChoice (choice);

    if (host != nullptr)
    {
        host->SetDebuggerDiskDrives (ToText (choice));
    }

    m_paneLayout.RelayoutDock();
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::ToText
//
////////////////////////////////////////////////////////////////////////////////

std::string DevicePanelController::ToText (DiskHeadView::DriveChoice choice)
{
    switch (choice)
    {
    case DiskHeadView::DriveChoice::Drive1:  return "1";
    case DiskHeadView::DriveChoice::Drive2:  return "2";
    case DiskHeadView::DriveChoice::Drive3:  return "3";
    case DiskHeadView::DriveChoice::Drive4:  return "4";
    case DiskHeadView::DriveChoice::All:     return "all";
    default:                                 return "both";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::FromText
//
////////////////////////////////////////////////////////////////////////////////

DiskHeadView::DriveChoice DevicePanelController::FromText (const std::string & text)
{
    if (text == "1")
    {
        return DiskHeadView::DriveChoice::Drive1;
    }

    if (text == "2")
    {
        return DiskHeadView::DriveChoice::Drive2;
    }

    if (text == "3")
    {
        return DiskHeadView::DriveChoice::Drive3;
    }

    if (text == "4")
    {
        return DiskHeadView::DriveChoice::Drive4;
    }

    if (text == "all")
    {
        return DiskHeadView::DriveChoice::All;
    }

    return DiskHeadView::DriveChoice::Both;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::IsApple3Disk
//
////////////////////////////////////////////////////////////////////////////////

bool DevicePanelController::IsApple3Disk() const
{
    return m_panelId == "apple3.disk";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::GetOfferedChoice
//
//  A choice the panel's bar does not offer, such as drive 3 saved from the
//  Apple /// panel and read by a Disk II panel, is the panel's default: Both
//  for a Disk II, All for the Apple ///.
//
////////////////////////////////////////////////////////////////////////////////

DiskHeadView::DriveChoice DevicePanelController::GetOfferedChoice (DiskHeadView::DriveChoice choice) const
{
    using Choice = DiskHeadView::DriveChoice;

    bool  isApple3Only = choice == Choice::Drive3 || choice == Choice::Drive4 || choice == Choice::All;



    if (IsApple3Disk())
    {
        return (choice == Choice::Both || choice == Choice::Selected) ? Choice::All : choice;
    }

    return isApple3Only ? Choice::Both : choice;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::GetBars
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiToolbar *> DevicePanelController::GetBars() const
{
    return { m_bar->GetBar() };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::PlaceBar
//
////////////////////////////////////////////////////////////////////////////////

void DevicePanelController::PlaceBar()
{
    m_bar->Place();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::RouteBarMouse
//
////////////////////////////////////////////////////////////////////////////////

bool DevicePanelController::RouteBarMouse (const DxuiMouseEvent & ev)
{
    return m_bar->RouteMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::RequestOpen
//
////////////////////////////////////////////////////////////////////////////////

bool DevicePanelController::RequestOpen()
{
    m_paneCommands.RunAction (SessionActions::GetPanel (m_panelId, true, m_latest.GetMode()));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::RequestClose
//
////////////////////////////////////////////////////////////////////////////////

bool DevicePanelController::RequestClose()
{
    m_paneCommands.RunAction (SessionActions::GetPanel (m_panelId, false, m_latest.GetMode()));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::GetViewMenuRank
//
//  A panel has a row while its device is in the machine, ordered by its
//  device as the logs are, and within one kind as the snapshot lists them.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> DevicePanelController::GetViewMenuRank (const DebuggerViewSnapshot * snapshot) const
{
    static constexpr int  kPanelsPerOrder = 12;



    if (snapshot == nullptr)
    {
        return std::nullopt;
    }

    for (size_t i = 0; i < snapshot->panels.size(); i++)
    {
        if (snapshot->panels[i].id == m_panelId)
        {
            return DebuggerLayout::kDevicePanelRank + DebuggerLayout::GetDevicePanelOrder (m_panelId) * kPanelsPerOrder + std::min ((int) i, kPanelsPerOrder - 1);
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::AddToDock
//
////////////////////////////////////////////////////////////////////////////////

void DevicePanelController::AddToDock (DxuiDockSite & dock)
{
    dock.AddPane (GetId(), m_title, m_model->GetFrame());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::GetContent
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * DevicePanelController::GetContent() const
{
    return m_model->GetFrame();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::GetMainControl
//
//  The sound board where the panel has one, since its list is hidden then, and
//  otherwise the list.
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * DevicePanelController::GetMainControl() const
{
    SoundBoardView  * board = m_model->GetBoard();



    return board->IsVisible() ? static_cast<IDxuiControl *> (board) : m_model->GetList();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::GetControls
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> DevicePanelController::GetControls() const
{
    std::vector<IDxuiControl *>  controls = m_model->GetControls();



    controls.insert (controls.begin(), { m_bar->GetSlot(), m_bar->GetBar() });
    return controls;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::GetLists
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiListView *> DevicePanelController::GetLists() const
{
    return { m_model->GetList() };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::GetColorKey
//
//  An info button in a band of its own, the panel having no toolbar, for
//  the key of the parts its device has.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<PaneColorKeySpec> DevicePanelController::GetColorKey() const
{
    const DiagnosticsPane  * model = m_model.get();



    return PaneColorKeySpec { nullptr, ColorLegend::Pane::MemoryMap, [model] { return model->GetColorKey(); } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::Apply
//
//  The memory map in the theme's colors, which fall back to its own. A
//  panel the window reopens at startup does not change the front tab of its
//  group, which is the tab in front when the window closed.
//
////////////////////////////////////////////////////////////////////////////////

void DevicePanelController::Apply (const DebuggerViewSnapshot & snapshot)
{
    const DiagnosticsSnapshot   * mine    = nullptr;
    bool                          wasOpen = m_isOpen;
    DebuggerTextColors::Set       colors  = m_look.GetTextColors();
    MemoryMapBar::SourceColors    map     = {};
    SoundBoardView::Palette       board;



    for (const DiagnosticsSnapshot & diagnostics : snapshot.diagnostics)
    {
        mine = (diagnostics.id == m_panelId) ? &diagnostics : mine;
    }

    m_isOpen = mine != nullptr;

    if (mine != nullptr)
    {
        map[(size_t) MemorySource::Main]    = colors.mapMain;
        map[(size_t) MemorySource::Aux]     = colors.mapAux;
        map[(size_t) MemorySource::LcBank1] = colors.mapLcBank1;
        map[(size_t) MemorySource::LcBank2] = colors.mapLcBank2;
        map[(size_t) MemorySource::Rom]     = colors.mapRom;
        map[(size_t) MemorySource::SlotRom] = colors.mapSlotRom;
        map[(size_t) MemorySource::Io]      = colors.mapIo;

        m_model->GetMap()->SetSourceColors (map);

        board.channels = { colors.mapMain, colors.mapRom, colors.mapIo };
        board.voice    = (m_look.GetTheme() != nullptr) ? m_look.GetTheme()->Accent() : board.voice;
        m_model->GetBoard()->SetPalette (board);

        if (m_model->Apply (*mine))
        {
            m_model->GetFrame()->Relayout();
        }
    }

    if (m_isOpen && !wasOpen && !m_paneViews.IsRestoringViews())
    {
        m_paneTabs.ActivatePaneTab (GetId());
    }

    if (m_isOpen != wasOpen)
    {
        m_paneLayout.RelayoutDock();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::Tick
//
////////////////////////////////////////////////////////////////////////////////

bool DevicePanelController::Tick (int64_t nowMs)
{
    m_model->Tick (nowMs);
    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::TryGetTipAt
//
//  Over the memory map's strips, the run of pages there and what it is, at
//  once and following the pointer, as a memory window's byte does; over the
//  disk head, what its colors mean.
//
////////////////////////////////////////////////////////////////////////////////

bool DevicePanelController::TryGetTipAt (POINT clientPx, DxuiTip & tip)
{
    MemoryMapBar    * map   = m_model->GetMap();
    DiskHeadView    * head  = m_model->GetHead();
    SoundBoardView  * board = m_model->GetBoard();



    if (map != nullptr && m_paneRouting.IsRoutable (map) && map->IsVisible() && map->TryGetTipAt (clientPx, tip.text))
    {
        tip.placement = DxuiTip::Placement::FollowPointer;
        tip.isDelayed = true;
        return true;
    }

    if (TryGetGraphicTipAt (clientPx, tip))
    {
        return true;
    }

    //  The tip is placed at the pointer where it first opens, and isn't moved
    //  while the pointer is over a part with the same tip. Moving the balloon
    //  with every move of the pointer lagged a frame behind it.
    if (board != nullptr && m_paneRouting.IsRoutable (board) && board->IsVisible() && board->TryGetTipAt (clientPx, tip.text))
    {
        if (tip.text != m_boardTipText)
        {
            m_boardTipText   = tip.text;
            m_boardTipAnchor = RECT { clientPx.x, clientPx.y, clientPx.x + 1, clientPx.y + 1 };
        }

        tip.placement = DxuiTip::Placement::AtPointer;
        tip.anchor    = m_boardTipAnchor;
        return true;
    }

    m_boardTipText.clear();

    if (head == nullptr || !m_paneRouting.IsRoutable (head))
    {
        return false;
    }

    tip.text = head->GetColorTipAt (clientPx);

    if (tip.text.empty())
    {
        return false;
    }

    tip.placement = DxuiTip::Placement::AtPointer;
    tip.anchor    = RECT { clientPx.x, clientPx.y, clientPx.x + 1, clientPx.y + 1 };
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::TryGetGraphicTipAt
//
//  Over a glyph of the character set, its code; over the DAC meter or its
//  waveform, the level there.
//
////////////////////////////////////////////////////////////////////////////////

bool DevicePanelController::TryGetGraphicTipAt (POINT clientPx, DxuiTip & tip)
{
    CharacterSetView  * charset = m_model->GetCharacterSet();
    DacMeterView      * dac     = m_model->GetDac();
    bool                isShown = false;



    isShown = charset != nullptr && m_paneRouting.IsRoutable (charset) && charset->IsVisible() && charset->TryGetTipAt (clientPx, tip.text);
    isShown = isShown || (dac != nullptr && m_paneRouting.IsRoutable (dac) && dac->IsVisible() && dac->TryGetTipAt (clientPx, tip.text));

    if (isShown)
    {
        tip.placement = DxuiTip::Placement::FollowPointer;
    }

    return isShown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::RouteContentMouse
//
//  A left press anywhere on a graphic focuses it, on its empty space as much
//  as on a mute.
//
////////////////////////////////////////////////////////////////////////////////

bool DevicePanelController::RouteContentMouse (const DxuiMouseEvent & ev)
{
    SoundBoardView  * board       = m_model->GetBoard();
    bool              isLeftPress = ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left;



    for (IDxuiControl * graphic : std::initializer_list<IDxuiControl *> { board, m_model->GetMap(), m_model->GetHead(), m_model->GetMeters() })
    {
        if (isLeftPress && graphic->IsVisible() && m_paneRouting.IsRoutable (graphic) && DxuiDockSite::Contains (graphic->GetBounds(), ev.positionDip))
        {
            m_paneFocus.FocusControl (graphic);
            (void) graphic->OnMouse (ev);
            return true;
        }
    }

    return board != nullptr && m_paneRouting.IsRoutable (board) && board->IsVisible() && board->OnMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelController::AddContentMenuItems
//
////////////////////////////////////////////////////////////////////////////////

void DevicePanelController::AddContentMenuItems (POINT clientPx, PaneMenuItems & items)
{
    (void) clientPx;

    if (m_panelId == "video" || m_panelId == "apple3.video")
    {
        items.push_back ({ L"Open video log", [this] { m_panePlaces.OpenPane (DebuggerLayout::kVideoLog, true); } });
    }
    else if (m_panelId.starts_with ("mockingboard") || m_panelId == "apple3.sound")
    {
        items.push_back ({ L"Open sound log", [this] { m_panePlaces.OpenPane (DebuggerLayout::kSoundLog, true); } });
    }
    else if (m_panelId == "serial-card" || m_panelId.starts_with ("serial-port-") || m_panelId == "apple3.serial")
    {
        items.push_back ({ L"Open serial log", [this] { m_panePlaces.OpenPane (DebuggerLayout::kSerialLog, true); } });
    }
    else if (m_panelId == "uthernet")
    {
        items.push_back ({ L"Open network log", [this] { m_panePlaces.OpenPane (DebuggerLayout::kNetworkLog, true); } });
    }
    else if (m_panelId == "disk" || m_panelId == "hard-disks" || m_panelId == "floppy35")
    {
        items.push_back ({ L"Open disk log", [this] { m_panePlaces.OpenPane (DebuggerLayout::kDiskLog, true); } });
    }
    else if (m_panelId == "mmu" || m_panelId == "language-card" || m_panelId == "apple3.memory")
    {
        items.push_back ({ L"Open memory log", [this] { m_panePlaces.OpenPane (DebuggerLayout::kMemoryLog, true); } });
    }
    else if (m_panelId == "printer" || m_panelId == "mouse" || m_panelId == "cassette" || m_panelId == "no-slot-clock" || m_panelId == "thunderclock")
    {
        items.push_back ({ L"Open device log", [this] { m_panePlaces.OpenPane (DebuggerLayout::kDeviceLog, true); } });
    }
}
