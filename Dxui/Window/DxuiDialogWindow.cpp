#include "Pch.h"

#include "DxuiDialogWindow.h"

#include "Core/DxuiPanel.h"
#include "Render/IDxuiTextRenderer.h"
#include "Theme/IDxuiTheme.h"
#include "Widgets/DxuiButton.h"
#include "Window/DxuiButtonRow.h"





static constexpr int  s_kMaxFitPasses = 3;





////////////////////////////////////////////////////////////////////////////////
//
//  SetDialogContentOwned
//
////////////////////////////////////////////////////////////////////////////////

void DxuiDialogWindow::SetDialogContentOwned (std::unique_ptr<DxuiPanel> content)
{
    HRESULT  hr = S_OK;



    CBRA (content != nullptr);

    m_contentOwned = std::move (content);
    m_content      = m_contentOwned.get();
    Adopt (*m_content);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDialogButtonLabel
//
////////////////////////////////////////////////////////////////////////////////

void DxuiDialogWindow::SetDialogButtonLabel (DxuiButton * button, const std::wstring & label)
{
    const DxuiDpiScaler  * scaler = GetScaler();



    button->SetLabel (label);

    if (scaler != nullptr)
    {
        Layout (GetBounds(), *scaler);
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddDialogButton
//
////////////////////////////////////////////////////////////////////////////////

DxuiButton * DxuiDialogWindow::AddDialogButton (const std::wstring &  label,
                                                int                   commandId,
                                                DxuiButtonRow::Anchor anchor)
{
    DxuiButton *  button = CreateChild<DxuiButton> (label);



    button->SetCommandId (commandId);
    m_dialogButtons.push_back ({ button, commandId, anchor });

    return button;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Layout
//
//  The host lays this window (content root) out in physical pixels, below
//  its own caption. Reserve a fixed-height bottom strip for the buttons,
//  inset and fill the remainder with the content, then place the buttons:
//  the primary group is right-aligned in the canonical Win32 order (OK,
//  Cancel, Apply, ...), while Anchor::Left buttons (e.g. "Browse...") pin
//  to the bottom-left. All share the standard DxuiButtonRow metrics.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiDialogWindow::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    int   pad     = scaler.ToPx (DxuiButtonRow::kEdgePadDip);
    int   rowH    = scaler.ToPx (DxuiButtonRow::kRowHeightDip);
    bool  hasRow  = !m_dialogButtons.empty();
    RECT  content = boundsPx;



    std::vector<ButtonEntry *>  right;
    std::vector<ButtonEntry *>  left;
    size_t                      i = 0;


    SetBounds (boundsPx);

    content.bottom -= hasRow ? rowH : 0;
    content.left   += pad;
    content.top    += pad;
    content.right  -= pad;
    content.bottom -= pad;

    if (m_content != nullptr)
    {
        m_content->Layout (content, scaler);

        if (GrowToContent (content))
        {
            return;
        }
    }

    // Split by anchor; order the right group into the canonical button order
    // (stable, so like-ranked / synthetic ids keep registration order).
    for (ButtonEntry & e : m_dialogButtons)
    {
        (e.anchor == DxuiButtonRow::Anchor::Left ? left : right).push_back (&e);
    }

    std::stable_sort (right.begin(), right.end(),
                      [] (const ButtonEntry * a, const ButtonEntry * b)
                      {
                          return DxuiButtonRow::GetStandardRank (a->commandId) <
                                 DxuiButtonRow::GetStandardRank (b->commandId);
                      });

    {
        std::vector<int>   rWidths (right.size(), DxuiButtonRow::kButtonWidthDip);
        std::vector<int>   lWidths (left.size(),  DxuiButtonRow::kButtonWidthDip);

        // Size each button to its own label. A fixed width clipped anything
        // longer than a short verb.
        for (i = 0; i < right.size(); ++i)
        {
            rWidths[i] = DxuiButtonRow::GetWidthForLabel (right[i]->button->GetAccessibleName());
        }

        for (i = 0; i < left.size(); ++i)
        {
            lWidths[i] = DxuiButtonRow::GetWidthForLabel (left[i]->button->GetAccessibleName());
        }

        std::vector<RECT>  rRects  (right.size());
        std::vector<RECT>  lRects  (left.size());

        DxuiButtonRow::LayoutRightGroup (boundsPx, scaler, rWidths, rRects);
        DxuiButtonRow::LayoutLeftGroup  (boundsPx, scaler, lWidths, lRects);

        // Shift the right-aligned group so its two outer margins match.
        if (m_centerButtons && !rRects.empty())
        {
            LONG  shift = (rRects.front().left - boundsPx.left - (boundsPx.right - rRects.back().right)) / 2;

            for (RECT & rc : rRects)
            {
                rc.left  -= shift;
                rc.right -= shift;
            }
        }

        for (i = 0; i < right.size(); ++i)
        {
            right[i]->button->Layout (rRects[i], scaler);
        }

        for (i = 0; i < left.size(); ++i)
        {
            left[i]->button->Layout (lRects[i], scaler);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogWindow::OnDialogShowing
//
////////////////////////////////////////////////////////////////////////////////

void DxuiDialogWindow::OnDialogShowing()
{
    HRESULT  hr = FitHeightToContent();



    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogWindow::GrowToContent
//
//  The height set before the window appeared can run short of the content
//  laid out later, so every layout measures again, at the width and DPI it
//  lays the content out at, and a window too short for its content grows.
//  True when the window was resized: the resize lays the window out again,
//  so the layout that called this has nothing left to place.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiDialogWindow::GrowToContent (const RECT & content)
{
    HRESULT                 hr       = S_OK;
    IDxuiMeasuredContent  * measured = dynamic_cast<IDxuiMeasuredContent *> (m_content);
    IDxuiTextRenderer     * text     = GetTextRenderer();
    const IDxuiTheme      * theme    = GetTheme();
    int                     needPx   = 0;
    bool                    ok       = false;
    bool                    clipped  = false;
    bool                    grew     = false;



    BAIL_OUT_IF (measured == nullptr || m_growing || GetHwnd() == nullptr || text == nullptr || theme == nullptr, S_OK);
    BAIL_OUT_IF (content.right <= content.left, S_OK);

    ok      = measured->TryMeasureHeightPx (*text, *theme, content.right - content.left, needPx);
    clipped = ok && needPx > content.bottom - content.top;
    BAIL_OUT_IF (!clipped, S_OK);

    hr   = GrowHeightBy (needPx - (int) (content.bottom - content.top));
    grew = SUCCEEDED (hr);

Error:
    return grew;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogWindow::FitHeightToContent
//
//  The caller's size came from an estimate made before the window had a
//  renderer, and an estimate that runs short clips the text. Here the
//  content is measured at the width it was laid out at, and the window grows
//  or shrinks by the difference.
//
//  The first resize can also change the window's frame, which removes width
//  and height from the content area on top of the difference. A second pass
//  measures the content at its width after that and closes the gap. When a
//  pass doesn't change the content's height, the window is at the work
//  area's ceiling.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiDialogWindow::FitHeightToContent()
{
    HRESULT                 hr        = S_OK;
    IDxuiMeasuredContent  * measured  = dynamic_cast<IDxuiMeasuredContent *> (m_content);
    IDxuiTextRenderer     * text      = GetTextRenderer();
    const IDxuiTheme      * theme     = GetTheme();
    RECT                    content   = {};
    int                     needPx    = 0;
    int                     deltaPx   = 0;
    int                     heightPx  = 0;
    int                     pass      = 0;
    bool                    ok        = false;



    BAIL_OUT_IF (measured == nullptr, S_OK);
    CBR (text != nullptr && theme != nullptr);

    for (pass = 0; pass < s_kMaxFitPasses; pass++)
    {
        content  = m_content->GetBounds();
        heightPx = content.bottom - content.top;
        ok       = measured->TryMeasureHeightPx (*text, *theme, content.right - content.left, needPx);
        CBR (ok);

        deltaPx = needPx - heightPx;
        BAIL_OUT_IF (deltaPx == 0, S_OK);

        hr = ResizeHeightBy (deltaPx);
        CHR (hr);

        content = m_content->GetBounds();
        BAIL_OUT_IF (content.bottom - content.top == heightPx, S_OK);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogWindow::GrowHeightBy
//
//  ResizeHeightBy for a positive delta only. The layouts the resize causes
//  do not grow the window again.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiDialogWindow::GrowHeightBy (int deltaPx)
{
    HRESULT  hr = S_OK;



    BAIL_OUT_IF (deltaPx <= 0 || m_growing, S_OK);

    m_growing = true;

    hr = ResizeHeightBy (deltaPx);

    m_growing = false;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogWindow::ResizeHeightBy
//
//  The window taller or shorter by deltaPx, keeping its center where the
//  caller put it. The work area's height is the ceiling.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiDialogWindow::ResizeHeightBy (int deltaPx)
{
    HRESULT      hr       = S_OK;
    HWND         hwnd     = GetHwnd();
    RECT         window   = {};
    int          heightPx = 0;
    int          top      = 0;
    bool         ok       = false;
    HMONITOR     monitor  = nullptr;
    MONITORINFO  mi       = { sizeof (mi) };



    CBR (hwnd != nullptr);
    BAIL_OUT_IF (deltaPx == 0, S_OK);

    ok = GetWindowRect (hwnd, &window) != FALSE;
    CBR (ok);

    heightPx = (window.bottom - window.top) + deltaPx;
    top      = window.top - deltaPx / 2;
    monitor  = DxuiDisplay::Get().MonitorFromWindow (hwnd, MONITOR_DEFAULTTONEAREST);

    if (monitor != nullptr && DxuiDisplay::Get().GetMonitorInfoW (monitor, &mi))
    {
        heightPx = std::min (heightPx, (int) (mi.rcWork.bottom - mi.rcWork.top));
        top      = std::clamp (top, (int) mi.rcWork.top, (int) mi.rcWork.bottom - heightPx);
    }

    ok = SetWindowPos (hwnd, nullptr, window.left, top, window.right - window.left, heightPx,
                       SWP_NOZORDER | SWP_NOACTIVATE) != FALSE;
    CBR (ok);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDialogWindow::ResizeWidthBy
//
//  The window wider or narrower by deltaPx, keeping its center where the
//  caller put it. The work area's width is the ceiling.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiDialogWindow::ResizeWidthBy (int deltaPx)
{
    HRESULT      hr      = S_OK;
    HWND         hwnd    = GetHwnd();
    RECT         window  = {};
    int          widthPx = 0;
    int          left    = 0;
    bool         ok      = false;
    HMONITOR     monitor = nullptr;
    MONITORINFO  mi      = { sizeof (mi) };



    CBR (hwnd != nullptr);
    BAIL_OUT_IF (deltaPx == 0, S_OK);

    ok = GetWindowRect (hwnd, &window) != FALSE;
    CBR (ok);

    widthPx = (window.right - window.left) + deltaPx;
    left    = window.left - deltaPx / 2;
    monitor = MonitorFromWindow (hwnd, MONITOR_DEFAULTTONEAREST);

    if (monitor != nullptr && GetMonitorInfoW (monitor, &mi))
    {
        widthPx = std::min (widthPx, (int) (mi.rcWork.right - mi.rcWork.left));
        left    = std::clamp (left, (int) mi.rcWork.left, (int) mi.rcWork.right - widthPx);
    }

    ok = SetWindowPos (hwnd, nullptr, left, window.top, widthPx, window.bottom - window.top,
                       SWP_NOZORDER | SWP_NOACTIVATE) != FALSE;
    CBR (ok);

Error:
    return hr;
}
