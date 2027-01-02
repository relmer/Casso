#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsRowPanel
//
//  The geometry of a settings page with a list of rows at the left and the
//  selected row's options in a panel at the right: where each row, its label
//  and its control are, which row a press selects, and the one outline drawn
//  around the panel and the selected row. The Slots and Ports pages lay out
//  their controls from it.
//
////////////////////////////////////////////////////////////////////////////////

class SettingsRowPanel
{
public:
    static constexpr int    kPagePadDp   = 16;
    static constexpr int    kPanelGapDp  = 16;      // between the list and the panel
    static constexpr int    kRowPitchDp  = 32;      // from one row to the next
    static constexpr int    kRowHeightDp = 28;      // a row's control
    static constexpr int    kRowInsetDp  = 2;
    static constexpr int    kLabelGapDp  = 4;       // after a row's label
    static constexpr float  kTextDip     = 13.0f;   // the size the row labels and controls draw their text in

    void  SetRowCount  (int rows) { m_firstRow = 0; m_rows = rows; }

    // The rows in the list, by number. The ones before `first` are not in it.
    void  SetRowRange  (int first, int last) { m_firstRow = first; m_rows = last + 1; }
    void  SetPlace     (const RECT & base, const DxuiDpiScaler & scaler);
    void  SetColumnsPx (int labelPx, int listWidthPx);

    int   GetRowCount     () const { return m_rows; }
    RECT  GetRowRect      (int row) const;
    RECT  GetRowLabelRect (int row) const;
    RECT  GetRowValueRect (int row) const;
    int   GetListWidthPx  () const;
    int   GetListBottomPx () const;
    int   GetDetailLeftPx () const;
    int   MeasureTextPx   (const std::wstring & str) const;

    // A row's control took the focus since the pointer last moved.
    void  SetNewlyFocusedRow (int row) { m_newlyFocused = row; }

    // The row a mouse event selects and focuses, or -1.
    int   GetPressedRow (const DxuiMouseEvent & ev, int selectedRow);

    void  PaintOutline (IDxuiPainter & painter, const IDxuiTheme & theme, int selectedRow, const RECT & panel) const;

private:
    static constexpr int  kDefaultLabelDp = 48;
    static constexpr int  kDefaultListDp  = 300;

    RECT           m_base         = {};
    DxuiDpiScaler  m_scaler;
    int            m_firstRow     = 0;
    int            m_rows         = 0;    // one past the last row
    int            m_labelPx      = 0;    // 0 before the first measurement
    int            m_listWidthPx  = 0;
    int            m_newlyFocused = -1;
};
