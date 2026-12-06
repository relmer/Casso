#include "Pch.h"

#include "Widgets/DxuiWalkthrough.h"
#include "Core/DxuiDpiScaler.h"
#include "Core/DxuiEvents.h"
#include "Render/IDxuiPainter.h"
#include "Render/IDxuiTextRenderer.h"
#include "Theme/DxuiTheme.h"
#include "Theme/IDxuiTheme.h"





static constexpr float     s_kPadDip     = 16.0f;
static constexpr float     s_kGapDip     = 12.0f;
static constexpr float     s_kTitleDip   = 16.0f;
static constexpr float     s_kBodyDip    = 13.0f;
static constexpr float     s_kButtonWDip = 84.0f;
static constexpr float     s_kButtonHDip = 28.0f;
static constexpr float     s_kOutlineDip = 2.0f;
static constexpr float     s_kTitleLines = 1.6f;
static constexpr uint32_t  s_kDimArgb    = 0xA0000000u;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough::DxuiWalkthrough
//
////////////////////////////////////////////////////////////////////////////////

DxuiWalkthrough::DxuiWalkthrough()
{
    m_next.SetVariant (DxuiButton::Variant::Primary);

    m_close.SetOnClick ([this] () { Close(); });
    m_back.SetOnClick  ([this] () { Back();  });
    m_next.SetOnClick  ([this] () { Next();  });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough::Open
//
//  Opens at the first step. An empty list changes nothing. Opening while
//  open replaces the steps without calling the closed handler.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWalkthrough::Open (std::vector<DxuiWalkthroughStep> steps)
{
    if (!steps.empty())
    {
        m_steps  = std::move (steps);
        m_isOpen = true;
        m_step   = 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough::Close
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWalkthrough::Close()
{
    if (m_isOpen)
    {
        Finish (false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough::Back
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWalkthrough::Back()
{
    m_step = std::max (m_step - 1, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough::Next
//
//  Steps on, or on the last step closes the walkthrough.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWalkthrough::Next()
{
    if (m_isOpen && IsLastStep())
    {
        Finish (true);
    }
    else if (m_isOpen)
    {
        m_step++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough::Finish
//
//  Closes the walkthrough, returns it to its first step, and calls the
//  closed handler last, so the handler can open another walkthrough.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWalkthrough::Finish (bool atLastStep)
{
    m_isOpen = false;
    m_step   = 0;

    if (m_onClosed)
    {
        m_onClosed (atLastStep);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough::GetArea
//
////////////////////////////////////////////////////////////////////////////////

int DxuiWalkthrough::GetArea() const
{
    return m_steps.empty() ? DxuiWalkthroughStep::kNoArea : m_steps[std::clamp (m_step, 0, GetCount() - 1)].area;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough::GetAreaPx
//
//  The current step's area from the host, or an empty rectangle for a step
//  with no area.
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiWalkthrough::GetAreaPx() const
{
    int   area = GetArea();
    RECT  rect = {};



    if (area != DxuiWalkthroughStep::kNoArea && m_areaFn)
    {
        rect = m_areaFn (area);
    }

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough::Paint
//
//  The card, then the layer flushed so the buttons cover it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWalkthrough::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const DxuiDpiScaler & scaler, const RECT & windowPx)
{
    if (m_isOpen)
    {
        PaintCard (text, theme, scaler, windowPx);

        m_next.SetLabel   (IsLastStep() ? L"Done" : L"Next");
        m_back.SetEnabled (m_step > 0);

        m_close.Layout (m_closePx, scaler);
        m_back.Layout  (m_backPx,  scaler);
        m_next.Layout  (m_nextPx,  scaler);

        painter.FlushLayer();

        for (DxuiButton * button : { &m_close, &m_back, &m_next })
        {
            button->Paint (painter, text, theme);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough::PaintCard
//
//  The window dimmed in four bands around the area, an outline around it,
//  then the card: the title, the step count and the text. Close, Back and
//  Next go along the bottom, in the rectangles GetButtonRect returns. Drawn
//  with the text renderer's FillRect and DrawString, which draw in order
//  with the window's text, so the dimming covers that text too.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWalkthrough::PaintCard (IDxuiTextRenderer & text, const IDxuiTheme & theme, const DxuiDpiScaler & scaler, const RECT & windowPx)
{
    const DxuiWalkthroughStep &  step    = m_steps[std::clamp (m_step, 0, GetCount() - 1)];
    RECT                         areaPx  = GetAreaPx();
    bool                         hasArea = !IsRectEmpty (&areaPx);
    RECT                         hole    = hasArea ? areaPx : RECT { windowPx.left, windowPx.top, windowPx.left, windowPx.top };
    float                        pad     = scaler.ToPxf (s_kPadDip);
    float                        width   = scaler.ToPxf (kCardWidthDip);
    float                        buttonW = scaler.ToPxf (s_kButtonWDip);
    float                        buttonH = scaler.ToPxf (s_kButtonHDip);
    float                        titleH  = scaler.ToPxf (s_kTitleDip) * s_kTitleLines;
    float                        bodyW   = 0.0f;
    float                        bodyH   = 0.0f;
    float                        line    = scaler.ToPxf (s_kOutlineDip);
    std::wstring                 count   = std::format (L"{} of {}", m_step + 1, m_steps.size());
    RECT                         card    = {};
    float                        x       = 0.0f;
    float                        y       = 0.0f;



    text.MeasureStringWrapped (step.body.c_str(), scaler.ToPxf (s_kBodyDip), DxuiTheme::kBodyFace, width - 2 * pad, bodyW, bodyH);

    if (hasArea)
    {
        text.FillRect (static_cast<float> (windowPx.left), static_cast<float> (windowPx.top), static_cast<float> (windowPx.right - windowPx.left),
                       static_cast<float> (hole.top - windowPx.top), s_kDimArgb);
        text.FillRect (static_cast<float> (windowPx.left), static_cast<float> (hole.bottom), static_cast<float> (windowPx.right - windowPx.left),
                       static_cast<float> (windowPx.bottom - hole.bottom), s_kDimArgb);
        text.FillRect (static_cast<float> (windowPx.left), static_cast<float> (hole.top), static_cast<float> (hole.left - windowPx.left),
                       static_cast<float> (hole.bottom - hole.top), s_kDimArgb);
        text.FillRect (static_cast<float> (hole.right), static_cast<float> (hole.top), static_cast<float> (windowPx.right - hole.right),
                       static_cast<float> (hole.bottom - hole.top), s_kDimArgb);

        for (float edge : { static_cast<float> (hole.top), static_cast<float> (hole.bottom) - line })
        {
            text.FillRect (static_cast<float> (hole.left), edge, static_cast<float> (hole.right - hole.left), line, theme.Accent());
        }

        for (float edge : { static_cast<float> (hole.left), static_cast<float> (hole.right) - line })
        {
            text.FillRect (edge, static_cast<float> (hole.top), line, static_cast<float> (hole.bottom - hole.top), theme.Accent());
        }
    }
    else
    {
        text.FillRect (static_cast<float> (windowPx.left), static_cast<float> (windowPx.top), static_cast<float> (windowPx.right - windowPx.left),
                       static_cast<float> (windowPx.bottom - windowPx.top), s_kDimArgb);
    }

    card = PlaceCard (windowPx, hasArea ? areaPx : RECT {}, static_cast<int> (width), static_cast<int> (pad * 3 + titleH + bodyH + buttonH), static_cast<int> (scaler.ToPxf (s_kGapDip)));

    text.FillRect (static_cast<float> (card.left), static_cast<float> (card.top), static_cast<float> (card.right - card.left), static_cast<float> (card.bottom - card.top),
                   theme.BackgroundElevated());

    for (float edge : { static_cast<float> (card.top), static_cast<float> (card.bottom) - 1.0f })
    {
        text.FillRect (static_cast<float> (card.left), edge, static_cast<float> (card.right - card.left), 1.0f, theme.Border());
    }

    for (float edge : { static_cast<float> (card.left), static_cast<float> (card.right) - 1.0f })
    {
        text.FillRect (edge, static_cast<float> (card.top), 1.0f, static_cast<float> (card.bottom - card.top), theme.Border());
    }

    x = card.left + pad;
    y = card.top + pad;

    text.DrawString (step.title.c_str(), x, y, width - 2 * pad, titleH, theme.HeadingForeground(), scaler.ToPxf (s_kTitleDip), DxuiTheme::kBodyFace,
                     DxuiTextHAlign::Left, DxuiTextVAlign::Top, DxuiFontWeight::SemiBold, false);
    text.DrawString (count.c_str(), x, y, width - 2 * pad, titleH, theme.ForegroundMuted(), scaler.ToPxf (s_kBodyDip), DxuiTheme::kBodyFace,
                     DxuiTextHAlign::Right, DxuiTextVAlign::Top, DxuiFontWeight::Normal, false);
    text.DrawString (step.body.c_str(), x, y + titleH, width - 2 * pad, bodyH + pad, theme.Foreground(), scaler.ToPxf (s_kBodyDip), DxuiTheme::kBodyFace,
                     DxuiTextHAlign::Left, DxuiTextVAlign::Top, DxuiFontWeight::Normal, true);

    y         = card.bottom - pad - buttonH;
    m_closePx = { static_cast<LONG> (x), static_cast<LONG> (y), static_cast<LONG> (x + buttonW), static_cast<LONG> (y + buttonH) };
    m_nextPx  = { static_cast<LONG> (card.right - pad - buttonW), static_cast<LONG> (y), static_cast<LONG> (card.right - pad), static_cast<LONG> (y + buttonH) };
    m_backPx  = { static_cast<LONG> (m_nextPx.left - pad / 2 - buttonW), static_cast<LONG> (y), static_cast<LONG> (m_nextPx.left - pad / 2), static_cast<LONG> (y + buttonH) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough::GetButtonRect
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiWalkthrough::GetButtonRect (DxuiWalkthroughButton button) const
{
    RECT  rect = {};



    switch (button)
    {
        case DxuiWalkthroughButton::Back:  rect = m_backPx;  break;
        case DxuiWalkthroughButton::Next:  rect = m_nextPx;  break;
        case DxuiWalkthroughButton::Close: rect = m_closePx; break;
        case DxuiWalkthroughButton::None:                    break;
    }

    return rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough::HitTest
//
////////////////////////////////////////////////////////////////////////////////

DxuiWalkthroughButton DxuiWalkthrough::HitTest (POINT pointPx) const
{
    DxuiWalkthroughButton  button = DxuiWalkthroughButton::None;



    if (PtInRect (&m_closePx, pointPx))
    {
        button = DxuiWalkthroughButton::Close;
    }
    else if (PtInRect (&m_backPx, pointPx) && m_step > 0)
    {
        button = DxuiWalkthroughButton::Back;
    }
    else if (PtInRect (&m_nextPx, pointPx))
    {
        button = DxuiWalkthroughButton::Next;
    }

    return button;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough::OnMouse
//
//  While the walkthrough is open, mouse events go to its buttons and to no
//  other control.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiWalkthrough::OnMouse (const DxuiMouseEvent & ev)
{
    bool  isHandled = m_isOpen;



    if (isHandled)
    {
        for (DxuiButton * button : { &m_close, &m_back, &m_next })
        {
            button->OnMouse (ev);
        }
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough::OnKey
//
//  While the walkthrough is open: Escape closes it, Left steps back, and
//  Right or Enter steps on. It takes every key.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiWalkthrough::OnKey (const DxuiKeyEvent & ev)
{
    bool  isHandled = m_isOpen;



    if (isHandled && ev.kind == DxuiKeyEventKind::Down)
    {
        switch (ev.vk)
        {
            case VK_ESCAPE: Close(); break;
            case VK_LEFT:   Back();  break;
            case VK_RIGHT:
            case VK_RETURN: Next();  break;
            default:                 break;
        }
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough::PlaceCard
//
//  Beside the area where the card fits, in the order right, left, below and
//  above, else in the middle of the window.
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiWalkthrough::PlaceCard (const RECT & windowPx, const RECT & areaPx, int widthPx, int heightPx, int gapPx)
{
    int   midX     = (windowPx.left + windowPx.right - widthPx) / 2;
    int   midY     = (windowPx.top + windowPx.bottom - heightPx) / 2;
    RECT  centered = { midX, midY, midX + widthPx, midY + heightPx };
    RECT  placed   = centered;
    int   y        = std::clamp (static_cast<int> (areaPx.top), static_cast<int> (windowPx.top) + gapPx, static_cast<int> (windowPx.bottom) - heightPx - gapPx);
    int   x        = std::clamp (static_cast<int> (areaPx.left), static_cast<int> (windowPx.left) + gapPx, static_cast<int> (windowPx.right) - widthPx - gapPx);



    if (IsRectEmpty (&areaPx))
    {
        placed = centered;
    }
    else if (areaPx.right + gapPx + widthPx <= windowPx.right - gapPx)
    {
        placed = { areaPx.right + gapPx, y, areaPx.right + gapPx + widthPx, y + heightPx };
    }
    else if (areaPx.left - gapPx - widthPx >= windowPx.left + gapPx)
    {
        placed = { areaPx.left - gapPx - widthPx, y, areaPx.left - gapPx, y + heightPx };
    }
    else if (areaPx.bottom + gapPx + heightPx <= windowPx.bottom - gapPx)
    {
        placed = { x, areaPx.bottom + gapPx, x + widthPx, areaPx.bottom + gapPx + heightPx };
    }
    else if (areaPx.top - gapPx - heightPx >= windowPx.top + gapPx)
    {
        placed = { x, areaPx.top - gapPx - heightPx, x + widthPx, areaPx.top - gapPx };
    }

    return placed;
}
