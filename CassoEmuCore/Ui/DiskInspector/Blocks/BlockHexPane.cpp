#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Ui/DiskInspector/Blocks/BlockFieldsView.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderText.h"
#include "Ui/DiskInspector/Blocks/BlockHexPane.h"
#include "Ui/DiskInspector/Blocks/BlockHexView.h"
#include "Ui/DiskInspector/DiskInspectorPalette.h"
#include "Core/NumberFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::Create
//
//  B's view is read-only. The link copies A's settings and scroll to B's
//  view and back.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::Create (DxuiPanel & parent)
{
    m_hexA   = parent.CreateChild<BlockHexView>();
    m_hexB   = parent.CreateChild<BlockHexView>();
    m_fields = parent.CreateChild<BlockFieldsView>();

    InitView (*m_hexA, m_streamA);
    InitView (*m_hexB, m_streamB);

    m_hexB->GetHostEdit().SetEditable (false);
    m_hexB->SetVisible (false);

    m_link.Link (*m_hexA, *m_hexB);
    m_link.SetOnScrolled ([this] (bool fromFirst)
    {
        (void) fromFirst;

        OnViewMoved();
    });

    m_hexA->SetOnSelectionChanged ([this] () { OnViewMoved(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::InitView
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::InitView (BlockHexView & view, BoxedHexStream & stream)
{
    stream.SetAbsentMark (BlockHexSource::kMarkAbsent);
    stream.SetLabel      ([] (uint32_t block) { return L"Block " + NumberFormat::FormatInteger (block); });
    stream.SetStyle      ([this] (uint32_t block) { return GetBoxStyle (block); });

    view.SetSource       (&stream);
    view.SetBytesPerRow  (kBytesPerRow);
    view.SetTextEncoding (DxuiHexView::TextEncoding::AppleHighBit);
    view.SetMarkColor    ([this] (uint8_t mark, uint32_t & outArgb)
    {
        uint8_t  kind = mark & kMarkMask;



        outArgb = GetMarkColor (kind);

        return kind != BlockHexSource::kMarkNone && kind != BlockHexSource::kMarkDiffers && kind != BlockHexSource::kMarkField && kind != BlockHexSource::kMarkAbsent;
    });
    view.SetByteStyle    ([this] (uint64_t offset, uint8_t mark, bool isSelected, DxuiHexViewTypes::Column column, DxuiHexViewTypes::ByteStyle & outStyle)
    {
        (void) offset;
        (void) column;

        return PickStyle (mark, isSelected, outStyle);
    });

    view.GetHostEdit().SetIsChanged ([] (uint64_t offset, uint8_t mark)
    {
        (void) offset;

        return (mark & kMarkMask) == BlockHexSource::kMarkChanged;
    });

    view.SetTightRegionEdges (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::GetBoxStyle
//
//  The current block's box is raised, and it and the blocks highlighted on
//  the map are outlined in the accent color; any other box has a plain
//  edge.
//
////////////////////////////////////////////////////////////////////////////////

BoxedHexStream::BoxStyle BlockHexPane::GetBoxStyle (uint32_t block) const
{
    BoxedHexStream::BoxStyle  style;
    bool                      isLit = std::find (m_highlighted.begin(), m_highlighted.end(), block) != m_highlighted.end();



    style.isRaised = block == m_current;
    style.argb     = (style.isRaised || isLit) ? m_linkArgb : m_edgeArgb;

    return style;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::PickStyle
//
//  While comparing, a byte that matches the other image's is dimmed, as in
//  the Sectors tab, and one that differs has a band under it. The field
//  under the pointer has a fill behind it.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockHexPane::PickStyle (uint8_t mark, bool isSelected, DxuiHexViewTypes::ByteStyle & outStyle) const
{
    uint8_t  kind = mark & kMarkMask;



    outStyle = DxuiHexViewTypes::ByteStyle();

    if (isSelected)
    {
        return false;
    }

    if (kind == BlockHexSource::kMarkDiffers)
    {
        outStyle.underline = m_differenceArgb | 0xFF000000u;
    }

    if (m_isComparing && (mark & kMatchBit) != 0)
    {
        outStyle.ink = m_matchInkArgb;
    }

    if (kind == BlockHexSource::kMarkField)
    {
        outStyle.fill = m_hoverArgb;
    }

    return outStyle.underline != 0 || outStyle.fill != 0 || outStyle.ink != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::GetMarkColor
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockHexPane::GetMarkColor (uint8_t mark) const
{
    return mark == BlockHexSource::kMarkChanged ? m_changedArgb
         : mark == BlockHexSource::kMarkDiffers ? m_differenceArgb | 0xFF000000u
         : mark == BlockHexSource::kMarkField   ? m_hoverArgb
         :                                        m_linkArgb;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::SetTheme
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::SetTheme (const IDxuiTheme & theme)
{
    DiskInspectorPalette  palette = DiskInspectorPalette::Resolve (theme);



    m_changedArgb    = palette.colors.pendingEdit;
    m_differenceArgb = palette.colors.difference;
    m_linkArgb       = theme.Accent();
    m_hoverArgb      = theme.ContentHover();
    m_matchInkArgb   = DxuiColor::Mix (theme.TextViewBackground(), theme.Foreground(), kMatchInkShare);
    m_edgeArgb       = DxuiColor::Mix (theme.TextViewBackground(), theme.Foreground(), kEdgeShare);

    m_fields->SetDifferenceArgb (m_differenceArgb);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::ShowBytes
//
//  The current block's fields, and while comparing, B's beside them. Each
//  loaded block in view is copied into the streams, and the current block
//  too, wherever the views are. A new current block that isn't the view's
//  block is scrolled to, with the caret on its first byte.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockHexPane::ShowBytes (BlockInspectorModel & model)
{
    BlockInspectorModel::Block    bytes   = {};
    BlockInspectorModel::Block    other   = {};
    vector<BlockField>            fields;
    vector<BlockField>            fieldsB;
    BlockInspectorModel         * modelB  = model.GetOtherModel();
    uint32_t                      block   = model.GetBlock();
    bool                          isNew   = (int64_t) block != m_drawn;
    bool                          wasB    = m_isComparing;
    uint32_t                      first   = 0;
    uint32_t                      last    = 0;
    HRESULT                       hr      = S_OK;



    m_isComparing = model.IsComparing() && model.IsOpen();
    m_current     = block;

    m_streamA.SetLayout (model.GetBlockCount(), (uint32_t) BlockInspectorModel::kBlockBytes);
    m_streamB.SetLayout (m_isComparing && modelB != nullptr ? modelB->GetBlockCount() : 0, (uint32_t) BlockInspectorModel::kBlockBytes);
    m_streamA.ClearBoxes();
    m_streamB.ClearBoxes();
    m_highlighted.clear();

    hr = model.ReadBlock (block, bytes);
    IGNORE_RETURN_VALUE (hr, S_OK);

    model.GetFields (block, bytes, fields);
    m_fields->SetHeading   (L"Fields in block " + NumberFormat::FormatInteger (block));
    m_fields->SetEmptyText (L"There are no fields in this block.");

    if (m_isComparing && modelB != nullptr)
    {
        hr = model.ReadOtherBlock (m_otherBlock == kSameBlock ? block : m_otherBlock, other);
        IGNORE_RETURN_VALUE (hr, S_OK);

        modelB->GetFields (m_otherBlock == kSameBlock ? block : m_otherBlock, other, fieldsB);
    }

    //  The field under the pointer in the field list is marked again each
    //  time the marks are rebuilt; no field of a new block is under the
    //  pointer yet.
    if (isNew)
    {
        m_hoverField = {};
    }

    if (isNew && (int64_t) GetViewBlock() != (int64_t) block)
    {
        ScrollToBlock (block);
    }

    GetShownBlocks (first, last);

    for (uint32_t shown = first; shown <= last && shown < model.GetBlockCount(); shown++)
    {
        if (shown != block && model.IsLoaded (shown))
        {
            CopyBlock (model, shown);
        }
    }

    CopyBlock (model, block);

    if (isNew)
    {
        m_fields->SetFields (std::move (fields));
        m_fieldTip.Hide();

        m_drawn = block;
        m_hexA->GetHostEdit().ResetNibble();
    }
    else
    {
        m_fields->UpdateFields (std::move (fields));
    }

    m_fields->SetOtherFields (std::move (fieldsB));
    m_fields->SetColumnNames (BlockHeaderText::GetSideNames (model));

    m_hexB->SetVisible (m_isComparing);

    return isNew || wasB != m_isComparing;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::CopyBlock
//
//  A block's bytes into A's stream, marked: a pending edit, a byte that
//  differs from B's, a link, and on the current block, the field under the
//  pointer. While comparing, B's block of the same number goes into B's
//  stream with its differing bytes marked, and a byte that matches has the
//  match bit in both.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::CopyBlock (BlockInspectorModel & model, uint32_t block)
{
    BlockInspectorModel::Block  bytes   = {};
    BlockInspectorModel::Block  other   = {};
    vector<uint8_t>             marks (BlockInspectorModel::kBlockBytes, BlockHexSource::kMarkNone);
    vector<uint8_t>             marksB;
    vector<BlockField>          fields;
    bool                        isOther = m_isComparing && block < m_streamB.GetBoxCount();
    HRESULT                     hr      = S_OK;



    hr = model.ReadBlock (block, bytes);
    IGNORE_RETURN_VALUE (hr, S_OK);

    if (model.IsHighlighted (block))
    {
        m_highlighted.push_back (block);
    }

    for (size_t i = 0; i < marks.size(); i++)
    {
        if (model.GetEdits().IsChanged (block, (int) i))
        {
            marks[i] = BlockHexSource::kMarkChanged;
        }
    }

    model.GetFields (block, bytes, fields);

    for (const BlockField & field : fields)
    {
        if (field.link != BlockField::kNoLink)
        {
            MarkFieldBytes (marks, field.offset, field.length, field.pairOffset, BlockHexSource::kMarkLink);
        }
    }

    if (block == m_current && m_hoverField.length > 0)
    {
        MarkFieldBytes (marks, m_hoverField.offset, m_hoverField.length, m_hoverField.pairOffset, BlockHexSource::kMarkField);
    }

    if (isOther)
    {
        hr = model.ReadOtherBlock (block, other);
        IGNORE_RETURN_VALUE (hr, S_OK);

        marksB.assign (marks.size(), BlockHexSource::kMarkNone);

        for (size_t i = 0; i < marks.size(); i++)
        {
            if (bytes[i] == other[i])
            {
                marks[i]  |= kMatchBit;
                marksB[i] |= kMatchBit;
            }
            else
            {
                marksB[i] = BlockHexSource::kMarkDiffers;

                if (marks[i] == BlockHexSource::kMarkNone && model.IsDifferent (block))
                {
                    marks[i] = BlockHexSource::kMarkDiffers;
                }
            }
        }

        m_streamB.SetBox (block, other, marksB);
    }

    m_streamA.SetBox (block, bytes, marks);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::MarkFieldBytes
//
//  A field's bytes, and a split pointer's high byte at pairOffset.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::MarkFieldBytes (vector<uint8_t> & ioMarks, uint32_t offset, uint32_t length, int32_t pairOffset, uint8_t mark) const
{
    for (size_t i = offset; i < (size_t) offset + length && i < ioMarks.size(); i++)
    {
        ioMarks[i] = mark;
    }

    if (pairOffset >= 0 && (size_t) pairOffset < ioMarks.size())
    {
        ioMarks[(size_t) pairOffset] = mark;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::ToBlockOffset
//
////////////////////////////////////////////////////////////////////////////////

bool BlockHexPane::ToBlockOffset (uint64_t viewOffset, uint32_t & outBlock, uint32_t & outOffset) const
{
    if (viewOffset >= m_streamA.GetByteCount())
    {
        return false;
    }

    outBlock  = (uint32_t) (viewOffset / BlockInspectorModel::kBlockBytes);
    outOffset = (uint32_t) (viewOffset % BlockInspectorModel::kBlockBytes);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::ToViewOffset
//
////////////////////////////////////////////////////////////////////////////////

uint64_t BlockHexPane::ToViewOffset (uint32_t block, uint32_t offset) const
{
    return m_streamA.GetBoxStart (block) + offset;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::GetShownBlocks
//
//  Before the view is laid out, the rows in view are unknown, and the top
//  row's block alone is in view.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::GetShownBlocks (uint32_t & outFirst, uint32_t & outLast) const
{
    uint64_t  perRow = (uint64_t) std::max (1, m_hexA->GetBytesPerRow());
    uint64_t  rows   = (uint64_t) std::max (1, m_hexA->GetRowCap());
    uint64_t  top    = m_hexA->GetTopRow() * perRow;



    outFirst = m_streamA.GetBoxAt (top);
    outLast  = m_streamA.GetBoxAt (top + rows * perRow - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::GetViewBlock
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockHexPane::GetViewBlock() const
{
    uint32_t  first = 0;
    uint32_t  last  = 0;
    uint32_t  caret = 0;



    GetShownBlocks (first, last);

    if (m_hexA->HasSelection())
    {
        caret = m_streamA.GetBoxAt (m_hexA->GetCaret());

        if (caret >= first && caret <= last)
        {
            return caret;
        }
    }

    return first;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::ScrollToBlock
//
//  The caret goes on the block's first byte, so the view's block is the
//  block wherever the views scroll to next.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::ScrollToBlock (uint32_t block)
{
    uint64_t  perRow = (uint64_t) std::max (1, m_hexA->GetBytesPerRow());



    m_isQuiet = true;

    if (m_hexA->HasSelection() && m_streamA.GetBoxAt (m_hexA->GetCaret()) != block)
    {
        m_hexA->SelectByte (m_streamA.GetBoxStart (block), DxuiHexViewTypes::Column::Hex);
    }

    m_hexA->SetTopRow (m_streamA.GetBoxStart (block) / perRow);
    DxuiHexViewLink::CopyScroll (*m_hexA, *m_hexB);

    m_isQuiet = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::OnViewMoved
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::OnViewMoved()
{
    if (!m_isQuiet && m_onViewBlock)
    {
        m_onViewBlock (GetViewBlock());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::MarkField
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::MarkField (BlockInspectorModel & model, const BlockField * field)
{
    m_hoverField = (field != nullptr) ? HoverField { field->offset, field->length, field->pairOffset } : HoverField {};

    (void) ShowBytes (model);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::Layout
//
//  While comparing, the views go side by side or stacked, whichever fits
//  more of a block at once, with a title row over each.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::Layout (const RECT & hexPx, const RECT & fieldsPx, const DxuiDpiScaler & scaler)
{
    HexPairLayout::Inputs  in;



    in.area      = hexPx;
    in.isPair    = m_isComparing;
    in.rowDip    = kTitleRowDip;
    in.unitBytes = (int) BlockInspectorModel::kBlockBytes;
    in.pickBytes = [&scaler] (float widthPx) { return HexPairLayout::FitBytesPerRow (scaler, widthPx, kBytesPerRow); };

    m_pair = HexPairLayout::Place (in, scaler);

    m_isQuiet = true;

    m_hexA->SetVisible   (true);
    m_hexB->SetVisible   (m_isComparing);
    m_fields->SetVisible (!IsRectEmpty (&fieldsPx));

    m_hexA->Layout   (m_pair.a, scaler);
    m_hexB->Layout   (m_isComparing ? m_pair.b : RECT {}, scaler);
    m_fields->Layout (fieldsPx, scaler);
    FitRows ((int) (m_pair.a.right - m_pair.a.left), scaler);

    m_isQuiet = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::RefitRows
//
////////////////////////////////////////////////////////////////////////////////

bool BlockHexPane::RefitRows (const DxuiDpiScaler & scaler)
{
    if (m_hexA->GetContentWidthPx() == m_contentPx)
    {
        return false;
    }

    FitRows ((int) (m_hexA->GetBounds().right - m_hexA->GetBounds().left), scaler);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::FitRows
//
//  The most bytes in a row, of 16, 8 and 4, whose columns fit A's view, so
//  no scroll bar across is drawn; B's view takes the same. Before the view
//  has measured its text, the rows stay as they are. The views stay at the
//  same block.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::FitRows (int widthPx, const DxuiDpiScaler & scaler)
{
    int       room   = widthPx - scaler.ToPx ((int) kHexScrollDip);
    int       bytes  = m_hexA->GetBytesPerRow();
    int       was    = bytes;
    uint64_t  topAt  = m_hexA->GetTopRow() * (uint64_t) std::max (1, was);
    bool      quiet  = m_isQuiet;



    for (int count : { 16, 8, 4 })
    {
        m_hexA->SetBytesPerRow (count);
        bytes = count;

        if (m_hexA->GetContentWidthPx() == 0 || m_hexA->GetContentWidthPx() <= room)
        {
            break;
        }
    }

    m_isQuiet = true;

    m_hexA->SetBytesPerRow (bytes);
    m_hexB->SetBytesPerRow (bytes);

    if (bytes != was)
    {
        m_hexA->SetTopRow (topAt / (uint64_t) bytes);
    }

    DxuiHexViewLink::CopyScroll (*m_hexA, *m_hexB);

    m_isQuiet   = quiet;
    m_contentPx = m_hexA->GetContentWidthPx();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::MeasureMinHexPx
//
////////////////////////////////////////////////////////////////////////////////

int BlockHexPane::MeasureMinHexPx (const DxuiDpiScaler & scaler)
{
    int  bytes  = m_hexA->GetBytesPerRow();
    int  width  = 0;



    m_hexA->SetBytesPerRow (kMinHexBytes);
    width = m_hexA->GetContentWidthPx() > 0 ? m_hexA->GetContentWidthPx() + scaler.ToPx ((int) kHexScrollDip) : 0;
    m_hexA->SetBytesPerRow (bytes);

    return width;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::FitHexWidthPx
//
//  The frame is counted whether or not the block is edited, so entering
//  and leaving edit mode doesn't move the views.
//
////////////////////////////////////////////////////////////////////////////////

int BlockHexPane::FitHexWidthPx (int widthPx, const DxuiDpiScaler & scaler)
{
    int  frame = std::max (1, scaler.ToPx (DxuiHexHostEdit::kEditFrameDip));



    if (m_isComparing)
    {
        return widthPx;
    }

    FitRows (widthPx - 2 * frame, scaler);

    if (m_contentPx == 0)
    {
        return widthPx;
    }

    return std::min (widthPx, m_contentPx + scaler.ToPx ((int) kHexScrollDip) + 2 * frame);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::GetTooltip
//
//  A split pointer's high byte lies outside its field, at pairOffset. The
//  fields are the current block's, so a byte of another block has no field
//  in the tip.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockHexPane::GetTooltip (POINT pointPx, const BlockInspectorModel & model, std::wstring & outText, RECT & outAnchorPx, vector<DxuiTooltipSwatch> & outSwatches) const
{
    RECT                    boundsB  = m_hexB->GetBounds();
    bool                    isB      = m_hexB->IsVisible() && PtInRect (&boundsB, pointPx) != FALSE;
    const BlockHexView    & view     = isB ? *m_hexB : *m_hexA;
    DxuiHexView::HitResult  hit      = view.IsVisible() ? view.HitTestPoint (pointPx) : DxuiHexView::HitResult();
    uint8_t                 mark     = BlockHexSource::kMarkNone;
    const BlockField      * field    = nullptr;
    int                     noteLine = -1;
    uint32_t                block    = 0;
    uint32_t                at       = 0;
    std::wstring            side;



    if (!hit.hit || !ToBlockOffset (hit.offset, block, at) || view.GetSource()->IsByteAbsent (hit.offset))
    {
        return false;
    }

    view.GetSource()->ReadMarks (hit.offset, std::span<uint8_t> (&mark, 1));
    mark &= kMarkMask;

    for (const BlockField & candidate : m_fields->GetFields())
    {
        if (block == m_current && !isB && field == nullptr && (candidate.Contains (at) || candidate.pairOffset == (int) at))
        {
            field = &candidate;
        }
    }

    if (m_isComparing)
    {
        side = isB ? BlockHeaderText::GetSideNames (model).b : BlockHeaderText::GetSideNames (model).a;
    }

    outText = L"Block " + NumberFormat::FormatInteger (block) + L"\n"
            + BlockHeaderText::BuildByteTip (at, mark, field, side, noteLine);

    if (noteLine >= 0)
    {
        outSwatches = { { noteLine + 1, GetMarkColor (mark) } };
    }
    else
    {
        outSwatches.clear();
    }

    outAnchorPx = { pointPx.x, pointPx.y, pointPx.x + 1, pointPx.y + 1 };

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::PaintTitles
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::PaintTitles (IDxuiTextRenderer & text, const IDxuiTheme & theme, const BlockInspectorModel & model, const DxuiDpiScaler & scaler) const
{
    float  textPx = scaler.ToPxf (kTitleTextDip);



    if (!m_isComparing)
    {
        return;
    }

    for (int side = 0; side < 2; side++)
    {
        const RECT          & r    = (side == 0) ? m_pair.titleA : m_pair.titleB;
        const std::wstring    name = (side == 0) ? BlockHeaderText::GetSideNames (model).a : BlockHeaderText::GetSideNames (model).b;



        text.DrawString (name.c_str(), (float) r.left, (float) r.top, (float) (r.right - r.left), (float) (r.bottom - r.top),
                         theme.HeadingForeground(), textPx, DxuiTheme::kBodyFace, DxuiTextHAlign::Left, DxuiTextVAlign::Center,
                         DxuiFontWeight::SemiBold, false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::UpdateFieldTip
//
//  As Casso Explorer's tree draws a name its pane cuts off: the field row
//  under the pointer whole, laid over the row and on over the map, at
//  once, with the pointer passing through to the row. A press, the wheel
//  or leaving the row hides it.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::UpdateFieldTip (const DxuiMouseEvent & ev, IDxuiTextRenderer * text, const IDxuiTheme * theme)
{
    int   row = -1;
    RECT  box = {};



    if (ev.kind == DxuiMouseEventKind::Move && text != nullptr && theme != nullptr && m_fields->IsVisible())
    {
        row = m_fields->FindRowAt (ev.positionDip);
    }

    if (row < 0 || !m_fields->GetClippedRowRect (row, *text, box))
    {
        m_fieldTip.Hide();
        return;
    }

    m_fieldTip.Show (box, theme->BackgroundElevated() | 0xFF000000u, [this, row, theme] (IDxuiPainter & painter, IDxuiTextRenderer & rowText)
    {
        m_fields->PaintRowTip (row, painter, rowText, *theme);
    });
}
