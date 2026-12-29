#pragma once

#include "Pch.h"
#include "Widgets/ListView/DxuiListViewTypes.h"

class DxuiListView;
struct DxuiMouseEvent;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiListRows
//
//  The data rows: pressing, dragging and activating them in every view, and
//  drawing them in Details.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiListRows
{
public:
    explicit DxuiListRows (DxuiListView & list);

    //  A row's highlight ends this far short of the last column's right edge,
    //  and the columns after the name are drawn at this strength, as
    //  Explorer's are against its full white.
    static constexpr int       s_kRowBoxEndInsetDip    = 4;
    static constexpr int       s_kCheckBoxRowMarginDip = 1;
    static constexpr float     s_kRowMarkBarDip        = 5.0f;
    static constexpr float     s_kRowMarkLineDip       = 1.5f;
    static constexpr uint32_t  s_kRowMarkTintAlpha     = 0x24000000u;
    static constexpr uint32_t  s_kSecondaryColumnAlpha = 0xCC000000u;

    //  A wrapped column's narrowest width before the list scrolls sideways.
    static constexpr int       s_kWrapMinWidthDip      = 160;

    //  A press on a row, the drag that extends the selection from it, and the
    //  release that activates it; EndPress ends the press before the release
    //  goes anywhere else.
    bool  OnPress   (const DxuiMouseEvent & ev, int row);
    bool  OnDrag    (int ly);
    bool  EndPress  ();
    bool  OnRelease (int row, int lx, int ly);

    //  A press on a cell's check box, where a cell's box is drawn and hit,
    //  and Space on the selected rows' boxes.
    bool  OnCheckPress   (int lx, int ly, int row);
    bool  GetCheckRectPx (int row, size_t column, RECT & outRect) const;
    bool  ToggleChecks   (bool apply);

    //  A tree row's chevron, relative to the list, with the row's whole height
    //  to press in; false for a row with none or out of view. A press on one,
    //  and Left or Right on the keyboard's row, in a list whose host opens and
    //  closes its rows (SetOnTreeToggled).
    bool  TryGetChevronRectPx (int row, RECT & outRect) const;
    bool  OnChevronPress      (int lx, int ly, int row);
    bool  OnTreeKey           (bool isLeft);

    //  Whether a press on a check box other than an item's selects its row.
    void  SetSelectOnCheckPress    (bool select) { m_selectOnCheckPress = select; }

    //  Ends a drag that is extending the selection, keeping what it selected.
    void  EndDragSelect            () { m_dragSelecting = false; }
    bool  IsDragSelecting          () const { return m_dragSelecting; }
    void  ClearRowPress            () { m_rowPressed = false; }
    void  SetActivateOnDoubleClick (bool enabled) { m_activateOnDoubleClick = enabled; }

    //  Word wrap in a stretch column: a pushed Details list with no groups,
    //  whose rows grow by the lines their wrapped cells take. While a list
    //  wraps, its rows are not lifted at the bottom and a page doesn't slide.
    void  SetWrapsText             (bool enabled) { m_wrapsText = enabled; m_wrapWidthPx = -1; }
    void  InvalidateRowHeights     () { m_wrapWidthPx = -1; }
    bool  IsWrapped                () const;
    bool  IsWrappedCell            (size_t column, const DxuiListViewTypes::Cell & cell) const;
    int   GetRowHeightPx           (int row) const;
    int   GetRowsHeightPx          (int first, int end) const;
    int   CountRowsFitting         (int topRow, int bodyH) const;
    int   GetTopRowEndingAt        (int lastRow, int bodyH) const;
    bool  IsSelectionJoined        (int row, int neighbor) const;
    int   FindVisibleRow           (int bodyY) const;

    //  The scroll layout for a paint, with each row's height measured first
    //  while the list wraps.
    DxuiListViewTypes::ScrollLayout  MeasureForPaint (IDxuiTextRenderer & text) const;

    //  Whether the last paint cut the cell at a row and column short.
    bool  IsCellClipped            (int row, size_t column) const { return std::find (m_clipped.begin(), m_clipped.end(), std::pair<int, size_t> { row, column }) != m_clipped.end(); }

    void  Paint (IDxuiPainter                     & painter,
                 IDxuiTextRenderer                & text,
                 const DxuiListViewTypes::Palette & pal,
                 float                              x,
                 float                              y,
                 float                              layoutW,
                 int                                firstRow,
                 int                                lastRow,
                 const std::vector<int>           & colXPx,
                 const std::vector<int>           & colWPx) const;

    //  An item check box, centered in the height from rowTop, at left.
    void  PaintCheckBox (IDxuiPainter                     & painter,
                         IDxuiTextRenderer                & text,
                         DxuiListViewTypes::Cell::Check     check,
                         float                              left,
                         float                              rowTop,
                         float                              rowH,
                         bool                               overText = false) const;

private:
    //  The first column in view whose cell in the row is a tree's, or -1, and
    //  the row's depth in the tree, or -1.
    int   FindTreeColumn (int row) const;
    int   GetTreeDepth   (int row) const;

    //  Where a cell is drawn in its row, the row's ends and fill, and whether
    //  the cell is the first or last drawn and in the row's highlight.
    struct CellSpot
    {
        float     left    = 0.0f;
        float     width   = 0.0f;
        float     rowLeft = 0.0f;
        float     rowEnd  = 0.0f;
        float     top     = 0.0f;
        float     height  = 0.0f;
        float     lineH   = 0.0f;
        uint32_t  rowFill = 0;
        uint32_t  above   = 0;   // a blended column's fill in the rows above and below
        uint32_t  below   = 0;
        bool      isFirst = false;
        bool      isLast  = false;
        bool      isLit   = false;
    };

    void      PaintCell           (IDxuiPainter & painter, IDxuiTextRenderer & text, const DxuiListViewTypes::Palette & pal, const DxuiListViewTypes::Cell & cell, int row, size_t c, const CellSpot & place) const;
    void      PaintJoinedOutline  (IDxuiPainter & painter, float left, float top, float width, float height, bool isJoinedUp, bool isJoinedDown, uint32_t argb) const;
    void      PaintRowMark        (IDxuiPainter & painter, int row, float left, float top, float width, float height) const;
    bool      IsEmptyRangeAt      (int row) const;
    void      FillTextRange       (IDxuiPainter & painter, IDxuiTextRenderer & text, const std::wstring & cellText, const wchar_t * face, float textX, float textW, int first, int last, float top, float height, float insetY, uint32_t fill, uint32_t edge) const;
    void      PaintHeadingChevron (IDxuiPainter & painter, bool isOpen, float textX, float midY, float fontPx, uint32_t argb) const;
    void      PaintTextRuns       (IDxuiTextRenderer & text, const DxuiListViewTypes::Palette & pal, const DxuiListViewTypes::Cell & cell, const wchar_t * face, uint32_t argb, uint32_t under, const std::vector<std::tuple<int, int, uint32_t>> & bands, float textX, float textW, float top, float height) const;
    uint32_t  GetReadableInk      (uint32_t ink, uint32_t fill) const;
    uint32_t  GetNeighborFill     (int row, size_t c) const;
    void      FillBlended         (IDxuiPainter & painter, float x, float width, const CellSpot & place, uint32_t fill) const;

    //  Extends the selection from the row the drag began on to the row under
    //  the pointer.
    void  DragSelectTo (int ly);

    //  Where a column's check box starts in its cell.
    float GetCheckBoxLeftPx (size_t column, float padL) const;

    //  Each row's height at the wrapped column's width, measured again only
    //  when the rows or that width change.
    void  MeasureRowHeights (IDxuiTextRenderer & text, int viewportW) const;

    DxuiListView  & m_list;

    bool     m_activateOnDoubleClick = false;
    bool     m_wrapsText             = false;
    bool     m_dragSelecting         = false;
    bool     m_pressModified         = false;   // Ctrl or Shift was down for the row press
    bool     m_rowPressed            = false;   // set by a press on a row in the list; a release without one is ignored
    int      m_lastClickRow          = -1;
    int64_t  m_lastClickMs           = 0;
    int      m_lastCtrlClickRow      = -1;
    int64_t  m_lastCtrlClickMs       = 0;
    bool     m_selectOnCheckPress    = true;

    //  GetReadableInk's results, by ink and fill.
    mutable std::unordered_map<uint64_t, uint32_t>  m_readableInks;

    //  Each row's height from the last paint while wrapping, the wrapped
    //  column's width it was measured at (-1 when the rows changed), one
    //  text line's height, and the cells the last paint cut short.
    mutable std::vector<int>                     m_rowHeightsPx;
    mutable int                                  m_wrapWidthPx = -1;
    mutable float                                m_wrapLinePx  = 0.0f;
    mutable std::vector<std::pair<int, size_t>>  m_clipped;
};
