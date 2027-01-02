#include "Pch.h"

#include "Ui/Debugger/Panes/MemoryWindows.h"
#include "Ui/Debugger/Panes/HeatMapPane.h"
#include "Ui/Debugger/Panes/PaneMenuRows.h"
#include "Ui/Debugger/BankList.h"
#include "Ui/Debugger/MemoryActions.h"
#include "Ui/Debugger/WatchActions.h"

#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"
#include "Debugger/Source/SourcePathList.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerMenuCommand.h"
#include "Ui/Debugger/MemoryAddressEntry.h"
#include "Ui/Debugger/MemoryBarCommands.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/MemoryPane.h"
#include "Ui/Debugger/UndoText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowPane::MemoryWindowPane
//
////////////////////////////////////////////////////////////////////////////////

MemoryWindowPane::MemoryWindowPane (const DebuggerPaneParts & parts, MemoryWindowGroup & group, int id) :
    m_windowHost   (parts.windowHost),
    m_paneWindow   (parts.window),
    m_paneReplies  (parts.replies),
    m_paneRouting  (parts.routing),
    m_paneCommands (parts.commands),
    m_latest       (parts.latest),
    m_group        (group),
    m_windowId     (id),
    m_id           (DebuggerLayout::GetMemoryPaneId (id)),
    m_slot         (std::make_unique<DebuggerPaneFrame> (L"Memory commands")),
    m_isOpen       (id == 1)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowPane::~MemoryWindowPane
//
////////////////////////////////////////////////////////////////////////////////

MemoryWindowPane::~MemoryWindowPane() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowPane::GetId
//
////////////////////////////////////////////////////////////////////////////////

const std::wstring & MemoryWindowPane::GetId() const
{
    return m_id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowPane::GetTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring MemoryWindowPane::GetTitle() const
{
    return std::format (L"Memory {}", m_windowId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowPane::GetTabTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring MemoryWindowPane::GetTabTitle() const
{
    if (m_model == nullptr || m_model->GetSpace().empty())
    {
        return GetTitle();
    }

    return std::format (L"{}: {}", GetTitle(), BankList::GetLabel (m_model->GetSpace()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowPane::CreateControls
//
//  Every window exists from the start; the ones not open are hidden.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowPane::CreateControls()
{
    m_view  = m_paneWindow.CreateChild<DxuiHexView>();
    m_model = std::make_unique<MemoryPane> (
        m_windowId, m_view,
        [this] (int window, Word first)
        {
            if (m_windowHost != nullptr)
            {
                m_windowHost->SetDebuggerMemoryWindow (window, first);
            }
        },
        [this] (const DebuggerActionBuilder & build) { m_paneCommands.RunAction (build (m_latest.GetMode())); },
        [this] (const std::string & line)            { m_paneReplies.ShowPaneReply (GetId(), { line }, false); });

    m_view->SetVisible (m_isOpen);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowPane::Configure
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowPane::Configure()
{
    m_model->Configure (m_paneRouting.GetOwnerHwnd());
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowPane::AddToDock
//
//  The window is its command bar over its bytes. The bar is a place at the
//  window's top; the controls, shared by every window, are put in the bar of
//  the one they act on.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowPane::AddToDock (DxuiDockSite & dock)
{
    m_frame = std::make_unique<DebuggerPaneFrame> (GetTitle());
    m_frame->AddPart (m_slot.get(), [] (int, const DxuiDpiScaler & scaler) { return scaler.ToPx (DxuiToolbar::kCompactBandDp); });
    m_frame->AddPart (m_view);
    m_view->SetPaneTextInset (true);

    dock.AddPane (GetId(), GetTitle(), m_frame.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowPane::GetContent
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * MemoryWindowPane::GetContent() const
{
    return m_frame.get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowPane::GetControls
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> MemoryWindowPane::GetControls() const
{
    return { m_slot.get(), m_view };
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowPane::GetColorKey
//
////////////////////////////////////////////////////////////////////////////////

std::optional<PaneColorKeySpec> MemoryWindowPane::GetColorKey() const
{
    return PaneColorKeySpec { m_slot.get(), ColorLegend::Pane::Memory, nullptr };
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowPane::RequestOpen
//
//  A window after the first opens where the first one is.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryWindowPane::RequestOpen()
{
    MemoryWindowPane  * first = m_group.GetWindow (1);



    if (m_windowId == 1)
    {
        return false;
    }

    if (m_windowHost != nullptr && first != nullptr)
    {
        m_windowHost->SetDebuggerMemoryWindow (m_windowId, first->GetModel().GetTopAddress());
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowPane::RequestClose
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryWindowPane::RequestClose()
{
    if (m_windowId == 1)
    {
        return false;
    }

    if (m_windowHost != nullptr)
    {
        m_windowHost->SetDebuggerMemoryWindow (m_windowId, std::nullopt);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowPane::AddContentMenuItems
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowPane::AddContentMenuItems (POINT clientPx, PaneMenuItems & items)
{
    m_group.AddWindowMenuItems (*this, clientPx, items);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowPane::OnGoToKey
//
//  The Address box takes the focus, as with Go to... on the menu.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryWindowPane::OnGoToKey()
{
    m_group.FocusAddressBox();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::MemoryWindowGroup
//
////////////////////////////////////////////////////////////////////////////////

MemoryWindowGroup::MemoryWindowGroup (const DebuggerPaneParts & parts, HeatMapPane & heatMap) :
    m_windowHost (parts.windowHost),
    m_paneScaler (parts.scaler),
    m_paneWindow (parts.window),
    m_paneReplies (parts.replies),
    m_paneDialogs (parts.dialogs),
    m_paneViews (parts.views),
    m_paneLayout (parts.layout),
    m_paneTips (parts.tips),
    m_paneBars (parts.bars),
    m_paneRouting (parts.routing),
    m_paneFocus (parts.focus),
    m_paneTabs (parts.tabs),
    m_panePlaces (parts.places),
    m_paneCommands (parts.commands),
    m_heatMap (heatMap),
    m_latest (parts.latest),
    m_parts (parts),
    m_look (parts.look)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::~MemoryWindowGroup
//
////////////////////////////////////////////////////////////////////////////////

MemoryWindowGroup::~MemoryWindowGroup() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::CreateWindows
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::unique_ptr<IDebuggerPane>> MemoryWindowGroup::CreateWindows()
{
    std::vector<std::unique_ptr<IDebuggerPane>>  windows;



    for (int id = 1; id <= DebuggerViewState::kMaxMemoryWindows; id++)
    {
        std::unique_ptr<MemoryWindowPane>  window = std::make_unique<MemoryWindowPane> (m_parts, *this, id);

        m_windows[(size_t) (id - 1)] = window.get();
        windows.push_back (std::move (window));
    }

    return windows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::GetWindow
//
////////////////////////////////////////////////////////////////////////////////

MemoryWindowPane * MemoryWindowGroup::GetWindow (int id) const
{
    return (id >= 1 && id <= DebuggerViewState::kMaxMemoryWindows) ? m_windows[(size_t) (id - 1)] : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::GetOpenWindows
//
//  In window order, which is the order they are laid out.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<MemoryWindowPane *> MemoryWindowGroup::GetOpenWindows() const
{
    std::vector<MemoryWindowPane *>  open;



    for (MemoryWindowPane * window : m_windows)
    {
        if (window != nullptr && window->IsOpen())
        {
            open.push_back (window);
        }
    }

    return open;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::GetActive
//
//  The window last clicked in, which the Address box and the bar act on, or
//  the one in view when that one is behind another tab; the first window until
//  another is clicked.
//
////////////////////////////////////////////////////////////////////////////////

MemoryWindowPane * MemoryWindowGroup::GetActive() const
{
    return (m_active != nullptr) ? m_active : m_windows[0];
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::GetFocused
//
////////////////////////////////////////////////////////////////////////////////

MemoryWindowPane * MemoryWindowGroup::GetFocused() const
{
    IDxuiControl  * focused = m_paneFocus.GetFocusedControl();



    for (MemoryWindowPane * window : GetOpenWindows())
    {
        if (focused != nullptr && focused == window->GetView())
        {
            return window;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::IsAnyHeatOn
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryWindowGroup::IsAnyHeatOn() const
{
    return std::ranges::any_of (m_windows, [] (const MemoryWindowPane * window) { return window != nullptr && window->GetModel().IsHeatOn(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::ClearHistories
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::ClearHistories()
{
    for (MemoryWindowPane * window : m_windows)
    {
        window->GetModel().ClearHistory();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::ApplyColors
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::ApplyColors()
{
    for (MemoryWindowPane * window : m_windows)
    {
        window->GetModel().SetTextColors  (m_look.GetTextColors());
        window->GetModel().SetHeatPalette (m_look.GetHeatPalette());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::CreateControls
//
//  The bar before its Address box, so the box paints over the strip.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::CreateControls()
{
    m_bar = m_paneWindow.CreateChild<DxuiToolbar>();
    m_box = m_paneWindow.CreateChild<DxuiTextInput>();

    m_bar->SetKeyboardStops (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowPane::GetFindView
//
////////////////////////////////////////////////////////////////////////////////

IDxuiFindTarget * MemoryWindowPane::GetFindView() const
{
    return m_model.get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::Configure
//
//  Visual Studio's memory window bar: the Address box, Refresh, Columns and
//  the grouping. View > Memory opens another window. Typing into the bytes or
//  POKE at the console writes memory, so the bar has no poke box; a window
//  closes from its tab.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::Configure()
{
    MemoryBarCommands::Handlers  handlers;



    handlers.dispatch  = [this] (int id) { RunBarEntry (id); };
    handlers.getLabel  = [this] (int id) { return GetBarLabel (id); };
    handlers.isEnabled = [this] (int id) { return IsBarEnabled (id); };
    handlers.isChecked = [this] (int id) { return id == MemoryBarCommands::kHeat && GetActive() != nullptr && GetActive()->GetModel().IsHeatOn(); };
    handlers.getTip    = [this] (int id) { return GetBarTip (id); };

    m_commands     = std::make_unique<MemoryBarCommands>  (std::move (handlers));
    m_addressEntry = std::make_unique<MemoryAddressEntry> (m_box);

    m_addressEntry->SetTooltips (L"Address: a hex address, a register, a symbol, or an expression such as (3E),Y; Enter goes there",
                                 L"Addresses entered before");

    m_bar->SetTextRenderer  (m_paneWindow.GetTextRenderer());
    m_box->SetTextRenderer  (m_paneWindow.GetTextRenderer());
    m_bar->SetPopupHost     (m_paneWindow.GetPopupHost());
    m_bar->SetIconFace      (DxuiToolbar::kMdl2IconFace);
    m_bar->SetCompact       (true);
    m_bar->SetPaneTextInset (true);
    m_bar->SetBottomEdge    (false);
    m_bar->EnableSeeMore    (s_kpszMdl2More, L"See more");
    SetBarEntries();
    m_bar->SetVisible       (false);

    m_box->SetHwnd        (m_paneRouting.GetOwnerHwnd());
    m_box->SetMaxLength   (256);
    m_box->SetPlaceholder (L"Address: 0300, PC, (3E),Y");

    SetBarMenus();

    //  Over a byte, its address and value, and its heat while the heat is on.
    for (MemoryWindowPane * window : m_windows)
    {
        if (window != nullptr && window->GetView() != nullptr)
        {
            window->GetView()->SetTipFn ([this] (POINT clientPx, DxuiTip & tip) { return TryGetTipAt (clientPx, tip); });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::SetBarMenus
//
//  The Address box's history, newest first, and the machine's banks. Built
//  again whenever the history changes, since the rows have the state they
//  were built with.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::SetBarMenus()
{
    std::vector<DxuiPopupMenuItem>  history;



    for (const std::wstring & entered : m_history)
    {
        history.push_back (DxuiPopupMenuItem::ForCommand (DebuggerMenuCommand::Make (entered, [this, entered]
        {
            m_box->SetText (entered);
            SubmitBox();
        })));
    }

    m_bar->SetDropDownItems (MemoryBarCommands::kAddress, std::move (history));

    if (m_hasBanks && m_latest.Get() != nullptr)
    {
        m_bar->SetDropDownItems (MemoryBarCommands::kBank, BankList::BuildItems (m_latest.Get()->spaces,
                                                                                 [this] { return GetActive()->GetModel().GetSpace(); },
                                                                                 [this] (const std::string & word) { ChooseSpace (word); }));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::GetBarLabel
//
//  The bank list has the active window's bank; every other entry has its
//  label from the bar's rows.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring MemoryWindowGroup::GetBarLabel (int id) const
{
    return (id == MemoryBarCommands::kBank) ? BankList::GetLabel (GetActive()->GetModel().GetSpace()) : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::IsBarEnabled
//
//  Undo and Redo, while the active window has an edit to take back or make
//  again.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryWindowGroup::IsBarEnabled (int id) const
{
    MemoryWindowPane  * window = GetActive();



    if (id == MemoryBarCommands::kUndo)
    {
        return window != nullptr && window->GetModel().CanUndo();
    }

    if (id == MemoryBarCommands::kRedo)
    {
        return window != nullptr && window->GetModel().CanRedo();
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::GetBarTip
//
//  Undo's and Redo's tips quote what they would act on.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring MemoryWindowGroup::GetBarTip (int id) const
{
    MemoryWindowPane  * window = GetActive();
    std::wstring        text;



    if (window != nullptr && id == MemoryBarCommands::kUndo && window->GetModel().CanUndo())
    {
        text = UndoText::GetLabel (false, window->GetModel().GetUndoText());
    }
    else if (window != nullptr && id == MemoryBarCommands::kRedo && window->GetModel().CanRedo())
    {
        text = UndoText::GetLabel (true, window->GetModel().GetRedoText());
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::RunBarEntry
//
//  The drop-downs open from the strip; a choice from one comes back through
//  ChooseColumns.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::RunBarEntry (int id)
{
    switch (id)
    {
    case MemoryBarCommands::kAddress:
        m_paneFocus.FocusControl (m_box);
        break;

    case MemoryBarCommands::kRefresh:
        GetActive()->GetModel().Refresh();
        break;

    case MemoryBarCommands::kUndo:
    case MemoryBarCommands::kRedo:
        Undo (GetActive(), id == MemoryBarCommands::kRedo);
        break;

    case MemoryBarCommands::kHeat:
        GetActive()->GetModel().SetHeatOn (!GetActive()->GetModel().IsHeatOn());
        m_paneViews.SyncHeatRecording();
        break;

    default:
        break;
    }

    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::ChooseColumns
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::ChooseColumns (int columns)
{
    GetActive()->GetModel().SetColumns (columns);
    SetBarMenus();
    m_paneLayout.RelayoutWindow();
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::ChooseSpace
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::ChooseSpace (const std::string & space)
{
    MemoryWindowPane            * window   = GetActive();
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();
    Word                          address  = 0;



    if (snapshot == nullptr || m_windowHost == nullptr || space == window->GetModel().GetSpace())
    {
        return;
    }

    address = BankList::GetAddressIn (snapshot->spaces, space, window->GetModel().GetTopAddress());
    m_windowHost->GoToDebuggerMemory (window->GetWindowId(), BankList::GetAddressText (space, address));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::GoToCurrentView
//
//  A window in a memory space goes through the machine's thread, which moves
//  it out of the space.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::GoToCurrentView (MemoryWindowPane & window, Word address)
{
    if (window.GetModel().GetSpace().empty() || m_windowHost == nullptr)
    {
        window.GetModel().GoTo (address);
        return;
    }

    m_windowHost->GoToDebuggerMemory (window.GetWindowId(), BankList::GetAddressText (std::string(), address));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::AddHistory
//
//  Newest first, each address once, as Visual Studio's Address box lists it.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::AddHistory (const std::wstring & text)
{
    constexpr size_t  kMaxHistory = 16;
    std::wstring      entered     = text;



    std::erase (m_history, entered);
    m_history.insert (m_history.begin(), entered);

    if (m_history.size() > kMaxHistory)
    {
        m_history.resize (kMaxHistory);
    }

    SetBarMenus();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::SubmitBox
//
//  A word of hex digits can be a register or a symbol, as A and FADD are, so
//  it goes to the resolver. One with a $ or a digit first is a number.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::SubmitBox()
{
    const std::wstring &  text     = m_box->GetText();
    Word                  address  = 0;
    bool                  isBlank  = std::all_of (text.begin(), text.end(), [] (wchar_t ch) { return iswspace (ch) != 0; });



    if (isBlank)
    {
        return;
    }

    AddHistory (text);

    if (TextDialog::TryParseHexOnly (text, address))
    {
        GoToCurrentView (*GetActive(), address);
    }
    else if (m_windowHost != nullptr)
    {
        m_windowHost->GoToDebuggerMemory (GetActive()->GetWindowId(), SourcePathList::WideToUtf8 (m_box->GetText()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::Undo
//
//  A window's last edit taken back, or with `redo` made again, while the
//  machine is stopped and the window takes edits.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::Undo (MemoryWindowPane * window, bool redo)
{
    if (window == nullptr)
    {
        return;
    }

    (void) (redo ? window->GetModel().Redo() : window->GetModel().Undo());
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::GetPaneOfSharedControl
//
//  The bar and its Address box are in the pane they sit in.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring MemoryWindowGroup::GetPaneOfSharedControl (const IDxuiControl * control) const
{
    return (control != nullptr && (control == m_bar || control == m_box)) ? m_barPane : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::TakesTyping
//
//  A window's bytes are typed into, as a box is.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryWindowGroup::TakesTyping (const IDxuiControl * control) const
{
    return std::ranges::any_of (GetOpenWindows(), [control] (const MemoryWindowPane * window) { return control != nullptr && control == window->GetView(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::Apply
//
//  A Go to the CPU thread resolved, once; a Find's or a comparison's
//  results; then which windows are open: each one the snapshot lists is
//  shown and given its bytes, and the rest are hidden. A window opened comes
//  to the front of its tab group.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::Apply (const DebuggerViewSnapshot & snapshot)
{
    std::array<bool, DebuggerViewState::kMaxMemoryWindows>  open    = {};
    bool                                                    changed = false;
    bool                                                    isMoved = false;



    if (snapshot.goTo.has_value() && snapshot.goTo->serial != m_goToSerial && snapshot.goTo->window != DebuggerViewState::kHeatMapGoTo)
    {
        const DebuggerViewSnapshot::GoTo & goTo = *snapshot.goTo;

        m_goToSerial = goTo.serial;

        if (goTo.address.has_value() && GetWindow (goTo.window) != nullptr)
        {
            GetWindow (goTo.window)->GetModel().GoTo (*goTo.address);
        }
        else
        {
            m_paneReplies.ShowPaneReply (GetWindow (goTo.window) != nullptr ? GetWindow (goTo.window)->GetId() : std::wstring(),
                                  { std::format ("\"{}\" is not an address.", goTo.text), goTo.error }, true);
        }
    }

    m_isPaused    = snapshot.isPaused;
    m_hasSnapshot = true;

    ApplyResults (snapshot);
    ApplyBanks   (snapshot);

    for (const DebuggerViewSnapshot::MemoryWindow & window : snapshot.memoryWindows)
    {
        MemoryWindowPane  * each = GetWindow (window.id);



        if (each == nullptr)
        {
            continue;
        }

        open[(size_t) (window.id - 1)] = true;

        each->GetModel().SetTextColors (m_look.GetTextColors());
        each->GetModel().SetPaused     (snapshot.isPaused);
        each->GetModel().SetCycles     (snapshot.cycles);
        each->GetModel().SetSlotCards  (snapshot.slotCards);
        each->GetModel().SetMachineId  (snapshot.machineId);
        each->GetModel().SetMemoryImage (window.space.empty() ? snapshot.memoryImage : window.image);
        each->GetModel().SetSymbols    (snapshot.symbols == nullptr ? nullptr : std::shared_ptr<const std::vector<SymbolInfo>> (snapshot.symbols, &snapshot.symbols->symbols));

        //  The heat is counted by the CPU's addresses, so a window in a bank
        //  has none.
        each->GetModel().SetHeat (window.space.empty() ? snapshot.heatColumns : nullptr, m_look.GetHeatPalette());

        //  Bytes are edited while the machine is stopped, as Visual Studio's
        //  memory window allows: a running machine would overwrite the edit,
        //  or be changed under the code using it.
        if (each->GetView()->GetSourceEdit().IsEditable() != snapshot.isPaused)
        {
            each->GetView()->GetSourceEdit().SetEditable (snapshot.isPaused);
        }

        isMoved = each->GetModel().GetSpace() != window.space;
        each->GetModel().Apply (window);

        if (isMoved)
        {
            m_paneTabs.SetPaneTitle (each->GetId(), each->GetTabTitle());
        }
    }

    for (size_t i = 0; i < m_windows.size(); i++)
    {
        if (m_windows[i]->IsOpen() != open[i])
        {
            m_windows[i]->SetOpen (open[i]);
            changed = true;

            if (open[i])
            {
                m_paneTabs.ActivatePaneTab (m_windows[i]->GetId());
            }
        }

        if (!open[i] && m_active == m_windows[i])
        {
            m_active = nullptr;
        }
    }

    if (changed)
    {
        m_paneLayout.RelayoutDock();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::ApplyResults
//
//  A Find's hits or a comparison's differences, once the snapshot has the
//  ones its command made.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::ApplyResults (const DebuggerViewSnapshot & snapshot)
{
    m_compareSerial = snapshot.compareSerial;

    if (m_compare.isAwaiting && snapshot.compareSerial != m_compare.awaited && GetWindow (m_compare.window) != nullptr)
    {
        m_compare.isAwaiting = false;
        GetWindow (m_compare.window)->GetModel().SetComparison (snapshot.comparison);
        m_paneLayout.Repaint();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::Tick
//
//  Each open window sends a read request around the rows it scrolled to,
//  and its scrollbars fade.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryWindowGroup::Tick (int64_t nowMs)
{
    bool  isAnimating = false;



    for (MemoryWindowPane * window : GetOpenWindows())
    {
        window->GetModel().FollowScroll();
        isAnimating = window->GetView()->TickScrollbars (nowMs) || isAnimating;
    }

    return isAnimating;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowPane::SetTextZoom
//
//  Each memory window's bytes are sized apart from the other windows', so
//  zooming one does not resize the rest.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowPane::SetTextZoom (float zoom)
{
    if (m_view != nullptr)
    {
        m_view->SetZoom (zoom);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::PlaceBar
//
//  The bar sits in the bar of the window it acts on: the active one when it
//  is shown in this window, or else the first one shown, which becomes the
//  active one. With none shown in this window, it hides.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::PlaceBar()
{
    DebuggerPaneFrame  * slot   = nullptr;
    MemoryWindowPane   * owner  = GetActive();
    DxuiWindow         * host   = nullptr;
    RECT                 bounds = {};



    if (owner != nullptr && owner->GetSlot()->IsVisible())
    {
        slot      = owner->GetSlot();
        m_barPane = owner->GetId();
    }

    for (size_t i = 0; slot == nullptr && i < m_windows.size(); i++)
    {
        if (m_windows[i]->GetSlot()->IsVisible())
        {
            slot      = m_windows[i]->GetSlot();
            m_barPane = m_windows[i]->GetId();
            m_active  = m_windows[i];
        }
    }

    //  The bar is the pane's, so it goes with the pane into a floating
    //  window; with no pane to sit in, it is put in the main window.
    host = (slot != nullptr) ? m_paneBars.GetPaneWindow (m_barPane) : m_paneBars.GetPaneWindow (std::wstring());
    MoveBar (host);

    if (slot == nullptr)
    {
        m_barPane.clear();
    }

    m_bar->SetVisible (slot != nullptr);

    //  A hidden box has no focus, or it would go on taking the keys; they go
    //  back to the command line, as they do when the find bar closes.
    m_box->SetVisible (slot != nullptr);

    if (slot == nullptr && m_paneFocus.GetFocusedControl() == m_box)
    {
        m_paneFocus.FocusDefault();
    }

    if (slot == nullptr)
    {
        return;
    }

    //  The strip lays out its own entries, the Address box among them, and
    //  moves what does not fit into its "..." menu.
    bounds = slot->GetBounds();

    m_bar->SetTextRenderer   (host->GetTextRenderer());
    m_box->SetTextRenderer   (host->GetTextRenderer());
    m_bar->SetPopupHost      (host->GetPopupHost());
    m_bar->SetHostClientRect (host->GetBounds());
    m_bar->Layout            (m_paneBars.GetBarStrip (m_barPane, bounds), m_paneScaler);

    host->SetChildClip (m_bar, bounds);
    host->SetChildClip (m_box, bounds);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::MoveBar
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::MoveBar (DxuiWindow * to)
{
    DxuiWindow  * from = (m_barHost != nullptr) ? m_barHost : m_paneBars.GetPaneWindow (std::wstring());



    if (to == from)
    {
        return;
    }

    m_panePlaces.MoveSharedControls ({ m_bar, m_box }, from, to);
    m_barHost = to;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::OnFloatClosed
//
//  The bar may be sitting in a window of the floating one, and would go
//  with it.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::OnFloatClosed (DxuiWindow * window)
{
    if (m_barHost == window)
    {
        MoveBar (m_paneBars.GetPaneWindow (std::wstring()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::RouteBarMouse
//
//  As the command bar's, less the Address box: the box is a control of its
//  own and takes its presses as every box does.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryWindowGroup::RouteBarMouse (const DxuiMouseEvent & ev)
{
    int   x     = ev.positionDip.x;
    int   y     = ev.positionDip.y;
    bool  open  = false;
    bool  over  = false;



    if (!m_paneRouting.IsBarRouted (m_barPane))
    {
        return false;
    }

    open = m_bar->IsMenuOpen();
    over = m_bar->IsVisible() && DxuiDockSite::Contains (m_bar->GetBounds(), POINT { x, y }) &&
           !(m_box->IsVisible() && DxuiDockSite::Contains (m_box->GetBounds(), POINT { x, y }));

    if (!over && !open)
    {
        m_bar->OnToolbarMouseLeave();
        return false;
    }

    //  The right button over the strip opens the pane's own menu.
    if ((ev.kind == DxuiMouseEventKind::Down || ev.kind == DxuiMouseEventKind::Up) && ev.button != DxuiMouseButton::Left && !open)
    {
        return false;
    }

    switch (ev.kind)
    {
    case DxuiMouseEventKind::Move:
        m_paneTips.UpdateTooltip (ev.positionDip);
        return m_bar->OnToolbarMouseMove (x, y);

    case DxuiMouseEventKind::Down:
        //  The rows have the checks they were built with, and the active
        //  window may have changed since, so they are built again here.
        if (!open)
        {
            SetBarMenus();
        }

        return m_bar->OnToolbarLButtonDown (x, y);

    case DxuiMouseEventKind::Up:
        return m_bar->OnToolbarLButtonUp (x, y);

    default:
        return open;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::RouteContentMouse
//
//  A drag in a window has its events until it ends; a press or the wheel
//  goes to the window under it, and a press makes it the active one.
//  Every window gets the release, so none is left mid-drag.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryWindowGroup::RouteContentMouse (const DxuiMouseEvent & ev)
{
    POINT  at = ev.positionDip;



    for (MemoryWindowPane * window : GetOpenWindows())
    {
        DxuiHexView  * view   = window->GetView();
        RECT           bounds = view->GetBounds();
        bool           inside = view->IsVisible() && at.x >= bounds.left && at.x < bounds.right && at.y >= bounds.top && at.y < bounds.bottom;

        if (!m_paneRouting.IsRoutable (view))
        {
            continue;
        }

        if (view->IsDragging() && ev.kind != DxuiMouseEventKind::Down)
        {
            (void) view->OnMouse (ev);
            return true;
        }

        if (inside && (ev.kind == DxuiMouseEventKind::Down || ev.kind == DxuiMouseEventKind::Wheel))
        {
            (void) view->OnMouse (ev);

            //  A press starts a selection or an edit, which the address tip
            //  would sit over; the next move brings it back.
            if (ev.kind == DxuiMouseEventKind::Down)
            {
                m_paneTips.HideTooltip();
                m_paneFocus.FocusControl (view);
                m_active = window;
            }

            return true;
        }

        if (ev.kind == DxuiMouseEventKind::Up)
        {
            (void) view->OnMouse (ev);
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::RouteEditKey
//
//  Typing into a window is an edit, which the address tip would sit over;
//  the next move of the pointer brings it back. Characters go to the
//  window's bytes, and Ctrl+Z and Ctrl+Y undo and redo its edits. Alt+Down
//  in the address box opens its list.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryWindowGroup::RouteEditKey (const DxuiKeyEvent & ev, IDxuiControl * focused)
{
    MemoryWindowPane  * window = GetFocused();



    //  Alt+Down or F4 in the address box opens its earlier addresses, as in
    //  a combo box.
    if (focused != nullptr && focused == m_box && ev.kind == DxuiKeyEventKind::Down && m_bar != nullptr &&
        ((ev.vk == VK_DOWN && ev.alt && !ev.ctrl) || (ev.vk == VK_F4 && !ev.alt && !ev.ctrl)))
    {
        m_bar->OpenDropDownList (MemoryBarCommands::kAddress);
        return true;
    }

    if (window == nullptr || focused != window->GetView())
    {
        return false;
    }

    if (ev.kind == DxuiKeyEventKind::Down)
    {
        m_paneTips.HideTooltip();
    }

    if (ev.kind == DxuiKeyEventKind::Char)
    {
        return focused->OnKey (ev);
    }

    if (ev.kind == DxuiKeyEventKind::Down && ev.ctrl && !ev.alt && (ev.vk == 'Z' || ev.vk == 'Y'))
    {
        Undo (window, ev.vk == 'Y');
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::OnMappedAction
//
//  Find, F3 and Shift+F3 are the window's find box's, as in every pane
//  with one: the window's model is its find target.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryWindowGroup::OnMappedAction (DebuggerKeySchemes::Action action, IDxuiControl *)
{
    (void) action;

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::SubmitTextBox
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryWindowGroup::SubmitTextBox (DxuiTextInput * box)
{
    if (box != m_box)
    {
        return false;
    }

    SubmitBox();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::TryGetTipAt
//
//  Over a byte of an open window, in either column, its address, after the
//  open delay and then following the pointer itself rather than snapping
//  from byte to byte; and while heat is on, its counts and what its tint
//  means.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryWindowGroup::TryGetTipAt (POINT clientPx, DxuiTip & tip)
{
    for (MemoryWindowPane * window : GetOpenWindows())
    {
        DxuiHexView  * view = window->GetView();

        if (m_paneRouting.IsRoutable (view) && view->IsVisible() && DxuiDockSite::Contains (view->GetBounds(), clientPx) &&
            view->TryGetByteTipAt (clientPx, tip.anchor, tip.text))
        {
            HeatStrip::Tip  heat = window->GetModel().GetHeatTip (view->HitTestPoint (clientPx).offset);

            if (!heat.text.empty())
            {
                tip.text += L"\n\n" + heat.text;
                tip.bars  = std::move (heat.bars);
            }

            tip.placement   = DxuiTip::Placement::FollowPointer;
            tip.isDelayed   = true;
            tip.isMonospace = true;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::TryGetCaretTip
//
//  The tip of the byte at the caret of the focused window's view, as the
//  pointer's tip over it, against the byte, after the open delay.
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryWindowGroup::TryGetCaretTip (const IDxuiControl * focused, DxuiTip & tip)
{
    for (MemoryWindowPane * window : GetOpenWindows())
    {
        DxuiHexView  * view = window->GetView();

        if (view == focused && view->IsVisible() && view->TryGetCaretTip (tip.anchor, tip.text))
        {
            HeatStrip::Tip  heat = window->GetModel().GetHeatTip (view->GetCaret());

            if (!heat.text.empty())
            {
                tip.text += L"\n\n" + heat.text;
                tip.bars  = std::move (heat.bars);
            }

            tip.placement   = DxuiTip::Placement::AtAnchor;
            tip.isMonospace = true;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::AddWindowMenuItems
//
//  Grouped: the two copies, then going and finding, with the byte's last
//  reader and writer under Last access, then what acts on a selection (Fill
//  and Copy write the machine, so only while it is stopped; Compare reads
//  it, so at any time), then the byte's watch and bookmark. The view's
//  format choices are under Display. Undo and Redo are the bar's.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::AddWindowMenuItems (MemoryWindowPane & window, POINT clientPx, PaneMenuItems & items)
{
    MemoryWindowPane                * each     = &window;
    MemoryPane                      & model    = window.GetModel();
    std::optional<Word>               byte;
    std::vector<DxuiPopupMenuItem>    viewItems;
    std::vector<DxuiPopupMenuItem>    copyItems;
    std::vector<DxuiPopupMenuItem>    displayItems;
    PaneMenuItems                     access;
    bool                              isPaused = m_isPaused;
    std::string                       space    = model.GetSpace();
    DebugAddress                      fixed;



    if (!window.IsOpen() || !m_paneRouting.IsRoutable (window.GetView()) || !window.GetView()->IsVisible() ||
        !DxuiDockSite::Contains (window.GetView()->GetBounds(), clientPx))
    {
        return;
    }

    m_active = each;

    //  The bytes, the actions and the byte's last access are the window's
    //  bank's. What the CPU reads by an address alone, as a pointer, is left
    //  out of a window in a bank.
    if (!space.empty())
    {
        (void) DebugAddress::Parse (space + DebugAddress::kColon + '0', DebugAddress::kColon, fixed);
    }

    window.GetView()->SetOnSettingsChanged ([this, each]
    {
        each->GetModel().SyncFromView();
        SetBarMenus();
        m_paneLayout.RelayoutWindow();
        m_paneLayout.Repaint();
    });

    //  The hex view's menu, Copy apart from its format choices.
    window.GetView()->BuildContextMenu (viewItems);

    for (const DxuiPopupMenuItem & item : viewItems)
    {
        std::wstring  label = (item.command != nullptr) ? item.command->label : std::wstring();



        std::erase (label, L'&');
        (label == L"Copy" ? copyItems : displayItems).push_back (item);
    }

    byte = model.GetAddressAt (clientPx);

    AppendViewItems (copyItems, std::wstring(), items);

    if (model.GetSelectedRange().has_value() && isPaused)
    {
        items.push_back ({ L"Copy selection to...", [this, each] { CopySelection (each); } });
    }

    items.push_back (PaneMenu::MakeSeparator());
    items.push_back ({ L"Go to...", [this] { FocusAddressBox(); } });

    //  The word the byte and the one after it make, as a pointer: the window
    //  goes to where it points.
    if (byte.has_value() && space.empty() && m_latest.Get() != nullptr && m_latest.Get()->memoryImage != nullptr)
    {
        std::optional<Word>  target = MemoryPane::GetWordAt (*m_latest.Get()->memoryImage, *byte);

        if (target.has_value())
        {
            items.push_back ({ std::format (L"Go to ${:04X}, the word here", *target), [each, at = *target] { each->GetModel().GoTo (at); } });
        }
    }

    if (byte.has_value() && (space.empty() || fixed.GetSpace() == DebugAddressSpace::Bank))
    {
        m_heatMap.AddAccessItems (*byte, space.empty() ? HeatMapOptions::Bank::Cpu : HeatMapOptions::MakeNumberedBank (fixed.GetBank()), access);

        for (auto & [label, action] : access)
        {
            if (!label.empty())
            {
                items.push_back ({ PaneMenu::MakeInSubmenu (L"Last access", label), action });
            }
        }

        PaneMenuRows::AddFindWriter (m_latest, m_paneCommands, *byte, items);
    }

    items.push_back ({ L"Find...", [this, each] { m_paneFocus.FocusControl (each->GetView()); (void) m_paneCommands.RunKeyAction (DebuggerKeySchemes::Action::Find); } });

    if (model.GetSelectedRange().has_value())
    {
        items.push_back (PaneMenu::MakeSeparator());

        if (isPaused)
        {
            items.push_back ({ L"Fill selection...", [this, each] { FillSelection (each); } });
        }

        items.push_back ({ L"Compare with...", [this, each] { CompareSelection (each); } });
    }

    if (model.HasComparison())
    {
        items.push_back ({ model.IsShowingOther() ? L"View this range's values" : L"View the other range's values", [each] { each->GetModel().ToggleShowOther(); } });
        items.push_back ({ L"Clear comparison", [each] { each->GetModel().ClearComparison(); } });
    }

    items.push_back (PaneMenu::MakeSeparator());
    AppendViewItems (displayItems, L"Display", items);

    if (byte.has_value() && *byte < 0x100 && space.empty())
    {
        items.push_back ({ L"Add as pointer watch", [this, at = (Byte) *byte] { m_paneCommands.RunAction (WatchActions::GetAddZeroPagePointer (at, m_latest.GetMode())); } });
    }

    if (byte.has_value())
    {
        PaneMenuRows::AddBookmark (m_latest, m_paneCommands, *byte, items, space);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::AppendViewItems
//
//  The view's menu as the pane menu's rows: a check as kChecked, a submenu's
//  rows under its label, a disabled row with no action, and no mnemonic.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::AppendViewItems (const std::vector<DxuiPopupMenuItem> & from, const std::wstring & submenu, PaneMenuItems & items)
{
    for (const DxuiPopupMenuItem & each : from)
    {
        std::wstring  label     = (each.command != nullptr) ? each.command->label : std::wstring();
        bool          isChecked = false;
        bool          isEnabled = true;



        std::erase (label, L'&');

        if (each.kind == DxuiPopupMenuItem::Kind::Separator && submenu.empty())
        {
            items.push_back (PaneMenu::MakeSeparator());
        }
        else if (each.kind == DxuiPopupMenuItem::Kind::Submenu)
        {
            AppendViewItems (each.children, submenu.empty() ? label : submenu, items);
        }
        else if (each.kind == DxuiPopupMenuItem::Kind::Command && each.command != nullptr)
        {
            isChecked = each.command->isChecked && each.command->isChecked();
            isEnabled = !each.command->isEnabled || each.command->isEnabled();
            label     = isChecked ? std::wstring (1, PaneMenu::kChecked) + label : label;
            label     = submenu.empty() ? label : PaneMenu::MakeInSubmenu (submenu, label);

            items.push_back ({ label, isEnabled ? std::function<void()> ([command = each.command] { command->dispatch(); }) : std::function<void()>() });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::SetBarEntries
//
//  The bar's commands, with the bank list on a machine with banks.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::SetBarEntries()
{
    m_bar->SetEntries (m_commands->BuildEntries (m_addressEntry.get(), m_hasBanks));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::ApplyBanks
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::ApplyBanks (const DebuggerViewSnapshot & snapshot)
{
    if (snapshot.hasBanks == m_hasBanks)
    {
        return;
    }

    m_hasBanks = snapshot.hasBanks;

    SetBarEntries();
    SetBarMenus();
    m_paneLayout.RelayoutDock();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::FillSelection
//
//  F of the selection with the bytes typed, repeated over it.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::FillSelection (MemoryWindowPane * window)
{
    std::optional<std::pair<Word, Word>>  range = (window != nullptr) ? window->GetModel().GetSelectedRange() : std::nullopt;
    std::optional<std::wstring>           typed;
    std::vector<Byte>                     bytes;



    if (window == nullptr || !range.has_value())
    {
        return;
    }

    typed = m_paneDialogs.RunTextDialog (L"Fill selection", L"Bytes", L"00 or A9 20", [] (const std::wstring & text, std::wstring & error)
    {
        std::vector<Byte>  parsed;

        error = L"Type one or more hex bytes, as 00 or A9 20.";
        return TextDialog::TryParseBytes (text, parsed);
    });

    if (typed.has_value() && TextDialog::TryParseBytes (*typed, bytes))
    {
        m_paneCommands.RunAction (DebuggerActions::InSpace (MemoryActions::GetFillMemory (range->first, range->second, bytes, m_latest.GetMode()), window->GetModel().GetSpace(), m_latest.GetMode()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::CopySelection
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::CopySelection (MemoryWindowPane * window)
{
    std::optional<std::pair<Word, Word>>  range = (window != nullptr) ? window->GetModel().GetSelectedRange() : std::nullopt;
    std::optional<std::wstring>           typed;
    Word                                  to    = 0;



    if (window == nullptr || !range.has_value())
    {
        return;
    }

    typed = m_paneDialogs.RunTextDialog (L"Copy selection to", L"Address", L"$6000", [] (const std::wstring & text, std::wstring & error)
    {
        Word  address = 0;

        error = L"Type an address, one to four hex digits, as $6000.";
        return TextDialog::TryParseAddress (text, address);
    });

    if (typed.has_value() && TextDialog::TryParseAddress (*typed, to))
    {
        m_paneCommands.RunAction (DebuggerActions::InSpace (MemoryActions::GetMoveMemory (to, range->first, range->second, m_latest.GetMode()), window->GetModel().GetSpace(), m_latest.GetMode()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::CompareSelection
//
//  MC of the selection with the range at the address typed; the window
//  marks the bytes that differ once the snapshot has them.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::CompareSelection (MemoryWindowPane * window)
{
    std::optional<std::pair<Word, Word>>  range = (window != nullptr) ? window->GetModel().GetSelectedRange() : std::nullopt;
    std::optional<std::wstring>           typed;
    Word                                  other = 0;



    if (window == nullptr || !range.has_value() || !m_hasSnapshot)
    {
        return;
    }

    typed = m_paneDialogs.RunTextDialog (L"Compare with", L"Address", L"$6000", [] (const std::wstring & text, std::wstring & error)
    {
        Word  address = 0;

        error = L"Type an address, one to four hex digits, as $6000.";
        return TextDialog::TryParseAddress (text, address);
    });

    if (typed.has_value() && TextDialog::TryParseAddress (*typed, other))
    {
        m_compare = Compare { window->GetWindowId(), m_compareSerial, true };
        m_paneCommands.RunAction (DebuggerActions::InSpace (MemoryActions::GetCompareMemory (other, range->first, range->second, m_latest.GetMode()), window->GetModel().GetSpace(), m_latest.GetMode()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::ShowAddress
//
//  A cell clicked on the heat map: the memory window last used goes to its
//  address if it is in view, or else the first that is. With none in view
//  the window last used goes there and its tab comes forward, which puts the
//  heat map behind it when they share a group, as they do by default.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::ShowAddress (Word address)
{
    MemoryWindowPane  * pane = GetActive();



    if (!pane->GetView()->IsVisible())
    {
        for (MemoryWindowPane * open : GetOpenWindows())
        {
            if (open->GetView()->IsVisible())
            {
                pane = open;
                break;
            }
        }
    }

    GoToCurrentView (*pane, address);

    if (!pane->GetView()->IsVisible())
    {
        m_paneTabs.ActivatePaneTab (pane->GetId());
        m_paneViews.SyncHeatRecording();
    }

    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowGroup::AddShowInItems
//
//  "Show <what> in Memory N" for every memory pane open, each resolving the
//  same Go to text in its own pane.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowGroup::AddShowInItems (const std::wstring & what, const std::string & goTo, PaneMenuItems & items)
{
    for (MemoryWindowPane * window : GetOpenWindows())
    {
        int  id = window->GetWindowId();

        items.push_back ({ std::format (L"Show {} in Memory {}", what, id), [this, id, goTo]
        {
            IDebuggerWindowHost  * windowHost = m_windowHost;



            if (windowHost != nullptr)
            {
                windowHost->GoToDebuggerMemory (id, goTo);
            }
        } });
    }
}
