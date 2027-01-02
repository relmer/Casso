#include "Pch.h"

#include "DxuiComboBox.h"
#include "Window/DxuiHwndSource.h"
#include "Window/DxuiPopupHost.h"
#include "Theme/IDxuiTheme.h"
#include "Theme/DxuiTheme.h"
#include "Theme/DxuiColor.h"
#include "Render/DxuiStroke.h"
#include "Core/DxuiEvents.h"
#include "Render/DxuiTextRenderer.h"





static constexpr uint32_t  s_kFocusRingArgb   = 0xFFAACCFF;
static constexpr float     s_kFocusRingPx     = 1.5f;
static constexpr wchar_t   s_kGlyphFamily[]   = L"Segoe MDL2 Assets";
static constexpr float     s_kGlyphColumn     = 1.75f;   // glyph column width, in font sizes
static constexpr float     s_kFocusInsetPx    = -2.0f;
static constexpr int       s_kRowHeightDip     = 28;
static constexpr int       s_kChevronWidthDip  = 10;
static constexpr int       s_kChevronHeightDip = 5;
static constexpr int       s_kChevronRightDip  = 10;
static constexpr uint32_t  s_kBoxIdleArgb     = 0xFF263241;
static constexpr uint32_t  s_kBoxHoverArgb    = 0xFF33475C;
static constexpr uint32_t  s_kBoxPressedArgb  = 0xFF1E2733;
static constexpr uint32_t  s_kBoxDisabledArgb = 0xFF1C242F;
static constexpr uint32_t  s_kMenuArgb        = 0xFF202A35;
static constexpr uint32_t  s_kMenuHoverArgb   = 0xFF34475F;
static constexpr uint32_t  s_kTextArgb        = 0xFFE8EEF4;
static constexpr uint32_t  s_kTextDisabledArgb = 0xFF6A7585;
static constexpr uint32_t  s_kEdgeArgb        = 0xFF5C7088;
static constexpr uint32_t  s_kEdgeDisabledArgb = 0xFF364252;
static constexpr float     s_kEdgePx          = 1.0f;
static constexpr float     s_kFontDip         = 13.0f;
static constexpr float     s_kDisabledScale   = 0.7f;   // darken themed box fill for the disabled state
static constexpr uint32_t  s_kTextMutedArgb   = 0xFFA8B4C2;
static constexpr uint32_t  s_kHeadingArgb     = 0xFF7FB2E5;
static constexpr uint32_t  s_kSeparatorArgb   = 0xFF3A4757;
static constexpr int       s_kTitleBandDip    = 26;     // the item line of a row with commentary
static constexpr int       s_kDescBottomDip   = 8;      // below a row's commentary
static constexpr float     s_kDescFontDip     = 12.0f;
static constexpr int       s_kHeadingRowDip   = 36;
static constexpr int       s_kRuleTopDip      = 10;     // a heading row's rule, from the row's top
static constexpr float     s_kHeadingScale    = 0.92f;  // a heading's font, of an item's
static const wchar_t * const s_kFontFamily    = DxuiTheme::GetUiFace();





////////////////////////////////////////////////////////////////////////////////
//
//  IsPointInRect
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiComboBox::IsPointInRect (const RECT & rect, int x, int y)
{
    return x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetItems
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::SetItems (const std::vector<std::wstring> & items)
{
    m_items      = items;
    m_fitWidthPx = -1.0f;
    m_glyphs.clear();
    m_itemsEnabled.clear();
    m_descriptions.clear();
    m_headings.clear();
    m_rowHeightsDip.clear();

    if (m_selected >= (int) m_items.size())
    {
        m_selected = (m_items.empty() || !m_placeholder.empty()) ? -1 : 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetItemsEnabled
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::SetItemsEnabled (const std::vector<bool> & enabled)
{
    m_itemsEnabled = enabled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsItemEnabled
//
//  An item with no flag of its own can be chosen, so a list whose flags were
//  never set behaves as it always has.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiComboBox::IsItemEnabled (int index) const
{
    return index < 0 || index >= (int) m_itemsEnabled.size() || m_itemsEnabled[(size_t) index];
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetItemDescriptions
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::SetItemDescriptions (const std::vector<std::wstring> & descriptions)
{
    m_descriptions = descriptions;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetItemHeadings
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::SetItemHeadings (const std::vector<bool> & headings)
{
    m_headings = headings;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsItemHeading
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiComboBox::IsItemHeading (int index) const
{
    return index >= 0 && index < (int) m_headings.size() && m_headings[(size_t) index];
}





////////////////////////////////////////////////////////////////////////////////
//
//  MeasureRows
//
//  Each row's height for the open list: an item with commentary is its item
//  line and the commentary as it wraps at the list's width, and a heading
//  has room for its rule above its label. A list with neither has every row
//  at s_kRowHeightDip.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::MeasureRows()
{
    HRESULT  hr        = S_OK;
    int      boxPx     = m_boundsDip.right - m_boundsDip.left;
    float    widthDip  = (float) MulDiv (boxPx, DxuiDpiScaler::kBaseDpi, (int) m_scaler.GetDpi()) - 2.0f * kTextInsetDip;
    float    textDip   = 0.0f;



    m_rowHeightsDip.assign (m_items.size(), s_kRowHeightDip);

    for (size_t i = 0; i < m_items.size() && HasRichRows(); i++)
    {
        bool  hasCommentary = i < m_descriptions.size() && !m_descriptions[i].empty();

        if (IsItemHeading ((int) i))
        {
            m_rowHeightsDip[i] = s_kHeadingRowDip;
        }
        else if (hasCommentary)
        {
            hr = DxuiTextRenderer::MeasureWrappedDip (m_descriptions[i].c_str(), s_kDescFontDip, s_kFontFamily, DxuiFontWeight::Normal, std::max (1.0f, widthDip), textDip);

            m_rowHeightsDip[i] = s_kTitleBandDip + (SUCCEEDED (hr) ? (int) std::ceil (textDip) : (int) s_kDescFontDip * 2) + s_kDescBottomDip;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRowHeightDip
//
//  Until the list first opens, every row is s_kRowHeightDip.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiComboBox::GetRowHeightDip (int index) const
{
    bool  measured = index >= 0 && index < (int) m_rowHeightsDip.size();



    return measured ? m_rowHeightsDip[(size_t) index] : s_kRowHeightDip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRowSpan
//
//  A row's place in pixels from the top of the first visible row.
//
////////////////////////////////////////////////////////////////////////////////

DxuiComboBox::RowSpan DxuiComboBox::GetRowSpan (int index) const
{
    RowSpan  span;
    int      i     = 0;



    for (i = m_scrollTop; i <= index; i++)
    {
        span.top    += span.height;
        span.height  = m_scaler.ToPx (GetRowHeightDip (i));
    }

    return span;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRowAtPx
//
//  The row at a height in pixels below the top of the first visible row, or -1
//  above it and past the last row.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiComboBox::GetRowAtPx (int yPx) const
{
    int  row = -1;
    int  top = 0;
    int  i   = 0;



    for (i = m_scrollTop; i < (int) m_items.size() && yPx >= top && row < 0; i++)
    {
        int  height = m_scaler.ToPx (GetRowHeightDip (i));

        row  = yPx < top + height ? i : row;
        top += height;
    }

    return row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetMenuHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int DxuiComboBox::GetMenuHeightPx() const
{
    int      last = m_scrollTop + GetVisibleRowCount() - 1;
    RowSpan  span = GetRowSpan (last);



    return GetVisibleRowCount() > 0 ? span.top + span.height : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSelected
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::SetSelected (int index)
{
    if (index < 0 || index >= (int) m_items.size())
    {
        m_selected = (m_items.empty() || !m_placeholder.empty()) ? -1 : 0;
        return;
    }

    m_selected = index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Open
//
//  Opens the list, preferring a real top-level popup window and falling back
//  to painting inside the owner.
//
//  Popup hosting is OPT-IN: with a host wired up, the menu renders into its
//  own WS_POPUP HWND and can therefore extend past the owner's client area,
//  which is what a dropdown near the bottom of a panel needs (SC-008). With no
//  host, the in-window PaintMenu path still works -- clipped, but functional --
//  so a caller that never wires a host is not broken, merely limited.
//
//  The open STATE is set before any of that and is never rolled back, so a
//  failed popup still yields an open dropdown drawn the fallback way.
//
//  The two coordinate conversions run in opposite directions and are easy to
//  get backwards. m_boundsDip holds physical CLIENT pixels despite the name
//  (the page lays out through DxuiDpiScaler::ToPx), so the anchor maps straight
//  to screen with ClientToScreen and needs no DPI scaling -- while Show scales
//  sizeDip by the owner's DPI, so the size must be converted BACK to DIPs
//  first.
//
//  The highlight opens on the current selection, or the first row when nothing
//  is selected, so a keyboard user starts somewhere meaningful.
//
//  The `acquired` flag gates the cleanup: the early bails share the exit path
//  and run before any popup exists, so releasing unconditionally would return
//  a popup that was never taken.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::Open()
{
    DxuiPopupHost::ShowParams  showParams;
    POINT                      tl       = {};
    POINT                      br       = {};
    HWND                       owner    = nullptr;
    HRESULT                    hr       = S_OK;
    // Gates the cleanup below: the two early bails must not reach a
    // ReleasePopup on a host that may be null or a popup never acquired.
    bool                       acquired = false;



    if (m_onOpen)
    {
        m_onOpen();
    }

    m_open      = true;
    m_highlight = (m_selected >= 0) ? m_selected : (m_items.empty() ? -1 : 0);
    m_scrollTop = 0;
    m_fitRows   = 0;
    MeasureRows();

    if (m_popupHost != nullptr)
    {
        m_fitRows = GetMonitorFitRows();
    }

    EnsureHighlightVisible();

    // Opt-in popup hosting: if a host window is wired up, acquire a
    // pooled popup that renders the menu into its own top-level
    // WS_POPUP HWND (no client-area clipping; delivers SC-008). With
    // no host, the menu falls back to the in-window PaintMenu path.
    BAIL_OUT_IF (m_popupHost == nullptr || m_activePopup != nullptr, S_OK);

    owner         = m_popupHost->GetHwnd();
    m_activePopup = m_popupHost->AcquirePopup();
    acquired      = (m_activePopup != nullptr);

    BAIL_OUT_IF (!acquired, S_OK);

    // Anchor in screen physical pixels. m_boundsDip holds physical
    // CLIENT pixels (the page lays out via DxuiDpiScaler::ToPx), so map
    // straight to screen with ClientToScreen — no extra DPI scaling.
    tl.x = m_boundsDip.left;
    tl.y = m_boundsDip.top;
    br.x = m_boundsDip.right;
    br.y = m_boundsDip.bottom;
    ClientToScreen (owner, &tl);
    ClientToScreen (owner, &br);

    showParams.ownerHwnd        = owner;
    showParams.anchorRectScreen = { tl.x, tl.y, br.x, br.y };
    showParams.placement        = DxuiPopupPlacement::Below;
    showParams.flipIfOffscreen  = true;
    showParams.dismiss          = DxuiPopupDismiss::OnClickOutside;
    showParams.input            = DxuiPopupInput::Interactive;
    showParams.shadow           = true;
    // Show() scales sizeDip by the owner DPI, so feed DIPs: convert the
    // box width (physical px) back to DIPs, and add the visible rows' DIP
    // heights for the column.
    showParams.sizeDip.cx       = MulDiv (GetPopupWidthPx(),
                                          DxuiDpiScaler::kBaseDpi,
                                          (int) m_scaler.GetDpi());
    showParams.sizeDip.cy       = 0;

    for (int row = m_scrollTop; row < m_scrollTop + GetVisibleRowCount(); row++)
    {
        showParams.sizeDip.cy += GetRowHeightDip (row);
    }

    showParams.backgroundArgb   = s_kMenuArgb;
    showParams.renderContent    = [this] (IDxuiPainter & p, IDxuiTextRenderer & t) { RenderPopupMenu (p, t); };
    showParams.onMoveInside     = [this] (POINT localPx) { OnPopupMove  (localPx); };
    showParams.onClickInside    = [this] (POINT localPx) { OnPopupClick (localPx); };
    showParams.onWheel          = [this] (int delta)     { ScrollBy (-m_wheel.Take (delta) * 3); };
    showParams.onClosed         = [this] () { Close(); };

    hr = m_activePopup->Show (std::move (showParams));
    CHR (hr);

Error:
    // Show failed — return the pooled popup and fall back to no menu. Gated
    // on `acquired` because the bails above also land here, and they run
    // before (or instead of) any acquisition.
    if (acquired && FAILED (hr))
    {
        m_popupHost->ReleasePopup (m_activePopup);
        m_activePopup = nullptr;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Close
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::Close()
{
    DxuiPopupHost *  popup  = m_activePopup;



    // Clear m_activePopup BEFORE releasing so the popup's onClosed
    // callback (which routes back here) sees no active popup and is a
    // no-op — preventing a double release / recursion.
    m_open        = false;
    m_activePopup = nullptr;

    if (popup != nullptr && m_popupHost != nullptr)
    {
        m_popupHost->ReleasePopup (popup);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnPopupMove
//
//  Pointer-move inside the popup (popup-local physical pixels). Maps
//  the y to a row and, on change, updates the highlight + notifies +
//  re-renders the popup. Cheap enough to run on every move.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::OnPopupMove (POINT localPx)
{
    int   row   = GetRowAtPx (localPx.y);
    bool  onRow = row >= 0;



    if (onRow && row != m_highlight)
    {
        m_highlight = row;

        if (m_highlightChange)
        {
            m_highlightChange (m_highlight);
        }

        if (m_activePopup != nullptr)
        {
            m_activePopup->MarkDirty();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnPopupClick
//
//  Left-click inside the popup (popup-local physical pixels). Commits
//  the row under the cursor and closes the menu.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::OnPopupClick (POINT localPx)
{
    int  row = GetRowAtPx (localPx.y);



    //  A click on a heading doesn't close the list, as nothing is chosen.
    if (row >= 0 && !IsItemHeading (row))
    {
        Commit (row);
        Close();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HitTest
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiComboBox::HitTest (int x, int y) const
{
    return IsPointInRect (m_boundsDip, x, y);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetInWindowMenuRect
//
//  What the open menu covers of this window. Derived from the box the same
//  way HitTestItem derives it, for the same reason: the fallback menu is laid
//  out immediately below the box, and deriving keeps both from drifting out of
//  step with the paint.
//
//  Empty for a live popup, which is a separate HWND covering the desktop
//  rather than anything in this window's frame.
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiComboBox::GetInWindowMenuRect() const
{
    RECT  menuRect = {};



    if (m_open && m_activePopup == nullptr && !m_items.empty())
    {
        menuRect        = m_boundsDip;
        menuRect.top    = m_boundsDip.bottom;
        menuRect.bottom = m_boundsDip.bottom + GetMenuHeightPx();
    }

    return menuRect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HitTestItem
//
//  Which list row a point falls on, for the IN-WINDOW fallback menu only.
//
//  A live popup owns its own hit-testing entirely -- it is a separate HWND
//  with its own coordinate space and its own click callback -- so this returns
//  a miss whenever one is up. Hit-testing both would double-handle every click
//  on a hosted dropdown.
//
//  A point below the last row is a miss, not the last row.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiComboBox::HitTestItem (int x, int y) const
{
    RECT  menuRect = m_boundsDip;
    int   index    = -1;
    bool  inMenu   = false;



    // A live popup owns its own hit-testing; this is the in-window fallback
    // menu only.
    if (m_activePopup == nullptr)
    {
        menuRect.top    = m_boundsDip.bottom;
        menuRect.bottom = m_boundsDip.bottom + GetMenuHeightPx();
        inMenu          = m_open && IsPointInRect (menuRect, x, y);
    }

    if (inMenu)
    {
        index = GetRowAtPx (y - menuRect.top);
    }

    return index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetMouseHover
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::SetMouseHover (int x, int y)
{
    int  item = HitTestItem (x, y);



    if (!m_enabled)
    {
        m_hover = false;
        m_armed = false;
        return;
    }

    m_hover = HitTest (x, y);

    if (item >= 0 && item != m_highlight)
    {
        m_highlight = item;
        if (m_highlightChange)
        {
            m_highlightChange (m_highlight);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnLButtonDown
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiComboBox::OnLButtonDown (int x, int y)
{
    bool  onBox     = m_enabled && HitTest (x, y);
    bool  onItem    = m_enabled && !onBox && HitTestItem (x, y) >= 0;
    bool  consumed  = onBox || onItem;



    if (onBox)
    {
        m_armed = true;
    }
    else if (m_enabled && !onItem && m_open)
    {
        // A press outside both the box and the open menu dismisses it, but
        // is not consumed -- whatever is underneath still gets the click.
        Close();
    }

    return consumed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnLButtonUp
//
//  Acts on the release: commit a row, or toggle the list open and shut.
//
//  A box click only counts if the press ARMED it. Pressing elsewhere and
//  releasing over the box does nothing, which is the standard cancel gesture
//  and the reason the armed flag exists at all.
//
//  The armed flag is cleared before any of the branches, so no path can leave
//  it set for the next click to inherit.
//
//  Committing also CLOSES, so selecting a row never leaves the list hanging
//  open over the value it just changed.
//
//  A release on the box while open closes rather than re-opening, which makes
//  the box a toggle instead of a control that cannot be dismissed by clicking
//  the thing that opened it.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiComboBox::OnLButtonUp (int x, int y)
{
    int   item     = HitTestItem (x, y);
    bool  wasArmed = m_armed;
    bool  onItem   = m_enabled && item >= 0;
    bool  onBox    = false;
    bool  consumed = false;



    if (m_enabled)
    {
        m_armed = false;
        onBox   = !onItem && wasArmed && HitTest (x, y);
    }

    if (onItem && !IsItemHeading (item))
    {
        Commit (item);
        Close();
    }
    else if (onBox && m_open)
    {
        Close();
    }
    else if (onBox)
    {
        Open();
    }

    consumed = onItem || onBox;

    return consumed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleKey
//
//  Keyboard handling, which is two different control schemes depending on
//  whether the list is open.
//
//  CLOSED, only a focused box responds, and only to the three keys that open
//  it (Enter, Space, Down). Everything else must pass through -- a closed
//  dropdown that swallowed arrow keys would trap keyboard navigation on the
//  page.
//
//  OPEN, the list owns navigation, commit, and dismiss outright, including
//  Escape. Focus is not re-checked, because an open list is modal in practice:
//  it is the thing the user is interacting with.
//
//  Home and End highlight the first and last items that can be chosen.
//
//  Up and Down WRAP. A short list is faster to reach the end of by going the
//  other way, and wrapping is what a dropdown does.
//
//  A hosted popup is explicitly marked dirty on a highlight change. It renders
//  in its own window and is not part of the owner's paint pass, so it would
//  otherwise show a stale highlight while the keyboard moves through it.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiComboBox::HandleKey (WPARAM vk)
{
    HRESULT  hr      = S_OK;
    int      count   = (int) m_items.size();
    int      from    = 0;
    bool     handled = false;



    BAIL_OUT_IF (!m_enabled || count <= 0, S_OK);

    // Closed: only a focused box responds, and only to the three keys that
    // open it. Open: the menu owns navigation, commit and dismiss.
    if (!m_open && m_focused && (vk == VK_RETURN || vk == VK_SPACE || vk == VK_F4 || (vk == VK_DOWN && m_arrowsOpen)))
    {
        Open();
        handled = true;
    }
    else if (m_open && (vk == VK_DOWN || vk == VK_UP || vk == VK_HOME || vk == VK_END))
    {
        //  Home steps down from the last item, which wraps to the first, and
        //  End steps up from the first.
        from = (vk == VK_HOME) ? count - 1 : (vk == VK_END) ? 0 : m_highlight;

        m_highlight = StepHighlight (from, (vk == VK_DOWN || vk == VK_HOME) ? 1 : -1);

        EnsureHighlightVisible();

        if (m_highlightChange)        { m_highlightChange (m_highlight); }
        if (m_activePopup != nullptr) { m_activePopup->MarkDirty(); }

        handled = true;
    }
    else if (m_open && vk == VK_RETURN)
    {
        Commit (m_highlight);
        Close();
        handled = true;
    }
    else if (m_open && vk == VK_ESCAPE)
    {
        Close();
        handled = true;
    }

Error:
    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetMonitorFitRows
//
//  The rows that fit between the box and the edge of its monitor's work
//  area, below the box or above it, whichever has more room. The popup flips
//  above the box when it doesn't fit below.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiComboBox::GetMonitorFitRows() const
{
    HWND         owner   = m_popupHost->GetHwnd();
    POINT        tl      = { m_boundsDip.left, m_boundsDip.top };
    POINT        br      = { m_boundsDip.right, m_boundsDip.bottom };
    MONITORINFO  info    = { sizeof (info) };
    int          room    = 0;
    int          usedPx  = 0;
    int          rows    = 0;



    ClientToScreen (owner, &tl);
    ClientToScreen (owner, &br);

    if (!GetMonitorInfoW (MonitorFromPoint (tl, MONITOR_DEFAULTTONEAREST), &info))
    {
        return 0;
    }

    room = std::max (info.rcWork.bottom - br.y, tl.y - info.rcWork.top);

    for (rows = 0; rows < (int) m_items.size(); rows++)
    {
        usedPx += m_scaler.ToPx (GetRowHeightDip (rows));

        if (usedPx > room)
        {
            break;
        }
    }

    return std::max (rows, 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetVisibleRowCount
//
////////////////////////////////////////////////////////////////////////////////

int DxuiComboBox::GetVisibleRowCount() const
{
    int  rows = (int) m_items.size();



    if (m_maxVisibleRows > 0)
    {
        rows = std::min (rows, m_maxVisibleRows);
    }

    if (m_fitRows > 0)
    {
        rows = std::min (rows, m_fitRows);
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ScrollBy
//
//  Moves the first shown row, clamped so the list never scrolls past either
//  end.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::ScrollBy (int rows)
{
    int  maxTop = std::max (0, (int) m_items.size() - GetVisibleRowCount());
    int  top    = std::clamp (m_scrollTop + rows, 0, maxTop);



    if (top == m_scrollTop)
    {
        return;
    }

    m_scrollTop = top;

    if (m_activePopup != nullptr)
    {
        m_activePopup->MarkDirty();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EnsureHighlightVisible
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::EnsureHighlightVisible()
{
    int  visible = GetVisibleRowCount();



    if (m_highlight < 0 || visible <= 0)
    {
        return;
    }

    if (m_highlight < m_scrollTop)
    {
        ScrollBy (m_highlight - m_scrollTop);
    }
    else if (m_highlight >= m_scrollTop + visible)
    {
        ScrollBy (m_highlight - (m_scrollTop + visible - 1));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepHighlight
//
//  The next item in the direction of `step`, wrapping, that can be chosen,
//  or `from` when none can.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiComboBox::StepHighlight (int from, int step) const
{
    int  count = (int) m_items.size();
    int  index = from;
    int  i     = 0;



    for (i = 0; i < count; i++)
    {
        index = (index + step + count) % count;

        if (IsItemChoosable (index))
        {
            return index;
        }
    }

    return from;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Commit
//
//  A disabled item is not chosen.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::Commit (int index)
{
    bool  changed  = index != m_selected;
    bool  inRange  = index >= 0 && index < (int) m_items.size();



    if (!inRange || !IsItemChoosable (index))
    {
        return;
    }

    m_selected = index;

    if (changed && m_select)
    {
        m_select (index);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Paint
//
//  Convenience that paints both the base box and (if open) the popup
//  menu in a single call. Callers that need correct z-order with
//  multiple dropdowns should use PaintBase / PaintMenu separately.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text) const
{
    if (m_fitWidthPx < 0.0f)
    {
        m_fitWidthPx = GetFitWidthPx (text);
    }

    PaintBase (painter, text);
    PaintMenu (painter, text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolveColors
//
//  Resolves the box / menu / text / edge / focus colors from the active
//  theme (set via SetTheme or the themed Paint override). With no theme
//  set the hardcoded dark defaults stand in, so a dropdown painted before
//  a theme is supplied still renders sensibly.
//
////////////////////////////////////////////////////////////////////////////////

DxuiComboBox::ResolvedColors DxuiComboBox::ResolveColors() const
{
    ResolvedColors  c = { s_kBoxIdleArgb,  s_kBoxHoverArgb,     s_kBoxPressedArgb,
                          s_kBoxDisabledArgb, s_kMenuArgb,      s_kMenuHoverArgb,
                          s_kTextArgb,     s_kTextDisabledArgb, s_kEdgeArgb,
                          s_kEdgeDisabledArgb, s_kFocusRingArgb,
                          s_kTextMutedArgb, s_kHeadingArgb,     s_kSeparatorArgb };



    if (m_hasThemeColors)
    {
        c = m_themeColors;
    }

    return c;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTheme
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::SetTheme (const IDxuiTheme * theme) const
{
    if (theme == nullptr)
    {
        m_hasThemeColors = false;
        return;
    }

    m_themeColors.boxIdle      = theme->BackgroundElevated();
    m_themeColors.boxHover     = theme->HoverBackground();
    m_themeColors.boxPressed   = theme->PressedBackground();
    m_themeColors.boxDisabled  = DxuiColor::Darken (theme->BackgroundElevated(), s_kDisabledScale);
    m_themeColors.menu         = theme->BackgroundElevated();
    m_themeColors.menuHover    = theme->HoverBackground();
    m_themeColors.text         = theme->Foreground();
    m_themeColors.textDisabled = theme->ForegroundDisabled();
    m_themeColors.edge         = theme->Border();
    m_themeColors.edgeDisabled = theme->Divider();
    m_themeColors.focus        = theme->FocusRing();
    m_themeColors.textMuted    = theme->ForegroundMuted();
    m_themeColors.heading      = theme->Accent();
    m_themeColors.separator    = theme->MenuSeparator();
    m_hasThemeColors           = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintBase
//
//  Paints the closed-box portion of the dropdown: background fill,
//  border, selected-item text, and a chevron glyph on the right that
//  signals click-to-open.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::PaintBase (IDxuiPainter & painter, IDxuiTextRenderer & text) const
{
    HRESULT         hr           = S_OK;
    ResolvedColors  c            = ResolveColors();
    uint32_t        textColor    = 0;
    uint32_t        edgeColor    = 0;
    std::wstring    label;
    float           edgePx       = 0.0f;
    float           fontDip      = 0.0f;
    int             textInset    = 0;
    int             chevronW     = 0;
    int             chevronH     = 0;
    int             chevronRight = 0;
    int             chevronX     = 0;
    int             chevronY     = 0;
    float           textWidth    = 0.0f;
    bool            isChrome     = true;
    uint32_t     boxColor      = !m_enabled            ? c.boxDisabled
                                 : (m_armed && m_hover) ? c.boxPressed
                                 : (m_open || m_hover)  ? c.boxHover
                                 :                        c.boxIdle;



    textColor = m_enabled ? c.text : c.textDisabled;
    edgeColor = m_enabled ? c.edge : c.edgeDisabled;
    edgePx = m_scaler.ToPxf (s_kEdgePx);
    fontDip = m_scaler.ToPxf (s_kFontDip);
    textInset = m_scaler.ToPx (kTextInsetDip);
    chevronW = m_scaler.ToPx (s_kChevronWidthDip);
    chevronH = m_scaler.ToPx (s_kChevronHeightDip);
    chevronRight = m_scaler.ToPx (s_kChevronRightDip);
    chevronX = m_boundsDip.right - chevronRight - chevronW;
    chevronY = (m_boundsDip.top + m_boundsDip.bottom) / 2 - chevronH / 2;
    label     = GetClosedLabel (text, fontDip, textWidth);
    isChrome  = !m_isQuiet || m_open || m_focused;

    if (isChrome)
    {
        painter.FillRoundedRect ((float) m_boundsDip.left,
                                 (float) m_boundsDip.top,
                                 (float) (m_boundsDip.right - m_boundsDip.left),
                                 (float) (m_boundsDip.bottom - m_boundsDip.top),
                                 m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip),
                                 boxColor);
        painter.OutlineRoundedRect ((float) m_boundsDip.left,
                                    (float) m_boundsDip.top,
                                    (float) (m_boundsDip.right - m_boundsDip.left),
                                    (float) (m_boundsDip.bottom - m_boundsDip.top),
                                    m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip),
                                    edgePx,
                                    edgeColor);
    }

    PaintItemGlyph (text, m_selected, (float) (m_boundsDip.left + textInset), (float) m_boundsDip.top,
                    (float) (m_boundsDip.bottom - m_boundsDip.top), textColor, fontDip);

    DrawItemText (text, label, (float) (m_boundsDip.left + textInset) + GetGlyphIndent (fontDip), (float) m_boundsDip.top,
                  textWidth - GetGlyphIndent (fontDip), (float) (m_boundsDip.bottom - m_boundsDip.top), textColor, fontDip);

    if (label.empty() && !m_placeholder.empty())
    {
        HRESULT  hrHint = text.DrawString (m_placeholder.c_str(), (float) (m_boundsDip.left + textInset), (float) m_boundsDip.top,
                                           textWidth, (float) (m_boundsDip.bottom - m_boundsDip.top), c.textDisabled, fontDip,
                                           s_kFontFamily, DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Italic, false);

        IGNORE_RETURN_VALUE (hrHint, S_OK);
    }

    //  A down caret, two thin smoothed strokes meeting at a point, as the other
    //  dropdown arrows are drawn, rather than a filled triangle.
    if (isChrome)
    {
        DxuiStroke::Segment (painter, (float) chevronX, (float) chevronY,
                             (float) chevronX + (float) chevronW * 0.5f, (float) (chevronY + chevronH),
                             (std::max) (1.0f, m_scaler.ToPxf (1.0f)), textColor);
        DxuiStroke::Segment (painter, (float) (chevronX + chevronW), (float) chevronY,
                             (float) chevronX + (float) chevronW * 0.5f, (float) (chevronY + chevronH),
                             (std::max) (1.0f, m_scaler.ToPxf (1.0f)), textColor);
    }

    if (m_enabled && m_focused && IsFocusCueVisible())
    {
        float  focusInset = m_scaler.ToPxf (s_kFocusInsetPx);
        float  focusThick = m_scaler.ToPxf (s_kFocusRingPx);

        painter.OutlineRoundedRect ((float) m_boundsDip.left + focusInset,
                                    (float) m_boundsDip.top  + focusInset,
                                    (float) (m_boundsDip.right  - m_boundsDip.left) - focusInset * 2.0f,
                                    (float) (m_boundsDip.bottom - m_boundsDip.top)  - focusInset * 2.0f,
                                    m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip),
                                    focusThick,
                                    c.focus);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetClosedLabel
//
//  The selected item as the closed box draws it, cut short to fit when the
//  box elides, and the width in pixels the text has: the box less its inset,
//  the arrow and any room kept free after the text.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiComboBox::GetClosedLabel (IDxuiTextRenderer & text, float fontPx, float & outWidth) const
{
    std::wstring  label;
    bool          isArrow = !m_isQuiet || m_open || m_focused;
    int           inset   = m_scaler.ToPx (kTextInsetDip);
    int           arrow   = isArrow ? m_scaler.ToPx (s_kChevronRightDip) + m_scaler.ToPx (s_kChevronWidthDip) : 0;
    int           reserve = m_scaler.ToPx (m_trailingReserveDip);



    // The inset again on the right, as a gap between the text and the arrow.
    // A quiet box at rest doesn't draw its arrow, so its text has that room
    // too.
    outWidth = (std::max) (0.0f, (float) ((m_boundsDip.right - m_boundsDip.left) - 2 * inset - arrow - reserve));

    if (m_selected >= 0 && m_selected < (int) m_items.size())
    {
        label = m_items[(size_t) m_selected];
    }

    if (m_elide != DxuiElide::None && !label.empty() && label.find (L'\t') == std::wstring::npos)
    {
        label = DxuiTextElide::ToWidth (text, label, fontPx, s_kFontFamily, outWidth - GetGlyphIndent (fontPx), m_elide);
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetWidthForTextPx
//
//  The inverse of GetClosedLabel's room: the box width at which a text of
//  `textPx` fits without being cut short. Rounded up a pixel, since the
//  text is placed on fractional pixels.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiComboBox::GetWidthForTextPx (float textPx, bool withArrow) const
{
    float  fontPx = m_scaler.ToPxf (s_kFontDip);
    int    inset  = m_scaler.ToPx (kTextInsetDip);
    int    arrow  = withArrow ? m_scaler.ToPx (s_kChevronRightDip) + m_scaler.ToPx (s_kChevronWidthDip) : 0;
    int    extra  = m_scaler.ToPx (m_trailingReserveDip);



    return (int) std::ceil (textPx + GetGlyphIndent (fontPx)) + 2 * inset + arrow + extra + 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetWidthForItemsPx
//
//  An item with tab-separated columns is measured as one line, with
//  DirectWrite's default tab stops.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiComboBox::GetWidthForItemsPx() const
{
    float  widest = 0.0f;



    for (const std::wstring & item : m_items)
    {
        widest = (std::max) (widest, MeasureTextPx (item));
    }

    return GetWidthForTextPx (widest, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MeasureTextPx
//
////////////////////////////////////////////////////////////////////////////////

float DxuiComboBox::MeasureTextPx (const std::wstring & text) const
{
    float    widthDip = 0.0f;
    HRESULT  hr       = DxuiTextRenderer::MeasureLineDip (text.c_str(), s_kFontDip, s_kFontFamily, DxuiFontWeight::Normal, widthDip);



    IGNORE_RETURN_VALUE (hr, S_OK);

    return m_scaler.ToPxf (widthDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTextRightPx
//
////////////////////////////////////////////////////////////////////////////////

float DxuiComboBox::GetTextRightPx (IDxuiTextRenderer & text) const
{
    HRESULT       hr     = S_OK;
    float         fontPx = m_scaler.ToPxf (s_kFontDip);
    float         room   = 0.0f;
    float         width  = 0.0f;
    float         height = 0.0f;
    std::wstring  label  = GetClosedLabel (text, fontPx, room);
    float         left   = (float) (m_boundsDip.left + m_scaler.ToPx (kTextInsetDip)) + GetGlyphIndent (fontPx);



    if (!label.empty())
    {
        hr = text.MeasureString (label.c_str(), fontPx, s_kFontFamily, width, height);
    }

    if (label.empty() || FAILED (hr))
    {
        width = 0.0f;
    }

    return left + (std::min) (width, room);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetFitWidthPx
//
//  The closed box's inset, the widest item as measured, the glyph column
//  when there are glyphs, the same inset again as the gap before the arrow,
//  and the arrow with its margin. A measure that fails counts as nothing,
//  which leaves the box no wider than its chrome.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiComboBox::GetFitWidthPx (IDxuiTextRenderer & text) const
{
    HRESULT             hr      = S_OK;
    float               fontPx  = m_scaler.ToPxf (s_kFontDip);
    float               widest  = 0.0f;
    float               width   = 0.0f;
    float               height  = 0.0f;
    float               inset   = (float) m_scaler.ToPx (kTextInsetDip);
    float               arrow   = (float) (m_scaler.ToPx (s_kChevronWidthDip) + m_scaler.ToPx (s_kChevronRightDip));
    std::vector<float>  columns;



    for (const std::wstring & item : m_items)
    {
        hr = text.MeasureString (item.c_str(), fontPx, s_kFontFamily, width, height);

        if (SUCCEEDED (hr))
        {
            widest = (std::max) (widest, width);
        }
    }

    widest = (std::max) (widest, GetColumnStarts (text, fontPx, columns));

    return inset + GetGlyphIndent (fontPx) + widest + inset + arrow;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPopupWidthPx
//
//  Rows with commentary wrap to the box's width, so a list with any is the
//  box's width. Section headings don't wrap, so a list with only those is
//  widened to its longest item like a plain one.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiComboBox::GetPopupWidthPx() const
{
    int   boxPx         = m_boundsDip.right - m_boundsDip.left;
    bool  hasCommentary = std::any_of (m_descriptions.begin(), m_descriptions.end(), [] (const std::wstring & text) { return !text.empty(); });



    if (hasCommentary || m_fitWidthPx < 0.0f)
    {
        return boxPx;
    }

    return (std::max) (boxPx, (int) std::ceil (m_fitWidthPx));
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetColumnStarts
//
//  Where each tab-separated part starts, from the widest of that part in any
//  item, and the width of the widest whole item laid out that way. A list
//  with no tabs has one column at 0.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiComboBox::GetColumnStarts (IDxuiTextRenderer & text, float fontPx, std::vector<float> & outStarts) const
{
    std::vector<float>  widest;
    float               gap    = fontPx;
    float               total  = 0.0f;



    for (const std::wstring & item : m_items)
    {
        size_t  column = 0;

        for (size_t start = 0, tab = 0; start <= item.size(); start = tab + 1, column++)
        {
            float         width  = 0.0f;
            float         height = 0.0f;
            HRESULT       hr     = S_OK;
            std::wstring  part;

            tab  = item.find (L'\t', start);
            tab  = (tab == std::wstring::npos) ? item.size() : tab;
            part = item.substr (start, tab - start);

            hr = text.MeasureString (part.c_str(), fontPx, s_kFontFamily, width, height);
            IGNORE_RETURN_VALUE (hr, S_OK);

            if (widest.size() <= column)
            {
                widest.push_back (0.0f);
            }

            widest[column] = (std::max) (widest[column], width);
        }
    }

    outStarts.assign (1, 0.0f);

    for (size_t column = 0; column < widest.size(); column++)
    {
        total += widest[column] + ((column + 1 < widest.size()) ? gap : 0.0f);

        if (column + 1 < widest.size())
        {
            outStarts.push_back (total);
        }
    }

    return total;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrawItemText
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::DrawItemText (IDxuiTextRenderer & text, const std::wstring & item, float x, float top, float width, float height, uint32_t color, float fontPx) const
{
    std::vector<float>  starts;
    size_t              column = 0;
    HRESULT             hr     = S_OK;



    if (item.find (L'\t') == std::wstring::npos)
    {
        hr = text.DrawString (item.c_str(), x, top, width, height, color, fontPx, s_kFontFamily,
                              DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);
        return;
    }

    GetColumnStarts (text, fontPx, starts);

    for (size_t start = 0, tab = 0; start <= item.size() && column < starts.size(); start = tab + 1, column++)
    {
        std::wstring  part;

        tab  = item.find (L'\t', start);
        tab  = (tab == std::wstring::npos) ? item.size() : tab;
        part = item.substr (start, tab - start);

        if (starts[column] < width)
        {
            hr = text.DrawString (part.c_str(), x + starts[column], top, width - starts[column], height, color, fontPx, s_kFontFamily,
                                  DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
            IGNORE_RETURN_VALUE (hr, S_OK);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetItemGlyphs
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::SetItemGlyphs (const std::vector<std::wstring> & glyphs)
{
    m_glyphs = glyphs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetGlyphIndent
//
//  How far the text moves right for the glyph column. Every row of a list
//  with any glyph gets the column, glyph or not, so the names stay aligned.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiComboBox::GetGlyphIndent (float fontPx) const
{
    bool  hasGlyph = std::any_of (m_glyphs.begin(), m_glyphs.end(), [] (const std::wstring & glyph) { return !glyph.empty(); });



    return hasGlyph ? fontPx * s_kGlyphColumn : 0.0f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintItemGlyph
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::PaintItemGlyph (IDxuiTextRenderer & text, int index, float x, float top, float height, uint32_t color, float fontPx) const
{
    HRESULT  hr = S_OK;



    if (index < 0 || index >= (int) m_glyphs.size() || m_glyphs[(size_t) index].empty())
    {
        return;
    }

    hr = text.DrawString (m_glyphs[(size_t) index].c_str(),
                          x,
                          top,
                          GetGlyphIndent (fontPx),
                          height,
                          color,
                          fontPx,
                          s_kGlyphFamily,
                          DxuiTextHAlign::Left,
                          DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintMenu
//
//  Paints the popup list when the dropdown is open. Pages that host
//  several dropdowns should call this AFTER painting every other
//  widget so the open menu draws on top of them.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::PaintMenu (IDxuiPainter & painter, IDxuiTextRenderer & text) const
{
    HRESULT         hr      = S_OK;
    int             i       = 0;
    float           fontDip = m_scaler.ToPxf (s_kFontDip);
    ResolvedColors  c       = ResolveColors();



    (void) painter;

    if (!m_open || m_activePopup != nullptr)
    {
        return;
    }

    for (i = m_scrollTop; i < m_scrollTop + GetVisibleRowCount(); i++)
    {
        RowSpan   span  = GetRowSpan (i);
        RECT      row   = { m_boundsDip.left, m_boundsDip.bottom + span.top, m_boundsDip.right, m_boundsDip.bottom + span.top + span.height };
        uint32_t  color = (i == m_highlight && IsItemChoosable (i)) ? c.menuHover : c.menu;

        // D2D fill (not D3D painter) so the menu background composites
        // in submission order with prior text and hides sibling text
        // underneath the open menu.
        hr = text.FillRect ((float) row.left,
                            (float) row.top,
                            (float) (row.right - row.left),
                            (float) (row.bottom - row.top),
                            color);
        IGNORE_RETURN_VALUE (hr, S_OK);

        PaintRow (text, i, row, fontDip, c);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintRow
//
//  A row's content in `row`, in the space the caller paints in: a heading's
//  rule and label, or an item's glyph and text, with its commentary under
//  the item line when it has some.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::PaintRow (IDxuiTextRenderer & text, int index, const RECT & row, float fontPx, const ResolvedColors & c) const
{
    HRESULT   hr            = S_OK;
    float     inset         = (float) m_scaler.ToPx (kTextInsetDip);
    float     indent        = GetGlyphIndent (fontPx);
    float     left          = (float) row.left + inset;
    float     width         = (float) (row.right - row.left) - inset;
    float     height        = (float) (row.bottom - row.top);
    bool      enabled       = IsItemEnabled (index);
    uint32_t  ink           = enabled ? c.text : c.textDisabled;
    bool      hasCommentary = index < (int) m_descriptions.size() && !m_descriptions[(size_t) index].empty();
    float     titleH        = hasCommentary ? (float) m_scaler.ToPx (s_kTitleBandDip) : height;
    float     ruleY         = (float) row.top + (float) m_scaler.ToPx (s_kRuleTopDip);



    if (IsItemHeading (index))
    {
        hr = text.FillRect (left, ruleY, width - inset, std::max (1.0f, m_scaler.ToPxf (1.0f)), c.separator);
        IGNORE_RETURN_VALUE (hr, S_OK);

        hr = text.DrawString (m_items[(size_t) index].c_str(), left, ruleY, width - inset, (float) row.bottom - ruleY, c.heading,
                              fontPx * s_kHeadingScale, s_kFontFamily, DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::SemiBold, false);
        IGNORE_RETURN_VALUE (hr, S_OK);
        return;
    }

    PaintItemGlyph (text, index, left, (float) row.top, titleH, ink, fontPx);
    DrawItemText (text, m_items[(size_t) index], left + indent, (float) row.top, width - indent, titleH, ink, fontPx);

    if (hasCommentary)
    {
        hr = text.DrawString (m_descriptions[(size_t) index].c_str(), left + indent, (float) row.top + titleH, width - indent - inset, height - titleH,
                              enabled ? c.textMuted : c.textDisabled, m_scaler.ToPxf (s_kDescFontDip), s_kFontFamily,
                              DxuiTextHAlign::Left, DxuiTextVAlign::Top, DxuiFontWeight::Normal, true);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RenderPopupMenu
//
//  Renders the option list into the popup's own back buffer, in
//  popup-local PHYSICAL pixels (origin 0,0 = popup top-left). Mirrors
//  PaintMenu but DPI-scales coordinates itself (the popup's text
//  renderer is bound at 96 DPI, so its logical units are pixels).
//  Backgrounds use the D2D text path (not the D3D painter) so rows
//  composite in submission order with the per-row label.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::RenderPopupMenu (IDxuiPainter & painter, IDxuiTextRenderer & text) const
{
    constexpr float  kHoverInsetXDip = 4.0f;
    constexpr float  kHoverInsetYDip = 2.0f;
    int              i               = 0;
    int              width           = GetPopupWidthPx();
    float            fontPx          = m_scaler.ToPxf (s_kFontDip);
    float            insetX          = m_scaler.ToPxf (kHoverInsetXDip);
    float            insetY          = m_scaler.ToPxf (kHoverInsetYDip);
    ResolvedColors   c               = ResolveColors();



    // The card is rounded at the overlay radius, as the popup host draws it.
    // Rows used to be filled square edge to edge, which painted the first
    // and last rows' corners back over the host's rounded card. The fill
    // goes through the painter, which the host renders beneath the text.
    painter.FillRoundedRect (0.0f,
                             0.0f,
                             (float) width,
                             (float) GetMenuHeightPx(),
                             m_scaler.ToPxf (DxuiTheme::kOverlayCornerRadiusDip),
                             c.menu);

    // A list longer than it shows says so with a thumb down its right edge,
    // sized and placed by how much of the list is in view.
    if ((int) m_items.size() > GetVisibleRowCount())
    {
        float  trackH = (float) GetMenuHeightPx();
        float  thumbW = m_scaler.ToPxf (3.0f);
        float  thumbH = std::max (thumbW * 4.0f, trackH * GetVisibleRowCount() / (float) m_items.size());
        float  thumbY = (trackH - thumbH) * m_scrollTop / (float) (m_items.size() - GetVisibleRowCount());

        painter.FillRoundedRect ((float) width - thumbW * 2.0f, thumbY, thumbW, thumbH, thumbW * 0.5f, c.edge);
    }

    for (i = m_scrollTop; i < m_scrollTop + GetVisibleRowCount(); i++)
    {
        RowSpan  span = GetRowSpan (i);
        RECT     row  = { 0, span.top, width, span.top + span.height };

        // The highlight is the same inset rounded card a menu row's hover
        // draws, not a full-bleed band. A disabled item or heading isn't highlighted.
        if (i == m_highlight && IsItemChoosable (i))
        {
            painter.FillRoundedRect ((float) row.left + insetX,
                                     (float) row.top  + insetY,
                                     (float) (row.right  - row.left) - insetX - insetX,
                                     (float) (row.bottom - row.top)  - insetY - insetY,
                                     m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip),
                                     c.menuHover);
        }

        PaintRow (text, i, row, fontPx, c);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiComboBox::Layout  (IDxuiControl override)
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsDip);
    m_scaler     = scaler;
    m_fitWidthPx = -1.0f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiComboBox::Paint  (IDxuiControl override)
//
////////////////////////////////////////////////////////////////////////////////

void DxuiComboBox::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    SetTheme (&theme);
    static_cast<const DxuiComboBox *> (this)->Paint (painter, text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiComboBox::OnMouse
//
//  The IDxuiControl entry point: unpacks the event and forwards to the
//  per-gesture handlers, which take plain coordinates and are testable without
//  framework events.
//
//  A move only updates hover and is reported unhandled, so the pointer
//  crossing the box does not consume moves other widgets want.
//
//  Note that a HOSTED popup never reaches this function at all -- it lives in
//  its own HWND and delivers its moves and clicks through the callbacks
//  installed in Open. This path serves the box, plus the in-window fallback
//  menu.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiComboBox::OnMouse (const DxuiMouseEvent & ev)
{
    bool  handled = false;



    switch (ev.kind)
    {
    case DxuiMouseEventKind::Move:
        SetMouseHover (ev.positionDip.x, ev.positionDip.y);
        break;
    case DxuiMouseEventKind::Down:
        if (ev.button == DxuiMouseButton::Left)
        {
            handled = OnLButtonDown (ev.positionDip.x, ev.positionDip.y);
        }

        break;
    case DxuiMouseEventKind::Up:
        if (ev.button == DxuiMouseButton::Left)
        {
            handled = OnLButtonUp (ev.positionDip.x, ev.positionDip.y);
        }

        break;
    default:
        break;
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiComboBox::OnKey  (IDxuiControl override)
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiComboBox::OnKey (const DxuiKeyEvent & ev)
{
    bool  handled = false;



    if (ev.kind == DxuiKeyEventKind::Down && ev.alt && ev.vk == VK_DOWN && !m_open && m_focused && m_enabled && !m_items.empty())
    {
        Open();
        handled = true;
    }
    else if (ev.kind == DxuiKeyEventKind::Down)
    {
        handled = HandleKey (ev.vk);
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiComboBox::GetAccessibleName  (IDxuiControl override)
//
//  Returns the label of the selected item (or empty if no selection).
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiComboBox::GetAccessibleName() const
{
    std::wstring  name;
    bool          hasSelection = m_selected >= 0 && m_selected < (int) m_items.size();



    if (hasSelection)
    {
        name = m_items[(size_t) m_selected];
        std::replace (name.begin(), name.end(), L'\t', L' ');
    }

    return name;
}

