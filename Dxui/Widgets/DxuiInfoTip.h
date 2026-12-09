#pragma once

#include "Pch.h"
#include "Core/IDxuiControl.h"
#include "Widgets/DxuiInfoBar.h"
#include "Widgets/DxuiTooltip.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoTip
//
//  A small "i" in a ring beside a setting. Its tooltip contains what the
//  setting's own label has no room for. It is a tab stop. Hovering opens the
//  tip at once, until the pointer moves off. A click, Enter or Space
//  opens it at once and pins it, with no time limit: it is up until a click
//  anywhere else, a change of focus, Escape, or a second click on the "i".
//  It tracks the pointer without consuming any move, so it can sit beside a
//  control without taking input from it.
//
//  One tip is pinned at a time. The window closes it on Escape before
//  Escape cancels a dialog, and on a press outside it.
//
//  The tip shows through a popup host when one is set, as a dropdown's menu
//  does, so it can extend past the page it sits on.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiInfoTip : public IDxuiControl
{
public:
    DxuiInfoTip  () { SetFocusable (true); }
    ~DxuiInfoTip () override;

    //  The pinned tip closed, if one is open; false when none was.
    static bool  CloseOpen ();

    //  The pinned tip closed unless the press at `pointDip` is on its "i",
    //  whose own click toggles it.
    static void  CloseOpenOutside (POINT pointDip);

    //  Close the pinned tip when the focus moves to any other control.
    static void  CloseOpenUnlessFocused (IDxuiControl * focused);

    void  SetText      (const std::wstring & text) { m_text = text; }

    //  The tip's text appears, unpinned, while the tip has the keyboard focus,
    //  as on hover. Off by default.
    void  SetShowsOnFocus (bool showsOnFocus) { m_showsOnFocus = showsOnFocus; }

    //  How serious the tip is, with the same levels as an info banner. Info
    //  is the gray "i"; a warning is the warning triangle in the warning
    //  color, and an error the error mark in the error color.
    void                   SetSeverity (DxuiInfoBar::Severity severity) { m_severity = severity; }
    DxuiInfoBar::Severity  GetSeverity () const                            { return m_severity; }

    bool  IsFocused    () const { return m_isFocused; }
    void  SetRect      (const RECT & rect)         { SetBounds (rect); }
    void  SetPopupHost (DxuiHwndSource * host)     { m_tooltip.SetPopupHost (host); }
    //  A grid under the text, one row of cells per row, its columns lined up.
    void  SetTable     (const std::vector<std::vector<std::wstring>> & rows) { m_tableRows = rows; }

    const std::wstring  & GetText    () const { return m_text; }
    const DxuiTooltip   & GetTooltip () const { return m_tooltip; }

    void  Layout         (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void  Paint          (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse        (const DxuiMouseEvent & ev) override;
    bool  OnKey          (const DxuiKeyEvent & ev) override;
    void  OnFocusChanged (bool focused) override;
    void  Tick           (int64_t nowMs) override { m_tooltip.Tick (nowMs); }

    std::wstring        GetAccessibleName () const override { return m_text; }
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Label; }

    static constexpr const wchar_t *  kGlyph        = L"\xE946";           // Segoe MDL2 Info: "i" in a ring
    static constexpr const wchar_t *  kWarningGlyph = L"\xE7BA";           // Segoe MDL2 Warning: a triangle
    static constexpr const wchar_t *  kErrorGlyph   = L"\xEA39";           // Segoe MDL2 ErrorBadge: an X in a ring
    static constexpr const wchar_t *  kGlyphFace = L"Segoe MDL2 Assets";
    static constexpr float            kGlyphDip  = 14.0f;

private:
    static int64_t  GetNowMs ();

    void          Open        ();
    void          Close       ();
    std::wstring  GetTipText  () const;

    static inline DxuiInfoTip * s_open = nullptr;

    std::wstring                            m_text;
    std::vector<std::vector<std::wstring>>  m_tableRows;
    DxuiTooltip                             m_tooltip;
    DxuiDpiScaler                           m_scaler;
    bool                                    m_isHovered    = false;
    bool                                    m_isFocused    = false;
    bool                                    m_showsOnFocus = false;

    DxuiInfoBar::Severity  m_severity = DxuiInfoBar::Severity::Info;
};
