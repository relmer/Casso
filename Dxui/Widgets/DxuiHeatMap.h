#pragma once

#include "Pch.h"
#include "Core/IDxuiControl.h"
#include "Widgets/DxuiColorFade.h"
#include "Core/DxuiDpiScaler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHeatMap
//
//  A grid of cells, each colored by a value from 0 to 1: the theme's control
//  background at 0, its accent color at 1, and a blend between. A cell with
//  no value is filled with the theme's background. One cell is selected. A
//  click selects the cell under it, and the arrow keys, Home, End, Ctrl+Home
//  and Ctrl+End move the selection while the control has focus. The
//  selection callback is where a host updates a readout of the cell's value.
//  Setting a value invalidates the map and nothing else does: Paint clears
//  the flag unless a cell is partway through a fade, and the owner repaints
//  while IsInvalidated is true or through the callback from SetOnInvalidate.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiHeatMap : public IDxuiControl
{
public:
    using SelectFn     = std::function<void (int row, int col)>;
    using InvalidateFn = std::function<void()>;

    static constexpr int       kNoCell          = -1;
    static constexpr float     kInsetDip        = 2.0f;
    static constexpr float     kCellGapDip      = 1.0f;
    static constexpr float     kSelectionDip    = 1.0f;
    static constexpr float     kFocusRingDip    = 2.0f;
    static constexpr float     kNoValue         = -1.0f;

    DxuiHeatMap();

    //  Replaces the grid, with no values and no selection. A count under 1 is 1.
    void  SetGrid         (int rows, int cols);

    //  Sets a value, clamped to 0 through 1. A cell outside the grid is ignored.
    void  SetValue        (int row, int col, float value);
    void  ClearValue      (int row, int col);
    void  ClearValues     ();

    //  Selects a cell, or nothing for a cell outside the grid. Calls the
    //  selection callback when the selection changes.
    void  SetSelectedCell (int row, int col);
    void  SetOnSelect     (SelectFn fn)     { m_onSelect     = std::move (fn); }
    void  SetOnInvalidate (InvalidateFn fn) { m_onInvalidate = std::move (fn); }

    //  Fades each cell to its color when its value changes. Off by default.
    void  SetFaded        (bool isFaded)    { m_isFaded = isFaded; }

    int   GetRows         () const { return m_rows; }
    int   GetCols         () const { return m_cols; }
    int   GetSelectedRow  () const { return m_selectedRow; }
    int   GetSelectedCol  () const { return m_selectedCol; }
    bool  IsInvalidated   () const { return m_isInvalidated; }
    bool  IsFocused       () const { return m_isFocused; }

    //  The cell's value, or kNoValue for a cell with none or outside the grid.
    float  GetValue       (int row, int col) const;
    bool   HasValue       (int row, int col) const;

    //  The fill for a value on a theme, as Paint uses it. For kNoValue it is
    //  the theme's background.
    static uint32_t  GetValueColor (float value, const IDxuiTheme & theme);

    //  The rectangle of a cell in pixels, with the gap between cells inside
    //  it, in the bounds the last Layout set. Empty for a cell outside the grid.
    RECT  GetCellRect     (int row, int col) const;

    //  The cell at a point in the same coordinates as the bounds, or
    //  kNoCell in both outputs when the point is outside every cell.
    void  GetCellAt       (int x, int y, int & outRow, int & outCol) const;

    //  The selected cell as label text for assistive technology and a readout:
    //  its row and column from 1, and its value as a percentage.
    std::wstring  GetCellText (int row, int col) const;

    void                Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool                OnMouse           (const DxuiMouseEvent & ev) override;
    bool                OnKey             (const DxuiKeyEvent   & ev) override;
    void                OnFocusChanged    (bool focused) override;
    std::wstring        GetAccessibleName () const override;
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Custom; }


private:
    void  Invalidate  ();
    bool  IsInGrid    (int row, int col) const;
    void  GetPlot     (float & outLeft, float & outTop, float & outWidth, float & outHeight) const;

    int                 m_rows          = 1;
    int                 m_cols          = 1;
    int                 m_selectedRow   = kNoCell;
    int                 m_selectedCol   = kNoCell;
    bool                m_isInvalidated = true;
    bool                m_isFocused     = false;
    bool                m_isFaded       = false;
    std::vector<float>  m_values;
    DxuiColorFade       m_fade;
    SelectFn            m_onSelect;
    InvalidateFn        m_onInvalidate;
    DxuiDpiScaler       m_scaler;
};
