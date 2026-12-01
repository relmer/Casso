#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/BoxedHexStream.h"
#include "Ui/DiskInspector/Blocks/BlockHexSource.h"
#include "Ui/DiskInspector/HexPairLayout.h"

class BlockFieldsView;
class BlockHexView;
class BlockInspectorModel;
struct BlockField;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane
//
//  The image's blocks as one stream in volume order, each in a box labeled
//  "Block N", beside the current block's fields list. The block at the
//  caret, when the caret is in view, else the topmost block in view, is
//  the view's block, and the host makes it current. Only the blocks loaded
//  are drawn. While comparing, B's view goes beside A's or below it, as
//  HexPairLayout places them, with each image's file name over its view;
//  the views scroll together by block number, and a byte that differs is
//  marked in both. The fields list has a column for each image. The views
//  are children of the panel that creates the pane.
//
////////////////////////////////////////////////////////////////////////////////

class BlockHexPane
{
public:
    static constexpr int      kBytesPerRow  = 16;
    static constexpr int      kMinHexBytes  = 8;   // the fewest bytes in a hex row when the fields are fitted
    static constexpr float    kHexScrollDip = 12.0f;   // room for the hex view's vertical scroll bar
    static constexpr int      kTitleRowDip  = 18;   // a row of the title over each view while comparing
    static constexpr float    kTitleTextDip = 12.0f;
    static constexpr uint8_t  kMatchBit     = 0x80;   // a mark's bit for a byte that matches the other image's
    static constexpr uint8_t  kMarkMask     = 0x7F;

    using ViewBlockFn = std::function<void (uint32_t block)>;

    void  Create       (DxuiPanel & parent);
    void  SetPopupHost (DxuiHwndSource * host) { m_fieldTip.SetPopupHost (host); }

    //  B's block whose fields go beside the current block's while comparing;
    //  with kSameBlock, B's block at the current block's number.
    static constexpr uint32_t  kSameBlock = UINT32_MAX;

    void  SetOtherBlock (uint32_t block) { m_otherBlock = block; }

    //  The band under a byte that differs from the other image's.
    void  SetDifferenceArgb (uint32_t argb) { m_differenceArgb = argb; }

    //  Called when the view's block changes by scrolling or a click, but
    //  not when the pane scrolls to the current block.
    void  SetOnViewBlock (ViewBlockFn fn) { m_onViewBlock = std::move (fn); }

    BlockHexView     & GetHexView  () const { return *m_hexA; }
    BlockHexView     & GetHexViewB () const { return *m_hexB; }
    BlockFieldsView  & GetFields   () const { return *m_fields; }

    //  The block and the offset in it of a byte of either view, and a
    //  block's byte in the views. False for a byte past the last block.
    bool      ToBlockOffset (uint64_t viewOffset, uint32_t & outBlock, uint32_t & outOffset) const;
    uint64_t  ToViewOffset  (uint32_t block, uint32_t offset) const;

    //  The block at the caret when the caret is in view, else the topmost
    //  block in view.
    uint32_t  GetViewBlock () const;

    //  The first and the last block in view.
    void  GetShownBlocks (uint32_t & outFirst, uint32_t & outLast) const;

    //  The views scrolled so the block's box is at the top.
    void  ScrollToBlock (uint32_t block);

    //  The loaded blocks in view and the current block, with their marks,
    //  and the current block's fields. True when the current block or the
    //  comparison changed, so the views are laid out again.
    bool  ShowBytes (BlockInspectorModel & model);

    //  The bytes again, with the field under the pointer marked over the
    //  link marks.
    void  MarkField (BlockInspectorModel & model, const BlockField * field);

    //  The views in `hexPx`, side by side or stacked while comparing, and
    //  the fields list in `fieldsPx`.
    void  Layout (const RECT & hexPx, const RECT & fieldsPx, const DxuiDpiScaler & scaler);

    //  The hex views measure their text as they paint, so their rows are
    //  fitted again once their width is known. True when the rows were
    //  fitted.
    bool  RefitRows (const DxuiDpiScaler & scaler);

    //  A hex view's width for kMinHexBytes in a row, with its scroll bar,
    //  or 0 before the view has measured its text.
    int  MeasureMinHexPx (const DxuiDpiScaler & scaler);

    //  The views' width within `widthPx`: a single view's columns for the
    //  most bytes in a row that fit, its scroll bar and the edit frame, or
    //  `widthPx` while comparing or before the view has measured its text.
    int  FitHexWidthPx (int widthPx, const DxuiDpiScaler & scaler);

    //  The tip for a byte under a point: its block and offset, its field,
    //  and what its color marks. False where there is no byte.
    bool  GetTooltip (POINT pointPx, const BlockInspectorModel & model, std::wstring & outText, RECT & outAnchorPx, vector<DxuiTooltipSwatch> & outSwatches) const;

    //  A cut-off field row under the pointer, drawn whole over the row.
    void  UpdateFieldTip (const DxuiMouseEvent & ev, IDxuiTextRenderer * text, const IDxuiTheme * theme);

    //  Each image's file name over its view, while comparing.
    void  PaintTitles (IDxuiTextRenderer & text, const IDxuiTheme & theme, const BlockInspectorModel & model, const DxuiDpiScaler & scaler) const;

    const HexPairLayout::Frames  & GetPairFrames () const { return m_pair; }
    bool                           IsComparing   () const { return m_isComparing; }

    //  The marks' colors from a theme: a pending edit and a difference as the
    //  disk inspector draws them, a link as the fields list draws one, the
    //  field under the pointer with a list's hover fill, and each box's edge.
    void  SetTheme (const IDxuiTheme & theme);

private:
    static constexpr float  kMatchInkShare = 0.35f;     // a matching byte's ink, as the Sectors tab mixes it
    static constexpr float  kEdgeShare     = 0.45f;     // a box's edge, between the background and the text

    //  The bytes of the field under the pointer in the field list.
    struct HoverField
    {
        uint32_t  offset     = 0;
        uint32_t  length     = 0;
        int32_t   pairOffset = -1;
    };

    void      InitView       (BlockHexView & view, BoxedHexStream & stream);
    uint32_t  GetMarkColor   (uint8_t mark) const;
    bool      PickStyle      (uint8_t mark, bool isSelected, DxuiHexViewTypes::ByteStyle & outStyle) const;
    void      CopyBlock      (BlockInspectorModel & model, uint32_t block);
    void      MarkFieldBytes (vector<uint8_t> & ioMarks, uint32_t offset, uint32_t length, int32_t pairOffset, uint8_t mark) const;
    void      FitRows        (int widthPx, const DxuiDpiScaler & scaler);
    void      OnViewMoved    ();

    BoxedHexStream::BoxStyle  GetBoxStyle (uint32_t block) const;

    BlockHexView           * m_hexA           = nullptr;
    BlockHexView           * m_hexB           = nullptr;
    BlockFieldsView        * m_fields         = nullptr;
    BoxedHexStream           m_streamA;
    BoxedHexStream           m_streamB;
    DxuiHexViewLink          m_link;
    HexPairLayout::Frames    m_pair;
    DxuiInPlaceTip           m_fieldTip;
    ViewBlockFn              m_onViewBlock;
    int64_t                  m_drawn          = -1;
    uint32_t                 m_current        = 0;
    int                      m_contentPx      = 0;     // a hex view's width for all its columns when the rows were fitted
    uint32_t                 m_differenceArgb = 0xFFC030A0;
    uint32_t                 m_changedArgb    = 0xFFE0A030;
    uint32_t                 m_linkArgb       = 0xFF60D090;
    uint32_t                 m_hoverArgb      = 0;
    uint32_t                 m_matchInkArgb   = 0;
    uint32_t                 m_edgeArgb       = 0xFF808080;
    bool                     m_isComparing    = false;
    bool                     m_isQuiet        = false;  // the pane is moving the views, so the view's block isn't reported
    HoverField               m_hoverField;
    vector<uint32_t>         m_highlighted;             // the blocks highlighted on the map, outlined in the accent color
    uint32_t                 m_otherBlock     = kSameBlock;
};
