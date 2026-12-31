#include "Pch.h"

#include "Widgets/DxuiWalkthrough.h"
#include "Core/DxuiDpiScaler.h"
#include "Core/DxuiEvents.h"
#include "Render/IDxuiPainter.h"
#include "Render/IDxuiTextRenderer.h"
#include "Theme/DxuiTheme.h"
#include "Theme/IDxuiTheme.h"





static constexpr float     s_kPadDip      = 16.0f;
static constexpr float     s_kIconDip     = 96.0f;
static constexpr float     s_kGapDip      = 28.0f;
static constexpr float     s_kTailHalfDip = 12.0f;
static constexpr float     s_kTitleDip    = 16.0f;
static constexpr float     s_kBodyDip     = 13.0f;
static constexpr float     s_kSpaceDip    = 34.0f;     // two body lines above the buttons
static constexpr float     s_kButtonWDip  = 84.0f;
static constexpr float     s_kLaterWDip   = 128.0f;
static constexpr float     s_kButtonHDip  = 28.0f;
static constexpr float     s_kOutlineDip  = 2.0f;
static constexpr float     s_kTitleLines  = 1.6f;
static constexpr uint32_t  s_kDimArgb     = 0xA0000000u;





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
    m_later.SetOnClick ([this] () { Later(); });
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

        NotifyStep();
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
//  DxuiWalkthrough::Later
//
//  Closes the walkthrough and calls the later handler, not the closed
//  handler. Does nothing without a later handler.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWalkthrough::Later()
{
    if (m_isOpen && m_onLater)
    {
        m_isOpen = false;
        m_step   = 0;

        NotifyStep();
        m_onLater();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough::Back
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWalkthrough::Back()
{
    if (m_isOpen && m_step > 0)
    {
        m_step--;
        NotifyStep();
    }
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
        NotifyStep();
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

    NotifyStep();

    if (m_onClosed)
    {
        m_onClosed (atLastStep);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough::NotifyStep
//
//  Calls the step handler with the current step's area, or with kNoArea
//  once the walkthrough is closed.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWalkthrough::NotifyStep()
{
    if (m_onStep)
    {
        m_onStep (m_isOpen ? GetArea() : DxuiWalkthroughStep::kNoArea);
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
        const DxuiWalkthroughStep  & step = m_steps[std::clamp (m_step, 0, GetCount() - 1)];

        PaintCard (text, theme, scaler, windowPx);

        m_next.SetLabel   (!step.nextLabel.empty() ? step.nextLabel : IsLastStep() ? std::wstring (L"Done") : std::wstring (L"Next"));
        m_close.SetLabel  (!step.closeLabel.empty() ? step.closeLabel : std::wstring (L"Close"));
        m_back.SetEnabled (m_step > 0);
        m_next.SetVariant (m_isBusy ? DxuiButton::Variant::Default : DxuiButton::Variant::Primary);

        m_close.Layout (m_closePx, scaler);
        m_back.Layout  (m_backPx,  scaler);
        m_next.Layout  (m_nextPx,  scaler);
        m_later.Layout (m_laterPx, scaler);

        painter.FlushLayer();

        if (m_isCardHidden)
        {
            return;
        }

        for (DxuiButton * button : { &m_close, &m_back, &m_next })
        {
            if (button != &m_back || !step.isIntro)
            {
                button->Paint (painter, text, theme);
            }
        }

        if (HasLater())
        {
            m_later.Paint (painter, text, theme);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough::PaintCard
//
//  The window dimmed in four bands around the area, an outline around it,
//  then the card: the title, the step count, and the text. Close, Remind me
//  later, Back, and Next go along the bottom, in the rectangles GetButtonRect returns. Drawn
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
    float                        width   = scaler.ToPxf (HasLater() ? kCardWidthLaterDip : kCardWidthDip);
    float                        buttonW = scaler.ToPxf (s_kButtonWDip);
    float                        laterW  = scaler.ToPxf (s_kLaterWDip);
    float                        buttonH = scaler.ToPxf (s_kButtonHDip);
    float                        titleH  = scaler.ToPxf (s_kTitleDip) * s_kTitleLines;
    float                        iconW   = step.icon && !step.icon->bgraPremul.empty() ? scaler.ToPxf (s_kIconDip) + pad : 0.0f;
    float                        bodyW   = 0.0f;
    float                        bodyH   = 0.0f;
    float                        line    = scaler.ToPxf (s_kOutlineDip);
    int                          first   = (!m_steps.empty() && m_steps[0].isIntro) ? 1 : 0;
    std::wstring                 count   = step.isIntro ? std::wstring() : std::format (L"{} of {}", m_step + 1 - first, m_steps.size() - first);
    RECT                         card    = {};
    RECT                         target  = {};
    float                        x       = 0.0f;
    float                        y       = 0.0f;



    text.MeasureStringWrapped (step.body.c_str(), scaler.ToPxf (s_kBodyDip), DxuiTheme::kBodyFace, width - 2 * pad, bodyW, bodyH);

    if (hasArea && !m_isOutlineHidden)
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

    if (m_isCardHidden)
    {
        m_closePx = {};
        m_nextPx  = {};
        m_backPx  = {};
        m_laterPx = {};
        return;
    }

    //  The card is level with the target the host returns inside the area,
    //  or else with the middle of the area.
    if (hasArea && m_tipFn)
    {
        target = m_tipFn (GetArea());
    }

    card = PlaceCard (windowPx, hasArea ? areaPx : RECT {}, static_cast<int> (width + iconW), static_cast<int> (pad * 3 + std::max (titleH + bodyH, iconW - pad) + scaler.ToPxf (s_kSpaceDip) + buttonH), static_cast<int> (scaler.ToPxf (s_kGapDip)),
                      IsRectEmpty (&target) ? &areaPx : &target);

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

    if (hasArea)
    {
        PaintTail (text, theme, scaler, card, hole, IsRectEmpty (&target) ? hole : target);
    }

    x = card.left + pad + iconW;
    y = card.top + pad;

    if (iconW > 0.0f)
    {
        HRESULT  hr = text.DrawIconBitmap (step.icon->bgraPremul.data(), step.icon->width, step.icon->height, card.left + pad, y, iconW - pad, iconW - pad);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    text.DrawString (step.title.c_str(), x, y, width - 2 * pad, titleH, theme.HeadingForeground(), scaler.ToPxf (s_kTitleDip), DxuiTheme::kBodyFace,
                     DxuiTextHAlign::Left, DxuiTextVAlign::Top, DxuiFontWeight::SemiBold, false);
    text.DrawString (count.c_str(), x, y, width - 2 * pad, titleH, theme.ForegroundMuted(), scaler.ToPxf (s_kBodyDip), DxuiTheme::kBodyFace,
                     DxuiTextHAlign::Right, DxuiTextVAlign::Top, DxuiFontWeight::Normal, false);
    text.DrawString (step.body.c_str(), x, y + titleH, width - 2 * pad, bodyH + pad, theme.Foreground(), scaler.ToPxf (s_kBodyDip), DxuiTheme::kBodyFace,
                     DxuiTextHAlign::Left, DxuiTextVAlign::Top, DxuiFontWeight::Normal, true);

    x         = card.left + pad;
    y         = card.bottom - pad - buttonH;
    m_closePx = { static_cast<LONG> (x), static_cast<LONG> (y), static_cast<LONG> (x + buttonW), static_cast<LONG> (y + buttonH) };
    m_nextPx  = { static_cast<LONG> (card.right - pad - (step.nextLabel.empty() ? buttonW : laterW)), static_cast<LONG> (y), static_cast<LONG> (card.right - pad), static_cast<LONG> (y + buttonH) };
    m_backPx  = { static_cast<LONG> (m_nextPx.left - pad / 2 - buttonW), static_cast<LONG> (y), static_cast<LONG> (m_nextPx.left - pad / 2), static_cast<LONG> (y + buttonH) };
    m_laterPx = {};

    if (HasLater())
    {
        m_laterPx = { static_cast<LONG> (m_closePx.right + pad / 2), static_cast<LONG> (y), static_cast<LONG> (m_closePx.right + pad / 2 + laterW), static_cast<LONG> (y + buttonH) };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough::PaintTail
//
//  A speech bubble's tail: a triangle whose base lies on the card's edge
//  facing the area, opposite the middle of the target where it can be, and
//  whose tip touches the area's edge, in line with the target. The target is
//  the area unless the host's tip source returns part of it. The base is one pixel inside the card, so
//  the card's border under it is covered and the tail joins the card. A
//  card not beside the area is drawn without a tail.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWalkthrough::PaintTail (IDxuiTextRenderer & text, const IDxuiTheme & theme, const DxuiDpiScaler & scaler, const RECT & card, const RECT & area, const RECT & target)
{
    float       half      = scaler.ToPxf (s_kTailHalfDip);
    bool        isRight   = card.left >= area.right;
    bool        isLeft    = card.right <= area.left;
    bool        isBelow   = card.top >= area.bottom;
    bool        isAbove   = card.bottom <= area.top;
    float       mid       = 0.0f;
    float       tip       = 0.0f;
    float       base      = 0.0f;
    DxuiPointF  points[3] = {};



    float  center = (target.top + target.bottom) / 2.0f;
    float  edge   = isRight ? static_cast<float> (area.right) : static_cast<float> (area.left);



    if ((isRight || isLeft) && (center > card.bottom + 4 * half || center < card.top - 4 * half))
    {
        //  A target well past the card's bottom or top: the base is on that
        //  edge, at the corner nearest the area, so the tail isn't a sliver.
        mid       = isRight ? card.left + 3 * half : card.right - 3 * half;
        base      = (center > card.bottom) ? card.bottom - 1.0f : card.top + 1.0f;
        points[0] = { mid - half, base };
        points[1] = { edge, center };
        points[2] = { mid + half, base };
    }
    else if (isRight || isLeft)
    {
        mid       = std::clamp ((target.top + target.bottom) / 2.0f, card.top + 2 * half, std::max (card.bottom - 2 * half, card.top + 2 * half));
        tip       = (center > card.bottom || center < card.top) ? center : std::clamp (mid, static_cast<float> (target.top), static_cast<float> (target.bottom));
        base      = isRight ? card.left + 1.0f : card.right - 1.0f;
        points[0] = { base, mid - half };
        points[1] = { isRight ? static_cast<float> (area.right) : static_cast<float> (area.left), tip };
        points[2] = { base, mid + half };
    }
    else if (isBelow || isAbove)
    {
        mid       = std::clamp ((target.left + target.right) / 2.0f, card.left + 2 * half, std::max (card.right - 2 * half, card.left + 2 * half));
        tip       = std::clamp (mid, static_cast<float> (target.left), static_cast<float> (target.right));
        base      = isBelow ? card.top + 1.0f : card.bottom - 1.0f;
        points[0] = { mid - half, base };
        points[1] = { tip, isBelow ? static_cast<float> (area.bottom) : static_cast<float> (area.top) };
        points[2] = { mid + half, base };
    }

    if (isRight || isLeft || isBelow || isAbove)
    {
        text.FillPolygon (points, std::size (points), theme.BackgroundElevated());
        text.DrawLine    (points[0].x, points[0].y, points[1].x, points[1].y, 1.0f, theme.Border());
        text.DrawLine    (points[1].x, points[1].y, points[2].x, points[2].y, 1.0f, theme.Border());
    }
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
        case DxuiWalkthroughButton::Later: rect = m_laterPx; break;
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
    else if (PtInRect (&m_laterPx, pointPx) && HasLater())
    {
        button = DxuiWalkthroughButton::Later;
    }
    else if (PtInRect (&m_backPx, pointPx) && m_step > 0 && !m_steps[m_step].isIntro)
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
//  other control. A release of the mouse's back button steps back, and one of
//  its forward button steps on. On the last step the forward button does
//  nothing, because Done closes the walkthrough.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiWalkthrough::OnMouse (const DxuiMouseEvent & ev)
{
    bool  isHandled = m_isOpen;
    bool  isSide    = ev.button == DxuiMouseButton::Back || ev.button == DxuiMouseButton::Forward;
    bool  isRelease = ev.kind == DxuiMouseEventKind::Up;



    if (isHandled && isSide && isRelease && ev.button == DxuiMouseButton::Back)
    {
        Back();
    }
    else if (isHandled && isSide && isRelease && !IsLastStep())
    {
        Next();
    }
    else if (isHandled && !isSide)
    {
        for (DxuiButton * button : { &m_close, &m_back, &m_next })
        {
            button->OnMouse (ev);
        }

        if (HasLater())
        {
            m_later.OnMouse (ev);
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

RECT DxuiWalkthrough::PlaceCard (const RECT & windowPx, const RECT & areaPx, int widthPx, int heightPx, int gapPx, const RECT * levelWith)
{
    int   midX     = (windowPx.left + windowPx.right - widthPx) / 2;
    int   midY     = (windowPx.top + windowPx.bottom - heightPx) / 2;
    RECT  centered = { midX, midY, midX + widthPx, midY + heightPx };
    RECT  placed   = centered;
    int   wantY    = levelWith != nullptr ? static_cast<int> ((levelWith->top + levelWith->bottom - heightPx) / 2) : static_cast<int> (areaPx.top);
    int   y        = std::clamp (wantY, static_cast<int> (windowPx.top) + gapPx, static_cast<int> (windowPx.bottom) - heightPx - gapPx);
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
