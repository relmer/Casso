#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockCompareRows.h"
#include "Ui/DiskInspector/Blocks/BlockHexSource.h"

class BlockFieldsView;
class BlockHexView;
class BlockInspectorModel;
struct BlockField;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane
//
//  The current block's hex view beside its fields list: the bytes with
//  their marks, a byte's tip, a cut-off field row's tip, and the most bytes
//  in a hex row that fit. The hex view draws the edit look. While comparing,
//  a row whose bytes match the other image's is drawn once, in dim ink, and
//  a row that differs is drawn twice, A's over B's, labeled "A" and "B",
//  as BlockCompareRows lays them out; the fields list has a column for each
//  image. The views are children of the panel that creates the pane.
//
////////////////////////////////////////////////////////////////////////////////

class BlockHexPane
{
public:
    static constexpr int    kBytesPerRow   = 16;
    static constexpr int    kMinHexBytes   = 8;       // the fewest bytes in a hex row when the fields are fitted
    static constexpr float  kHexScrollDip  = 12.0f;   // room for the hex view's vertical scroll bar

    void  Create       (DxuiPanel & parent);
    void  SetPopupHost (DxuiHwndSource * host) { m_fieldTip.SetPopupHost (host); }

    //  B's block compared with the current block while comparing; with
    //  kSameBlock, B's block at the current block's number.
    static constexpr uint32_t  kSameBlock = UINT32_MAX;

    void  SetOtherBlock (uint32_t block) { m_otherBlock = block; }

    //  The band under a byte that differs from the other image's.
    void  SetDifferenceArgb (uint32_t argb) { m_differenceArgb = argb; }

    BlockHexView     & GetHexView () const { return *m_hex; }
    BlockFieldsView  & GetFields  () const { return *m_fields; }

    //  The block's offset and image of a byte of the hex view, and the byte
    //  of the view with a byte of A's block. Outside a comparison the
    //  offsets are the same. False for a byte of no block.
    bool      ToBlockOffset (uint64_t viewOffset, bool & outIsB, uint32_t & outOffset) const;
    uint64_t  ToViewOffset  (uint32_t blockOffset) const;

    //  The rows while comparing.
    const BlockCompareRows  & GetRows () const { return m_rows; }

    //  The block's bytes with their marks, and its fields. True when the
    //  block differs from the last one drawn, so the hex view starts over
    //  at the top, or when comparing began or ended, so the views are laid
    //  out again.
    bool  ShowBytes (BlockInspectorModel & model);

    //  The bytes again, with the field under the pointer marked over the
    //  link marks.
    void  MarkField (BlockInspectorModel & model, const BlockField * field);

    void  Layout (const RECT & hexPx, const RECT & fieldsPx, const DxuiDpiScaler & scaler);

    //  The hex view measures its text as it paints, so its rows are fitted
    //  again once their width is known. True when the rows were fitted.
    bool  RefitRows (const DxuiDpiScaler & scaler);

    //  The hex view's width for kMinHexBytes in a row, with its scroll bar,
    //  or 0 before the view has measured its text.
    int  MeasureMinHexPx (const DxuiDpiScaler & scaler);

    //  The hex view's width within `widthPx`: its columns for the most bytes
    //  in a row that fit, its scroll bar and the edit frame, or `widthPx`
    //  before the view has measured its text.
    int  FitHexWidthPx (int widthPx, const DxuiDpiScaler & scaler);

    //  The tip for a byte under a point: its field, and what its color
    //  marks. False where there is no byte.
    bool  GetTooltip (POINT pointPx, const BlockInspectorModel & model, std::wstring & outText, RECT & outAnchorPx, vector<DxuiTooltipSwatch> & outSwatches) const;

    //  A cut-off field row under the pointer, drawn whole over the row.
    void  UpdateFieldTip (const DxuiMouseEvent & ev, IDxuiTextRenderer * text, const IDxuiTheme * theme);

    //  The marks' colors from a theme: a pending edit and a difference as the
    //  disk inspector draws them, a link as the fields list draws one, and
    //  the field under the pointer with a list's hover fill.
    void  SetTheme (const IDxuiTheme & theme);

private:
    static constexpr float  kMatchInkShare = 0.35f;     // a matching byte's ink, as the Sectors tab mixes it

    uint32_t  GetMarkColor   (uint8_t mark) const;
    bool      PickStyle      (uint64_t offset, uint8_t mark, bool isSelected, DxuiHexViewTypes::ByteStyle & outStyle) const;
    void      ComposeBytes   ();
    void      MarkFieldBytes (vector<uint8_t> & ioMarks, uint32_t offset, uint32_t length, int32_t pairOffset, uint8_t mark) const;

    static std::wstring  GetThisName (const BlockInspectorModel & model);

    //  The bytes of the field under the pointer in the field list.
    struct HoverField
    {
        uint32_t  offset     = 0;
        uint32_t  length     = 0;
        int32_t   pairOffset = -1;
    };

    void  FitRows (int widthPx, const DxuiDpiScaler & scaler);

    BlockHexView     * m_hex            = nullptr;
    BlockFieldsView  * m_fields         = nullptr;
    BlockHexSource     m_source;
    BlockCompareRows   m_rows;
    vector<Byte>       m_bytesA;
    vector<Byte>       m_bytesB;
    vector<uint8_t>    m_marksA;
    DxuiInPlaceTip     m_fieldTip;
    int64_t            m_drawn          = -1;
    int                m_contentPx      = 0;     // the hex view's width for all its columns when the rows were fitted
    uint32_t           m_differenceArgb = 0xFFC030A0;
    uint32_t           m_changedArgb    = 0xFFE0A030;
    uint32_t           m_linkArgb       = 0xFF60D090;
    uint32_t           m_hoverArgb      = 0;
    uint32_t           m_matchInkArgb   = 0;
    bool               m_isComparing    = false;
    HoverField         m_hoverField;
    vector<bool>       m_isMatch;               // while comparing, each byte that matches the other image's
    uint32_t           m_composedRow    = 0;     // the bytes in a row the view's bytes were composed for
    uint32_t           m_otherBlock     = kSameBlock;
};
