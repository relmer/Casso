#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockStripCells.h"
#include "Ui/DiskInspector/Blocks/BlockStripExtents.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView
//
//  The file strip: the current item's blocks in file order as extents, laid
//  out by BlockStripExtents, one row, or A's over B's while comparing. Each
//  row has its caption first, "<name>" over "N extents, M blocks", then its
//  extents left to right, each a rounded rect in its first block's color
//  joined to the next by a short line. A rect is labeled "Extent n" when
//  the label fits, with "Block" over its first block's number at its left
//  edge and over its last's at its right edge. Where those don't fit, the
//  numbers are drawn alone, and then neither; a one-block extent has its
//  block number, under "Block" when that fits. The current block is marked in its extent. Each block that
//  differs or has a problem has a tick at the bottom of its extent, in its color. A click on an extent
//  calls the select function with the block clicked, the extent's first
//  and last blocks, and whether they are B's.
//
////////////////////////////////////////////////////////////////////////////////

class BlockStripView : public IDxuiControl
{
public:
    using SelectFn = std::function<void (uint32_t block, uint32_t first, uint32_t last, bool isB)>;

    static constexpr float  kRowDip        = 36.0f;   // a row's height, two lines of labels
    static constexpr float  kInsetDip      = 2.0f;    // above and below a row's rects
    static constexpr float  kMinRectDip    = 72.0f;   // the narrowest extent, wide enough for its block numbers
    static constexpr float  kWheelStepDip  = 48.0f;   // the scroll for a wheel notch
    static constexpr float  kLinkDip       = 8.0f;    // the line between two extents
    static constexpr float  kRadiusDip     = 4.0f;
    static constexpr float  kMarkDip       = 2.0f;    // the current block's mark
    static constexpr float  kTickDip       = 3.0f;    // a tick's width, for a block that differs or has a problem
    static constexpr float  kTickTallDip   = 7.0f;    // and its height, up from the extent's bottom
    static constexpr float  kCaptionDip    = 280.0f;  // the widest the captions are
    static constexpr float  kFontDip       = 12.0f;
    static constexpr float  kLabelDip      = 11.0f;
    static constexpr float  kPadDip        = 8.0f;    // between the captions and the extents
    static constexpr float  kTextPadDip    = 4.0f;    // inside a rect, at each edge

    void  SetOnSelect (SelectFn fn) { m_onSelect = std::move (fn); }

    //  New rows, and their extents.
    void  SetRows (vector<BlockStripCells::Row> rows);

    //  The name in each row's caption.
    void  SetCaptions (vector<std::wstring> captions) { m_captions = std::move (captions); }

    //  The blocks marked: A's current block, and B's.
    void  SetCurrent (uint32_t blockA, uint32_t blockB) { m_isScrollDue = m_isScrollDue || blockA != m_currentA; m_currentA = blockA; m_currentB = blockB; }

    const vector<BlockStripCells::Row>        & GetRows    () const { return m_rows; }
    const vector<BlockStripExtents::Extents>  & GetExtents () const { return m_extents; }

    //  Each row's caption as drawn.
    std::wstring  GetCaption (size_t row) const;

    //  The extents' part of the strip, after the captions, and each extent's
    //  rect in a row.
    RECT          GetExtentArea  () const;
    vector<RECT>  GetExtentRects (size_t row) const;

    //  The file, extent and block under a point, one per line, anchored at
    //  the point.
    bool  GetTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx) const;

    void  Layout  (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse (const DxuiMouseEvent & ev) override;

    std::wstring        GetAccessibleName () const override { return L"File strip"; }
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Custom; }

private:
    bool          FindExtentAt    (POINT point, size_t & outRow, int & outExtent) const;
    vector<RECT>  GetPlacedRects  (size_t row) const;
    int           GetMaxScrollPx  () const;
    void          ScrollBy        (int deltaPx);
    void          ScrollToCurrent ();
    void          PaintMarks      (IDxuiPainter & painter, const IDxuiTheme & theme, size_t row, const vector<RECT> & rects) const;
    void          PaintExtent     (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, size_t row, size_t index, const RECT & rect) const;
    bool          DrawFitted      (IDxuiTextRenderer & text, const std::wstring & label, float x, float y, float w, float h, uint32_t ink, DxuiTextHAlign align) const;
    float         MeasureText     (IDxuiTextRenderer & text, const std::wstring & label, float fontPx) const;

    DxuiDpiScaler                         m_scaler;
    vector<BlockStripCells::Row>          m_rows;
    vector<BlockStripExtents::Extents>    m_extents;
    vector<vector<BlockStripMark>>        m_marks;       // each row's ticks for blocks that differ or have a problem
    vector<std::wstring>                  m_captions;
    SelectFn                              m_onSelect;
    uint32_t                              m_currentA    = BlockStripSlot::kNoBlock;
    uint32_t                              m_currentB    = BlockStripSlot::kNoBlock;
    int                                   m_captionPx   = 0;     // the captions' width as last drawn, or 0 before the first paint
    bool                                  m_isPressed   = false;
    bool                                  m_isHovered   = false; // the pointer is over an extent, and a line marks it
    int                                   m_hoverX      = 0;
    size_t                                m_hoverRow    = 0;
    int                                   m_scrollPx    = 0;     // how far the extents are scrolled left
    bool                                  m_isScrollDue = true;  // the current block is to be scrolled into view at the next paint
};
