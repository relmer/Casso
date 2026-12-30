#include "Pch.h"
#include "Theme/DxuiTheme.h"

#include "DxuiTooltip.h"
#include "Window/DxuiHwndSource.h"
#include "Window/DxuiPopupHost.h"
#include "Core/DxuiSystemSettings.h"




static constexpr float     s_kPadXDip         = 8.0f;
static constexpr float     s_kPadYDip         = 4.0f;
static constexpr float     s_kBorderDip       = 1.0f;

//
//  Text wider than this wraps onto additional lines instead of growing the
//  balloon past the window edge.
//
static constexpr int       s_kPointerGapDip      = 26;   // above the pointer, as Explorer places its tips
static constexpr int       s_kPointerBelowGapDip = 4;    // below the pointer's arrow, when there is no room above

//
//  Fallback glyph metrics used to size the balloon when precise text
//  measurement is unavailable (e.g. test mode, where the popup has no
//  DWrite factory). Deliberately a little generous so text never clips.
//
static constexpr float     s_kEstCharWidthEm  = 0.62f;
static constexpr float     s_kEstLineHeightEm = 1.4f;

//
//  A swatch is a square a little smaller than the text's height, set off
//  from the text by a small gap.
//
static constexpr float     s_kSwatchEm        = 0.85f;
static constexpr float     s_kSwatchGapDip    = 6.0f;

//  A tip with swatches is not wrapped: each swatch sits beside one line, so
//  a line must stay one line.
static constexpr float     s_kMaxSwatchTextWidthDip = 2000.0f;

//  A table's columns are set apart by this gap, and the table from the text
//  above it by one blank line.
static constexpr float     s_kTableGapDip     = 8.0f;
static constexpr float     s_kTableTopLines   = 1.0f;

//  A headed table's header row is set off from the rows under it by a rule
//  centered in this gap.
static constexpr float     s_kTableRuleGapDip = 6.0f;
static constexpr float     s_kTableRuleDip    = 1.0f;

//  A headed table's columns are set farther apart, with a rule between them.
static constexpr float     s_kHeadedTableGapDip = 17.0f;





////////////////////////////////////////////////////////////////////////////////
//
//  PaintHatch
//
//  Light, with dark diagonal stripes two pixels wide every four, a pixel
//  at a time.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::PaintHatch (IDxuiPainter & painter, float left, float top, float side)
{
    int  count = (int) side;



    painter.FillRect (left, top, side, side, DxuiTooltipSwatch::kHatchLight);

    for (int y = 0; y < count; y++)
    {
        for (int x = 0; x < count; x++)
        {
            if ((x + y) % 4 < 2)
            {
                painter.FillRect (left + (float) x, top + (float) y, 1.0f, 1.0f, DxuiTooltipSwatch::kHatchDark);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ComputeVisibleMs
//
//  How long a tip stays up: the system's tip lifetime, or long enough to
//  read its text when that is longer, up to kMaxReadMs.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiTooltip::ComputeVisibleMs (size_t textLength, int systemMs)
{
    int64_t  readMs = (int64_t) textLength * kReadMsPerChar;



    readMs = (std::min) (readMs, (int64_t) kMaxReadMs);

    return (int) (std::max) ((int64_t) systemMs, readMs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChooseWrapWidth
//
//  The width to wrap a tip at. A tip that fits in the maximum width isn't
//  wrapped. A tip that is a little wider grows to its longest line. A longer
//  tip is wrapped into lines of about the same length, so its last line is
//  never a word or two.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiTooltip::ChooseWrapWidth (const std::vector<float> & lineWidths, float maxWidth)
{
    float  widest        = 0.0f;
    float  widestFitting = 0.0f;
    float  lineCount     = 0.0f;
    float  balanced      = 0.0f;



    for (float width : lineWidths)
    {
        widest        = (std::max) (widest, width);
        widestFitting = (width <= maxWidth) ? (std::max) (widestFitting, width) : widestFitting;
    }

    if (widest <= maxWidth || maxWidth <= 0.0f)
    {
        return maxWidth;
    }

    //  One more pixel than the text, so rounding can't wrap its last word.
    if (widest <= maxWidth * kNoWrapGrowth)
    {
        return std::ceil (widest) + 1.0f;
    }

    lineCount = std::ceil (widest / maxWidth);
    balanced  = widest / lineCount * kBalanceSlack;

    return (std::min) (maxWidth, (std::max) (balanced, widestFitting));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MeasurePointerExtent
//
//  The rows of the current pointer's image that draw anything, measured from
//  its hot spot, as the system's own tips are placed below the pointer's
//  visible bottom rather than below its whole cell. A row draws where its AND
//  mask is clear or, for a monochrome pointer, where its XOR mask inverts. A
//  pointer that cannot be read gives the system's cursor height below the hot
//  spot, which is never short of the image.
//
////////////////////////////////////////////////////////////////////////////////

DxuiTooltip::PointerExtent DxuiTooltip::MeasurePointerExtent()
{
    constexpr WORD        kBitsPerPixel = 32;
    constexpr uint32_t    kRgbMask      = 0x00FFFFFFu;
    HRESULT               hr            = S_OK;
    PointerExtent         extent        = { 0, GetSystemMetrics (SM_CYCURSOR) };
    CURSORINFO            cursor        = { sizeof (cursor) };
    ICONINFO              icon          = {};
    BITMAP                mask          = {};
    BITMAPINFO            info          = {};
    std::vector<uint32_t> pixels;
    HDC                   screen        = nullptr;
    BOOL                  isRead        = FALSE;
    int                   copied        = 0;
    int                   rows          = 0;
    int                   first         = -1;
    int                   last          = -1;
    bool                  isMono        = false;
    bool                  isDrawn       = false;



    isRead = GetCursorInfo (&cursor);
    CBR (isRead && cursor.hCursor != nullptr);

    isRead = GetIconInfo (cursor.hCursor, &icon);
    CBR (isRead);

    copied = GetObjectW (icon.hbmMask, sizeof (mask), &mask);
    CBR (copied == sizeof (mask) && mask.bmWidth > 0 && mask.bmHeight > 0);

    isMono = icon.hbmColor == nullptr;
    rows   = isMono ? mask.bmHeight / 2 : mask.bmHeight;

    pixels.resize ((size_t) mask.bmWidth * (size_t) mask.bmHeight);

    info.bmiHeader.biSize        = sizeof (info.bmiHeader);
    info.bmiHeader.biWidth       = mask.bmWidth;
    info.bmiHeader.biHeight      = -mask.bmHeight;
    info.bmiHeader.biPlanes      = 1;
    info.bmiHeader.biBitCount    = kBitsPerPixel;
    info.bmiHeader.biCompression = BI_RGB;

    screen = GetDC (nullptr);
    CWR (screen);

    copied = GetDIBits (screen, icon.hbmMask, 0, (UINT) mask.bmHeight, pixels.data(), &info, DIB_RGB_COLORS);
    CBR (copied == mask.bmHeight);

    for (int y = 0; y < rows; y++)
    {
        isDrawn = false;

        for (int x = 0; x < mask.bmWidth && !isDrawn; x++)
        {
            isDrawn = (pixels[(size_t) y * (size_t) mask.bmWidth + (size_t) x] & kRgbMask) == 0 ||
                      (isMono && (pixels[(size_t) (y + rows) * (size_t) mask.bmWidth + (size_t) x] & kRgbMask) != 0);
        }

        if (isDrawn)
        {
            first = (first < 0) ? y : first;
            last  = y;
        }
    }

    CBR (last >= 0);

    extent.aboveHotspotPx = (std::max) (0, (int) icon.yHotspot - first);
    extent.belowHotspotPx = (std::max) (0, last + 1 - (int) icon.yHotspot);

Error:
    if (screen != nullptr)
    {
        ReleaseDC (nullptr, screen);
    }

    if (icon.hbmMask != nullptr)
    {
        DeleteObject (icon.hbmMask);
    }

    if (icon.hbmColor != nullptr)
    {
        DeleteObject (icon.hbmColor);
    }

    return extent;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakePointerClearAnchor
//
//  The pointer can be anywhere inside the anchor, so the tip clears the
//  lowest its image reaches from the anchor's bottom edge, and, placed above,
//  the highest it reaches from the top edge.
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiTooltip::MakePointerClearAnchor (const RECT & anchor, const PointerExtent & extent, int gapPx)
{
    RECT  clear = anchor;



    clear.top    -= extent.aboveHotspotPx + gapPx;
    clear.bottom += extent.belowHotspotPx + gapPx;

    return clear;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPlacementAnchor
//
//  A hover tip sits by the pointer, as the system's own tips do: below the
//  pointer's image from where it rests, or above where below would leave the
//  screen. Placed against its control instead, a tip lined up flush with the
//  control's edge, away from where the user was looking. A timed notice
//  keeps its anchor, since the pointer may be captured while it shows.
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiTooltip::GetPlacementAnchor() const
{
    RECT   anchor  = m_anchor;
    POINT  pointer = {};
    HWND   owner   = (m_popupHost != nullptr) ? m_popupHost->GetHwnd() : nullptr;



    if (m_isPointerTip && !m_isBelowPointer && m_pfnLocatePointer != nullptr && m_pfnLocatePointer (owner, pointer))
    {
        anchor = { pointer.x, pointer.y, pointer.x + 1, pointer.y + 1 };
    }

    if (m_isPointerTip && m_pfnMeasurePointer != nullptr)
    {
        anchor = MakePointerClearAnchor (anchor, m_pfnMeasurePointer(), m_scaler.ToPx (kPointerGapDip));
    }

    return anchor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LocatePointer
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTooltip::LocatePointer (HWND owner, POINT & outClientPx)
{
    bool  isFound = GetCursorPos (&outClientPx) != FALSE;



    if (isFound && owner != nullptr)
    {
        isFound = ScreenToClient (owner, &outClientPx) != FALSE;
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsAppActive
//
//  With no foreground window, as during a switch between windows, the app
//  counts as active.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTooltip::IsAppActive()
{
    HWND   foreground = GetForegroundWindow();
    DWORD  processId  = 0;



    if (foreground != nullptr)
    {
        GetWindowThreadProcessId (foreground, &processId);
    }

    return foreground == nullptr || processId == GetCurrentProcessId();
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsAllowed
//
//  Whether a hover tip may be up: while a window of this app is in the
//  foreground, as the system's tips are. A tip below the pointer, such as a
//  map cell's, is also allowed while the pointer is over its owner window,
//  so pointing at the window without clicking it first has the tip.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTooltip::IsAllowed (bool isBelowPointer) const
{
    POINT  cursor = {};
    HWND   under  = nullptr;
    HWND   owner  = (m_popupHost != nullptr) ? GetAncestor (m_popupHost->GetHwnd(), GA_ROOT) : nullptr;



    if (m_pfnIsActive == nullptr || m_pfnIsActive())
    {
        return true;
    }

    if (isBelowPointer && owner != nullptr && GetCursorPos (&cursor))
    {
        under = WindowFromPoint (cursor);
    }

    return under != nullptr && GetAncestor (under, GA_ROOT) == owner;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSystemVisibleMs
//
////////////////////////////////////////////////////////////////////////////////

int DxuiTooltip::GetSystemVisibleMs()
{
    UINT  doubleClickMs = GetDoubleClickTime();



    return (doubleClickMs > 0) ? (int) doubleClickMs * 10 : kMaxVisibleMs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RequestShow
//
//  Queues the tooltip for display after the open dwell timeout. If
//  the tooltip is already up over a different anchor, swap text +
//  anchor instantly.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::RequestShow (const RECT & anchor, const std::wstring & text, int64_t nowMs)
{
    m_isInstant     = false;
    m_isPointerTip  = true;
    m_isBelowPointer = false;
    m_placement     = DxuiPopupPlacement::Below;

    if (m_visible)
    {
        bool  changed = (text != m_text) ||
                        anchor.left   != m_anchor.left  ||
                        anchor.top    != m_anchor.top   ||
                        anchor.right  != m_anchor.right ||
                        anchor.bottom != m_anchor.bottom;

        m_anchor = anchor;
        m_text   = text;

        //  The pointer is back on the control: a tip with a link that was
        //  about to go stays up.
        if (!changed && !m_linkText.empty())
        {
            m_hideAtMs = GetHideAtMs (nowMs);
        }

        // THE DEADLINE SURVIVES A RE-REQUEST for the same tip. Consumers
        // re-issue RequestShow on every mouse-move over the same control, so
        // clearing the hide time here meant a resting pointer wiped it
        // sixty times a second and the tip never dismissed itself -- the
        // lifetime existed and could not once be reached. A move to a
        // DIFFERENT control is a new tip and starts its own clock.
        //  A tip that follows the pointer is placed where the pointer is when
        //  it shows, so a move to another control takes the old one down and
        //  shows the new one after the full delay again, as File Explorer's do.
        if (changed && m_followPointer)
        {
            ReleaseActivePopup();

            m_visible       = false;
            m_pendingAnchor = anchor;
            m_pendingText   = text;
            m_pending       = true;
            m_showAtMs      = nowMs + (int64_t) m_dwellOpenMs;
            return;
        }

        if ((changed || m_isSwatchChanged) && m_popupHost != nullptr)
        {
            m_hideAtMs = GetHideAtMs (nowMs);

            UpdatePopup();
        }

        return;
    }

    //  A move over the same control keeps the clock it started, as Windows'
    //  tips do: restarting it on every move held the tip back until the
    //  pointer had stopped for the whole dwell.
    if (m_pending && text == m_pendingText)
    {
        m_pendingAnchor = anchor;
        return;
    }

    m_pendingAnchor = anchor;
    m_pendingText   = text;
    m_pending       = true;
    m_showAtMs      = nowMs + (int64_t) m_dwellOpenMs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RequestShowNow
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::RequestShowNow (const RECT & anchor, const std::wstring & text, int64_t nowMs)
{
    ShowNow (anchor, text, nowMs, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RequestShowNowBelowPointer
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::RequestShowNowBelowPointer (POINT pointerPx, const std::wstring & text, int64_t nowMs)
{
    ShowNow (RECT { pointerPx.x, pointerPx.y, pointerPx.x + 1, pointerPx.y + 1 }, text, nowMs, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShowNow
//
//  The tip is put up on the request itself. A repeat for the same anchor,
//  text and placement has no effect, so the tip and its deadline stay, as
//  with RequestShow; a new request replaces the tip at once and starts a new
//  lifetime. A tip that isn't allowed, as Tick would hide it, isn't put up:
//  put up again at each move, the tip blinked on and off.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::ShowNow (const RECT & anchor, const std::wstring & text, int64_t nowMs, bool isBelowPointer)
{
    bool  isSame     = IsShown() && !m_fadingOut && !m_isSwatchChanged && isBelowPointer == m_isBelowPointer && text == m_text && EqualRect (&anchor, &m_anchor) != FALSE;
    bool  isAllowed  = IsAllowed (isBelowPointer);



    if (!isSame && isAllowed)
    {
        m_anchor        = anchor;
        m_text          = text;
        m_pending       = false;
        m_visible       = true;
        m_fadingOut     = false;
        m_isInstant     = true;
        m_isPointerTip  = true;
        m_isBelowPointer = isBelowPointer;
        m_placement     = DxuiPopupPlacement::Below;
        m_hideAtMs      = GetHideAtMs (nowMs);

        UpdatePopup();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShowTimed
//
//  Shows the tooltip immediately and schedules an auto-hide durationMs
//  later, for notices that no pointer-leave will dismiss.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::ShowTimed (const RECT & anchor, const std::wstring & text, int64_t nowMs, int durationMs, DxuiPopupPlacement placement)
{
    bool  changed = !m_visible || m_fadingOut || text != m_text;



    m_fadingOut = false;
    m_placement = placement;
    m_anchor    = anchor;
    m_text      = text;
    m_pending   = false;
    m_visible   = true;
    m_isInstant     = false;
    m_isPointerTip  = false;
    m_isBelowPointer = false;
    m_hideAtMs      = nowMs + (int64_t) durationMs;

    if (m_popupHost != nullptr && (changed || m_isSwatchChanged || m_activePopup == nullptr))
    {
        UpdatePopup();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RequestHide
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::RequestHide (int64_t nowMs)
{
    if (m_pending)
    {
        m_pending = false;
    }

    if (m_visible)
    {
        m_hideAtMs = nowMs + (int64_t) (m_linkText.empty() ? m_dwellCloseMs : std::max (m_dwellCloseMs, kLinkGraceMs));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Tick
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::Tick (int64_t nowMs)
{
    //  A hover tip is hidden when another app is in the foreground, since the
    //  app's windows then get no pointer messages to dismiss it. A timed notice
    //  ends at its set time.
    if (m_isPointerTip && (m_pending || m_visible) && !IsAllowed (m_isBelowPointer))
    {
        m_pending = false;
        FinishHide();
    }

    if (m_pending && nowMs >= m_showAtMs)
    {
        m_anchor   = m_pendingAnchor;
        m_text     = m_pendingText;
        m_visible  = true;
        m_pending  = false;

        // A hover tip has no hide time unless SetHasLifetime turned that on. A
        // caller that captures the pointer calls HideImmediate as the capture
        // starts, since no later move dismisses the tip.
        m_hideAtMs = GetHideAtMs (nowMs);

        ShowPopup();

    }

    //  A tip with a link stays up while the pointer is on it.
    if (m_visible && m_hideAtMs != 0 && nowMs >= m_hideAtMs && !m_fadingOut && !m_linkText.empty() && IsPointerOverPopup())
    {
        m_hideAtMs = nowMs + (int64_t) kLinkGraceMs;
    }

    // Time up: start the fade rather than vanish on the frame. The tip stays
    // `m_visible` until the fade finishes, which is what keeps it rendered
    // and what keeps this loop asking for frames.
    if (m_visible && m_hideAtMs != 0 && nowMs >= m_hideAtMs && !m_fadingOut)
    {
        if (m_activePopup != nullptr && DxuiSystemSettings::Instance().AreMenuAnimationsEnabled())
        {
            m_fadingOut = true;
            m_activePopup->BeginFadeOut (kFadeMs);
        }
        else
        {
            FinishHide();
        }
    }

    // Drive whatever animation is running. AdvanceReveal reports false when
    // nothing is, which is the ordinary case, so the fade-out completion is
    // read only while one was actually started.
    if (m_activePopup != nullptr)
    {
        bool  more = m_activePopup->AdvanceReveal (nowMs);

        if (!more && m_fadingOut)
        {
            FinishHide();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FinishHide
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::FinishHide()
{
    m_visible   = false;
    m_fadingOut = false;
    m_hideAtMs  = 0;
    m_text.clear();

    ReleaseActivePopup();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HideImmediate
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::HideImmediate()
{
    m_pending  = false;
    m_visible  = false;
    m_hideAtMs = 0;
    m_text.clear();

    ReleaseActivePopup();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShowPopup
//
//  Raises the tooltip balloon in a pooled popup window, sized to its text.
//
//  Three conditions mean "nothing to do" and none is an error: no host, no
//  text, or a balloon ALREADY UP. That last one is why the test cannot be
//  re-derived from m_activePopup further down -- by then this function may
//  have just acquired one, and it would look like the already-up case.
//
//  The DPI is taken from the host when the balloon is raised.
//
//  Text is measured on the pooled popup's own text renderer BEFORE Show builds
//  the swap chain, so the balloon is created at the right size rather than
//  resized after appearing. When that renderer is unavailable -- test mode has
//  no device -- it falls back to a glyph-count estimate, so placement logic
//  stays testable without a GPU.
//
//  An exhausted pool simply shows nothing. A tooltip is an enhancement, and
//  failing to show one must never disturb what the user is doing.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::ShowPopup()
{
    DxuiPopupHost::ShowParams  showParams;
    HRESULT                    hr       = S_OK;
    bool                       shows    = false;



    // No host, nothing to say, or a balloon ALREADY UP: all three mean there
    // is nothing to do, and none of them is an error. The already-up case is
    // why this cannot be re-derived from m_activePopup further down -- by
    // then this function may have just acquired one.
    shows = (m_popupHost != nullptr && m_activePopup == nullptr && !m_text.empty());

    if (shows)
    {
        // The tooltip's DPI follows its host window.
        m_scaler = m_popupHost->GetScaler();

        m_activePopup = m_popupHost->AcquirePopup();

        // The pool can be exhausted, leaving no balloon to fill in.
        shows = (m_activePopup != nullptr);
    }

    if (shows)
    {
        MeasureBox (showParams.anchorRectScreen, showParams.sizeDip);

        showParams.ownerHwnd        = m_popupHost->GetHwnd();
        showParams.placement        = m_placement;

        //  An anchor as wide as the tip, centered on the pointer and spanning
        //  the pointer's height, so above it the tip clears the pointer's
        //  tip and below it clears the arrow. With a pointer offset, the tip
        //  starts that far right of the pointer instead. The host moves it
        //  onto the monitor.
        if (m_followPointer && m_isPointerTip && !m_isBelowPointer)
        {
            POINT  pointer = {};
            int    boxWPx  = MulDiv (showParams.sizeDip.cx, (int) m_scaler.GetDpi(), (int) DxuiDpiScaler::kBaseDpi);
            int    gap     = m_scaler.ToPx (s_kPointerGapDip);
            int    below   = GetSystemMetrics (SM_CYCURSOR) / 2;
            int    halfW   = (m_pointerOffsetDip > 0) ? -m_scaler.ToPx (m_pointerOffsetDip) : boxWPx / 2;
            BOOL   got     = GetCursorPos (&pointer);

            IGNORE_RETURN_VALUE (got, TRUE);

            showParams.anchorRectScreen = { pointer.x - halfW, pointer.y - gap, pointer.x - halfW + boxWPx, pointer.y + below + m_scaler.ToPx (s_kPointerBelowGapDip) };
            showParams.placement        = DxuiPopupPlacement::Above;
        }

        showParams.flipIfOffscreen  = true;
        showParams.dismiss          = DxuiPopupDismiss::Manual;
        showParams.input            = DxuiPopupInput::PassThrough;
        showParams.shadow           = true;
        showParams.backgroundArgb   = m_bgArgb;

        // A tip fades in rather than appearing. Same switch the menus read,
        // so turning menu animation off turns this off with it. An instant
        // tip appears whole, since it moves from cell to cell with the pointer.
        showParams.revealMs         = (DxuiSystemSettings::Instance().AreMenuAnimationsEnabled() && !m_isInstant)
                                          ? kFadeMs : 0;
        showParams.revealFade       = true;
        showParams.renderContent    = [this] (IDxuiPainter & p, IDxuiTextRenderer & t) { RenderPopup (p, t); };

        if (!m_linkText.empty())
        {
            m_isLinkHot                = false;
            showParams.input           = DxuiPopupInput::Interactive;
            showParams.grabsCapture    = false;
            showParams.onMoveInside    = [this] (POINT localPx) { OnPopupMove (localPx); };
            showParams.onClickInside   = [this] (POINT localPx) { OnPopupClick (localPx); };
        }

        //  When the host closes the balloon on its own, as when another popup
        //  takes its place, the tip is marked hidden, so the next request
        //  opens it again. A balloon this tip releases is no longer the active
        //  one by the time it closes.
        showParams.onClosed         = [this, popup = m_activePopup] ()
        {
            if (m_activePopup == popup)
            {
                m_activePopup = nullptr;
                m_visible     = false;
                m_fadingOut   = false;
            }
        };

        hr = m_activePopup->Show (std::move (showParams));
        if (FAILED (hr))
        {
            m_popupHost->ReleasePopup (m_activePopup);
            m_activePopup = nullptr;
        }

        //  A new balloon replaces one that was fading out.
        m_fadingOut = false;
        AssertPopupShown();
    }

    m_isSwatchChanged = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdatePopup
//
//  The balloon already up is updated in place with the new text, anchor or
//  swatch, so a tip that follows the pointer does not blink at each change. A
//  balloon fading out, or one that fails to update, is replaced by a new one.
//  The popup's own fade state is tested, since a request clears m_fadingOut
//  before this runs; updated in place, a fading balloon ended its fade open
//  and invisible, and every later tip went to it unseen.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::UpdatePopup()
{
    HRESULT  hr      = E_FAIL;
    RECT     anchor  = {};
    SIZE     sizeDip = {};



    if (m_activePopup != nullptr && !m_fadingOut && !m_activePopup->IsFadingOut() && !m_text.empty())
    {
        MeasureBox (anchor, sizeDip);
        hr = m_activePopup->Update (anchor, sizeDip);
        AssertPopupShown();
    }

    if (FAILED (hr))
    {
        ReleaseActivePopup();
        ShowPopup();
    }

    m_isSwatchChanged = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssertPopupShown
//
//  Debug builds only. Asserts that a balloon just opened or updated is on
//  screen: visible, not fading out, and above its owner window in the
//  z-order. A test-mode popup has no window and is not checked.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::AssertPopupShown() const
{
#if defined(_DEBUG)
    HRESULT  hr    = S_OK;
    HWND     hwnd  = (m_activePopup != nullptr) ? m_activePopup->GetHwnd() : nullptr;
    HWND     owner = (m_popupHost != nullptr) ? GetAncestor (m_popupHost->GetHwnd(), GA_ROOT) : nullptr;
    HWND     next  = hwnd;
    bool     isUp  = false;



    BAIL_OUT_IF (hwnd == nullptr || owner == nullptr, S_OK);

    isUp = IsWindowVisible (hwnd) != FALSE && !m_activePopup->IsFadingOut();
    CBRA (isUp);

    //  The owner comes after the balloon in the z-order.
    while (next != nullptr && next != owner)
    {
        next = GetWindow (next, GW_HWNDNEXT);
    }

    CBRA (next == owner);

Error:
    return;
#endif
}





////////////////////////////////////////////////////////////////////////////////
//
//  FitWrapWidth
//
//  The width in pixels to wrap the active popup's text at, from the measured
//  width of each line. The maximum width is returned when the text can't be
//  measured, or when a narrower width would add a line.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiTooltip::FitWrapWidth (float fontPx, float maxWidthPx)
{
    HRESULT             hr         = S_OK;
    float               unwrapPx   = m_scaler.ToPxf (s_kMaxSwatchTextWidthDip);
    float               fitPx      = maxWidthPx;
    float               widthPx    = 0.0f;
    float               heightPx   = 0.0f;
    float               fitHPx     = 0.0f;
    float               maxHPx     = 0.0f;
    size_t              start      = 0;
    size_t              end        = 0;
    std::wstring        line;
    std::vector<float>  lineWidths;



    while (start < m_text.size())
    {
        end  = m_text.find (L'\n', start);
        end  = (end == std::wstring::npos) ? m_text.size() : end;
        line = m_text.substr (start, end - start);

        if (!line.empty())
        {
            hr = m_activePopup->MeasureTextWrapped (line.c_str(), fontPx, GetFace(), unwrapPx, widthPx, heightPx);
            CHR (hr);

            lineWidths.push_back (widthPx);
        }

        start = end + 1;
    }

    fitPx = ChooseWrapWidth (lineWidths, maxWidthPx);

    if (fitPx < maxWidthPx)
    {
        hr = m_activePopup->MeasureTextWrapped (m_text.c_str(), fontPx, GetFace(), fitPx, widthPx, fitHPx);
        CHR (hr);

        hr = m_activePopup->MeasureTextWrapped (m_text.c_str(), fontPx, GetFace(), maxWidthPx, widthPx, maxHPx);
        CHR (hr);

        fitPx = (fitHPx > maxHPx) ? maxWidthPx : fitPx;
    }

Error:
    return FAILED (hr) ? maxWidthPx : fitPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MeasureBox
//
//  The balloon's size in DIPs and the anchor in screen pixels, for the
//  active popup.
//
//  Text is measured on the pooled popup's own text renderer BEFORE Show builds
//  the swap chain, so the balloon is created at the right size rather than
//  resized after appearing. When that renderer is unavailable -- test mode has
//  no device -- it falls back to a glyph-count estimate, so placement logic
//  stays testable without a GPU. Swatches take a column of their own before
//  the text.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::MeasureBox (RECT & outAnchorScreen, SIZE & outSizeDip)
{
    HRESULT  hr       = S_OK;
    RECT     anchor   = GetPlacementAnchor();
    POINT    topLeft  = { anchor.left,  anchor.top };
    POINT    botRight = { anchor.right, anchor.bottom };
    HWND     owner    = m_popupHost->GetHwnd();
    UINT     dpi      = m_popupHost->GetScaler().GetDpi();
    float    fontPx   = m_scaler.ToPxf (m_fontDip);
    float    maxWPx   = m_scaler.ToPxf ((m_swatches.empty() && m_lineArgbs.empty()) ? m_maxTextWidthDip : s_kMaxSwatchTextWidthDip);
    float    padXPx   = m_scaler.ToPxf (s_kPadXDip);
    float    padYPx   = m_scaler.ToPxf (s_kPadYDip);
    float    textWPx  = 0.0f;
    float    textHPx  = 0.0f;
    float    lineWPx  = 0.0f;
    float    boxWPx   = 0.0f;
    float    boxHPx   = 0.0f;



    dpi = (dpi == 0) ? (UINT) DxuiDpiScaler::kBaseDpi : dpi;

    if (m_swatches.empty() && m_lineArgbs.empty())
    {
        maxWPx = FitWrapWidth (fontPx, maxWPx);
    }


    // MEASURED IN THE PIXELS IT WILL BE DRAWN IN, not in DIPs. RenderPopup
    // draws at the DPI-scaled font, and a string's width at that size is
    // not its width at 96 DPI scaled up -- hinting rounds each glyph. A
    // balloon sized from the DIP measurement therefore came out a hair
    // narrow, which is all DWrite needs to wrap at the last break
    // opportunity and hide a trailing glyph on a second line the balloon
    // has no room for. "Power-cycle the Apple //e" lost its "e" that way,
    // to the break after the slashes.
    hr = m_activePopup->MeasureTextWrapped (m_text.c_str(), fontPx, GetFace(), maxWPx, textWPx, textHPx);

    if (FAILED (hr) || textWPx <= 0.0f)
    {
        float  estWPx   = (float) m_text.size() * fontPx * s_kEstCharWidthEm;
        float  estLines = std::ceil (estWPx / maxWPx);

        textWPx = std::min (estWPx, maxWPx);
        textHPx = std::max (estLines, 1.0f) * fontPx * s_kEstLineHeightEm;
    }

    if (textHPx <= 0.0f)
    {
        textHPx = fontPx * s_kEstLineHeightEm;
    }

    //  One line's height places the swatch beside its line.
    hr = m_activePopup->MeasureTextWrapped (L"Ag", fontPx, GetFace(), maxWPx, lineWPx, m_lineHeightPx);
    m_lineHeightPx = (FAILED (hr) || m_lineHeightPx <= 0.0f) ? fontPx * s_kEstLineHeightEm : m_lineHeightPx;

    if (!m_table.empty())
    {
        float  tableWPx = 0.0f;
        float  tableHPx = 0.0f;

        MeasureTable (fontPx, tableWPx, tableHPx);

        //  With no text, the table is at the top.
        if (IsTextBlank())
        {
            m_tableTopPx = padYPx;
            textWPx      = tableWPx;
            textHPx      = tableHPx;
        }
        else
        {
            m_tableTopPx = padYPx + std::ceil (textHPx) + m_lineHeightPx * s_kTableTopLines;
            textWPx      = std::max (textWPx, tableWPx);
            textHPx      = std::ceil (textHPx) + m_lineHeightPx * s_kTableTopLines + tableHPx;
        }
    }

    //  Put the link on a separate line, half a line under the text.
    if (!m_linkText.empty())
    {
        hr = m_activePopup->MeasureTextWrapped (m_linkText.c_str(), fontPx, GetFace(), maxWPx, m_linkWPx, m_linkHPx);

        if (FAILED (hr) || m_linkHPx <= 0.0f)
        {
            m_linkWPx = std::min ((float) m_linkText.size() * fontPx * s_kEstCharWidthEm, maxWPx);
            m_linkHPx = m_lineHeightPx;
        }

        m_linkTopPx = padYPx + std::ceil (textHPx) + m_lineHeightPx / 2.0f;
        textWPx     = std::max (textWPx, m_linkWPx);
        textHPx     = std::ceil (textHPx) + m_lineHeightPx / 2.0f + m_linkHPx;
    }

    boxWPx = std::ceil (textWPx) + padXPx * 2.0f + GetSwatchColumnPx();
    boxHPx = std::ceil (textHPx) + padYPx * 2.0f;

    // Anchor arrives in client pixels; the popup wants screen pixels.
    ClientToScreen (owner, &topLeft);
    ClientToScreen (owner, &botRight);

    outAnchorScreen = { topLeft.x, topLeft.y, botRight.x, botRight.y };

    //  A tip below the pointer is centered on it, as wide as the tip.
    if (m_isBelowPointer)
    {
        LONG  boxW = (LONG) std::ceil (boxWPx);

        outAnchorScreen.left  = (topLeft.x + botRight.x) / 2 - boxW / 2;
        outAnchorScreen.right = outAnchorScreen.left + boxW;
    }

    //  With a pointer offset, the tip starts that far right of the anchor.
    if (m_pointerOffsetDip > 0)
    {
        LONG  offset = m_scaler.ToPx (m_pointerOffsetDip);

        outAnchorScreen.left  += offset;
        outAnchorScreen.right += offset;
    }

    // Show scales these back up by the owner DPI, so the trip into DIPs
    // rounds UP -- rounding down here would hand back the pixel the
    // measurement above exists to keep.
    outSizeDip.cx = (int) std::ceil (boxWPx * (float) DxuiDpiScaler::kBaseDpi / (float) dpi);
    outSizeDip.cy = (int) std::ceil (boxHPx * (float) DxuiDpiScaler::kBaseDpi / (float) dpi);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MeasureTable
//
//  Each column's width, its widest cell's, and the table's size with the
//  gaps between columns.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::MeasureTable (float fontPx, float & outWidthPx, float & outHeightPx)
{
    HRESULT  hr    = S_OK;
    float    gapPx = GetColumnGapPx();
    float    cellW = 0.0f;
    float    cellH = 0.0f;



    m_tableColumnsPx.clear();

    for (const std::vector<std::wstring> & row : m_table)
    {
        m_tableColumnsPx.resize (std::max (m_tableColumnsPx.size(), row.size()), 0.0f);

        for (size_t c = 0; c < row.size(); c++)
        {
            hr    = (m_isTableHeaded && &row == &m_table.front()) ? m_activePopup->MeasureTextWeighted (row[c].c_str(), fontPx, GetFace(), DxuiFontWeight::SemiBold, cellW, cellH) :
                                                                    m_activePopup->MeasureTextWrapped (row[c].c_str(), fontPx, GetFace(), m_scaler.ToPxf (s_kMaxSwatchTextWidthDip), cellW, cellH);
            cellW = SUCCEEDED (hr) ? cellW : static_cast<float> (row[c].size()) * fontPx * s_kEstCharWidthEm;

            m_tableColumnsPx[c] = std::max (m_tableColumnsPx[c], std::ceil (cellW));
        }
    }

    outWidthPx = 0.0f;

    for (float column : m_tableColumnsPx)
    {
        outWidthPx += column;
    }

    outWidthPx  += gapPx * static_cast<float> (std::max<size_t> (m_tableColumnsPx.size(), 1) - 1);
    outHeightPx  = m_lineHeightPx * static_cast<float> (m_table.size()) + GetHeaderGapPx();
    m_tableWPx   = outWidthPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetColumnGapPx
//
////////////////////////////////////////////////////////////////////////////////

float DxuiTooltip::GetColumnGapPx() const
{
    return m_scaler.ToPxf (m_isTableHeaded ? s_kHeadedTableGapDip : s_kTableGapDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetHeaderGapPx
//
//  The room between a headed table's header row and the rows under it, or
//  0 for a table with no header.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiTooltip::GetHeaderGapPx() const
{
    return (m_isTableHeaded && m_table.size() > 1) ? m_scaler.ToPxf (s_kTableRuleGapDip) : 0.0f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsTextBlank
//
//  Whether the text above a table is only spaces and line breaks.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTooltip::IsTextBlank() const
{
    return m_text.find_first_not_of (L" \n") == std::wstring::npos;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSwatchColumnPx
//
//  The room a swatch takes before the text, or none without one.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiTooltip::GetSwatchColumnPx() const
{
    return m_swatches.empty() ? 0.0f : m_scaler.ToPxf (m_fontDip * s_kSwatchEm + s_kSwatchGapDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetHideAtMs
//
//  When a tip shown now dismisses itself, or never for one without a
//  lifetime.
//
////////////////////////////////////////////////////////////////////////////////

int64_t DxuiTooltip::GetHideAtMs (int64_t nowMs) const
{
    return m_hasLifetime ? nowMs + ComputeVisibleMs (m_text.size(), GetSystemVisibleMs()) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSwatches
//
//  A square of a color beside each of the given lines, for a tip about
//  colors; with an empty list, no squares are drawn. Applies from the next
//  RequestShow or RequestShowNow.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::SetSwatches (const std::vector<DxuiTooltipSwatch> & swatches)
{
    bool  isSame = swatches.size() == m_swatches.size() &&
                   std::equal (swatches.begin(), swatches.end(), m_swatches.begin(),
                               [] (const DxuiTooltipSwatch & a, const DxuiTooltipSwatch & b) { return a.line == b.line && a.argb == b.argb; });



    m_isSwatchChanged = m_isSwatchChanged || !isSame;
    m_swatches        = swatches;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetLineColors
//
//  A color for each line from the top; zero, or a line past the last, is
//  drawn in the tip's text color. A change raises the tip again, as a
//  change of swatches does.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::SetLineColors (const std::vector<uint32_t> & argbs)
{
    m_isSwatchChanged = m_isSwatchChanged || argbs != m_lineArgbs;
    m_lineArgbs       = argbs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetLink
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::SetLink (const std::wstring & text, LinkFn onClick)
{
    m_linkText  = text;
    m_onLink    = std::move (onClick);
    m_isLinkHot = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsPointerOverPopup
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTooltip::IsPointerOverPopup() const
{
    POINT  pointer = {};
    RECT   placed  = {};



    if (m_activePopup == nullptr || m_activePopup->GetHwnd() == nullptr || !GetCursorPos (&pointer))
    {
        return false;
    }

    return GetWindowRect (m_activePopup->GetHwnd(), &placed) && PtInRect (&placed, pointer);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsOverLink
//
//  The link's line, in the popup's pixels.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTooltip::IsOverLink (POINT localPx) const
{
    float  left = m_scaler.ToPxf (s_kPadXDip) + GetSwatchColumnPx();



    return !m_linkText.empty()
        && (float) localPx.x >= left && (float) localPx.x < left + m_linkWPx
        && (float) localPx.y >= m_linkTopPx && (float) localPx.y < m_linkTopPx + m_linkHPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnPopupMove
//
//  The link is underlined while the pointer is on it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::OnPopupMove (POINT localPx)
{
    bool  hot = IsOverLink (localPx);



    if (hot != m_isLinkHot && m_activePopup != nullptr)
    {
        m_isLinkHot = hot;
        m_activePopup->MarkDirty();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnPopupClick
//
//  A click on the link hides the tip and then calls the link's function,
//  which can open a window over the tip's place.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::OnPopupClick (POINT localPx)
{
    LinkFn  onLink;



    if (IsOverLink (localPx) && m_onLink)
    {
        onLink = m_onLink;

        HideImmediate();
        onLink();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTable
//
//  A change raises the tip again, as a change of swatches does.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::SetTable (const std::vector<std::vector<std::wstring>> & rows, bool isHeaded)
{
    m_isSwatchChanged = m_isSwatchChanged || rows != m_table || isHeaded != m_isTableHeaded;
    m_table           = rows;
    m_isTableHeaded   = isHeaded;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReleaseActivePopup
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::ReleaseActivePopup()
{
    DxuiPopupHost *  popup = m_activePopup;



    // Null the pointer first so the popup's onClosed callback (which
    // routes back here) is a no-op and cannot double-release.
    m_activePopup = nullptr;

    if (popup != nullptr && m_popupHost != nullptr)
    {
        m_popupHost->ReleasePopup (popup);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Paint
//
//  Draws the IN-WINDOW tooltip: the fallback used when no popup host is
//  available.
//
//  It exits immediately when a popup IS active, because that balloon renders
//  itself in its own window. Painting both would double-draw the tooltip, once
//  clipped to the client area and once not.
//
//  The box is placed below the anchor and then CLAMPED to the viewport on both
//  axes, so a tooltip near a window edge stays fully visible instead of being
//  clipped away -- which is the whole limitation of the in-window path, and
//  why the popup-hosted version exists.
//
//  Text is measured at paint time rather than cached, since the string changes
//  with whatever is hovered and the measurement is one call for a short label.
//
//  Dimensions are ceiled before padding is added, so a fractional text width
//  cannot round down and clip the final glyph.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text) const
{
    constexpr float     s_kAnchorGapDip = 4.0f;



    HRESULT  hr        = S_OK;
    float    fontPx    = m_scaler.ToPxf (m_fontDip);
    float    padX      = m_scaler.ToPxf (s_kPadXDip);
    float    padY      = m_scaler.ToPxf (s_kPadYDip);
    float    borderPx  = m_scaler.ToPxf (s_kBorderDip);
    float    anchorGap = m_scaler.ToPxf (s_kAnchorGapDip);
    float    textW     = 0.0f;
    float    textH     = 0.0f;
    float    width     = 0.0f;
    float    height    = 0.0f;
    float    boxLeft   = 0.0f;
    float    boxTop    = 0.0f;
    RECT     anchor    = {};



    if (!m_visible || m_text.empty() || m_activePopup != nullptr)
    {
        return;
    }

    hr = const_cast<IDxuiTextRenderer &> (text).MeasureStringWrapped (
             m_text.c_str(), fontPx, GetFace(),
             m_scaler.ToPxf (m_maxTextWidthDip), textW, textH);
    IGNORE_RETURN_VALUE (hr, S_OK);

    anchor  = GetPlacementAnchor();
    width   = std::ceil (textW)  + padX * 2.0f;
    height  = std::ceil (textH)  + padY * 2.0f;
    boxLeft = (float) anchor.left;
    boxTop  = (float) anchor.bottom + anchorGap;

    if (m_viewportWPx > 0)
    {
        float  edgePad = m_scaler.ToPxf (s_kAnchorGapDip);

        if (boxLeft + width > (float) m_viewportWPx - edgePad)
        {
            boxLeft = (float) m_viewportWPx - edgePad - width;
        }

        if (boxLeft < edgePad)
        {
            boxLeft = edgePad;
        }
    }

    if (m_viewportHPx > 0)
    {
        float  flippedTop = (float) anchor.top - anchorGap - height;

        if (boxTop + height > (float) m_viewportHPx && flippedTop >= 0.0f)
        {
            boxTop = flippedTop;
        }
    }

    painter.FillRect    (boxLeft, boxTop, width, height, m_bgArgb);
    painter.OutlineRect (boxLeft, boxTop, width, height, borderPx, m_borderArgb);

    hr = text.DrawString (m_text.c_str(),
                          boxLeft + padX,
                          boxTop  + padY,
                          width  - padX * 2.0f - GetSwatchColumnPx(),
                          height - padY * 2.0f,
                          m_textArgb,
                          fontPx,
                          GetFace());
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTooltip::Layout  (IDxuiControl override)
//
//  The popup geometry is driven by RequestShow / Paint anchor-based
//  placement; the override just records bounds and DPI for the panel.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsDip);

    //  A balloon in a popup is measured and drawn at its host's DPI, set by
    //  ShowPopup. The scaler a layout passes can be a zoomed one; set while a
    //  balloon is up, it would draw the text larger than the box it was
    //  measured into.
    if (m_popupHost == nullptr)
    {
        m_scaler = scaler;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTooltip::Paint  (IDxuiControl override)
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    SetTheme (theme);
    static_cast<const DxuiTooltip *> (this)->Paint (painter, text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RenderPopup
//
//  Popup-host render hook. The host has already cleared the back buffer
//  to s_kBgArgb, so this only draws the border (painter / D3D, under the
//  text) and the text (D2D, composited on top). Coordinates are popup-
//  local pixels with the origin at the balloon's top-left.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::RenderPopup (IDxuiPainter & painter, IDxuiTextRenderer & text) const
{
    HRESULT  hr        = S_OK;
    RECT     placed    = {};
    float    width     = 0.0f;
    float    height    = 0.0f;
    float    padX      = m_scaler.ToPxf (s_kPadXDip);
    float    padY      = m_scaler.ToPxf (s_kPadYDip);
    float    borderPx  = m_scaler.ToPxf (s_kBorderDip);
    float    fontPx    = m_scaler.ToPxf (m_fontDip);
    float    swatch    = m_scaler.ToPxf (m_fontDip * s_kSwatchEm);
    bool     isWrapped = m_swatches.empty() && m_lineArgbs.empty();



    if (m_activePopup == nullptr)
    {
        return;
    }

    placed = m_activePopup->GetPlacedRectScreenPx();
    width  = (float) (placed.right  - placed.left);
    height = (float) (placed.bottom - placed.top);

    //  A tip that follows the pointer is a card with a shadow and no border,
    //  as Explorer's are.
    if (!m_followPointer)
    {
        painter.OutlineRoundedRect (0.0f, 0.0f, width, height, m_scaler.ToPxf (DxuiTheme::kOverlayCornerRadiusDip), borderPx, m_borderArgb);
    }

    //  Each swatch beside its line, outlined so a color close to the
    //  balloon's own is visible against it.
    for (const DxuiTooltipSwatch & s : m_swatches)
    {
        float  top = padY + s.line * m_lineHeightPx + (m_lineHeightPx - swatch) / 2.0f;

        if (s.argb == DxuiTooltipSwatch::kHatchedArgb)
        {
            PaintHatch (painter, padX, top, swatch);
        }
        else
        {
            painter.FillRect (padX, top, swatch, swatch, s.argb);
        }

        painter.OutlineRect (padX, top, swatch, swatch, borderPx, m_borderArgb);
    }

    if (!m_linkText.empty())
    {
        hr = text.DrawString (m_linkText.c_str(), padX + GetSwatchColumnPx(), m_linkTopPx, m_linkWPx + 1.0f, m_linkHPx,
                              m_linkArgb, fontPx, GetFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Top, DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);

        if (m_isLinkHot)
        {
            painter.FillRect (padX + GetSwatchColumnPx(), m_linkTopPx + m_linkHPx - borderPx, m_linkWPx, borderPx, m_linkArgb);
        }
    }

    if (isWrapped && !(IsTextBlank() && !m_table.empty()))
    {
        hr = text.DrawString (m_text.c_str(),
                              padX + GetSwatchColumnPx(),
                              padY,
                              width  - padX * 2.0f - GetSwatchColumnPx(),
                              (!m_linkText.empty() ? m_linkTopPx : m_table.empty() ? height - padY : m_tableTopPx) - padY,
                              m_textArgb,
                              fontPx,
                              GetFace());
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    for (size_t r = 0; r < m_table.size(); r++)
    {
        float  x = padX + GetSwatchColumnPx();
        float  y = m_tableTopPx + static_cast<float> (r) * m_lineHeightPx + ((r > 0) ? GetHeaderGapPx() : 0.0f);

        for (size_t c = 0; c < m_table[r].size() && c < m_tableColumnsPx.size(); c++)
        {
            hr = text.DrawString (m_table[r][c].c_str(), x, y, m_tableColumnsPx[c], m_lineHeightPx,
                                  m_textArgb, fontPx, GetFace(), (c == 0 || m_isTableHeaded) ? DxuiTextHAlign::Left : DxuiTextHAlign::Center, DxuiTextVAlign::Top,
                                  (m_isTableHeaded && r == 0) ? DxuiFontWeight::SemiBold : DxuiFontWeight::Normal, false);
            IGNORE_RETURN_VALUE (hr, S_OK);

            x += m_tableColumnsPx[c] + GetColumnGapPx();
        }
    }

    if (m_isTableHeaded && !m_table.empty())
    {
        PaintTableRules (painter);
    }

    //  With swatches or line colors, each line is drawn alone and unwrapped,
    //  at the line height the swatches use.
    for (size_t start = 0, line = 0; !isWrapped && start <= m_text.size(); line++)
    {
        size_t        end  = std::min (m_text.find (L'\n', start), m_text.size());
        std::wstring  part = m_text.substr (start, end - start);
        uint32_t      argb = (line < m_lineArgbs.size() && m_lineArgbs[line] != 0) ? m_lineArgbs[line] : m_textArgb;

        hr = text.DrawString (part.c_str(),
                              padX + GetSwatchColumnPx(),
                              padY + static_cast<float> (line) * m_lineHeightPx,
                              width - padX * 2.0f - GetSwatchColumnPx(),
                              m_lineHeightPx,
                              argb,
                              fontPx,
                              GetFace(),
                              DxuiTextHAlign::Left,
                              DxuiTextVAlign::Top,
                              DxuiFontWeight::Normal,
                              false);
        IGNORE_RETURN_VALUE (hr, S_OK);

        start = end + 1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintTableRules
//
//  A headed table's rule under its header row, and a rule centered in each
//  gap between columns, from the table's top to its bottom.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTooltip::PaintTableRules (IDxuiPainter & painter) const
{
    float  left   = m_scaler.ToPxf (s_kPadXDip) + GetSwatchColumnPx();
    float  gapPx  = GetColumnGapPx();
    float  rulePx = std::max (1.0f, std::round (m_scaler.ToPxf (s_kTableRuleDip)));
    float  height = m_lineHeightPx * static_cast<float> (m_table.size()) + GetHeaderGapPx();
    float  x      = left;



    if (m_table.size() > 1)
    {
        painter.FillRect (left, std::round (m_tableTopPx + m_lineHeightPx + (GetHeaderGapPx() - rulePx) / 2.0f), m_tableWPx, rulePx, m_borderArgb);
    }

    for (size_t c = 0; c + 1 < m_tableColumnsPx.size(); c++)
    {
        x += m_tableColumnsPx[c];

        painter.FillRect (std::round (x + (gapPx - rulePx) / 2.0f), m_tableTopPx, rulePx, height, m_borderArgb);

        x += gapPx;
    }
}
