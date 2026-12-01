#include "Pch.h"

#include "NetworkPage.h"

#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"
#include "Devices/Disk/ChangePrompt.h"
#include "Devices/Network/VirtualSubnet.h"
#include "Net/FirewallText.h"
#include "Seams/Win32FirewallHelper.h"
#include "SettingsPanelState.h"




// Layout metrics (DIP).
static constexpr int  s_kRowHeightDp     = 28;
static constexpr float s_kTogglePillDip    = 36.0f;  // DxuiToggle's pill
static constexpr float s_kToggleTextGapDip = 8.0f;   // DxuiToggle's gap between the pill and its text
static constexpr int  s_kLabelWidthDp    = 130;
static constexpr int  s_kMacWidthDp      = 220;
static constexpr int  s_kListRowDp       = 26;
static constexpr int  s_kListRows        = 7;
static constexpr int  s_kMinListRows     = 2;
static constexpr int  s_kRemoveColumnDp  = 40;
static constexpr int  s_kRemoveButtonDp  = 18;
static constexpr int  s_kRemoveGlyphDp    = 11;
static constexpr int  s_kListRadiusDp    = 4;
static constexpr int  s_kProtocolWidthDp = 100;
static constexpr int  s_kPortWidthDp     = 90;
static constexpr int  s_kButtonWidthDp   = 80;
static constexpr int  s_kSmallGapDp      = 8;
static constexpr int  s_kSectionGapDp    = 14;
static constexpr int  s_kPagePadDp       = 16;
static constexpr int  s_kLabelGapDp      = 12;     // after the widest label
static constexpr int  s_kFieldInsetDp    = 8;      // a field's text inset on each side
static constexpr float s_kTextDip        = 13.0f;  // the size the labels and fields draw their text in
static constexpr const wchar_t *  s_kpszWidestMac = L"WW:WW:WW:WW:WW:WW";   // measures a MAC in any face

// The program in the firewall's words.
static constexpr const wchar_t *  s_kFirewallTitle = L"Casso";

static constexpr const wchar_t *  s_kpszIntro = L"Casso provides an IP address and gateway to this {} via DHCP.";

static constexpr const char *     s_kpszBadPort = "Invalid port, must be 1-65535";

static constexpr const wchar_t *  s_kpszLanDenyNote =
    L"Only programs on this PC, including other Casso machines, can connect to the forwarded "
    L"ports. Outbound connections are always allowed.";

static constexpr const wchar_t *  s_kpszLanAllowNote =
    L"Other computers on the network can connect to the forwarded ports too. Outbound "
    L"connections are always allowed.";





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::NetworkPage
//
////////////////////////////////////////////////////////////////////////////////

NetworkPage::NetworkPage (std::wstring title)
    : DxuiPropertyPage (std::move (title))
{
    std::vector<DxuiListView::Column>  columns (5);



    for (IDxuiControl * control : std::initializer_list<IDxuiControl *> {
             &m_firewallBanner, &m_intro, &m_dhcpAddressLabel, &m_dhcpAddress, &m_dhcpGatewayLabel, &m_dhcpGateway, &m_listenBanner,
             &m_macLabel, &m_mac, &m_newMac,
             &m_lanLabel, &m_lan, &m_lanNote, &m_forwardsLabel, &m_forwards, &m_newLabel, &m_protocol, &m_hostPort,
             &m_guestPort, &m_add, &m_error })
    {
        Adopt (*control);
    }

    m_firewallBanner.SetSeverity (DxuiInfoBar::Severity::Warning);
    m_firewallBanner.SetVisible  (false);
    m_firewallBanner.SetOnAction ([this] (size_t index) { OnFirewallAction (index); });

    //  Each column is as wide as the field under it and the gap after it.
    columns[0].title                = L"Protocol";
    columns[0].widthDip             = s_kProtocolWidthDp + s_kSmallGapDp;
    columns[1].title                = L"Host port";
    columns[1].widthDip             = s_kPortWidthDp + s_kSmallGapDp;
    columns[2].title                = L"Guest port";
    columns[2].widthDip             = s_kPortWidthDp + s_kSmallGapDp;
    columns[kFillColumn].stretch    = true;
    columns[kRemoveColumn].widthDip = s_kRemoveColumnDp;

    // Six pairs of hex digits, with the colons filled in as they're typed.
    m_mac.SetGroupedFormat (L':', 2, 6, [] (wchar_t ch) { return iswxdigit (ch) != 0; });
    m_forwards.SetColumns            (std::move (columns));
    m_forwards.SetShowHeader         (true);
    m_forwards.SetRowHeightDip       (s_kListRowDp);
    m_forwards.SetAlwaysShowSelection (true);

    //  Digits only, and never more than a port number can be.
    m_hostPort.SetValidator    (IsPortPrefix);
    m_guestPort.SetValidator   (IsPortPrefix);
    m_hostPort.SetPlaceholder        (L"Host port");
    m_guestPort.SetPlaceholder       (L"Guest port");
    m_hostPort.SetPlaceholderItalic  (true);
    m_guestPort.SetPlaceholderItalic (true);
    m_protocol.SetPlaceholder        (L"Protocol");
    m_protocol.SetItems              ({ L"TCP", L"UDP" });
    m_protocol.SetSelected           (-1);

    m_intro.SetTextAlign  (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    m_macLabel.SetText         (L"MAC address:");
    m_dhcpAddressLabel.SetText (L"DHCP address:");
    m_dhcpGatewayLabel.SetText (L"DHCP gateway:");
    m_dhcpAddress.SetText      (FormatIp (VirtualSubnet::kGuestIp));
    m_dhcpGateway.SetText      (FormatIp (VirtualSubnet::kGatewayIp));
    m_newMac.SetLabel          (L"New");

    m_lanLabel.SetText     (L"Connections from other computers:");
    m_lanLabel.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    m_lan.SetLabel         (L"Don't allow");
    m_lanNote.SetText      (s_kpszLanDenyNote);
    m_lanNote.SetTextRole  (DxuiTextRole::Muted);
    m_lanNote.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);

    m_error.SetTextRole  (DxuiTextRole::Error);
    m_error.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    m_error.SetVisible   (false);


    m_listenBanner.SetSeverity (DxuiInfoBar::Severity::Warning);
    m_listenBanner.SetVisible  (false);

    WireCallbacks();
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::~NetworkPage
//
//  A running helper is left to exit; only the handle is closed.
//
////////////////////////////////////////////////////////////////////////////////

NetworkPage::~NetworkPage()
{
    if (m_firewallHelper != nullptr)
    {
        CloseHandle (m_firewallHelper);
        m_firewallHelper = nullptr;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::SetFirewall
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::SetFirewall (FirewallMonitor * firewall, GuestPortsFn guestPorts)
{
    m_firewall      = firewall;
    m_guestPorts    = std::move (guestPorts);
    m_firewallDrawn = false;

    SyncFirewall();
    SyncListenProblem();
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::SetListenProblem
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::SetListenProblem (ListenProblemFn listenProblem)
{
    m_listenProblem = std::move (listenProblem);

    SyncListenProblem();
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::SyncListenProblem
//
//  Called each dialog tick; the page is laid out again only when the
//  sentence changes.
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::SyncListenProblem()
{
    std::wstring  text    = m_listenProblem ? m_listenProblem() : std::wstring();
    bool          shown   = !text.empty() && !m_firewallBanner.IsVisible();
    bool          changed = text != m_listenBanner.GetText() || shown != m_listenBanner.IsVisible();



    //  The firewall banner reports the same blocked ports and offers the fix,
    //  so the listen problem shows only without it.
    if (changed)
    {
        m_listenBanner.SetText    (text);
        m_listenBanner.SetVisible (shown);

        Relayout();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::SetState
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::SetState (SettingsPanelState * state)
{
    m_state = state;
    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::SetPopupHost
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::SetPopupHost (DxuiHwndSource * host)
{
    m_popupHost = host;
    m_protocol.SetPopupHost (host);
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::MakeRect
//
////////////////////////////////////////////////////////////////////////////////

RECT NetworkPage::MakeRect (
    int  l,
    int  t,
    int  w,
    int  h)
{
    RECT  rc = { l, t, l + w, t + h };



    return rc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::Layout
//
//  The heights of the banners and the wrapped text are measured; the
//  controls between them are fixed rows on one control column, like the
//  other pages.
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::Layout (
    const RECT           & rect,
    const DxuiDpiScaler  & scaler)
{
    int  pad      = scaler.ToPx (s_kPagePadDp);
    int  bottom   = 0;
    int  overflow = 0;



    //  When the page runs past the sheet, as it does with the firewall
    //  banner showing, the forward list gives up rows to make room.
    m_listTrimPx = 0;
    bottom       = LayoutPage (rect, scaler);
    overflow     = bottom - (rect.bottom - pad);

    if (overflow > 0)
    {
        m_listTrimPx = overflow;
        LayoutPage (rect, scaler);
    }

    DxuiPanel::SetBounds (rect);
    SetContentHeightPx (GetLowestChildBottomPx() + pad - rect.top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::LayoutPage
//
//  Returns the bottom of the lowest control.
//
////////////////////////////////////////////////////////////////////////////////

int NetworkPage::LayoutPage (
    const RECT           & rect,
    const DxuiDpiScaler  & scaler)
{
    int   pad       = scaler.ToPx (s_kPagePadDp);
    int   gap       = scaler.ToPx (s_kSectionGapDp);
    int   x         = rect.left + pad;
    int   y         = rect.top  + pad;
    int   width     = (rect.right - rect.left) - pad * 2;
    int   firewallH = 0;
    int   listenH   = 0;



    m_lastRect   = rect;
    m_lastScaler = scaler;
    m_hasLayout  = true;

    //  At the top of the page, above everything it concerns.
    if (m_firewallBanner.IsVisible())
    {
        firewallH = (int) std::ceil (m_firewallBanner.GetPreferredHeightPx ((float) width, scaler));
        m_firewallBanner.Layout (MakeRect (x, y, width, firewallH), scaler);
        y += firewallH + gap;
    }

    y = LayoutIntro (x, y, width, scaler);

    //  Under the card's description, which the port is the guest's half of.
    if (m_listenBanner.IsVisible())
    {
        listenH = (int) std::ceil (m_listenBanner.GetPreferredHeightPx ((float) width, scaler));
        m_listenBanner.Layout (MakeRect (x, y, width, listenH), scaler);
        y += listenH + gap;
    }

    y = LayoutCardRows    (x, y, width, scaler);
    y = LayoutForwardRows (x, y, width, scaler);
    y += gap;

    ApplyScaler (scaler);

    return y;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::Paint
//
//  The port forward list on a field's surface inside a border, so its empty
//  area shows.
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT   list   = m_forwards.GetBounds();
    RECT   first  = {};
    RECT   remove = {};
    float  edge   = m_lastScaler.ToPxf (1.0f);
    float  radius = m_lastScaler.ToPxf (s_kListRadiusDp);
    int    row    = m_forwards.GetSelectedRow();



    if (m_forwards.IsVisible() && list.right > list.left)
    {
        painter.FillRoundedRect ((float) list.left - edge, (float) list.top - edge,
                                 (float) (list.right - list.left) + edge * 2.0f, (float) (list.bottom - list.top) + edge * 2.0f,
                                 radius, theme.Border());
        painter.FillRoundedRect ((float) list.left, (float) list.top,
                                 (float) (list.right - list.left), (float) (list.bottom - list.top),
                                 radius, theme.BackgroundElevated());
    }

    DxuiPropertyPage::Paint (painter, text, theme);

    //  A rule between the column headings and the rows.
    if (m_forwards.IsVisible() && list.right > list.left)
    {
        painter.FillRect ((float) list.left, (float) (list.top + m_forwards.GetHeaderHeightPx()),
                          (float) (list.right - list.left), edge, theme.Border());
    }

    PaintRemoveButtons (painter, text, theme);

    if (!m_forwards.IsListFocused())
    {
        m_isRemoveFocused = false;
    }

    //  The selection shows whether or not the list has focus, so a ring
    //  around the selected row marks focus, as in a Windows list view.
    if (m_forwards.IsListFocused() && !m_isRemoveFocused && m_forwards.IsFocusCueVisible() &&
        m_forwards.GetCellRectPx (row, 0, first) && m_forwards.GetCellRectPx (row, kRemoveColumn, remove))
    {
        DxuiFocusRing::Around (painter, (float) (list.left + first.left), (float) (list.top + first.top),
                               (float) (remove.left - first.left), (float) (first.bottom - first.top),
                               m_lastScaler, theme.FocusRing());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::PaintRemoveButtons
//
//  A bordered button with a cross in each forward's last cell, over the
//  list.
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::PaintRemoveButtons (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT     list    = m_forwards.GetBounds();
    RECT     cell    = {};
    float    side    = m_lastScaler.ToPxf ((float) s_kRemoveButtonDp);
    float    edge    = m_lastScaler.ToPxf (1.0f);
    float    radius  = m_lastScaler.ToPxf ((float) s_kListRadiusDp);
    float    glyphPx = m_lastScaler.ToPxf ((float) s_kRemoveGlyphDp);
    HRESULT  hr      = S_OK;
    float    bx      = 0.0f;
    float    by      = 0.0f;



    if (!m_forwards.IsVisible())
    {
        return;
    }

    for (int row = 0; row < m_forwards.GetRowCount(); row++)
    {
        if (!m_forwards.GetCellRectPx (row, kRemoveColumn, cell) || cell.top < m_forwards.GetHeaderHeightPx() || cell.bottom > list.bottom - list.top)
        {
            continue;
        }

        bx = (float) (list.left + (cell.left + cell.right) / 2) - side / 2.0f;
        by = (float) (list.top  + (cell.top + cell.bottom) / 2) - side / 2.0f;

        painter.FillRoundedRect (bx, by, side, side, radius, theme.ButtonBorder());
        painter.FillRoundedRect (bx + edge, by + edge, side - edge * 2.0f, side - edge * 2.0f, radius,
                                 row == m_hoverRemove ? theme.ButtonHover() : theme.ButtonIdle());

        hr = text.DrawString (s_kpszMdl2Delete, bx, by, side, side, theme.ButtonText(), glyphPx,
                              L"Segoe MDL2 Assets", DxuiTextHAlign::Center, DxuiTextVAlign::Center);
        IGNORE_RETURN_VALUE (hr, S_OK);

        if (m_isRemoveFocused && row == m_forwards.GetSelectedRow() && m_forwards.IsFocusCueVisible())
        {
            DxuiFocusRing::Around (painter, bx, by, side, side, m_lastScaler, theme.FocusRing());
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::HitTestRemove
//
//  The row whose remove button is at the point, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int NetworkPage::HitTestRemove (POINT pt) const
{
    RECT   list  = m_forwards.GetBounds();
    RECT   cell  = {};
    POINT  local = { pt.x - list.left, pt.y - list.top };
    int    row   = -1;



    if (!PtInRect (&list, pt))
    {
        return -1;
    }

    //  The list hit test counts a point past the columns' natural width as
    //  empty space, and the stretch column pushes the remove column there,
    //  so each row's remove cell is tested directly.
    for (row = 0; row < m_forwards.GetRowCount(); row++)
    {
        if (m_forwards.GetCellRectPx (row, kRemoveColumn, cell) && PtInRect (&cell, local))
        {
            return row;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::OnMouse
//
//  A press on a port forward's remove button removes the forward.
//
////////////////////////////////////////////////////////////////////////////////

bool NetworkPage::OnMouse (const DxuiMouseEvent & ev)
{
    int  row = HitTestRemove (POINT { ev.positionDip.x, ev.positionDip.y });



    m_hoverRemove = row;

    if (ev.kind == DxuiMouseEventKind::Down && row >= 0)
    {
        OnRemoveForward (row);
        return true;
    }

    return DxuiPropertyPage::OnMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::OnDescendantKey
//
//  Keyboard access to the port forward list, as in a Windows list view: Up,
//  Down, Home and End move between rows, Tab moves to the selected row's
//  remove button and Shift+Tab back, and Delete, or Space or Enter on the
//  remove button, removes the selected forward.
//
////////////////////////////////////////////////////////////////////////////////

bool NetworkPage::OnDescendantKey (const DxuiKeyEvent & ev)
{
    bool  isInList  = ev.kind == DxuiKeyEventKind::Down && m_forwards.IsListFocused() &&
                      m_forwards.GetSelectedRow() >= 0 && m_forwards.GetSelectedRow() < m_forwards.GetRowCount();
    bool  isPress   = ev.vk == VK_SPACE || ev.vk == VK_RETURN;
    bool  isHandled = false;
    int   last      = m_forwards.GetRowCount() - 1;
    int   row       = m_forwards.GetSelectedRow();



    if (!isInList)
    {
        return false;
    }

    if (ev.vk == VK_DELETE || (isPress && m_isRemoveFocused))
    {
        OnRemoveForward (m_forwards.GetSelectedRow());
        m_isRemoveFocused = false;
        isHandled         = true;
    }
    else if (ev.vk == VK_TAB && ev.shift == m_isRemoveFocused)
    {
        //  Tab moves from the list to the selected row's remove button, and
        //  Shift+Tab moves back.
        m_isRemoveFocused = !m_isRemoveFocused;
        MarkDirty();
        isHandled = true;
    }
    else if (ev.vk == VK_TAB)
    {
        m_isRemoveFocused = false;
    }
    else if (ev.vk == VK_UP || ev.vk == VK_DOWN || ev.vk == VK_HOME || ev.vk == VK_END)
    {
        switch (ev.vk)
        {
            case VK_UP:   row = std::max (row - 1, 0);    break;
            case VK_DOWN: row = std::min (row + 1, last); break;
            case VK_HOME: row = 0;                        break;
            default:      row = last;                     break;
        }

        m_forwards.SetSelectedRow (row);
        m_forwards.EnsureVisible  (row);
        m_forwards.SetFocusCueVisible (true);
        MarkDirty();
        isHandled = true;
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::LayoutWrapped
//
//  Places a label whose text wraps at the given width; returns its height.
//
////////////////////////////////////////////////////////////////////////////////

int NetworkPage::LayoutWrapped (
    DxuiLabel            & label,
    int                    x,
    int                    y,
    int                    width,
    const DxuiDpiScaler  & scaler)
{
    float    heightDip = 0.0f;
    int      height    = scaler.ToPx (s_kRowHeightDp);
    HRESULT  hrMeasure = S_OK;



    label.Layout (MakeRect (x, y, width, height), scaler);
    hrMeasure = label.MeasureWrappedDip ((float) width * (float) DxuiDpiScaler::kBaseDpi / (float) scaler.GetDpi(), heightDip);

    if (SUCCEEDED (hrMeasure) && heightDip > 0.0f)
    {
        height = (int) std::ceil (scaler.ToPxf (heightDip));
    }

    label.Layout (MakeRect (x, y, width, height), scaler);

    return height;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::LayoutIntro
//
//  The DHCP sentence, the address and gateway under it, then a blank row;
//  returns the y below them.
//
////////////////////////////////////////////////////////////////////////////////

int NetworkPage::LayoutIntro (
    int                    x,
    int                    y,
    int                    width,
    const DxuiDpiScaler  & scaler)
{
    int  rowHeight = scaler.ToPx (s_kRowHeightDp);
    int  gap       = scaler.ToPx (s_kSmallGapDp);
    int  labelW    = (m_labelPx > 0) ? m_labelPx : scaler.ToPx (s_kLabelWidthDp);
    int  lineH     = 0;



    y += LayoutWrapped (m_intro, x, y, width, scaler) + gap;

    //  Name and value columns, so the addresses line up.
    lineH = LayoutWrapped (m_dhcpAddressLabel, x, y, labelW, scaler);
    LayoutWrapped (m_dhcpAddress, x + labelW, y, width - labelW, scaler);
    y += lineH;

    lineH = LayoutWrapped (m_dhcpGatewayLabel, x, y, labelW, scaler);
    LayoutWrapped (m_dhcpGateway, x + labelW, y, width - labelW, scaler);
    y += lineH + rowHeight;

    return y;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::GetLabelColumnPx
//
//  The LAN access label wraps inside the column, so it isn't measured.
//
////////////////////////////////////////////////////////////////////////////////

int NetworkPage::GetLabelColumnPx (const DxuiDpiScaler & scaler) const
{
    int  widest = 0;



    for (const DxuiLabel * label : { &m_macLabel, &m_dhcpAddressLabel, &m_dhcpGatewayLabel })
    {
        widest = std::max (widest, MeasureTextPx (label->GetText().c_str(), scaler));
    }

    return widest + scaler.ToPx (s_kLabelGapDp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::GetMinWidthPx
//
//  The widest of the MAC row, the new port forward row, and the
//  connections row: its label on one line, then the toggle and its text.
//
////////////////////////////////////////////////////////////////////////////////

int NetworkPage::GetMinWidthPx (const DxuiDpiScaler & scaler) const
{
    int  gap      = scaler.ToPx (s_kSmallGapDp);
    int  macRow   = GetLabelColumnPx (scaler) + MeasureTextPx (s_kpszWidestMac, scaler) + 2 * scaler.ToPx (s_kFieldInsetDp)
                  + gap + scaler.ToPx (s_kButtonWidthDp);
    int  fieldRow = scaler.ToPx (s_kProtocolWidthDp) + 2 * scaler.ToPx (s_kPortWidthDp) + 3 * gap + scaler.ToPx (s_kButtonWidthDp);
    int  lanRow   = MeasureTextPx (m_lanLabel.GetText().c_str(), scaler) + 1 + scaler.ToPx (s_kLabelGapDp)
                  + (int) std::ceil (scaler.ToPxf (s_kTogglePillDip + s_kToggleTextGapDip))
                  + std::max (MeasureTextPx (L"Don't allow", scaler), MeasureTextPx (L"Allow", scaler)) + 2;



    return std::max ({ macRow, fieldRow, lanRow });
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::MeasureTextPx
//
//  One line in the face and size the page's labels and fields draw in.
//
////////////////////////////////////////////////////////////////////////////////

int NetworkPage::MeasureTextPx (const wchar_t * text, const DxuiDpiScaler & scaler)
{
    float    widthDip = 0.0f;
    HRESULT  hr       = DxuiTextRenderer::MeasureLineDip (text, s_kTextDip, DxuiTheme::GetUiFace(), DxuiFontWeight::Normal, widthDip);



    IGNORE_RETURN_VALUE (hr, S_OK);

    return (int) std::ceil (scaler.ToPxf (widthDip));
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::GetMachineTitle
//
//  The machine's display name, such as "Apple //e Enhanced", or "machine"
//  without one.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring NetworkPage::GetMachineTitle() const
{
    std::string  name;



    if (m_state != nullptr && m_state->GetDefaultJson().HasString ("name", name) && !name.empty())
    {
        return TextEncoding::NarrowToWide (name);
    }

    return L"machine";
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::FormatIp
//
////////////////////////////////////////////////////////////////////////////////

std::wstring NetworkPage::FormatIp (uint32_t ip)
{
    return std::format (L"{}.{}.{}.{}", (ip >> 24) & 0xFF, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF);
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::LayoutCardRows
//
//  The MAC address and LAN access rows; returns the y below them.
//
////////////////////////////////////////////////////////////////////////////////

int NetworkPage::LayoutCardRows (
    int                    x,
    int                    y,
    int                    width,
    const DxuiDpiScaler  & scaler)
{
    int  rowHeight  = scaler.ToPx (s_kRowHeightDp);
    int  labelWidth = (m_labelPx > 0) ? m_labelPx : scaler.ToPx (s_kLabelWidthDp);
    int  gap        = scaler.ToPx (s_kSectionGapDp);
    int  controlsX  = x + labelWidth;
    int  lanH       = 0;
    int  lanLabelW  = 0;
    int  newWidth   = scaler.ToPx (s_kButtonWidthDp);
    int  macWidth   = (m_controlPx > 0) ? m_controlPx : scaler.ToPx (s_kMacWidthDp);



    //  The field is wide enough for a whole address plus its text inset on
    //  both sides.
    m_macLabel.SetRect (MakeRect (x, y, labelWidth, rowHeight));
    macWidth = std::min (macWidth, width - labelWidth - newWidth - scaler.ToPx (s_kSmallGapDp));
    macWidth = std::max (macWidth, MeasureTextPx (s_kpszWidestMac, scaler) + 2 * scaler.ToPx (s_kFieldInsetDp));
    m_mac.SetRect      (MakeRect (controlsX, y, macWidth, rowHeight));
    m_newMac.Layout    (MakeRect (controlsX + macWidth + scaler.ToPx (s_kSmallGapDp), y, newWidth, rowHeight));
    y += rowHeight;

    if (m_isMacError && m_error.IsVisible())
    {
        y += LayoutWrapped (m_error, controlsX, y, width - labelWidth, scaler);
    }

    y += gap;

    //  The label is on one line, and the toggle follows it rather than lining
    //  up with the other controls.
    lanLabelW = MeasureTextPx (m_lanLabel.GetText().c_str(), scaler) + 1;
    lanH      = scaler.ToPx (s_kSmallGapDp) / 2 + LayoutWrapped (m_lanLabel, x, y + scaler.ToPx (s_kSmallGapDp) / 2, lanLabelW, scaler);
    m_lan.SetRect         (MakeRect (x + lanLabelW + scaler.ToPx (s_kLabelGapDp), y, width - lanLabelW - scaler.ToPx (s_kLabelGapDp), rowHeight));
    m_lan.SetLabelVisible (true);
    y += std::max (lanH, rowHeight) + scaler.ToPx (s_kSmallGapDp) / 2;

    y += LayoutWrapped (m_lanNote, x, y, width, scaler);
    y += gap;

    return y;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::LayoutForwardRows
//
//  The port forward list under its label across the full width, then the
//  fields for a new forward under the list's columns and Add; returns the y
//  below them.
//
////////////////////////////////////////////////////////////////////////////////

int NetworkPage::LayoutForwardRows (
    int                    left,
    int                    y,
    int                    width,
    const DxuiDpiScaler  & scaler)
{
    int              rowHeight = scaler.ToPx (s_kRowHeightDp);
    int              smallGap  = scaler.ToPx (s_kSmallGapDp);
    int              listH     = 0;
    int              x         = left;
    int              fieldW[3] = { scaler.ToPx (s_kProtocolWidthDp), scaler.ToPx (s_kPortWidthDp), scaler.ToPx (s_kPortWidthDp) };
    IDxuiControl   * fields[3] = { &m_protocol, &m_hostPort, &m_guestPort };



    m_forwardsLabel.SetRect (MakeRect (left, y, width, rowHeight));
    m_forwardsLabel.SetText (L"Port forwarding:");
    y += rowHeight;

    //  A fixed height, so the page doesn't move as forwards are added; more
    //  forwards than fit scroll.
    m_forwards.Layout (MakeRect (left, y, width, rowHeight), scaler);
    listH = m_forwards.GetHeaderHeightPx() + s_kListRows * scaler.ToPx (s_kListRowDp);
    listH = std::max (listH - m_listTrimPx, m_forwards.GetHeaderHeightPx() + s_kMinListRows * scaler.ToPx (s_kListRowDp));
    m_forwards.SetRect (MakeRect (left, y, width, listH));
    y += listH + smallGap * 2;

    m_newLabel.SetRect (MakeRect (left, y, width, rowHeight));
    m_newLabel.SetText (L"New port forward:");
    y += rowHeight;

    //  Each field under its column, no wider than the column, and Add after
    //  them inside the list's right edge.
    for (size_t i = 0; i < 3; i++)
    {
        int  columnW = m_forwards.GetColumnEffectiveWidthPx (i);

        fields[i]->Layout (MakeRect (x, y, std::min (fieldW[i], columnW - smallGap), rowHeight), scaler);
        x += columnW;
    }

    x = std::min (x, left + width - scaler.ToPx (s_kButtonWidthDp));

    m_add.SetLabel (L"Add");
    m_add.Layout   (MakeRect (x, y, scaler.ToPx (s_kButtonWidthDp), rowHeight));
    y += rowHeight;

    if (!m_isMacError && m_error.IsVisible())
    {
        y += LayoutWrapped (m_error, left, y, width, scaler);
    }

    return y;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::ApplyScaler
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::ApplyScaler (const DxuiDpiScaler & scaler)
{
    m_error.Layout (m_error.GetBounds(), scaler);
    m_newLabel.Layout (m_newLabel.GetBounds(), scaler);
    m_macLabel.Layout (m_macLabel.GetBounds(), scaler);
    m_mac.Layout (m_mac.GetBounds(), scaler);
    m_lanLabel.Layout (m_lanLabel.GetBounds(), scaler);
    m_lan.Layout (m_lan.GetBounds(), scaler);
    m_forwardsLabel.Layout (m_forwardsLabel.GetBounds(), scaler);
    m_forwards.Layout (m_forwards.GetBounds(), scaler);
    m_protocol.Layout (m_protocol.GetBounds(), scaler);
    m_hostPort.Layout (m_hostPort.GetBounds(), scaler);
    m_guestPort.Layout (m_guestPort.GetBounds(), scaler);
    m_add.Layout (m_add.GetBounds(), scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::Relayout
//
//  The error banner's height changes with its text, which moves nothing
//  above it but changes the content height.
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::Relayout()
{
    if (m_hasLayout)
    {
        Layout (m_lastRect, m_lastScaler);
    }

    if (m_onLayoutChanged)
    {
        m_onLayoutChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::WireCallbacks
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::WireCallbacks()
{
    m_mac.SetOnChange       ([this] (const std::wstring & text)  { OnMacChanged (text); });
    m_lan.SetOnChange       ([this] (bool on)                    { OnLanChanged (on); });
    m_add.SetOnClick        ([this] ()                           { OnAddForward(); });
    m_newMac.SetOnClick     ([this] ()                           { OnNewMac(); });
    m_protocol.SetSelect    ([this] (int)                        { UpdateAddEnabled(); });
    m_hostPort.SetOnChange  ([this] (const std::wstring &)       { OnPortChanged(); });
    m_guestPort.SetOnChange ([this] (const std::wstring &)       { OnPortChanged(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::ReadCard
//
////////////////////////////////////////////////////////////////////////////////

NetworkPage::CardView NetworkPage::ReadCard() const
{
    CardView                view;
    const HardwareEntry   * card = nullptr;



    if (m_state == nullptr)
    {
        return view;
    }

    card = m_state->GetNetworkCard();

    if (card != nullptr)
    {
        view.slot    = card->slot;
        view.network = card->network;
    }

    return view;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::Rebuild
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::Rebuild()
{
    m_view = ReadCard();

    std::wstring  title = GetMachineTitle();

    m_intro.SetText (std::vformat (s_kpszIntro, std::make_wformat_args (title)));
    ShowError ("");
    SyncWidgets();
    m_firewallDrawn = false;
    SyncFirewall();
    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::Sync
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::Sync()
{
    if (!(ReadCard() == m_view))
    {
        Rebuild();
    }

    SyncFirewall();
    SyncListenProblem();
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::CollectInboundPorts
//
////////////////////////////////////////////////////////////////////////////////

std::vector<FirewallPort> NetworkPage::CollectInboundPorts (const NetworkCardSettings & network, const std::vector<FirewallPort> & guestPorts)
{
    std::vector<FirewallPort>  ports;



    if (!network.lanAccess)
    {
        return ports;
    }

    for (const PortForward & forward : network.portForwards)
    {
        ports.push_back ({ forward.protocol == PortForwardProtocol::Udp ? HostSocketKind::Udp : HostSocketKind::Tcp, forward.hostPort });
    }

    for (const FirewallPort & port : guestPorts)
    {
        if (std::find (ports.begin(), ports.end(), port) == ports.end())
        {
            ports.push_back (port);
        }
    }

    return ports;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::SyncFirewall
//
//  Called each dialog tick. The banner is redrawn only when the ports or the
//  firewall's verdicts changed. Its text is the first blocked port's; the
//  helper admits every blocked one.
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::SyncFirewall()
{
    HRESULT                    result   = S_OK;
    std::vector<FirewallPort>  inbound;
    std::wstring               text;
    bool                       onPublic = false;



    if (m_firewall == nullptr)
    {
        return;
    }

    //  The helper changed the rules, which no notification reports.
    if (m_firewallHelper != nullptr && Win32FirewallHelper::TryFinish (m_firewallHelper, result))
    {
        m_firewall->Invalidate();

        if (FAILED (result))
        {
            ShowError ("Error: Windows Firewall could not be changed\n" + TextEncoding::WideToNarrow (ChangePrompt::DescribeError (result)));
        }
    }

    m_firewall->Update();
    inbound = CollectInboundPorts (m_view.network, m_guestPorts ? m_guestPorts() : std::vector<FirewallPort>());

    if (m_firewallDrawn && inbound == m_inbound && m_firewall->GetVersion() == m_firewallVersion)
    {
        return;
    }

    m_firewallDrawn   = true;
    m_inbound         = inbound;
    m_firewallVersion = m_firewall->GetVersion();
    m_blocked.clear();

    for (const FirewallPort & port : inbound)
    {
        FirewallVerdict  verdict = m_firewall->Check (port.protocol, port.port);

        if (verdict.IsAdmitted())
        {
            continue;
        }

        onPublic = onPublic || verdict.IsOnPublic();
        m_blocked.push_back (port);
    }

    text = FirewallText::DescribeBlocked (s_kFirewallTitle, m_blocked);

    if (onPublic)
    {
        text += std::wstring (L" ") + FirewallText::kPublicChoice;
    }

    m_firewallBanner.SetText    (text);
    m_firewallBanner.SetActions (onPublic ? std::vector<std::wstring> { FirewallText::kAllowShortAction, FirewallText::kPrivateShortAction }
                                          : std::vector<std::wstring> { FirewallText::kAllowShortAction });
    m_firewallBanner.SetVisible (!m_blocked.empty());

    if (m_isRefocusPending && m_blocked.empty())
    {
        m_isRefocusPending = false;

        if (m_onFocusRequest)
        {
            m_onFocusRequest (&m_lan);
        }
    }

    SyncListenProblem();
    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::OnFirewallAction
//
//  Allow is the first action and Make private the second. Declining the UAC
//  prompt changes nothing and is not an error.
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::OnFirewallAction (size_t index)
{
    HRESULT       hr = S_OK;
    FirewallPlan  plan;



    BAIL_OUT_IF (m_firewall == nullptr || m_firewallHelper != nullptr, S_OK);

    plan = FirewallRemedy::MakePlan (m_firewall->GetSnapshot(), m_firewall->GetProgram(), s_kFirewallTitle, m_blocked, index == 1);
    BAIL_OUT_IF (plan.ports.empty() && !plan.markPrivate, S_OK);

    hr = Win32FirewallHelper::Launch (m_popupHost != nullptr ? m_popupHost->GetHwnd() : nullptr, plan, m_firewallHelper);
    BAIL_OUT_IF (hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED), S_OK);
    CHR (hr);

    //  The banner and its buttons go away once the rules change.
    m_isRefocusPending = true;

Error:
    if (FAILED (hr))
    {
        ShowError ("Error: Windows Firewall could not be changed\n" + TextEncoding::WideToNarrow (ChangePrompt::DescribeError (hr)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::SyncWidgets
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::SyncWidgets()
{
    m_mac.SetText    (m_view.network.mac.IsSet() ? TextEncoding::NarrowToWide (m_view.network.mac.Format()) : L"");
    m_lan.SetChecked (m_view.network.lanAccess);
    m_lan.SetLabel   (m_view.network.lanAccess ? L"Allow" : L"Don't allow");
    m_lanNote.SetText (m_view.network.lanAccess ? s_kpszLanAllowNote : s_kpszLanDenyNote);
    UpdateAddEnabled();

    SyncForwardList();
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::SyncForwardList
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::SyncForwardList()
{
    std::vector<std::vector<DxuiListView::Cell>>  rows;



    for (const PortForward & forward : m_view.network.portForwards)
    {
        rows.push_back ({ { forward.protocol == PortForwardProtocol::Tcp ? L"TCP" : L"UDP" },
                          { std::to_wstring (forward.hostPort) },
                          { std::to_wstring (forward.guestPort) },
                          { L"" },
                          { L"" } });
    }

    //  Tab skips an empty list. A list with forwards always has a row
    //  selected, so focus on it shows and the arrow keys and Delete work.
    m_forwards.SetFocusable (!rows.empty());
    m_forwards.SetRows (std::move (rows));

    //  Removing the last forward takes focus off the list, so Tab and the
    //  remove button no longer apply to it.
    if (m_forwards.GetRowCount() == 0)
    {
        m_forwards.SetListFocused (false);
        m_forwards.SetSelectedRow (-1);
        m_isRemoveFocused = false;
    }
    else if (m_forwards.GetSelectedRow() < 0)
    {
        m_forwards.SetSelectedRow (0);
    }
    else if (m_forwards.GetSelectedRow() >= m_forwards.GetRowCount())
    {
        m_forwards.SetSelectedRow (m_forwards.GetRowCount() - 1);
    }

    m_hoverRemove = -1;
    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::ShowError
//
//  An empty error hides the text. A MAC address error is under the MAC
//  address; any other is under the new port forward's fields.
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::ShowError (const std::string & error, bool isMac)
{
    std::wstring  shown;



    m_errorText  = TextEncoding::NarrowToWide (error);
    m_isMacError = isMac;
    shown        = m_errorText;
    std::replace (shown.begin(), shown.end(), L'\n', L' ');

    m_error.SetText    (shown);
    m_error.SetVisible (!error.empty());
    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::OnMacChanged
//
//  Applied once the text parses. A full-length address that does not parse
//  produces the error; a shorter one is treated as mid-edit.
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::OnMacChanged (const std::wstring & text)
{
    constexpr size_t  kAddressLength = 17;
    HRESULT           hr             = S_OK;
    std::string       error;
    std::string       narrow         = TextEncoding::WideToNarrow (text);



    CBR (m_state != nullptr);

    hr = m_state->SetNetworkCardMac (narrow, error);

    if (SUCCEEDED (hr))
    {
        ShowError ("");
        m_view = ReadCard();
        MarkDirty();
    }
    else if (narrow.size() >= kAddressLength)
    {
        ShowError (error, true);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::OnNewMac
//
//  Replaces the MAC address with a new random one.
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::OnNewMac()
{
    std::random_device   source;
    MacAddress::Octets   octets = {};
    std::string          error;
    HRESULT              hr     = S_OK;



    if (m_state == nullptr)
    {
        return;
    }

    for (Byte & octet : octets)
    {
        octet = (Byte) (source() & 0xFF);
    }

    hr = m_state->SetNetworkCardMac (MacAddress::MakeRandomLocal (octets).Format(), error);
    IGNORE_RETURN_VALUE (hr, S_OK);

    ShowError ("");
    m_view = ReadCard();
    m_mac.SetText (TextEncoding::NarrowToWide (m_view.network.mac.Format()));
    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::OnLanChanged
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::OnLanChanged (bool lanAccess)
{
    if (m_state == nullptr)
    {
        return;
    }

    m_state->SetNetworkLanAccess (lanAccess);
    m_lan.SetLabel     (lanAccess ? L"Allow" : L"Don't allow");
    m_lanNote.SetText  (lanAccess ? s_kpszLanAllowNote : s_kpszLanDenyNote);
    m_view = ReadCard();
    MarkDirty();
    Relayout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::TryParsePort
//
//  Decimal digits only, 1-65535.
//
////////////////////////////////////////////////////////////////////////////////

bool NetworkPage::TryParsePort (
    const std::wstring  & text,
    uint16_t            & outPort)
{
    constexpr uint32_t  kMaxPort   = 65535;
    constexpr uint32_t  kDecimal   = 10;
    constexpr size_t    kMaxDigits = 5;
    uint32_t            value      = 0;



    if (text.empty() || text.size() > kMaxDigits)
    {
        return false;
    }

    for (wchar_t ch : text)
    {
        if (ch < L'0' || ch > L'9')
        {
            return false;
        }

        value = value * kDecimal + (uint32_t) (ch - L'0');
    }

    if (value == 0 || value > kMaxPort)
    {
        return false;
    }

    outPort = (uint16_t) value;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::IsPortPrefix
//
//  Text a port field accepts while it's edited: empty, or up to five digits
//  with no leading zero. A number past 65535 is accepted, and the error
//  under the fields shows it.
//
////////////////////////////////////////////////////////////////////////////////

bool NetworkPage::IsPortPrefix (const std::wstring & text)
{
    constexpr size_t  kMaxDigits = 5;



    if (text.empty())
    {
        return true;
    }

    if (text.size() > kMaxDigits || text[0] == L'0')
    {
        return false;
    }

    return std::all_of (text.begin(), text.end(), [] (wchar_t ch) { return ch >= L'0' && ch <= L'9'; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::IsNewForwardValid
//
////////////////////////////////////////////////////////////////////////////////

bool NetworkPage::IsNewForwardValid() const
{
    uint16_t  port = 0;



    return m_protocol.GetSelectedIndex() >= 0 &&
           TryParsePort (m_hostPort.GetText(), port) &&
           TryParsePort (m_guestPort.GetText(), port);
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::UpdateAddEnabled
//
//  Add is enabled once a protocol is chosen and both ports are valid. The
//  host window refreshes its Tab order when that changes.
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::UpdateAddEnabled()
{
    bool  wasEnabled = m_add.IsEnabled();
    bool  isEnabled  = IsNewForwardValid();



    m_add.SetEnabled (isEnabled);
    MarkDirty();

    //  Tab skips a disabled button, so the order built while Add was disabled
    //  leaves it out.
    if (isEnabled != wasEnabled && m_onLayoutChanged)
    {
        m_onLayoutChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::OnPortChanged
//
//  A port field with an invalid number shows the error until it's fixed.
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::OnPortChanged()
{
    uint16_t  port  = 0;
    bool      isBad = false;



    for (const DxuiTextInput * field : { &m_hostPort, &m_guestPort })
    {
        if (!field->GetText().empty() && !TryParsePort (field->GetText(), port))
        {
            isBad = true;
        }
    }

    if (isBad)
    {
        ShowError (s_kpszBadPort);
    }
    else if (!m_isMacError && m_errorText == TextEncoding::NarrowToWide (s_kpszBadPort))
    {
        ShowError ("");
    }

    UpdateAddEnabled();
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::OnAddForward
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::OnAddForward()
{
    HRESULT      hr       = S_OK;
    PortForward  forward;
    std::string  error;
    bool         parsed   = false;
    bool         isValid  = IsNewForwardValid();
    int          protocol = m_protocol.GetSelectedIndex();



    CBR (m_state != nullptr && isValid);

    forward.protocol = (protocol == 1) ? PortForwardProtocol::Udp : PortForwardProtocol::Tcp;
    parsed           = TryParsePort (m_hostPort.GetText(), forward.hostPort) && TryParsePort (m_guestPort.GetText(), forward.guestPort);

    CBR (parsed);

    hr = m_state->AddPortForward (forward, error);
    CHRF (hr, ShowError (error));

    //  Ready for the next forward. The focus moves before Add is disabled,
    //  so it doesn't pass to the next control in the tab order.
    if (m_onFocusRequest)
    {
        m_onFocusRequest (&m_protocol);
    }

    ShowError ("");
    m_protocol.SetSelected (-1);
    m_hostPort.SetText     (L"");
    m_guestPort.SetText    (L"");
    UpdateAddEnabled();

    m_view = ReadCard();
    SyncForwardList();
    MarkDirty();

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkPage::OnRemoveForward
//
////////////////////////////////////////////////////////////////////////////////

void NetworkPage::OnRemoveForward (int row)
{
    HRESULT  hr = S_OK;



    CBR (m_state != nullptr && row >= 0);

    hr = m_state->RemovePortForward ((size_t) row);
    CHR (hr);

    m_view = ReadCard();
    SyncForwardList();
    MarkDirty();

Error:
    return;
}
