#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexView
//
//  Block mode's hex and text panes: an editable hex view. A Ctrl+click on a
//  byte reports its offset, so a link there can be followed, a double-click
//  on a byte reports its offset, and Page Up, Page Down and Alt with an
//  arrow are reported before the view handles them.
//
////////////////////////////////////////////////////////////////////////////////

class BlockHexView : public DxuiHexView
{
public:
    using ClickFn    = std::function<void (uint64_t offset)>;
    using NavigateFn = std::function<bool (const DxuiKeyEvent & ev)>;

    void  SetOnClick    (ClickFn fn)    { m_onClick    = std::move (fn); }
    void  SetOnOpen     (ClickFn fn)    { m_onOpen     = std::move (fn); }
    void  SetOnNavigate (NavigateFn fn) { m_onNavigate = std::move (fn); }

    //  A theme the view paints with in place of its parent's, as the panel
    //  behind the bytes has; null for the parent's.
    void  SetPaintTheme (const IDxuiTheme * theme) { m_paintTheme = theme; }

    BlockHexView () { GetHostEdit().SetEditable (true); }

    bool  OnKey   (const DxuiKeyEvent & ev) override;
    bool  OnMouse (const DxuiMouseEvent & ev) override;
    void  Paint   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    ClickFn             m_onClick;
    ClickFn             m_onOpen;
    NavigateFn          m_onNavigate;
    const IDxuiTheme  * m_paintTheme = nullptr;
    uint64_t            m_pressAt    = 0;         // the byte the last press was on
    int64_t             m_pressMs    = 0;         // and when, for a double-click
};
