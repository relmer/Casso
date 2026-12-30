#pragma once

#include "Pch.h"
#include "Core/IDxuiControl.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Radio  +  DxuiRadioGroup
//
//  Pure-logic mutually-exclusive option set. Each `Radio` is a small
//  immutable record (rect + label) owned by the surrounding
//  `DxuiRadioGroup`; the group tracks which index is currently selected
//  and routes mouse / keyboard / focus state to the active option.
//
//  Keyboard contract on the focused group:
//      Left  / Up   -> select previous (wraps)
//      Right / Down -> select next     (wraps)
//      Space        -> select the first option when none is
//      Enter        -> commit (no-op when no change handler)
//
////////////////////////////////////////////////////////////////////////////////

struct DxuiRadioOption
{
    RECT          rect = {};
    std::wstring  label;

    // Optional second line, drawn under the label in the muted foreground.
    // For option sets whose labels cannot carry their own meaning -- where
    // the choice is between things the user has no prior name for, and a
    // one-word label would just be a token to guess at.
    //
    // Empty leaves the option exactly as it was: label alone, centered in
    // the option's rect. A described option needs a taller rect, which the
    // caller supplies; the widget splits what it is given rather than
    // growing to fit, because the caller owns the layout.
    std::wstring  description;

    // Optional text after the label on its line, muted and in the monospace
    // face, such as an example of what the option produces.
    std::wstring  sample;

    // False grays the option out: it can't be clicked or arrowed to, and its
    // button, label and description are drawn in the disabled color.
    bool          enabled = true;
};


class DxuiRadioGroup : public IDxuiControl
{
public:
    using ChangeFn = std::function<void (int newIndex)>;

    static constexpr float  s_kBoxSizeDip   = 16.0f;
    static constexpr float  s_kDotInsetDip  = 4.0f;
    static constexpr float  s_kLabelGapDip  = 6.0f;
    static constexpr float  s_kFontDip      = 13.0f;

    // The first line of an option with a description. The label sits in this band, the
    // BUTTON CENTERS ON IT, and the description gets whatever the caller's
    // rect has left over. Centering the button on the whole box instead would
    // float it down beside the description, pointing at neither line.
    static constexpr float  s_kLabelLineDip = 20.0f;

    // An option's height at `widthPx`: its label's line, and any
    // description wrapped beside the button.
    static int  MeasureOptionHeightPx (const DxuiRadioOption & option, int widthPx, const DxuiDpiScaler & scaler);

    DxuiRadioGroup() { m_focusable = true; }
    ~DxuiRadioGroup() override = default;

    void  SetOptions (std::vector<DxuiRadioOption> options) { m_options = std::move (options); }
    void  SetSelected (int index);
    void  SetEnabled  (bool enabled) { IDxuiControl::SetEnabled (enabled); m_enabled = enabled; }
    void  SetFocused  (bool focused) { m_focused = focused; }
    void  SetOnChange (ChangeFn fn)  { m_change = std::move (fn); }

    const std::vector<DxuiRadioOption> & GetOptions    () const { return m_options;  }
    int                              GetSelected   () const { return m_selected; }
    bool                             IsEnabled     () const { return m_enabled;  }
    bool                             IsFocused     () const { return m_focused;  }
    int                              GetHoverIndex () const { return m_hover;    }

    int   HitTest        (int x, int y) const;
    int   GetLabelLeft   (int index) const;
    int   GetLabelRight  (int index, IDxuiTextRenderer & text) const;
    void  SetMouseHover  (int x, int y);
    bool  OnLButtonDown  (int x, int y);
    bool  OnLButtonUp    (int x, int y);
    bool  OnKey          (WPARAM vk);

    //
    //  IDxuiControl overrides — additive shims for DxuiPanel trees.
    //
    void                Layout            (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool                OnMouse           (const DxuiMouseEvent & ev) override;
    bool                OnKey             (const DxuiKeyEvent   & ev) override;
    void                OnFocusChanged    (bool focused) override { SetFocused (focused); }
    std::wstring        GetAccessibleName () const override;
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Radio; }

private:
    static constexpr float  kBoxSizeDip  = 16.0f;
    static constexpr float  kLabelGapDip = 6.0f;
    static constexpr float  kFontDip     = 13.0f;

    void  Commit (int newIndex);


    std::vector<DxuiRadioOption>  m_options;
    ChangeFn                      m_change;
    int                           m_selected   = -1;
    int                           m_hover      = -1;
    int                           m_pressedIdx = -1;
    bool                          m_enabled    = true;
    bool                          m_focused    = false;
    DxuiDpiScaler                 m_scaler;
};
