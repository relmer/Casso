#pragma once

#include "Pch.h"
#include "Core/DxuiIconImage.h"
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

    //  A welcome card ahead of the steps has no step count or Back. The
    //  labels, when set, replace Close and Next on its card.
    bool          isIntro = false;
    std::wstring  closeLabel;
    std::wstring  nextLabel;

    //  A picture at the card's left, such as an app's icon on a welcome card.
    std::shared_ptr<const DxuiIconImage>  icon;

    //  A picture under the text, drawn by the host across the text's width
    //  in a rectangle pictureHeightDip tall.
    using PaintPictureFn = std::function<void (IDxuiTextRenderer & text, const IDxuiTheme & theme, const DxuiDpiScaler & scaler, const RECT & rectPx)>;

    PaintPictureFn  paintPicture;
    float           pictureHeightDip = 0.0f;
};


enum class DxuiWalkthroughButton
{
    None,
    Back,
    Next,
    Close,
    Later,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWalkthrough
//
//  A series of cards over a window, each beside the area of the window its
//  step is about, with the rest of the window dimmed. The host supplies the
//  steps and a function that returns each area's rectangle in pixels, and
//  passes the walkthrough to DxuiWindow::SetWalkthrough, which paints it over
//  everything else in the window and sends it every mouse and key event while
//  it is open. Tab and Shift+Tab move the focus between the card's buttons,
//  and Space or Enter presses the focused one. A host that sets a tip source aims the card's tail at
//  the rectangle it returns for an area, such as one item in a larger area.
//  A host that sets a later handler has a Show later button, which closes
//  the walkthrough and calls that handler in place of the closed handler.
//  Its Close button then reads Don't show again, since closing marks the
//  walkthrough seen.
//  The step handler is called with each step's area when the step is shown, and
//  with kNoArea when the walkthrough closes, so the host can set the window
//  up for a step.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiWalkthrough
{
public:
    using AreaFn   = std::function<RECT (int area)>;
    using ClosedFn = std::function<void (bool atLastStep)>;
    using LaterFn  = std::function<void ()>;
    using StepFn   = std::function<void (int area)>;
    using ChangeFn = std::function<void ()>;

    static constexpr float  kCardWidthDip      = 420.0f;
    static constexpr float  kCardWidthLaterDip = 504.0f;

    DxuiWalkthrough();
    DxuiWalkthrough (const DxuiWalkthrough &)             = delete;
    DxuiWalkthrough & operator= (const DxuiWalkthrough &) = delete;

    void  SetAreaSource (AreaFn areaFn)     { m_areaFn   = std::move (areaFn); }
    void  SetTipSource  (AreaFn tipFn)      { m_tipFn    = std::move (tipFn); }
    void  SetOnStep     (StepFn onStep)     { m_onStep   = std::move (onStep); }
    void  SetOnClosed   (ClosedFn onClosed) { m_onClosed = std::move (onClosed); }
    void  SetOnLater    (LaterFn onLater)   { m_onLater  = std::move (onLater); }

    //  Called each time the card changes: it opens, steps, or closes, or the
    //  focus moves to another button. DxuiWindow::SetWalkthrough sets it to
    //  repaint the window.
    void  SetOnChange   (ChangeFn onChange) { m_onChange = std::move (onChange); }

    //  While the host demonstrates a step: a hidden card isn't drawn, though
    //  the window is dimmed around the area, and a busy card's Next is drawn
    //  as a plain button rather than the default one. A busy walkthrough
    //  takes every event and acts only on Escape, which closes it.
    void  SetCardHidden    (bool hidden)    { m_isCardHidden    = hidden; }
    void  SetBusy          (bool busy)      { m_isBusy          = busy; }

    //  The whole window dimmed, with no outline, while the area isn't on
    //  screen yet; the card is placed beside it.
    void  SetOutlineHidden (bool hidden)    { m_isOutlineHidden = hidden; }

    void  Open  (std::vector<DxuiWalkthroughStep> steps);
    void  Close ();
    void  Later ();
    void  Back  ();
    void  Next  ();

    bool                                      IsOpen     () const { return m_isOpen; }
    int                                       GetStep    () const { return m_step; }
    const std::vector<DxuiWalkthroughStep>  & GetSteps   () const { return m_steps; }
    int                                       GetCount   () const { return static_cast<int> (m_steps.size()); }
    bool                                      IsLastStep () const { return m_step + 1 == GetCount(); }
    bool                                      HasLater   () const { return static_cast<bool> (m_onLater); }
    bool                                      IsBusy     () const { return m_isBusy; }
    int                                       GetArea    () const;

    //  The button with the keyboard focus, or None before Tab is pressed.
    DxuiWalkthroughButton  GetFocusedButton () const { return m_focus; }

    //  The Close button's label on a step: the step's closeLabel if set,
    //  else Don't show again beside Show later, else Close.
    std::wstring           GetCloseLabel    (const DxuiWalkthroughStep & step) const;

    RECT                   GetButtonRect (DxuiWalkthroughButton button) const;
    DxuiWalkthroughButton  HitTest       (POINT pointPx) const;

    void  Paint     (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const DxuiDpiScaler & scaler, const RECT & windowPx);
    void  PaintCard (IDxuiTextRenderer & text, const IDxuiTheme & theme, const DxuiDpiScaler & scaler, const RECT & windowPx);
    void  PaintTail (IDxuiTextRenderer & text, const IDxuiTheme & theme, const DxuiDpiScaler & scaler, const RECT & card, const RECT & area, const RECT & target);
    bool  OnMouse   (const DxuiMouseEvent & ev);
    bool  OnKey     (const DxuiKeyEvent & ev);

    static RECT  PlaceCard (const RECT & windowPx, const RECT & areaPx, int widthPx, int heightPx, int gapPx, const RECT * levelWith = nullptr);

private:
    void  Finish        (bool atLastStep);
    void  NotifyStep    ();
    void  NotifyChange  ();
    RECT  GetAreaPx     () const;
    bool  IsKeyButton   (DxuiWalkthroughButton button) const;
    void  MoveFocus     (bool forward);
    void  Press         (DxuiWalkthroughButton button);
    bool  OnBusyKey     (const DxuiKeyEvent & ev);

    DxuiButton *  GetButton (DxuiWalkthroughButton button);

    std::vector<DxuiWalkthroughStep>  m_steps;
    AreaFn                            m_areaFn;
    AreaFn                            m_tipFn;
    ClosedFn                          m_onClosed;
    LaterFn                           m_onLater;
    StepFn                            m_onStep;
    ChangeFn                          m_onChange;
    DxuiWalkthroughButton             m_focus           = DxuiWalkthroughButton::None;
    bool                              m_isOpen          = false;
    bool                              m_isCardHidden    = false;
    bool                              m_isBusy          = false;
    bool                              m_isOutlineHidden = false;
    int                               m_step            = 0;
    RECT                              m_backPx          = {};
    RECT                              m_nextPx          = {};
    RECT                              m_closePx         = {};
    RECT                              m_laterPx         = {};
    DxuiButton                        m_close           { L"Close" };
    DxuiButton                        m_back            { L"Back" };
    DxuiButton                        m_next            { L"Next" };
    DxuiButton                        m_later           { L"Show later" };
};
