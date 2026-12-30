#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalNoticeInfobar
//
//  The infobar across the top of the debugger window about a Pascal listing: its
//  text and a close button. The text comes with each snapshot, and a text that was
//  closed is hidden until another one takes its place, so a program that is run
//  again has no second infobar.
//
//  The controls are in the window's tree, so the button is in the tab order while
//  the infobar is up.
//
////////////////////////////////////////////////////////////////////////////////

class PascalNoticeInfobar
{
public:
    using ChangedFn = std::function<void()>;

    PascalNoticeInfobar (DxuiPanel & parent, ChangedFn onChanged);

    //  True when the infobar appeared, went away, or has another text.
    bool           Apply          (const std::string & text);
    int            Place          (const RECT & area, const DxuiDpiScaler & scaler);
    bool           IsShown        () const { return m_bar->IsVisible(); }
    bool           OwnsControl    (const IDxuiControl * control) const;
    bool           RouteMouse     (const DxuiMouseEvent & ev);

    //  The close button when it is under the point, or null.
    DxuiButton   * GetButtonAt    (POINT atDip) const;
    DxuiInfoBar  * GetBar         () const { return m_bar; }
    DxuiButton   * GetCloseButton () const { return m_closeButton; }

private:
    static constexpr float  kButtonHeightDip = 26.0f;
    static constexpr float  kCloseWidthDip   = 26.0f;
    static constexpr float  kGapDip          = 8.0f;
    static constexpr float  kEdgeDip         = 10.0f;
    static constexpr float  kBandPadDip      = 4.0f;

    void  SetShown       (bool isShown);
    void  OnCloseClicked ();

    DxuiInfoBar  * m_bar         = nullptr;
    DxuiButton   * m_closeButton = nullptr;
    std::string    m_text;
    std::string    m_closed;        // the text that was up when the button was clicked
    ChangedFn      m_onChanged;
};
