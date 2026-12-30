#include "Pch.h"

#include "Ui/Debugger/Panes/LogHexPart.h"
#include "Ui/Debugger/DebuggerPaneLook.h"
#include "Ui/Debugger/Panes/CommDataSplit.h"
#include "Ui/Debugger/Panes/DebuggerPaneParts.h"
#include "Ui/Debugger/Panes/FlameGraphView.h"
#include "Ui/Debugger/Panes/LogHexSource.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexPart::LogHexPart
//
////////////////////////////////////////////////////////////////////////////////

LogHexPart::LogHexPart (const DebuggerPaneParts & parts) :
    m_window  (parts.window),
    m_layout  (parts.layout),
    m_routing (parts.routing),
    m_focus   (parts.focus),
    m_tips    (parts.tips),
    m_look    (parts.look),
    m_source  (std::make_unique<LogHexSource>())
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexPart::~LogHexPart
//
////////////////////////////////////////////////////////////////////////////////

LogHexPart::~LogHexPart() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexPart::Create
//
////////////////////////////////////////////////////////////////////////////////

void LogHexPart::Create (DxuiListView * list, int minListDip, ChangeFn onChanged)
{
    m_onChanged = std::move (onChanged);
    m_list      = list;
    m_splitter  = m_window.CreateChild<DxuiSplitter>();
    m_view      = m_window.CreateChild<DxuiHexView>();
    m_split     = std::make_unique<CommDataSplit> (list, m_splitter, m_view, minListDip);

    m_splitter->SetOnMoved ([this] (int positionDip) { OnSplitterMoved (positionDip); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexPart::Configure
//
//  Text on an Apple II's disk usually has the high bit set, so its
//  characters are read without that bit. The selected rows stay drawn while
//  the hex view has the keyboard.
//
////////////////////////////////////////////////////////////////////////////////

void LogHexPart::Configure()
{
    m_view->SetOwnerWindow         (m_routing.GetOwnerHwnd());
    m_view->SetPaneTextInset       (true);
    m_view->SetProportionalOffsets (true);
    m_view->SetTextEncoding        (DxuiHexViewTypes::TextEncoding::AppleHighBit);
    m_view->SetShowRegions         (true);
    m_view->SetTightRegionEdges    (true);
    m_view->SetSource              (m_source.get());
    m_view->SetTipFn               ([this] (POINT clientPx, DxuiTip & tip) { return TryGetByteTipAt (clientPx, tip); });

    m_source->SetColorFn           ([this] (size_t color) { return GetBoxColor (color); });
    m_list->SetAlwaysShowSelection (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexPart::GetBoxColor
//
//  Moved until the box's label can be read.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t LogHexPart::GetBoxColor (size_t color) const
{
    static constexpr float   kMinTextContrast = 4.5f;
    const DxuiTheme        * theme            = m_look.GetTheme();



    return (theme != nullptr) ? DxuiColor::ComputeFillForContrast (FlameGraphView::GetRoutineColor (color), theme->ContentBackground(), kMinTextContrast) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexPart::TryGetByteTipAt
//
////////////////////////////////////////////////////////////////////////////////

bool LogHexPart::TryGetByteTipAt (POINT clientPx, DxuiTip & tip) const
{
    if (!m_view->IsVisible() || !m_routing.IsRoutable (m_view) || !m_view->TryGetByteTipAt (clientPx, tip.anchor, tip.text))
    {
        return false;
    }

    tip.placement   = DxuiTip::Placement::FollowPointer;
    tip.isDelayed   = true;
    tip.isMonospace = true;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexPart access to the split
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * LogHexPart::GetContent()    const { return m_split.get(); }
int            LogHexPart::GetMinimumDip() const { return m_split->GetMinimumDip(); }
bool           LogHexPart::IsShown()       const { return m_split->IsHexShown(); }





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexPart::ConfigureToggle
//
////////////////////////////////////////////////////////////////////////////////

void LogHexPart::ConfigureToggle (DxuiCommand & command)
{
    command.isChecked = [this] { return IsShown(); };
    command.dispatch  = [this] { Show (!IsShown()); };
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexPart::Show
//
//  The pane's least height has the hex view's in it, so the dock is laid out
//  again.
//
////////////////////////////////////////////////////////////////////////////////

void LogHexPart::Show (bool isShown)
{
    m_split->SetHexShown (isShown);
    m_isDue = true;

    m_onChanged();
    m_layout.RelayoutDock();
    m_layout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexPart::OnSplitterMoved
//
////////////////////////////////////////////////////////////////////////////////

void LogHexPart::OnSplitterMoved (int positionDip)
{
    m_split->OnSplitterMoved (positionDip);

    m_onChanged();
    m_layout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexPart::Update
//
//  The bytes are found again only once the rows or the selection changed, and
//  the view is scrolled to its top only when the bytes did.
//
////////////////////////////////////////////////////////////////////////////////

void LogHexPart::Update (const ILogHexRows & rows)
{
    ILogHexRows::Stamp              stamp    = rows.GetHexStamp();
    std::vector<int>                selected = m_list->GetSelectedRows();
    std::vector<ILogHexRows::Part>  parts;
    std::optional<int>              group;



    if (!IsShown() || (!m_isDue && stamp == m_stamp && selected == m_selected))
    {
        return;
    }

    //  The rows under an open group follow its row, and their bytes are among
    //  that row's.
    for (int row : selected)
    {
        if (group.has_value() && rows.IsUnderRow (row, *group))
        {
            continue;
        }

        parts.append_range (rows.GetHexParts (row));
        group = row;
    }

    //  None is selected, or only the row over the log's first entry.
    if (parts.empty())
    {
        parts.push_back (rows.GetNewestPart());
    }

    //  The rows the view can scroll to depend on the boxes, so they are counted
    //  again when the outlines are set.
    if (m_source->SetParts (parts))
    {
        m_view->SetSource           (m_source.get());
        m_view->SetTightRegionEdges (true);
        m_layout.Repaint();
    }

    m_isDue    = false;
    m_stamp    = stamp;
    m_selected = std::move (selected);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexPart::GetOptionsText
//
////////////////////////////////////////////////////////////////////////////////

std::string LogHexPart::GetOptionsText() const
{
    return std::format (";hex={};hexHeight={}", IsShown() ? 1 : 0, m_split->GetHexDip());
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexPart::SetOptionsText
//
////////////////////////////////////////////////////////////////////////////////

void LogHexPart::SetOptionsText (const std::string & text)
{
    static constexpr std::string_view  kHeight = ";hexHeight=";
    size_t                             height  = text.find (kHeight);



    m_split->SetHexShown (text.find (";hex=0") == std::string::npos);
    m_split->SetHexDip   ((height != std::string::npos) ? std::atoi (text.c_str() + height + kHeight.size()) : CommDataSplit::kDefaultHexDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexPart::RouteMouse
//
////////////////////////////////////////////////////////////////////////////////

bool LogHexPart::RouteMouse (const DxuiMouseEvent & ev)
{
    return m_routing.IsRoutable (m_view) && m_split->RouteMouse (ev, m_layout, m_focus, m_tips);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexPart::AddMenuItems
//
////////////////////////////////////////////////////////////////////////////////

void LogHexPart::AddMenuItems (POINT clientPx, PaneMenuItems & items)
{
    if (m_routing.IsRoutable (m_view))
    {
        m_split->AddMenuItems (clientPx, m_layout, items);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexPart::Tick
//
////////////////////////////////////////////////////////////////////////////////

bool LogHexPart::Tick (int64_t nowMs)
{
    return m_view != nullptr && m_view->TickScrollbars (nowMs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LogHexPart::SetTextZoom
//
////////////////////////////////////////////////////////////////////////////////

void LogHexPart::SetTextZoom (float zoom)
{
    if (m_view != nullptr)
    {
        m_view->SetZoom (zoom);
    }
}
