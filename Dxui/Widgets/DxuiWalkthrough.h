#pragma once

#include "Pch.h"
#include "Widgets/DxuiButton.h"

class  DxuiDpiScaler;
class  IDxuiPainter;
class  IDxuiTextRenderer;
class  IDxuiTheme;
struct DxuiKeyEvent;
struct DxuiMouseEvent;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthroughStep / DxuiWalkthroughButton
//
//  One card of a walkthrough: its title, its text, and the area of the
//  window it is about, as an id the host defines; and the card's buttons.
//
////////////////////////////////////////////////////////////////////////////////

struct DxuiWalkthroughStep
{
    static constexpr int  kNoArea = -1;

    int           area  = kNoArea;
    std::wstring  title;
    std::wstring  body;
};


enum class DxuiWalkthroughButton
{
    None,
    Back,
    Next,
    Close,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough
//
//  A series of cards over a window, each beside the area of the window its
//  step is about, with the rest of the window dimmed. The host supplies the
//  steps and a function that returns each area's rectangle in pixels, paints
//  the walkthrough after the rest of the window, and offers it every mouse
//  and key event first.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiWalkthrough
{
public:
    using AreaFn   = std::function<RECT (int area)>;
    using ClosedFn = std::function<void (bool atLastStep)>;

    static constexpr float  kCardWidthDip = 420.0f;

    DxuiWalkthrough();
    DxuiWalkthrough (const DxuiWalkthrough &)             = delete;
    DxuiWalkthrough & operator= (const DxuiWalkthrough &) = delete;

    void  SetAreaSource (AreaFn areaFn)     { m_areaFn   = std::move (areaFn); }
    void  SetOnClosed   (ClosedFn onClosed) { m_onClosed = std::move (onClosed); }

    void  Open  (std::vector<DxuiWalkthroughStep> steps);
    void  Close ();
    void  Back  ();
    void  Next  ();

    bool  IsOpen     () const { return m_isOpen; }
    int   GetStep    () const { return m_step; }
    int   GetCount   () const { return static_cast<int> (m_steps.size()); }
    bool  IsLastStep () const { return m_step + 1 == GetCount(); }
    int   GetArea    () const;

    RECT                   GetButtonRect (DxuiWalkthroughButton button) const;
    DxuiWalkthroughButton  HitTest       (POINT pointPx) const;

    void  Paint     (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const DxuiDpiScaler & scaler, const RECT & windowPx);
    void  PaintCard (IDxuiTextRenderer & text, const IDxuiTheme & theme, const DxuiDpiScaler & scaler, const RECT & windowPx);
    bool  OnMouse   (const DxuiMouseEvent & ev);
    bool  OnKey     (const DxuiKeyEvent & ev);

    static RECT  PlaceCard (const RECT & windowPx, const RECT & areaPx, int widthPx, int heightPx, int gapPx);

private:
    void  Finish    (bool atLastStep);
    RECT  GetAreaPx () const;

    std::vector<DxuiWalkthroughStep>  m_steps;
    AreaFn                            m_areaFn;
    ClosedFn                          m_onClosed;
    bool                              m_isOpen  = false;
    int                               m_step    = 0;
    RECT                              m_backPx  = {};
    RECT                              m_nextPx  = {};
    RECT                              m_closePx = {};
    DxuiButton                        m_close { L"Close" };
    DxuiButton                        m_back  { L"Back" };
    DxuiButton                        m_next  { L"Next" };
};
