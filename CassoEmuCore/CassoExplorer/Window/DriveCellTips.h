#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IDriveTipCells
//
//  The cells of a test's map or chart, for DriveCellTips: how many there are,
//  where each is drawn in pixels, and the text of its tooltip.
//
////////////////////////////////////////////////////////////////////////////////

class IDriveTipCells
{
public:
    virtual ~IDriveTipCells() = default;

    virtual int           GetTipCols () const = 0;
    virtual int           GetTipRows () const = 0;
    virtual RECT          GetTipRect (int col, int row) const = 0;
    virtual std::wstring  GetTipText (int col, int row) const = 0;

    //  The cell at a point, for cells that aren't rectangles. The default is
    //  the first cell whose rectangle has the point.
    virtual bool  TryFindTipCell (POINT point, int & outCol, int & outRow) const;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveCellTips
//
//  The tooltips of a map's or a chart's cells. The tip of the cell under the
//  pointer is shown at once and follows the pointer from cell to cell. With
//  the keyboard on the control, the arrow keys, Home, and End move a
//  selected cell, and its tip is shown. The control passes its events on,
//  and draws the selection with PaintSelection.
//
////////////////////////////////////////////////////////////////////////////////

class DriveCellTips
{
public:
    explicit DriveCellTips (const IDriveTipCells & cells) : m_cells (cells) {}
    ~DriveCellTips();

    static constexpr float  kSelectionDip       = 2.0f;
    static constexpr float  kSelectionRadiusDip = 2.0f;

    //  A rounded cell with a frame inside its edge.
    static void  PaintFramedCell (IDxuiPainter & painter, const RECT & cell, float radiusPx, float linePx, uint32_t frame, uint32_t fill);

    //  The popup host of the window, and the panel the control is in, whose
    //  viewport limits where the pointer counts.
    void  SetHost (DxuiHwndSource * popupHost, const DxuiScrollPanel * panel);

    void  Layout         (const DxuiDpiScaler & scaler);
    void  SetTheme       (const IDxuiTheme & theme) { m_tooltip.SetTheme (theme); }
    void  PaintSelection (IDxuiPainter & painter, const IDxuiTheme & theme, bool isCueShown);
    void  HandleMouse    (const DxuiMouseEvent & ev);
    bool  HandleKey      (const DxuiKeyEvent & ev);
    void  HandleFocus    (bool isFocused, bool isCueShown);

    //  The text of a tip that is shown, set again after the cells' data
    //  changed.
    void  Update ();
    void  Hide   ();

    //  The selected cell's text, for assistive technology.
    std::wstring  GetSelectedText () const;

    bool  IsFocused      () const { return m_isFocused; }
    int   GetSelectedCol () const { return m_selectedCol; }
    int   GetSelectedRow () const { return m_selectedRow; }
    bool  IsShown        () const { return m_shownCol >= 0; }

private:
    void  Show (int col, int row);

    const IDriveTipCells   & m_cells;
    const DxuiScrollPanel  * m_panel       = nullptr;
    DxuiTooltip              m_tooltip;
    DxuiDpiScaler            m_scaler;
    int                      m_shownCol    = -1;
    int                      m_shownRow    = -1;
    int                      m_selectedCol = 0;
    int                      m_selectedRow = 0;
    bool                     m_isFocused   = false;
};
