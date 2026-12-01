#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockStripCells.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView
//
//  The file strip: the current item's blocks in file order, one row, or A's
//  over B's while comparing, laid out by BlockStripCells. Each row has a
//  caption at its left: what the blocks are of and how many, or while
//  comparing, its image's label. A cell has its
//  block's color, a sparse block is drawn hollow, and the current block's
//  cell is outlined. A click on a cell calls the select function with its
//  block and whether it is B's. The wheel zooms about the pointer and a
//  drag pans, as the disk inspector's track strip does.
//
////////////////////////////////////////////////////////////////////////////////

class BlockStripView : public IDxuiControl
{
public:
    using SelectFn = std::function<void (uint32_t block, bool isB)>;

    static constexpr float   kRowDip     = 22.0f;   // a row's height
    static constexpr float   kMinCellDip = 4.0f;
    static constexpr float   kMaxCellDip = 24.0f;
    static constexpr double  kZoomRatio  = 1.25;
    static constexpr float   kOutlineDip = 2.0f;    // the current block's outline
    static constexpr float   kCaptionDip = 240.0f;  // the captions' width at the left
    static constexpr float   kFontDip    = 12.0f;
    static constexpr float   kPadDip     = 6.0f;    // between the captions and the cells

    void  SetOnSelect (SelectFn fn) { m_onSelect = std::move (fn); }

    //  New rows, zoomed out to the whole of them when they differ from the
    //  rows the strip has.
    void  SetRows    (vector<BlockStripCells::Row> rows);

    //  A name for each row, drawn as it is, or with withBlocks, with the
    //  row's count and runs of blocks after it, as far as they fit.
    void  SetCaptions (vector<std::wstring> names, bool withBlocks) { m_captions = std::move (names); m_hasRuns = withBlocks; }

    //  The blocks outlined: A's current block, and B's.
    void  SetCurrent (uint32_t blockA, uint32_t blockB) { m_currentA = blockA; m_currentB = blockB; }

    const vector<BlockStripCells::Row> &  GetRows () const { return m_rows; }
    BlockStripCells::View                 GetView () const;
    double                                GetSpan () const { return m_span; }

    //  The cells' part of the strip, after the captions.
    RECT  GetCellArea () const;

    //  The block under a point, as "Block 313, 3 of 24", and its cell.
    bool  GetTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx) const;

    void  Layout  (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse (const DxuiMouseEvent & ev) override;

    std::wstring        GetAccessibleName () const override { return L"File strip"; }
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Custom; }

private:
    size_t  GetSlotCount () const;
    void    ZoomAt       (int steps, int xPx);

    DxuiDpiScaler                   m_scaler;
    vector<BlockStripCells::Row>    m_rows;
    vector<std::wstring>            m_captions;
    SelectFn                        m_onSelect;
    bool                            m_hasRuns   = false;
    uint32_t                        m_currentA  = BlockStripSlot::kNoBlock;
    uint32_t                        m_currentB  = BlockStripSlot::kNoBlock;
    double                          m_start     = 0.0;   // the first slot in view, a share of the slots
    double                          m_span      = 1.0;   // the slots in view, a share of the slots
    bool                            m_isPressed = false;
    bool                            m_isPanning = false;
    POINT                           m_pressAt   = {};
    double                          m_pressFrom = 0.0;   // m_start when the press began
};
