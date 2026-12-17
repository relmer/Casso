#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterGrid
//
//  The cells of the Imaginary registers pane: each register as its name and
//  value, in as many columns as fit the control's width, filling a column
//  before the next. One cell is selected. The arrow keys, Home, End, Page Up
//  and Page Down move the selection, and Enter or F2 calls the activate
//  function; a double-click calls it too. A grid taller than the control
//  scrolls, by the wheel, the scrollbar, or the selection moving out of view.
//
//  The host sets the cells and each cell's register, and an edit is the
//  host's.
//
////////////////////////////////////////////////////////////////////////////////

class SoftRegisterGrid : public IDxuiControl
{
public:
    struct Cell
    {
        size_t        index     = 0;        // the register's row in the snapshot's soft registers
        std::wstring  text;
        std::wstring  tip;
        bool          isChanged = false;
    };

    using ActivateFn = std::function<void (size_t index)>;

    SoftRegisterGrid();
    ~SoftRegisterGrid() override = default;

    void  SetCells       (std::vector<Cell> cells);
    void  SetChangedArgb (uint32_t argb)           { m_changedArgb = argb; }
    void  SetTextZoom    (float zoom);
    void  SetOnActivate  (ActivateFn onActivate)   { m_onActivate = std::move (onActivate); }
    void  SetSelected    (int position);

    const std::vector<Cell> &  GetCells       () const { return m_cells; }
    int                        GetColumnCount () const { return m_columns; }
    int                        GetRowCount    () const { return m_rows; }
    int                        GetSelected    () const { return m_selected; }
    bool                       IsFocused      () const { return m_isFocused; }
    int                        GetScrollTop   () const { return m_scrollTop; }
    int                        GetCellWidthPx () const { return m_cellWidthPx; }
    bool                       IsScrollable   () const { return m_hasScrollbar; }

    //  The register row the selected cell is, none without one.
    std::optional<size_t>      GetSelectedIndex () const;

    //  The cell at a point, or -1; and where a cell is in the control's pixels,
    //  false for one scrolled out of view.
    int   GetCellAt      (POINT clientPx) const;
    bool  TryGetCellRect (int position, RECT & rect) const;

    //  Where a cell's value digits are, which an edit box lies over.
    bool  TryGetValueRect (int position, RECT & rect) const;

    //  Calls the activate function for the selected cell, as Enter does.
    void  ActivateSelected();

    //  A tip for the cell under a point, anchored to the cell.
    bool  TryGetTipAt   (POINT clientPx, DxuiTip & tip) const;

    void                Layout            (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool                OnMouse           (const DxuiMouseEvent & ev) override;
    bool                OnKey             (const DxuiKeyEvent & ev) override;
    void                OnFocusChanged    (bool focused) override { m_isFocused = focused; }
    void                Tick              (int64_t nowMs) override;
    bool                IsOverScrollbar   (POINT clientPx) const override;
    std::wstring        GetAccessibleName () const override { return L"Imaginary registers"; }
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::ListView; }

private:
    static constexpr float  kAdvanceEm      = 0.6f;     // a monospaced face's advance as a share of its size
    static constexpr int    kGapDip         = 8;
    static constexpr int    kScrollbarDip   = 12;
    static constexpr int    kWheelRows      = 3;
    static constexpr float  kFocusEdgePx    = 1.0f;

    void  Reflow             ();
    void  SyncScrollbar      ();
    void  RevealSelected     ();
    void  ScrollTo           (int top);
    int   GetContentHeightPx () const { return m_rows * m_rowPx; }
    int   GetViewHeightPx    () const { return (int) (m_boundsDip.bottom - m_boundsDip.top); }
    bool  HandlePress        (POINT at);

    std::vector<Cell>  m_cells;
    ActivateFn         m_onActivate;
    DxuiDpiScaler      m_scaler;
    DxuiScrollbar      m_scrollbar;
    uint32_t           m_changedArgb  = 0;
    float              m_zoom         = 1.0f;
    int                m_columns      = 1;
    int                m_rows         = 0;
    int                m_rowPx        = 1;
    int                m_cellWidthPx  = 1;
    int                m_leftPx       = 0;
    int                m_scrollTop    = 0;
    int                m_selected     = -1;
    int                m_hover        = -1;
    bool               m_isFocused    = false;
    bool               m_hasScrollbar = false;
    uint64_t           m_clickMs      = 0;
    int                m_clickCell    = -1;
};
