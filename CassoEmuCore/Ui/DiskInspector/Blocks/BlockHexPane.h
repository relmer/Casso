#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/BoxedHexStream.h"
#include "Ui/DiskInspector/HexPairLayout.h"
#include "Ui/DiskInspector/InspectorHexLook.h"

class BlockFieldsView;
class BlockHexView;
class BlockInspectorModel;
struct BlockBoxLabel;
struct BlockField;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane
//
//  The image's blocks as one stream in volume order, each in a box labeled
//  with its number, role and file, beside the current block's fields list, drawn as the Sector
//  data tab draws a track's sectors, with InspectorHexLook. The block at
//  the caret, when the caret is in view, else the topmost block in view, is
//  the view's block, and the host makes it current. Only the blocks loaded
//  are drawn. While comparing, B's view goes beside A's or below it, as
//  HexPairLayout places them, with each image's file name over its view;
//  the views scroll together by block number, a byte that differs is
//  marked in both, and either view is edited. The fields list has a column
//  for each image. The views are children of the panel that creates the
//  pane.
//
////////////////////////////////////////////////////////////////////////////////

class BlockHexPane
{
public:
    static constexpr int    kBytesPerRow  = 16;      // the bytes in a row of Copy block's text
    static constexpr int    kMinHexBytes  = 8;       // the fewest bytes in a hex row when the fields are fitted
    static constexpr float  kHexScrollDip = 12.0f;   // room for the hex view's vertical scroll bar

    using ViewBlockFn = std::function<void (uint32_t block)>;
    using DescribeFn  = std::function<bool (uint32_t block, bool isB, std::wstring & outReason, uint32_t & ioArgb)>;
    using LabelFn     = std::function<BlockBoxLabel (uint32_t block, bool isB, const std::wstring & reason)>;

    //  A view's rows in view: its top row, the bytes across a row, the whole
    //  rows that fit once it has measured a row, and its height and a guess
    //  at a row's height for before then.
    struct ShownRows
    {
        uint64_t  topRow     = 0;
        uint64_t  perRow     = 1;
        int       rowCap     = 0;
        int       heightPx   = 0;
        int       rowGuessPx = 0;
    };

    void  Create (DxuiPanel & parent);

    //  B's block whose fields go beside the current block's while comparing;
    //  with kSameBlock, B's block at the current block's number.
    static constexpr uint32_t  kSameBlock = UINT32_MAX;

    void  SetOtherBlock (uint32_t block) { m_otherBlock = block; }

    //  Called when the view's block changes by scrolling or a click, but
    //  not when the pane scrolls to the current block.
    void  SetOnViewBlock (ViewBlockFn fn) { m_onViewBlock = std::move (fn); }

    //  Why a box's block differs, and the difference's color, for its label.
    void  SetDescribe (DescribeFn fn) { m_describe = std::move (fn); }

    //  A box's label, from why its block differs. Without one, the label is
    //  the block's number and the reason.
    void  SetBoxLabel (LabelFn fn) { m_boxLabel = std::move (fn); }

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

    //  The first and the last block in view, a row partly in view included.
    void  GetShownBlocks (uint32_t & outFirst, uint32_t & outLast) const;

    static void  FindShownBlocks (const ShownRows & rows, uint32_t boxBytes, uint32_t boxCount, uint32_t & outFirst, uint32_t & outLast);

    //  True when a block in view isn't drawn yet, as when it wasn't loaded
    //  or the view has just measured its rows.
    bool  IsMissingBlocks () const;

    //  The views scrolled so the block's box is at the top.
    void  ScrollToBlock (uint32_t block);

    //  The loaded blocks in view and the current block, with their marks,
    //  and the current block's fields. True for the first block drawn and
    //  when the comparison changed, so the views are laid out again.
    bool  ShowBytes (BlockInspectorModel & model, bool isScroll = false);

    //  A field's bytes of `block` selected in A's view, and in B's while
    //  comparing, in the hex and text columns both.
    void  SelectField (uint32_t block, const BlockField & field);

    //  The bytes again, with the field under the pointer marked.
    void  MarkField (BlockInspectorModel & model, const BlockField * field);

    //  The views in `hexPx`, side by side or stacked while comparing, and
    //  the fields list in `fieldsPx`.
    void  Layout (const RECT & hexPx, const RECT & fieldsPx, const DxuiDpiScaler & scaler);

    //  The hex views measure their text as they paint, so the blocks' rows
    //  follow the views' once their width is known. True when the rows
    //  changed.
    bool  RefitRows ();

    //  A hex view's width for kMinHexBytes in a row, with its scroll bar,
    //  or 0 before the view has measured its text.
    int  MeasureMinHexPx (const DxuiDpiScaler & scaler) const;

    //  The views' width within `widthPx`: a single view's columns chosen in
    //  its menu, its scroll bar and the edit frame, or `widthPx` with
    //  automatic columns, while comparing, or before the view has measured
    //  its text.
    int  FitHexWidthPx (int widthPx, const DxuiDpiScaler & scaler) const;

    //  The tip for a byte under a point: its block and offset, its field,
    //  and what its color marks; or a box's label the view cuts off.
    bool  GetTooltip (POINT pointPx, const BlockInspectorModel & model, std::wstring & outText, RECT & outAnchorPx, vector<DxuiTooltipSwatch> & outSwatches) const;

    //  The panel behind the views, before the views paint, and each image's
    //  file name over its view while comparing, after.
    void  PaintPanel  (IDxuiPainter & painter, const DxuiDpiScaler & scaler) const;
    void  PaintTitles (IDxuiTextRenderer & text, const BlockInspectorModel & model, const DxuiDpiScaler & scaler) const;

    //  The hex view's menu items for where B's view goes, while comparing.
    void  AddArrangementMenu (std::vector<DxuiPopupMenuItem> & items, std::function<void()> onChanged);

    //  Where B's view goes, as the menu items and the button over the views
    //  set it. ToggleArrangement stacks views that are side by side, and
    //  puts stacked views side by side.
    HexPairLayout::Arrangement  GetArrangement    () const { return m_arrangement; }
    void                        ToggleArrangement ()       { m_arrangement = HexPairLayout::GetToggled (m_pair.isSide); }

    const HexPairLayout::Frames  & GetPairFrames () const { return m_pair; }
    const IDxuiTheme             & GetPanelTheme () const { return m_look.GetPanelTheme(); }
    bool                           IsComparing   () const { return m_isComparing; }

    //  The look's colors from a theme and the inspector's palette.
    void  SetTheme (const IDxuiTheme & theme, const DiskInspectorColors & colors);

private:
    //  The bytes of the field under the pointer in the field list.
    struct HoverField
    {
        uint32_t  offset     = 0;
        uint32_t  length     = 0;
        int32_t   pairOffset = -1;
    };

    void  InitView        (BlockHexView & view, BoxedHexStream & stream, bool isB);
    void  CopyBlock       (BlockInspectorModel & model, uint32_t block);
    void  MarkFieldBytes  (vector<uint8_t> & ioMarks, uint32_t offset, uint32_t length, int32_t pairOffset, uint8_t mark) const;
    bool  SyncRows        ();
    int   PickBytesPerRow (float widthPx, const DxuiDpiScaler & scaler) const;

    static int  GetChromePx (const DxuiDpiScaler & scaler);
    void        OnViewMoved ();

    static uint8_t  PickMark (bool isChanged, bool isCompared, bool isSame, bool isDifferent, uint8_t fieldMark);

    BoxedHexStream::BoxStyle  GetBoxStyle (uint32_t block) const;
    BlockBoxLabel             GetBoxLabel (uint32_t block, bool isB) const;

    //  The field of a drawn block's byte, in A's image or B's.
    bool  TryFindField (const BlockInspectorModel & model, bool isB, uint32_t block, uint32_t at, BlockField & outField) const;

    BlockHexView                * m_hexA         = nullptr;
    BlockHexView                * m_hexB         = nullptr;
    BlockFieldsView             * m_fields       = nullptr;
    BoxedHexStream                m_streamA;
    BoxedHexStream                m_streamB;
    DxuiHexViewLink               m_link;
    HexPairLayout::Frames         m_pair;
    InspectorHexLook              m_look;
    ViewBlockFn                   m_onViewBlock;
    DescribeFn                    m_describe;
    LabelFn                       m_boxLabel;
    int64_t                       m_drawn        = -1;
    uint32_t                      m_current      = 0;
    int                           m_rowGuessPx   = 0;   // a row's height before the view has measured one
    RECT                          m_area         = {};   // the views' area, which the panel is behind
    HexPairLayout::Arrangement    m_arrangement  = HexPairLayout::Arrangement::Auto;
    bool                          m_isComparing  = false;
    bool                          m_isQuiet      = false;   // the pane is moving the views, so the view's block isn't reported
    bool                          m_isCopyingSel = false;   // one view's selection is being copied to the other
    HoverField                    m_hoverField;
    vector<uint32_t>              m_highlighted;   // the blocks highlighted on the map, outlined in the accent color
    uint32_t                      m_otherBlock   = kSameBlock;
};
