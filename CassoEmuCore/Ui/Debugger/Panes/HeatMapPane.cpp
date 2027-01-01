#include "Pch.h"

#include "Ui/Debugger/Panes/HeatMapPane.h"

#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"
#include "Debugger/HeatAccessJump.h"
#include "Machines/Apple2/Common/Z80AddressMap.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerMenuCommand.h"
#include "Ui/Debugger/HeatMapBarCommands.h"
#include "Ui/Debugger/MemoryAddressEntry.h"
#include "Ui/Debugger/TextDialog.h"
#include "Debugger/Source/SourcePathList.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"





//  The address box's entry on the bar, and its tip while what it has is an
//  address.
static constexpr int              s_kAddressEntryId = 1000;
static constexpr const wchar_t *  s_kAddressTip     = L"Address: a hex address, a register, a symbol, or an expression; Enter moves the map to it at the largest zoom";

//  The rows a menu on a byte or a heat map cell gets for its last accesses.
static constexpr HeatMapView::PickAction  s_kAccessRows[] =
{
    HeatMapView::PickAction::ShowWriter,
    HeatMapView::PickAction::ShowReader,
    HeatMapView::PickAction::RewindToWrite,
    HeatMapView::PickAction::RewindToRead,
};





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::HeatMapPane
//
////////////////////////////////////////////////////////////////////////////////

HeatMapPane::HeatMapPane (const DebuggerPaneParts & parts, Ranges ranges) :
    m_windowHost    (parts.windowHost),
    m_paneScaler    (parts.scaler),
    m_paneWindow    (parts.window),
    m_paneReplies   (parts.replies),
    m_paneLayout    (parts.layout),
    m_paneTips      (parts.tips),
    m_paneBars      (parts.bars),
    m_paneRouting   (parts.routing),
    m_paneFocus     (parts.focus),
    m_paneNavigator (parts.navigator),
    m_look          (parts.look),
    m_latest        (parts.latest),
    m_ranges        (std::move (ranges)),
    m_bar           (parts, DebuggerLayout::kHeatMap, L"Heat map commands")
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::~HeatMapPane
//
////////////////////////////////////////////////////////////////////////////////

HeatMapPane::~HeatMapPane() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::GetId
//
////////////////////////////////////////////////////////////////////////////////

const std::wstring & HeatMapPane::GetId() const
{
    static const std::wstring  s_kId = DebuggerLayout::kHeatMap;



    return s_kId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::CreateControls
//
//  The map, then its bar and the strip beside its tabs, which paint over it.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::CreateControls()
{
    m_view    = m_paneWindow.CreateChild<HeatMapView>();
    m_view->SetTipFn ([this] (POINT clientPx, DxuiTip & tip) { return TryGetTipAt (clientPx, tip); });
    m_bar.Create();
    m_viewBar = m_paneWindow.CreateChild<DxuiToolbar>();
    m_viewBar->SetKeyboardStops (true);
    m_box     = m_paneWindow.CreateChild<DxuiTextInput>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::Configure
//
//  The options the user last left; each change is saved and sent on to the
//  machine as it is made.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::Configure()
{
    IDebuggerWindowHost         * windowHost = m_windowHost;
    HeatMapOptions                options    = HeatMapOptions::FromText ((windowHost != nullptr) ? windowHost->GetDebuggerHeatMapOptions() : std::string());
    HeatMapBarCommands::Handlers  handlers;



    m_view->SetOptions (options);

    m_view->SetOnOptionsChanged ([this]
    {
        SaveOptions (m_view->GetOptions());
        m_paneLayout.Repaint();
    });

    handlers.dispatch  = [this] (int id) { RunBarEntry (id); };
    handlers.isEnabled = [this] (int id) { return IsBarEnabled (id); };
    handlers.isChecked = [this] (int id) { return IsBarChecked (id); };
    handlers.getLabel  = [this] (int id) { return GetBarLabel (id); };

    m_commands = std::make_unique<HeatMapBarCommands> (std::move (handlers));

    m_bar.Configure();
    m_bar.SetOnPress ([this] { SetBarMenus(); });
    m_box->SetHwnd        (m_paneRouting.GetOwnerHwnd());
    m_box->SetMaxLength   (256);
    m_box->SetPlaceholder (L"Address: 0300, PC");
    m_box->SetVisible     (false);

    m_addressEntry = std::make_unique<MemoryAddressEntry> (m_box);
    m_addressEntry->SetTooltips (s_kAddressTip, s_kAddressTip);

    SetBarEntries (options.cumulative);

    //  The set of ranges and the bank, beside the map's tabs, as tall as
    //  their row.
    m_viewBar->SetTextRenderer (m_paneWindow.GetTextRenderer());
    m_box->SetTextRenderer     (m_paneWindow.GetTextRenderer());
    m_viewBar->SetPopupHost    (m_paneWindow.GetPopupHost());
    m_viewBar->SetIconFace     (DxuiToolbar::kMdl2IconFace);
    m_viewBar->SetCompact      (true);
    m_viewBar->SetBandDp       (HeatMapGrid::kBarDip);
    m_viewBar->SetBottomEdge   (false);
    m_viewBar->EnableSeeMore   (s_kpszMdl2More, L"See more");
    m_viewBar->SetEntries      (m_commands->BuildViewRowEntries());
    m_viewBar->SetVisible      (false);

    SetBarMenus();

    m_view->SetOnPickAddress ([this] (Word address) { GoToByte (address); });

    m_view->SetOnPickAccess ([this] (Word address, HeatMapView::PickAction action)
    {
        RequestAccess (address, action, m_view->GetShownBank());
    });

    m_view->SetOnHoverChanged ([this] (std::optional<Word> address) { SendHover (address); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::GoToByte
//
//  A byte its processor fetched an opcode from goes to the disassembly; any
//  other byte, to memory. The memory panes don't have a Premium SoftCard IIe's
//  memory, so all of its bytes go to the disassembly.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::GoToByte (Word address)
{
    bool  isZ80  = GetShownProcessor() == DebugProcessor::Z80;
    bool  isCode = isZ80 ? m_view->IsInstruction (address) || m_isPremiumZ80 : IsFetched (address);



    if (isCode)
    {
        m_paneNavigator.GoToCode (address, GetShownProcessor());
    }
    else
    {
        m_paneNavigator.ShowMemoryAddress (isZ80 ? Z80AddressMap::ToApple (address) : address);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::GetShownProcessor
//
////////////////////////////////////////////////////////////////////////////////

DebugProcessor HeatMapPane::GetShownProcessor() const
{
    return m_view->GetShownBank() == HeatMapOptions::Bank::Z80 ? DebugProcessor::Z80 : DebugProcessor::M6502;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::OnDocked
//
//  The options are sent on to the machine at once, since it starts from the
//  defaults. Not before the dock is built: a saved layout with no heat map
//  options predates the heat map, which the dock then opens closed.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::OnDocked()
{
    SaveOptions (m_view->GetOptions());
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::AddToDock
//
//  The bar, a place PlaceBar fills, over the map. The machine records
//  accesses only while the map is visible.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::AddToDock (DxuiDockSite & dock)
{
    m_frame = std::make_unique<DebuggerPaneFrame> (GetTitle());
    m_frame->AddPart (m_bar.GetSlot(), PaneBarSlot::GetHeightPx);
    m_frame->AddPart (m_view);
    m_view->SetVisible (false);

    dock.AddPane (GetId(), GetTitle(), m_frame.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::GetContent
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * HeatMapPane::GetContent() const
{
    return m_frame.get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::GetControls
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> HeatMapPane::GetControls() const
{
    return { m_bar.GetSlot(), m_view, m_bar.GetBar(), m_viewBar, m_box };
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::GetColorKey
//
////////////////////////////////////////////////////////////////////////////////

std::optional<PaneColorKeySpec> HeatMapPane::GetColorKey() const
{
    auto  legend = [this]() -> std::optional<ColorLegend::Pane>
    {
        HeatMapOptions  options = (m_view != nullptr) ? m_view->GetOptions() : HeatMapOptions();

        return ColorLegend::GetHeatMapPane (options.view, options.blend);
    };



    return PaneColorKeySpec { m_bar.GetSlot(), ColorLegend::GetHeatMapPane (HeatMapOptions::View::All, false), legend };
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::SaveOptions
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::SaveOptions (const HeatMapOptions & options)
{
    IDebuggerWindowHost  * windowHost = m_windowHost;



    if (windowHost != nullptr)
    {
        windowHost->SetDebuggerHeatMapOptions (options);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::SendHover
//
//  The machine is told which cell the mouse is over, for its last writer and
//  reader.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::SendHover (std::optional<Word> address)
{
    IDebuggerWindowHost  * windowHost = m_windowHost;



    if (windowHost != nullptr)
    {
        windowHost->SetDebuggerHeatMapHover (address);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::OnProjectSwitched
//
//  The other project's options, applied and sent on to the machine through
//  SetOptions, so the bar has Reset counts for a map that counts totals.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::OnProjectSwitched()
{
    IDebuggerWindowHost  * windowHost = m_windowHost;



    if (windowHost != nullptr)
    {
        SetOptions (HeatMapOptions::FromText (windowHost->GetDebuggerHeatMapOptions()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::SetOptions
//
//  The drop-downs' rows are built again, since each has the check it was
//  built with, and the bar's entries when the map starts or stops counting
//  totals, which Reset counts is shown only for.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::SetOptions (const HeatMapOptions & options)
{
    bool  wasCumulative = m_view->GetOptions().cumulative;



    m_view->SetOptions (options);

    if (options.cumulative != wasCumulative)
    {
        SetBarEntries (options.cumulative);
        PlaceBar();
    }

    SaveOptions (options);
    SendIgnore();
    SetBarMenus();
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::SetBarMenus
//
//  How the map counts: fading, at each of the fade times, then cumulative,
//  the one in force checked. Which accesses it shows, and the banks the
//  machine has, each with the one shown checked.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::SetBarMenus()
{
    std::vector<DxuiPopupMenuItem>  items;
    HeatMapOptions                  shown   = m_view->GetOptions();
    std::shared_ptr<DxuiCommand>    command;



    m_fadeCommands.clear();

    for (int seconds : HeatMapOptions::kFadeChoices)
    {
        command = DebuggerMenuCommand::Make (HeatMapBarCommands::GetFadeLabel (seconds), !shown.cumulative && seconds == shown.fadeSeconds, [this, seconds]
        {
            HeatMapOptions  options = m_view->GetOptions();



            options.cumulative  = false;
            options.fadeSeconds = seconds;
            SetOptions (options);
        });

        m_fadeCommands.push_back (command);
        items.push_back (DxuiPopupMenuItem::ForCommand (command));
    }

    command = DebuggerMenuCommand::Make (L"Cumulative", shown.cumulative, [this]
    {
        HeatMapOptions  options = m_view->GetOptions();



        options.cumulative = true;
        SetOptions (options);
    });

    m_fadeCommands.push_back (command);
    items.push_back (DxuiPopupMenuItem::ForSeparator());
    items.push_back (DxuiPopupMenuItem::ForCommand (command));

    m_bar.GetBar()->SetDropDownItems (HeatMapBarCommands::kMode, std::move (items));

    items.clear();
    m_viewCommands.clear();

    for (int index = 0; index < HeatMapView::kModeCount; index++)
    {
        HeatMapView::Mode  mode = (HeatMapView::Mode) index;

        command = DebuggerMenuCommand::Make (HeatMapCells::GetModeLabel (mode), mode == shown.view, [this, mode]
        {
            HeatMapOptions  options = m_view->GetOptions();



            options.view = mode;
            SetOptions (options);
        });

        m_viewCommands.push_back (command);
        items.push_back (DxuiPopupMenuItem::ForCommand (command));
    }

    m_viewBar->SetDropDownItems (HeatMapBarCommands::kView, std::move (items));

    items.clear();
    m_bankCommands.clear();

    for (HeatMapOptions::Bank bank : GetBanks())
    {
        command = DebuggerMenuCommand::Make (HeatMapOptions::GetBankLabel (bank), bank == GetShownBank(), [this, bank]
        {
            HeatMapOptions  options = m_view->GetOptions();



            options.bank = bank;
            SetOptions (options);
        });

        m_bankCommands.push_back (command);
        items.push_back (DxuiPopupMenuItem::ForCommand (command));
    }

    m_viewBar->SetDropDownItems (HeatMapBarCommands::kBank, std::move (items));

    SetIgnoreMenu();

    if (m_ranges.buildMenu)
    {
        m_ranges.buildMenu();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::SetIgnoreMenu
//
//  None and then every set of ranges, the one left out checked.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::SetIgnoreMenu()
{
    std::vector<DxuiPopupMenuItem>  items;
    std::string                     current = m_view->GetOptions().ignoreSet;
    std::vector<std::string>        names   = { std::string() };



    m_ignoreCommands.clear();

    for (const HeatMapRangeSet & set : m_ranges.sets().sets)
    {
        names.push_back (set.name);
    }

    for (const std::string & name : names)
    {
        std::wstring                  label   = name.empty() ? std::wstring (L"All of memory") : L"Not in " + TextEncoding::Utf8ToWide (name);
        std::shared_ptr<DxuiCommand>  command = DebuggerMenuCommand::Make (label, name == current, [this, name]
        {
            HeatMapOptions  options = m_view->GetOptions();



            options.ignoreSet = name;
            SetOptions (options);
        });

        m_ignoreCommands.push_back (command);
        items.push_back (DxuiPopupMenuItem::ForCommand (command));
    }

    m_bar.GetBar()->SetDropDownItems (HeatMapBarCommands::kIgnoreSet, std::move (items));
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::SendIgnore
//
//  The spans of the set whose reads before written are left out, as they
//  read against the symbols now, sent on to the machine when they change.
//  A set no longer there leaves out nothing.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::SendIgnore()
{
    IDebuggerWindowHost                 * windowHost = m_windowHost;
    std::vector<std::pair<Word, Word>>    spans;



    for (const HeatMapRangeSets::Span & span : m_ranges.sets().GetSpans (m_view->GetOptions().ignoreSet, m_ranges.symbols()))
    {
        spans.emplace_back (span.first, span.last);
    }

    if (windowHost == nullptr || (m_isIgnoreSent && spans == m_ignoreSpans))
    {
        return;
    }

    m_ignoreSpans  = spans;
    m_isIgnoreSent = true;
    windowHost->SetDebuggerHeatMapIgnore (spans);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::RenameIgnoreSet
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::RenameIgnoreSet (const std::string & from, const std::string & to)
{
    HeatMapOptions  options = m_view->GetOptions();



    if (options.ignoreSet != from || from == to)
    {
        return;
    }

    options.ignoreSet = to;
    SetOptions (options);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::GetBanks
//
//  The banks the machine has, as the last snapshot gave them; the CPU's
//  alone before one has.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<HeatMapOptions::Bank> HeatMapPane::GetBanks() const
{
    if (m_banks.empty())
    {
        return { HeatMapOptions::Bank::Cpu };
    }

    return m_banks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::GetShownBank
//
//  The bank chosen while the machine has it, and the CPU's otherwise.
//
////////////////////////////////////////////////////////////////////////////////

HeatMapOptions::Bank HeatMapPane::GetShownBank() const
{
    std::vector<HeatMapOptions::Bank>  banks  = GetBanks();
    HeatMapOptions::Bank               chosen = m_view->GetOptions().bank;



    return (std::ranges::find (banks, chosen) != banks.end()) ? chosen : HeatMapOptions::Bank::Cpu;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::PlaceBar
//
//  The bar sits in the place at the top of the pane, and the strip in the
//  map's row of views, beside the tabs. Both are the pane's controls, so
//  they go with the pane into a floating window and draw, measure and open
//  their menus there.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::PlaceBar()
{
    DxuiWindow  * host  = nullptr;
    RECT          row   = {};
    bool          shown = false;



    m_bar.Place();
    m_box->SetVisible (m_bar.GetBar()->IsVisible() && m_view->IsVisible());

    row   = m_view->GetViewRowFreeRect();
    shown = m_bar.GetBar()->IsVisible() && m_view->IsVisible() && row.right > row.left;

    m_viewBar->SetVisible (shown);

    if (!shown)
    {
        return;
    }

    host = m_paneBars.GetPaneWindow (GetId());

    m_viewBar->SetTextRenderer   (host->GetTextRenderer());
    m_box->SetTextRenderer       (host->GetTextRenderer());
    m_viewBar->SetPopupHost      (host->GetPopupHost());
    m_viewBar->SetHostClientRect (host->GetBounds());
    m_viewBar->Layout            (row, m_paneScaler);

    host->SetChildClip (m_viewBar, row);

    //  The note that the heat is being rebuilt goes in the room the strip
    //  leaves between its two ends.
    m_view->SetNoteRect (m_viewBar->GetFreeRect());
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::RouteBarMouse
//
//  The strip and the bar, each with whatever menu it has open, less the
//  Address box: the box is a separate control and takes its presses as
//  every box does, as the memory windows' does.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapPane::RouteBarMouse (const DxuiMouseEvent & ev)
{
    bool  isOverBox = m_box->IsVisible() && DxuiDockSite::Contains (m_box->GetBounds(), ev.positionDip);



    if (isOverBox && !m_viewBar->IsMenuOpen())
    {
        m_viewBar->OnToolbarMouseLeave();
        return false;
    }

    return PaneBarSlot::RouteToolbarMouse (m_paneRouting, m_paneTips, GetId(), m_viewBar, ev, [this] { SetBarMenus(); }) || m_bar.RouteMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::IsBarEnabled
//
//  There is a bank to choose only on a machine with aux RAM or a language
//  card.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapPane::IsBarEnabled (int id) const
{
    constexpr size_t  kBanksWithoutBanking = 3;        // the CPU's, main RAM and ROM



    switch (id)
    {
    case HeatMapBarCommands::kBank:        return GetBanks().size() > kBanksWithoutBanking || GetBanks().back() == HeatMapOptions::Bank::Z80;
    default:                               return true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::IsBarChecked
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapPane::IsBarChecked (int id) const
{
    switch (id)
    {
    case HeatMapBarCommands::kBlend:       return m_view->GetOptions().blend;
    case HeatMapBarCommands::kIgnoreSame:  return m_view->GetOptions().ignoreSameWrites;
    default:                               return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::GetBarLabel
//
//  The mode drop-down reads how the map counts, with the fade time while
//  fading; the bank drop-down the bank shown and the ranges' the set shown;
//  the rest have their own labels.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring HeatMapPane::GetBarLabel (int id) const
{
    if (id == HeatMapBarCommands::kMode)
    {
        return m_view->GetOptions().cumulative ? std::wstring (L"Cumulative")
                                               : HeatMapBarCommands::GetFadeLabel (m_view->GetOptions().fadeSeconds);
    }

    if (id == HeatMapBarCommands::kBank)
    {
        return HeatMapBarCommands::GetBankEntryLabel (GetShownBank());
    }

    if (id == HeatMapBarCommands::kView)
    {
        return HeatMapCells::GetModeLabel (m_view->GetOptions().view);
    }

    if (id == HeatMapBarCommands::kIgnoreSet)
    {
        return HeatMapBarCommands::GetIgnoreSetLabel (TextEncoding::Utf8ToWide (m_view->GetOptions().ignoreSet));
    }

    if (id == HeatMapBarCommands::kRangeSet)
    {
        return TextEncoding::Utf8ToWide (m_ranges.sets().shown.empty() ? std::string (HeatMapRangeSets::kpszAllMemory) : m_ranges.sets().shown);
    }

    return {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::RunBarEntry
//
//  How the map counts is chosen from its drop-down's rows, not here.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::RunBarEntry (int id)
{
    HeatMapOptions         options    = m_view->GetOptions();
    IDebuggerWindowHost  * windowHost = m_windowHost;



    switch (id)
    {
    case HeatMapBarCommands::kBlend:
        options.blend = !options.blend;
        SetOptions (options);
        break;

    case HeatMapBarCommands::kIgnoreSame:
        options.ignoreSameWrites = !options.ignoreSameWrites;
        SetOptions (options);
        break;

    case HeatMapBarCommands::kResetCounts:
        if (windowHost != nullptr)
        {
            windowHost->ResetDebuggerHeatMap();
        }

        break;

    default:
        break;
    }

    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::ZoomContent
//
//  The map zooms rather than the panes' text, wherever over the pane the
//  wheel turns: over the map about the pointer, framing the cell then under
//  it, and otherwise about the cell framed by the keys, or the map's middle
//  when there is none.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapPane::ZoomContent (float notches, std::optional<POINT> clientPx)
{
    DxuiMouseEvent  wheel;



    if (!m_paneRouting.IsRoutable (m_view) || !m_view->IsVisible())
    {
        return false;
    }

    m_zoomedAtMs = (int64_t) GetTickCount64();

    if (clientPx.has_value() && m_view->IsOverMap (*clientPx))
    {
        wheel.kind        = DxuiMouseEventKind::Wheel;
        wheel.ctrl        = true;
        wheel.wheelDelta  = notches;
        wheel.positionDip = *clientPx;

        (void) RouteContentMouse (wheel);
        return true;
    }

    m_view->ZoomStep (notches);
    m_paneLayout.RepaintLater();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::ResetContentZoom
//
//  The map fitted to the pane again, as the zoom widget's Reset does.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapPane::ResetContentZoom()
{
    if (!m_paneRouting.IsRoutable (m_view) || !m_view->IsVisible())
    {
        return false;
    }

    m_zoomedAtMs = (int64_t) GetTickCount64();

    m_view->ResetZoom();
    m_paneLayout.RepaintLater();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::RouteContentMouse
//
//  The map takes a press on its modes and scrollbars, a click or a drag on
//  its map and the wheel over it, and follows the mouse over its map for the
//  cell it frames; a move anywhere else clears the frame. A drag begun on
//  the map has the mouse until the button comes up, wherever it goes. Only
//  what it acts on is used up.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapPane::RouteContentMouse (const DxuiMouseEvent & ev)
{
    DxuiMouseEvent  leave  = ev;
    bool            isOver = m_paneRouting.IsRoutable (m_view) && m_view->IsVisible() &&
                             DxuiDockSite::Contains (m_view->GetBounds(), ev.positionDip);
    bool            isUsed = false;



    if (m_view->IsPressed())
    {
        isOver = true;
    }

    if (!isOver)
    {
        leave.kind = DxuiMouseEventKind::Leave;
        m_view->OnMouse (leave);
        return false;
    }

    isUsed = m_view->OnMouse (ev);

    //  A press on the map focuses it, as a press in any pane focuses that
    //  pane, so the pane takes the accent.
    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left)
    {
        m_paneFocus.FocusControl (m_view);
    }

    //  Painted once the messages waiting are handled, so a wheel spun hard
    //  moves the map by every notch before it is drawn, rather than drawing
    //  each notch while the rest wait.
    if (ev.kind == DxuiMouseEventKind::Move || isUsed)
    {
        m_paneLayout.RepaintLater();
    }

    return isUsed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::TryGetTipAt
//
//  Over the zoom, how to zoom, as a control's tip. Over the map, the cell the
//  mouse picks and what touched it, following the pointer after the open
//  delay, and after the delay again on each move to another cell. The
//  cell's last writer and reader come from the machine a frame or more later;
//  until then their lines end in an ellipsis, and Apply fills them in.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapPane::TryGetTipAt (POINT clientPx, DxuiTip & tip)
{
    bool  isShown = m_paneRouting.IsRoutable (m_view) && m_view->IsVisible();



    if (isShown && m_view->TryGetZoomTipAt (clientPx, tip.anchor, tip.text))
    {
        tip.placement = DxuiTip::Placement::AtPointer;
        return true;
    }

    m_tipAt.reset();

    if ((int64_t) GetTickCount64() - m_zoomedAtMs < kZoomQuietMs)
    {
        return false;
    }

    if (!isShown || !DxuiDockSite::Contains (m_view->GetBounds(), clientPx) || !m_view->TryGetTipAt (clientPx, tip.anchor, tip.text, tip.lineSwatches, tip.bars))
    {
        return false;
    }

    m_tipAt       = clientPx;
    tip.placement   = DxuiTip::Placement::FollowPointer;
    tip.isDelayed   = true;
    tip.isRedelayed = true;

    if (m_view->GetPickAt (clientPx).has_value())
    {
        m_view->GetTipFrame (*m_view->GetPickAt (clientPx), tip.frameLabel, tip.frameArgb);
        m_view->GetTipTag   (*m_view->GetPickAt (clientPx), tip.cornerTag,  tip.cornerTagArgb);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::TryGetByteTip
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapPane::TryGetByteTip (Word address, DxuiTip & tip, POINT & clientPx)
{
    RECT  cell = m_view->GetCellRect (address);



    if (IsRectEmpty (&cell))
    {
        return false;
    }

    clientPx = POINT { (cell.left + cell.right) / 2, (cell.top + cell.bottom) / 2 };

    return TryGetTipAt (clientPx, tip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::AddContentMenuItems
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::AddContentMenuItems (POINT clientPx, PaneMenuItems & items)
{
    std::optional<Word>  byte;



    if (!m_paneRouting.IsRoutable (m_view) || !m_view->IsVisible())
    {
        return;
    }

    byte = m_view->GetPickAt (clientPx);

    if (byte.has_value())
    {
        items.push_back ({ L"Show in disassembly", [this, address = *byte] { m_paneNavigator.GoToCode (address, GetShownProcessor()); } });
        AddAccessItems (*byte, m_view->GetShownBank(), items);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::IsFetched
//
//  Whether the CPU fetched an opcode from an address, by the latest
//  snapshot's memory image.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapPane::IsFetched (Word address) const
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();



    return snapshot != nullptr && snapshot->memoryImage != nullptr && snapshot->memoryImage->fetched[address];
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::RequestAccess
//
//  A Ctrl+click on a cell, or a row of a menu on one: the machine looks up
//  the access in the bank given and shows its instruction or goes back to
//  it, and writes to the console when it cannot.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::RequestAccess (Word address, HeatMapView::PickAction action, HeatMapOptions::Bank bank)
{
    IDebuggerWindowHost  * windowHost = m_windowHost;
    HeatAccessRequest      request;



    if (windowHost == nullptr || action == HeatMapView::PickAction::ShowMemory)
    {
        return;
    }

    request.isRewind = action == HeatMapView::PickAction::RewindToWrite || action == HeatMapView::PickAction::RewindToRead;
    request.isWrite  = action == HeatMapView::PickAction::RewindToWrite || action == HeatMapView::PickAction::ShowWriter;
    request.bank     = bank;
    request.address  = address;

    windowHost->RunDebuggerHeatMapAccess (request);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::AddAccessItems
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::AddAccessItems (Word address, HeatMapOptions::Bank bank, PaneMenuItems & items)
{
    const HeatAccessHover  * hover = (m_hover != nullptr && m_hover->address == address && m_hover->bank == bank) ? m_hover.get() : nullptr;



    for (HeatMapView::PickAction action : s_kAccessRows)
    {
        bool  isWrite  = action == HeatMapView::PickAction::ShowWriter || action == HeatMapView::PickAction::RewindToWrite;
        bool  isRewind = action == HeatMapView::PickAction::RewindToWrite || action == HeatMapView::PickAction::RewindToRead;



        items.push_back ({ GetAccessLabel (action, hover, m_cycles, m_isBehindLive),
                           IsAccessRowEnabled (hover, isWrite, isRewind) ? std::function<void()> ([this, address, bank, action] { RequestAccess (address, action, bank); })
                                                                         : std::function<void()>() });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::GetAccessLabel
//
//  "Show last writer", "Show last reader", and for a jump to the access's
//  time "Rewind to last write time", or "Fast-forward to last write time"
//  while the history is replayed from before it. A live machine is past
//  every access, whatever cycle its last snapshot had.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring HeatMapPane::GetAccessLabel (HeatMapView::PickAction action, const HeatAccessHover * hover, uint64_t cycles, bool isBehindLive)
{
    bool                    isWrite = action == HeatMapView::PickAction::ShowWriter || action == HeatMapView::PickAction::RewindToWrite;
    const HeatAccessInfo  * info    = (hover == nullptr) ? nullptr : (isWrite ? &hover->writer : &hover->reader);
    bool                    isAhead = isBehindLive && info != nullptr && info->has && info->cycle > cycles;



    switch (action)
    {
    case HeatMapView::PickAction::ShowWriter: return L"Show last writer";
    case HeatMapView::PickAction::ShowReader: return L"Show last reader";
    default:                                  break;
    }

    return std::format (L"{} to last {} time", isAhead ? L"Fast-forward" : L"Rewind", isWrite ? L"write" : L"read");
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::IsAccessRowEnabled
//
//  Until the machine has looked up the cell's accesses, every row is on. A
//  cell never written has no writer to show or go back to, and one written
//  before the history kept has no time to go back to.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapPane::IsAccessRowEnabled (const HeatAccessHover * hover, bool isWrite, bool isRewind)
{
    const HeatAccessInfo  * info = (hover == nullptr) ? nullptr : (isWrite ? &hover->writer : &hover->reader);



    return info == nullptr || (info->has && (!isRewind || !info->isTooOld));
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::Tick
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapPane::Tick (int64_t nowMs)
{
    return m_view->TickScrollbars (nowMs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::ApplyPalette
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::ApplyPalette()
{
    m_view->SetPalette (m_look.GetHeatPalette());
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::Apply
//
//  The map's levels are set only for a reading the machine has not given
//  before; the marks, the symbols and the cell under the mouse each time.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::Apply (const DebuggerViewSnapshot & snapshot)
{
    const DebuggerViewSnapshot::HeatMapState  & state      = snapshot.heatMap;
    std::vector<HeatMapView::Breakpoint>        breakpoints;
    bool                                        isNewHover = state.hover != nullptr;
    bool                                        isRead     = state.IsRead();



    m_banks        = state.banks;
    m_isPremiumZ80 = state.isPremiumZ80;

    m_view->SetShownBank (state.bank, state.hasAux);

    ApplyGoTo (snapshot);

    for (const DebuggerViewSnapshot::BreakpointLine & line : snapshot.breakpoints)
    {
        std::optional<HeatMapView::BreakKind>  kind = HeatMapCells::GetBreakKind (line.info, GetShownProcessor());



        if (kind.has_value())
        {
            breakpoints.push_back ({ line.id, line.info.address, std::max (line.info.address, line.info.last), *kind });
        }
    }

    m_view->SetPalette      (m_look.GetHeatPalette());
    m_view->SetTop          (state.top);
    m_view->SetSymbols      (GetShownProcessor() == DebugProcessor::Z80 ? snapshot.heatMapSymbolsZ80 : snapshot.heatMapSymbols);
    m_view->SetOpcodeForms  (state.opcodeForms);
    m_view->SetCpuMarks     (state.pc, state.stack);
    m_view->SetBreakpoints  (std::move (breakpoints));
    m_view->SetRebuilding   (state.isRebuilding);
    m_view->SetSlotCards    (snapshot.slotCards);
    m_view->SetMachineId    (snapshot.machineId);
    m_view->SetRegionColors (MemoryRegionKeys::GetColors (m_look.GetTextColors()));

    //  The machine reads its map only now and then while it runs, and the
    //  snapshots between have the same reading, whose cells are already
    //  colored. A state no reading numbered is always new. With the map off
    //  the screen there is no reading, and the cells are cleared once.
    if (isRead ? (state.serial == 0 || state.serial != m_appliedSerial) : !m_isCleared)
    {
        m_appliedSerial = state.serial;
        m_isCleared     = !isRead;

        m_view->SetOpcodes       (state.opcodes);
        m_view->SetInstructions  (state.instructions);
        m_view->SetValues        (state.values);
        m_view->SetRegions       (state.regions);
        m_view->SetChannelLevels (state.unwritten, state.changed, state.edited);
        m_view->SetLevels        (state.execute, state.read, state.write);
    }

    m_view->SetHoverAccess (state.hover);
    m_cycles       = snapshot.cycles;
    m_isBehindLive = snapshot.history.isBehindLive;

    if (state.hover != nullptr)
    {
        m_hover = state.hover;
    }

    //  The tip over the map lists the last writer and reader as soon as they
    //  come in, without waiting for the mouse to move, in place of the
    //  ellipses. The tip is drawn in the window the pane is in, so a
    //  floating pane's tip is drawn in its floating window.
    if (isNewHover && m_tipAt.has_value() && m_paneTips.IsPaneTooltipVisible (GetId()))
    {
        m_paneTips.UpdatePaneTooltip (GetId(), *m_tipAt);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::SetBarEntries
//
//  The bar's commands, then the address box.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::SetBarEntries (bool isCumulative)
{
    std::vector<DxuiToolbar::Entry>  entries = m_commands->BuildEntries (isCumulative);
    DxuiToolbar::Entry               address;
    auto                             command = std::make_shared<DxuiCommand>();



    command->id    = s_kAddressEntryId;
    command->label = L"Address";
    command->tip   = s_kAddressTip;

    address.command = command;
    address.custom  = m_addressEntry.get();
    address.pinned  = true;
    entries.push_back (std::move (address));

    m_bar.GetBar()->SetEntries (std::move (entries));
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::SubmitTextBox
//
//  The map moves at once to an address with a $ or a digit first; any other
//  text goes to the CPU thread, which evaluates it as the Memory pane's box does.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatMapPane::SubmitTextBox (DxuiTextInput * box)
{
    std::wstring  text    = (box != nullptr) ? box->GetText() : std::wstring();
    Word          address = 0;



    if (box != m_box || text.find_first_not_of (L" \t") == std::wstring::npos)
    {
        return false;
    }

    if (TextDialog::TryParseHexOnly (text, address))
    {
        ShowAddress (address);
        m_addressEntry->SetTooltips (s_kAddressTip, s_kAddressTip);
        m_paneLayout.Repaint();
    }
    else if (m_windowHost != nullptr)
    {
        m_windowHost->GoToDebuggerMemory (GetShownProcessor() == DebugProcessor::Z80 ? DebuggerViewState::kHeatMapZ80GoTo : DebuggerViewState::kHeatMapGoTo, SourcePathList::WideToUtf8 (text));
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::ShowAddress
//
//  The map zooms in on the address. One outside the ranges on the map has
//  no cell, and the reply reports that.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::ShowAddress (Word address)
{
    if (!m_view->ShowAddress (address))
    {
        m_paneReplies.ShowPaneReply (GetId(), { std::format ("${:04X} is not on the map.", address), "Choose ranges that include it." }, true);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapPane::ApplyGoTo
//
//  The address box's text as the CPU thread evaluated it, once: the map
//  moves to the address, or the reason it isn't one is over the pane and in
//  the box's tip, the map left where it is.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapPane::ApplyGoTo (const DebuggerViewSnapshot & snapshot)
{
    std::wstring  reason;



    if (!snapshot.goTo.has_value() || snapshot.goTo->serial == m_goToSerial || snapshot.goTo->window != DebuggerViewState::kHeatMapGoTo)
    {
        return;
    }

    m_goToSerial = snapshot.goTo->serial;

    if (snapshot.goTo->address.has_value())
    {
        ShowAddress (*snapshot.goTo->address);
        m_addressEntry->SetTooltips (s_kAddressTip, s_kAddressTip);
        return;
    }

    reason = std::format (L"\"{}\" is not an address. {}", TextEncoding::NarrowToWide (snapshot.goTo->text), TextEncoding::NarrowToWide (snapshot.goTo->error));
    m_addressEntry->SetTooltips (reason, reason);
    m_paneReplies.ShowPaneReply (GetId(), { std::format ("\"{}\" is not an address.", snapshot.goTo->text), snapshot.goTo->error }, true);
}
