#include "Pch.h"

#include "CassoExplorer/Window/Managers/ExplorerScreenPopup.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/InspectorWindowSet.h"
#include "CassoExplorer/Model/FolderOptions.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IExplorerWindow.h"
#include "CassoExplorer/Window/Managers/ExplorerCassoTarget.h"
#include "CassoExplorer/Window/Managers/ExplorerInput.h"
#include "CassoExplorer/Window/Managers/ExplorerPreviewManager.h"
#include "CassoExplorer/Window/Managers/ExplorerThumbnails.h"
#include "CassoExplorer/Window/Panes/ExplorerListPane.h"
#include "Ui/Chrome/ChromeMetrics.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::ExplorerScreenPopup
//
////////////////////////////////////////////////////////////////////////////////

ExplorerScreenPopup::ExplorerScreenPopup (ExplorerContext & context)
    : m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::~ExplorerScreenPopup
//
////////////////////////////////////////////////////////////////////////////////

ExplorerScreenPopup::~ExplorerScreenPopup()
{
    Close();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::TryOpen
//
//  Opens for one selected disk image, with or without a thumbnail. The popup
//  doesn't take the focus, so key messages go to the window while it is open.
//
//  Opened by a click on the picture in the preview, at a point in the window,
//  it is placed by that point on the monitor the point is on. Otherwise it is
//  centered on the window.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerScreenPopup::TryOpen (std::optional<POINT> clickPx)
{
    HRESULT                    hr       = S_OK;
    HRESULT                    hrShow   = S_OK;
    DxuiPopupHost::ShowParams  params;
    DxuiPopupHost            * popup    = nullptr;
    RECT                       thumb    = GetThumbRect();
    RECT                       area     = {};
    RECT                       card     = {};
    HWND                       hwnd     = m_context.window.GetHwnd();
    POINT                      point    = clickPx.value_or (POINT {});
    bool                       isAt     = clickPx.has_value() && !IsRectEmpty (&thumb);
    int                        dpi      = (int) m_context.scaler.GetDpi();
    bool                       isImage  = false;
    bool                       isOpened = false;



    Close();

    isImage = m_context.browser.GetSelection().AreSelectedRowsImages() && ReadSelection();
    CBR (isImage);

    m_host = m_context.window.GetPopupHost();
    CBR (m_host != nullptr);

    popup = m_host->AcquirePopup();
    CPRA (popup);

    m_popup = popup;

    if (isAt && hwnd != nullptr)
    {
        ClientToScreen (hwnd, &point);
    }

    m_over = isAt ? RECT { point.x, point.y, point.x + 1, point.y + 1 } : GetWindowArea();
    area   = GetPlaceArea (m_over);
    m_zoom = ClampZoom (1.0, GetFullSizePx(), GetRoomPx (area));
    m_card = MeasureCard();
    card   = isAt ? PlaceAtPoint (point, thumb, m_card, area) : CenterOver (m_over, area, m_card.size);
    m_over = isAt ? card : m_over;

    if (m_picture != nullptr && !IsRectEmpty (&thumb))
    {
        params.growMs           = DxuiSystemSettings::Instance().AreAnimationsEnabled() ? kGrowMs : 0;
        params.growFromScreenPx = thumb;
        params.growPartPx       = m_card.picture;
    }

    params.ownerHwnd        = hwnd;
    params.anchorRectScreen = { card.left, card.top, card.right, card.top };
    params.placement        = DxuiPopupPlacement::Below;
    params.flipIfOffscreen  = false;
    params.dismiss          = DxuiPopupDismiss::OnClickOutside;
    params.isDraggable      = true;
    params.sizeDip          = { MulDiv (m_card.size.cx, (int) DxuiDpiScaler::kBaseDpi, dpi), MulDiv (m_card.size.cy, (int) DxuiDpiScaler::kBaseDpi, dpi) };
    params.backgroundArgb   = m_context.theme->TooltipBackground() | 0xFF000000u;
    params.renderContent    = [this] (IDxuiPainter & painter, IDxuiTextRenderer & text) { Paint (painter, text); };
    params.onWheel          = [this] (int wheelDelta) { HandleWheel (wheelDelta); };

    //  A press outside, or another program coming to the front, closes the
    //  popup from its host.
    params.onClosed = [this, popup] ()
    {
        if (m_popup == popup)
        {
            Close();
        }
    };

    hrShow = popup->Show (std::move (params));

    if (FAILED (hrShow))
    {
        Close();
    }

    CHR (hrShow);

    m_placed = popup->GetPlacedRectScreenPx();
    isOpened = true;

Error:
    return isOpened;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::Close
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerScreenPopup::Close()
{
    DxuiPopupHost  * popup = m_popup;



    //  Cleared first, so the popup's onClosed, which calls this, does nothing.
    m_popup = nullptr;

    if (popup != nullptr)
    {
        m_host->ReleasePopup (popup);
    }

    m_picture.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::Refresh
//
//  Draws the item selected now, or its thumbnail once it is made. Anything but
//  one selected item closes the popup.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerScreenPopup::Refresh()
{
    HRESULT  hr    = S_OK;
    bool     isOne = false;



    BAIL_OUT_IF (m_popup == nullptr, S_OK);

    isOne = ReadSelection();

    if (isOne)
    {
        hr = Place();
    }

    if (!isOne || FAILED (hr))
    {
        Close();
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::Place
//
//  Sizes the open popup for its picture and zoom, about the center of the window
//  or of the place it was dragged to.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ExplorerScreenPopup::Place()
{
    HRESULT  hr      = S_OK;
    RECT     current = m_popup->GetPlacedRectScreenPx();
    RECT     area    = {};
    RECT     card    = {};
    int      dpi     = (int) m_context.scaler.GetDpi();



    if (current.left != m_placed.left || current.top != m_placed.top)
    {
        m_over = current;
    }

    area   = GetPlaceArea (m_over);
    m_zoom = ClampZoom (m_zoom, GetFullSizePx(), GetRoomPx (area));
    m_card = MeasureCard();
    card   = CenterOver (m_over, area, m_card.size);

    hr = m_popup->Update (RECT { card.left, card.top, card.right, card.top },
                          SIZE { MulDiv (m_card.size.cx, (int) DxuiDpiScaler::kBaseDpi, dpi), MulDiv (m_card.size.cy, (int) DxuiDpiScaler::kBaseDpi, dpi) });
    CHR (hr);

    m_placed = m_popup->GetPlacedRectScreenPx();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::SetZoom
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerScreenPopup::SetZoom (double zoom)
{
    HRESULT  hr    = S_OK;
    double   prior = m_zoom;



    BAIL_OUT_IF (m_popup == nullptr, S_OK);

    m_zoom = zoom;
    hr     = Place();

    if (FAILED (hr))
    {
        m_zoom = prior;
        Close();
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::ZoomBy
//
//  Zooms by wheel notches, in when positive. A touchpad's swipe is many small
//  parts of a notch, so it zooms smoothly.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerScreenPopup::ZoomBy (float notches)
{
    SetZoom (m_zoom * std::pow (kZoomStep, (double) notches));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::HandleWheel
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerScreenPopup::HandleWheel (int wheelDelta)
{
    HWND  hwnd  = (m_popup != nullptr) ? m_popup->GetHwnd() : nullptr;
    int   total = wheelDelta;
    MSG   waiting;



    //  Turns already waiting are taken with this one, so a fast swipe draws
    //  the popup once where it ends rather than once for each turn.
    while (hwnd != nullptr && PeekMessageW (&waiting, hwnd, WM_MOUSEWHEEL, WM_MOUSEWHEEL, PM_REMOVE))
    {
        total += GET_WHEEL_DELTA_WPARAM (waiting.wParam);
    }

    ZoomBy ((float) total / WHEEL_DELTA);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::HandleKey
//
//  Space opens the popup from the list, and from the preview while a picture
//  of the screen is there. While it is open, any key but the zoom keys closes
//  it. Space and Esc do only that, and any other key also does what it does with
//  the popup closed.
//
//  A Space is followed by its character, which the list would search for, so
//  the character of a Space used here is dropped.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerScreenPopup::HandleKey (const DxuiKeyEvent & ev)
{
    bool  isPlain = !ev.ctrl && !ev.alt && !ev.shift;
    bool  isSpace = ev.vk == VK_SPACE && isPlain;
    bool  isTaken = false;



    if (ev.kind == DxuiKeyEventKind::Char)
    {
        isTaken      = m_dropsSpace && ev.vk == L' ';
        m_dropsSpace = m_dropsSpace && isTaken;

        return isTaken;
    }

    if (ev.kind != DxuiKeyEventKind::Down)
    {
        return false;
    }

    //  Only the first press of a repeating Space counts.
    if (isSpace && ev.repeat && m_dropsSpace)
    {
        return true;
    }

    m_dropsSpace = false;

    if (IsOpen())
    {
        if (HandleZoomKey (ev))
        {
            return true;
        }

        isTaken = isSpace || (ev.vk == VK_ESCAPE && isPlain);

        if (!IsModifierKey (ev.vk))
        {
            Close();
        }
    }
    else if (isSpace && CanOpen())
    {
        isTaken = TryOpen();
    }

    m_dropsSpace = isTaken && isSpace;

    return isTaken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::HandleZoomKey
//
//  The preview's zoom keys, for the popup: Ctrl with +, - or 0.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerScreenPopup::HandleZoomKey (const DxuiKeyEvent & ev)
{
    if (!ev.ctrl || ev.alt)
    {
        return false;
    }

    switch (ev.vk)
    {
        case VK_OEM_PLUS:
        case VK_ADD:
            ZoomBy (1.0f);
            return true;

        case VK_OEM_MINUS:
        case VK_SUBTRACT:
            ZoomBy (-1.0f);
            return true;

        case '0':
        case VK_NUMPAD0:
            SetZoom (1.0);
            return true;

        default:
            return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::CanOpen
//
//  Whether a Space typed now is for the popup. In a list with item check boxes
//  it checks the item, and in a type-ahead search it is part of the name.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerScreenPopup::CanOpen() const
{
    ExplorerPane  focus = m_context.input.GetFocusPane();



    if (focus == ExplorerPane::Preview)
    {
        return m_context.preview.GetThumbnail().IsScreenShown();
    }

    return focus == ExplorerPane::List && !m_context.explorerOptions.checkBoxes && !m_context.listPane.GetListView()->IsTypingAhead();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::ReadSelection
//
//  The name, thumbnail and boot result of the one selected item. False with
//  none or several selected.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerScreenPopup::ReadSelection()
{
    const std::vector<int>         & selected = m_context.browser.GetSelectedRows();
    const std::vector<CatalogRow>  & rows     = m_context.browser.GetRows();
    std::wstring                     path;
    ExplorerThumbnails::Screen       screen;



    if (selected.size() != 1 || selected[0] < 0 || (size_t) selected[0] >= rows.size())
    {
        return false;
    }

    if (m_context.browser.GetSelection().AreSelectedRowsImages())
    {
        path = m_context.cassoTarget.GetSelectedImagePath();
    }

    if (InspectorWindowSet::CanInspect (path))
    {
        screen = ExplorerThumbnails::ReadScreen (m_context, path);
    }

    m_name    = rows[(size_t) selected[0]].name;
    m_picture = screen.picture;
    m_result  = screen.result;
    m_waiting = (screen.picture != nullptr) ? L"" : screen.isBooting ? ExplorerThumbnails::kpszBooting : L"No thumbnail";

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::GetWindowArea
//
//  The window on the screen, or the list's bounds with no window.
//
////////////////////////////////////////////////////////////////////////////////

RECT ExplorerScreenPopup::GetWindowArea() const
{
    HWND   hwnd    = m_context.window.GetHwnd();
    RECT   area    = m_context.listPane.GetBounds();
    POINT  topLeft = {};



    if (hwnd != nullptr && GetClientRect (hwnd, &area) && ClientToScreen (hwnd, &topLeft))
    {
        OffsetRect (&area, topLeft.x, topLeft.y);
    }

    return area;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::GetWorkArea
//
//  The work area of the monitor the rect is on.
//
////////////////////////////////////////////////////////////////////////////////

RECT ExplorerScreenPopup::GetWorkArea (HWND hwnd, const RECT & over)
{
    static constexpr RECT  kNoMonitor = { 0, 0, 1920, 1080 };
    MONITORINFO            info       = { sizeof (info) };
    HMONITOR               monitor    = (hwnd != nullptr) ? MonitorFromRect (&over, MONITOR_DEFAULTTONEAREST) : nullptr;



    return (monitor != nullptr && GetMonitorInfoW (monitor, &info)) ? info.rcWork : kNoMonitor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::GetFullSizePx
//
//  The picture at 100% of the display's scale. An Apple II screen's pixels are
//  taller than they are wide, so its picture is drawn at 4:3. A picture of any
//  other size, which the user set, is drawn at its proportions.
//
////////////////////////////////////////////////////////////////////////////////

SIZE ExplorerScreenPopup::GetFullSizePx (int width, int height, const DxuiDpiScaler & scaler)
{
    bool  isScreen = width <= 0 || height <= 0 || (width == ChromeMetrics::kFramebufferWidthPx && height == ChromeMetrics::kFramebufferHeightPx);



    return SIZE { scaler.ToPx (isScreen ? kScreenWideDip : width), scaler.ToPx (isScreen ? kScreenHighDip : height) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::GetFullSizePx
//
//  The picture's size at 100%, or an Apple II screen's with no picture.
//
////////////////////////////////////////////////////////////////////////////////

SIZE ExplorerScreenPopup::GetFullSizePx() const
{
    return GetFullSizePx (m_picture != nullptr ? m_picture->width : 0, m_picture != nullptr ? m_picture->height : 0, m_context.scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::ClampZoom
//
//  The zoom, from 100% to the largest that fits on the monitor. A picture that
//  doesn't fit at 100% is scaled down to fit.
//
////////////////////////////////////////////////////////////////////////////////

double ExplorerScreenPopup::ClampZoom (double zoom, SIZE fullPx, SIZE roomPx)
{
    double  fit  = (std::min) (roomPx.cx / (double) (std::max) (1L, fullPx.cx), roomPx.cy / (double) (std::max) (1L, fullPx.cy));
    double  most = (std::min) (fit, kMaxZoom);



    return std::clamp (zoom, (std::min) (kMinZoom, most), most);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::GetPlaceArea
//
//  Where the card can be on the monitor a rect is on.
//
////////////////////////////////////////////////////////////////////////////////

RECT ExplorerScreenPopup::GetPlaceArea (const RECT & over) const
{
    RECT  area = GetWorkArea (m_context.window.GetHwnd(), over);
    int   edge = m_context.scaler.ToPx (kEdgeDip);



    InflateRect (&area, -edge, -edge);

    return area;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::GetThumbRect
//
//  The picture in the preview, on the screen. Empty when it isn't there.
//
////////////////////////////////////////////////////////////////////////////////

RECT ExplorerScreenPopup::GetThumbRect() const
{
    HWND   hwnd    = m_context.window.GetHwnd();
    RECT   thumb   = {};
    POINT  topLeft = {};



    if (!m_context.preview.IsShown() || !m_context.preview.GetThumbnail().IsScreenShown())
    {
        return thumb;
    }

    thumb = m_context.preview.GetThumbnail().GetScreenRect();

    if (hwnd != nullptr && ClientToScreen (hwnd, &topLeft))
    {
        OffsetRect (&thumb, topLeft.x, topLeft.y);
    }

    return thumb;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::GetRoomPx
//
//  The most a picture can be in an area, with the card around it.
//
////////////////////////////////////////////////////////////////////////////////

SIZE ExplorerScreenPopup::GetRoomPx (const RECT & area) const
{
    const DxuiDpiScaler  & scaler = m_context.scaler;
    int                    pads   = 2 * scaler.ToPx (kPadDip);



    return SIZE { area.right - area.left - pads, area.bottom - area.top - pads - scaler.ToPx (kTextRoomDip) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::CenterOver
//
//  Centered over a rect, and moved the least that puts it in the area.
//
////////////////////////////////////////////////////////////////////////////////

RECT ExplorerScreenPopup::CenterOver (const RECT & over, const RECT & area, SIZE sizePx)
{
    LONG  left = (over.left + over.right  - sizePx.cx) / 2;
    LONG  top  = (over.top  + over.bottom - sizePx.cy) / 2;



    return ClampTo (RECT { left, top, left + sizePx.cx, top + sizePx.cy }, area);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::PlaceAtPoint
//
//  The card with the same point of its picture under the pointer as in the
//  thumbnail, moved the least that puts it in the area. All are on the screen.
//
////////////////////////////////////////////////////////////////////////////////

RECT ExplorerScreenPopup::PlaceAtPoint (POINT pointPx, const RECT & thumbPx, const CardLayout & card, const RECT & area)
{
    double  acrossX = (double) (pointPx.x - thumbPx.left) / (std::max) (1L, thumbPx.right  - thumbPx.left);
    double  acrossY = (double) (pointPx.y - thumbPx.top)  / (std::max) (1L, thumbPx.bottom - thumbPx.top);
    LONG    left    = pointPx.x - card.picture.left - std::lround (acrossX * (card.picture.right  - card.picture.left));
    LONG    top     = pointPx.y - card.picture.top  - std::lround (acrossY * (card.picture.bottom - card.picture.top));



    return ClampTo (RECT { left, top, left + card.size.cx, top + card.size.cy }, area);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::ClampTo
//
////////////////////////////////////////////////////////////////////////////////

RECT ExplorerScreenPopup::ClampTo (RECT rect, const RECT & area)
{
    LONG  left = (std::max) (area.left, (std::min) (rect.left, area.right  - (rect.right  - rect.left)));
    LONG  top  = (std::max) (area.top,  (std::min) (rect.top,  area.bottom - (rect.bottom - rect.top)));



    OffsetRect (&rect, left - rect.left, top - rect.top);

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::MeasureCard
//
//  The picture, the name under it, and a line for the boot result under that.
//  The line is there with no result too, so the card is one size as the
//  selection moves and as a thumbnail is made.
//
////////////////////////////////////////////////////////////////////////////////

ExplorerScreenPopup::CardLayout ExplorerScreenPopup::MeasureCard() const
{
    const DxuiDpiScaler  & scaler  = m_context.scaler;
    int                    pad     = scaler.ToPx (kPadDip);
    SIZE                   full    = GetFullSizePx();
    SIZE                   picture = { (std::max) (1L, std::lround (full.cx * m_zoom)), (std::max) (1L, std::lround (full.cy * m_zoom)) };
    int                    inner   = (std::max) ((int) picture.cx, scaler.ToPx (kMinWideDip));
    int                    left    = pad + (inner - picture.cx) / 2;
    int                    top     = pad + picture.cy + pad;
    CardLayout             card;



    card.picture = { left, pad, left + picture.cx, pad + picture.cy };
    card.name    = { pad, top, pad + inner, top + MeasureLinePx (m_name, inner) };
    card.result  = { pad, card.name.bottom, pad + inner, card.name.bottom + MeasureLinePx (m_result, inner) };
    card.size    = { inner + 2 * pad, card.result.bottom + pad };

    return card;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::MeasureLinePx
//
//  The height of a line of text, wrapped to the width where it is longer.
//
////////////////////////////////////////////////////////////////////////////////

int ExplorerScreenPopup::MeasureLinePx (const std::wstring & text, int widthPx) const
{
    HRESULT  hr    = S_OK;
    float    width = 0.0f;
    float    high  = 0.0f;



    hr = m_popup->MeasureTextWrapped (text.c_str(), m_context.scaler.ToPxf (kFontDip), DxuiTheme::GetUiFace(), (float) widthPx, width, high);
    IGNORE_RETURN_VALUE (hr, S_OK);

    return (int) std::ceil ((std::max) (high, m_context.scaler.ToPxf (kLineHeightDip)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::Paint
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerScreenPopup::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text) const
{
    HRESULT       hr      = S_OK;
    float         fontPx  = m_context.scaler.ToPxf (kFontDip);
    uint32_t      ink     = m_context.theme->TooltipForeground();
    const RECT  & picture = m_card.picture;
    const RECT  & name    = m_card.name;
    const RECT  & result  = m_card.result;



    UNREFERENCED_PARAMETER (painter);

    if (m_picture != nullptr)
    {
        hr = text.DrawIconBitmap (m_picture->bgraPremul.data(), m_picture->width, m_picture->height, (float) picture.left, (float) picture.top,
                                  (float) (picture.right - picture.left), (float) (picture.bottom - picture.top));
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
    else
    {
        text.DrawString (m_waiting.c_str(), (float) picture.left, (float) picture.top, (float) (picture.right - picture.left), (float) (picture.bottom - picture.top),
                         ink, fontPx, DxuiTheme::GetUiFace(), DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    }

    text.DrawString (m_name.c_str(), (float) name.left, (float) name.top, (float) (name.right - name.left), (float) (name.bottom - name.top),
                     ink, fontPx, DxuiTheme::GetUiFace(), DxuiTextHAlign::Center, DxuiTextVAlign::Top, DxuiFontWeight::SemiBold, true);

    if (!m_result.empty())
    {
        text.DrawString (m_result.c_str(), (float) result.left, (float) result.top, (float) (result.right - result.left), (float) (result.bottom - result.top),
                         ink, fontPx, DxuiTheme::GetUiFace(), DxuiTextHAlign::Center, DxuiTextVAlign::Top, DxuiFontWeight::Normal, true);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup::IsModifierKey
//
//  A key pressed as part of another, such as Ctrl of the zoom keys or the
//  Windows key of a screen capture.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerScreenPopup::IsModifierKey (WPARAM vk)
{
    return vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_LWIN || vk == VK_RWIN;
}
