#include "Pch.h"

#include "DxuiStripFlyout.h"
#include "Core/DxuiIconImage.h"
#include "Theme/DxuiTheme.h"
#include "Window/DxuiHwndSource.h"
#include "Window/DxuiPopupHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::~DxuiStripFlyout
//
//  Only the popup is released. The source can be destroyed before the strip.
//
////////////////////////////////////////////////////////////////////////////////

DxuiStripFlyout::~DxuiStripFlyout()
{
    m_source = nullptr;

    Close();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::SetPopupHost
//
//  A flyout open on the old host closes.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripFlyout::SetPopupHost (DxuiHwndSource * host)
{
    if (host != m_popupHost)
    {
        Close();
    }

    m_popupHost = host;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::Track
//
//  Resting on the same mark goes on counting toward the open; a move to
//  another mark starts counting again, and closes a flyout open for the
//  last one. A move off every mark closes it, unless the pointer went into
//  it or it was opened from the keyboard.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripFlyout::Track (
    IDxuiImageStripSource  * source,
    bool                     isOverMark,
    uint64_t                 markId,
    const RECT             & anchorScreen,
    int64_t                  nowMs)
{
    bool  isSameMark = isOverMark && m_isOverMark && markId == m_markId;



    m_source = source;

    if (isSameMark)
    {
        return;
    }

    if (!isOverMark && m_isOpen && (m_isByKeyboard || IsPointerOn()))
    {
        return;
    }

    Close();

    m_isOverMark = isOverMark;
    m_markId     = markId;
    m_anchor     = anchorScreen;
    m_restSince  = nowMs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::OpenByKeyboard
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripFlyout::OpenByKeyboard (
    IDxuiImageStripSource  * source,
    uint64_t                 markId,
    const RECT             & anchorScreen)
{
    Close();

    m_source       = source;
    m_markId       = markId;
    m_anchor       = anchorScreen;
    m_isByKeyboard = true;

    if (m_source != nullptr)
    {
        Open();
    }

    if (!m_isOpen)
    {
        m_isByKeyboard = false;
        return;
    }

    m_wasHostActive = IsHostActive();

    SetHovered (0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::OnKey
//
//  Up and Down wrap at the ends, as in a menu. Left and Right are taken and
//  do nothing, so they don't move the strip's point under the open rows.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiStripFlyout::OnKey (WPARAM vk)
{
    int  count = (int) m_rows.size();



    if (!m_isOpen || count == 0)
    {
        return false;
    }

    switch (vk)
    {
    case VK_DOWN:
        SetHovered ((m_hoveredRow + 1) % count);
        return true;

    case VK_UP:
        SetHovered ((m_hoveredRow > 0) ? m_hoveredRow - 1 : count - 1);
        return true;

    case VK_HOME:
        SetHovered (0);
        return true;

    case VK_END:
        SetHovered (count - 1);
        return true;

    case VK_RETURN:
    case VK_SPACE:
        ChooseRow (m_hoveredRow);
        return true;

    case VK_ESCAPE:
        Close();
        return true;

    case VK_LEFT:
    case VK_RIGHT:
        return true;

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::IsHostActive
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiStripFlyout::IsHostActive() const
{
    HWND  hwnd = (m_popupHost != nullptr) ? m_popupHost->GetHwnd() : nullptr;



    return hwnd != nullptr && GetActiveWindow() == GetAncestor (hwnd, GA_ROOT);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::Sync
//
//  A flyout opened from the keyboard is above every window, so it closes once
//  its window stops being the active one.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripFlyout::Sync (int64_t nowMs)
{
    std::vector<DxuiStripForkRow>  rows;
    bool                           isChanged = false;
    bool                           isActive  = false;
    uint64_t                       hoveredId = 0;



    if (m_source == nullptr)
    {
        return;
    }

    if (!m_isOpen && m_isOverMark && nowMs - m_restSince >= kOpenDelayMs)
    {
        Open();
        return;
    }

    if (!m_isOpen)
    {
        return;
    }

    isActive = m_isByKeyboard && IsHostActive();

    if (m_isByKeyboard && m_wasHostActive && !isActive)
    {
        Close();
        return;
    }

    m_wasHostActive = isActive;

    m_source->GetForkRows (m_markId, rows);

    isChanged = rows.size() != m_rows.size();

    for (size_t i = 0; i < rows.size() && !isChanged; i++)
    {
        isChanged = rows[i].id != m_rows[i].id || rows[i].picture != m_rows[i].picture;
    }

    if (!isChanged)
    {
        return;
    }

    hoveredId = (m_hoveredRow >= 0) ? m_rows[(size_t) m_hoveredRow].id : 0;

    m_rows.swap (rows);

    if (m_rows.empty())
    {
        Close();
        return;
    }

    FollowRow (hoveredId);

    if (m_popup != nullptr)
    {
        m_popup->MarkDirty();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::FollowRow
//
//  Rows that changed under the pointer go to the source as a hover again: the
//  same height can be another branch's row now, or past the last one. A
//  highlight moved by keys stays on its branch, or goes to a row left when
//  that branch is gone.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripFlyout::FollowRow (uint64_t hoveredId)
{
    int  count = (int) m_rows.size();
    int  row   = m_hoveredRow;



    if (row < 0)
    {
        return;
    }

    for (int i = 0; m_isByKeyboard && i < count; i++)
    {
        if (m_rows[(size_t) i].id == hoveredId)
        {
            m_hoveredRow = i;
            return;
        }
    }

    if (row >= count)
    {
        row = m_isByKeyboard ? count - 1 : -1;
    }

    if (row < 0 || m_rows[(size_t) row].id != hoveredId)
    {
        SetHovered (row);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::Open
//
//  The rows are taken from the source; with none, nothing opens. Without a
//  popup host, as in tests, the flyout is open with no window.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripFlyout::Open()
{
    DxuiPopupHost::ShowParams  params;
    HRESULT                    hr = S_OK;



    m_source->GetForkRows (m_markId, m_rows);

    if (m_rows.empty())
    {
        m_isOverMark = false;
        return;
    }

    m_isOpen     = true;
    m_hoveredRow = -1;

    if (m_popupHost == nullptr)
    {
        return;
    }

    m_popup = m_popupHost->AcquirePopup();

    if (m_popup == nullptr)
    {
        return;
    }

    params.ownerHwnd        = m_popupHost->GetHwnd();
    params.anchorRectScreen = m_anchor;
    params.placement        = DxuiPopupPlacement::Above;
    params.flipIfOffscreen  = true;
    params.dismiss          = m_isByKeyboard ? DxuiPopupDismiss::Manual : DxuiPopupDismiss::OnPointerLeave;
    params.input            = DxuiPopupInput::Interactive;
    params.shadow           = true;
    params.grabsCapture     = false;
    params.sizeDip          = GetSizeDip();
    params.renderContent    = [this] (IDxuiPainter & painter, IDxuiTextRenderer & text) { Render (painter, text); };
    params.onMoveInside     = [this] (POINT localPx) { HoverAt (localPx); };
    params.onClickInside    = [this] (POINT localPx) { ClickAt (localPx); };
    params.onClosed         = [this] () { Close(); };

    hr = m_popup->Show (std::move (params));

    if (FAILED (hr))
    {
        Close();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::Close
//
//  The flyout is closed before either call out of it: the popup's release
//  calls Close again through its close callback, and so can the source from
//  the hover of row 0, for none, that ends its hover.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripFlyout::Close()
{
    DxuiPopupHost          * popup   = m_popup;
    IDxuiImageStripSource  * hovered = (m_isOpen && m_hoveredRow >= 0) ? m_source : nullptr;



    m_popup        = nullptr;
    m_isOpen       = false;
    m_isOverMark   = false;
    m_isByKeyboard = false;
    m_hoveredRow   = -1;

    m_rows.clear();

    if (popup != nullptr && m_popupHost != nullptr)
    {
        m_popupHost->ReleasePopup (popup);
    }

    if (hovered != nullptr)
    {
        hovered->OnForkRowHovered (0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::Detach
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripFlyout::Detach()
{
    Close();

    m_source = nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::HoverAt
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripFlyout::HoverAt (POINT localPx)
{
    int  row = HitTestRow (localPx.y, GetRowPx(), (int) m_rows.size());



    if (row != m_hoveredRow)
    {
        SetHovered (row);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::SetHovered
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripFlyout::SetHovered (int row)
{
    if (m_source == nullptr)
    {
        return;
    }

    m_hoveredRow = row;

    m_source->OnForkRowHovered ((row >= 0) ? m_rows[(size_t) row].id : 0);

    if (m_popup != nullptr)
    {
        m_popup->MarkDirty();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::ClickAt
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripFlyout::ClickAt (POINT localPx)
{
    ChooseRow (HitTestRow (localPx.y, GetRowPx(), (int) m_rows.size()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::ChooseRow
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripFlyout::ChooseRow (int row)
{
    uint64_t                  id     = 0;
    IDxuiImageStripSource   * source = m_source;



    if (row < 0 || source == nullptr)
    {
        return;
    }

    id = m_rows[(size_t) row].id;

    Close();

    source->OnForkRowClicked (id);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::IsPointerOn
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiStripFlyout::IsPointerOn() const
{
    POINT  cursor = {};



    if (m_popup == nullptr || !GetCursorPos (&cursor))
    {
        return false;
    }

    return PtInRect (&m_popup->GetPlacedRectScreenPx(), cursor) != FALSE;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::TryGetPlacedRect
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiStripFlyout::TryGetPlacedRect (RECT & outScreenPx) const
{
    if (!m_isOpen || m_popup == nullptr || !m_popup->IsOpen())
    {
        return false;
    }

    outScreenPx = m_popup->GetPlacedRectScreenPx();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::HitTestRow
//
////////////////////////////////////////////////////////////////////////////////

int DxuiStripFlyout::HitTestRow (
    int  localY,
    int  rowPx,
    int  count)
{
    int  row = (rowPx > 0 && localY >= 0) ? localY / rowPx : -1;



    return (row >= 0 && row < count) ? row : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::GetRowPx
//
//  A row is its picture with padding above and below, in the popup's
//  pixels.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiStripFlyout::GetRowPx() const
{
    float  rowDip = kPictureDip + 2.0f * kPadDip;



    if (m_popupHost == nullptr)
    {
        return (int) rowDip;
    }

    return m_popupHost->GetScaler().ToPx ((int) rowDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::GetSizeDip
//
////////////////////////////////////////////////////////////////////////////////

SIZE DxuiStripFlyout::GetSizeDip() const
{
    float  pictureWide = kPictureDip * m_aspect;
    float  wide        = kPadDip * 3.0f + pictureWide + kTextDip;
    float  tall        = (kPictureDip + 2.0f * kPadDip) * (float) m_rows.size();



    return SIZE { (LONG) std::lround (wide), (LONG) std::lround (tall) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiStripFlyout::Render
//
//  Popup-local pixels: each row its picture at the left, or a dark panel
//  until it is drawn, and its two lines beside it; the hovered row lit.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiStripFlyout::Render (
    IDxuiPainter       & painter,
    IDxuiTextRenderer  & text)
{
    constexpr uint32_t  kInkArgb   = 0xFFF0F0F0u;
    constexpr uint32_t  kDimArgb   = 0xFFB0B0B0u;
    constexpr uint32_t  kHoverArgb = 0x30303030u;   // translucent white, premultiplied
    constexpr uint32_t  kEmptyArgb = 0xFF101010u;



    const DxuiDpiScaler  & scaler  = m_popupHost->GetScaler();
    float                  pad     = scaler.ToPxf (kPadDip);
    float                  tall    = scaler.ToPxf (kPictureDip);
    float                  wide    = tall * m_aspect;
    float                  textX   = pad * 2.0f + wide;
    float                  textW   = scaler.ToPxf (kTextDip);
    float                  font    = scaler.ToPxf (kFontDip);
    float                  rowPx   = (float) GetRowPx();
    float                  top     = 0.0f;
    HRESULT                hr      = S_OK;



    UNREFERENCED_PARAMETER (painter);

    for (size_t i = 0; i < m_rows.size(); i++)
    {
        const DxuiStripForkRow  & row = m_rows[i];



        top = rowPx * (float) i;

        if ((int) i == m_hoveredRow)
        {
            hr = text.DrawIconBitmap (&kHoverArgb, 1, 1, 0.0f, top, textX + textW + pad, rowPx);
            IGNORE_RETURN_VALUE (hr, S_OK);
        }

        if (row.picture != nullptr && row.picture->width > 0)
        {
            hr = text.DrawFramebuffer (row.picture->bgraPremul.data(), row.picture->width, row.picture->height, pad, top + pad, wide, tall);
        }
        else
        {
            hr = text.DrawIconBitmap (&kEmptyArgb, 1, 1, pad, top + pad, wide, tall);
        }

        IGNORE_RETURN_VALUE (hr, S_OK);

        hr = text.DrawString (row.ranFor.c_str(), textX, top + pad, textW, tall / 2.0f, kInkArgb, font, DxuiTheme::kBodyFace,
                              DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);

        hr = text.DrawString (row.leftAt.c_str(), textX, top + pad + tall / 2.0f, textW, tall / 2.0f, kDimArgb, font, DxuiTheme::kBodyFace,
                              DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}
