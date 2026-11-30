#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Ui/DiskInspector/Blocks/BlockFieldsView.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderText.h"
#include "Ui/DiskInspector/Blocks/BlockHexPane.h"
#include "Ui/DiskInspector/Blocks/BlockHexView.h"
#include "Ui/DiskInspector/DiskInspectorPalette.h"
#include "Core/NumberFormat.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/Inspector/DiskComparer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::Create
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::Create (DxuiPanel & parent)
{
    m_hex    = parent.CreateChild<BlockHexView>();
    m_fields = parent.CreateChild<BlockFieldsView>();

    m_source.SetAbsentMark (BlockHexSource::kMarkAbsent);

    m_hex->SetBytesPerRow  (kBytesPerRow);
    m_hex->SetTextEncoding (DxuiHexView::TextEncoding::AppleHighBit);
    m_hex->SetMarkColor    ([this] (uint8_t mark, uint32_t & outArgb)
    {
        outArgb = GetMarkColor (mark);

        return mark != BlockHexSource::kMarkNone && mark != BlockHexSource::kMarkDiffers && mark != BlockHexSource::kMarkField && mark != BlockHexSource::kMarkAbsent;
    });
    m_hex->SetByteStyle    ([this] (uint64_t offset, uint8_t mark, bool isSelected, DxuiHexViewTypes::Column column, DxuiHexViewTypes::ByteStyle & outStyle)
    {
        (void) column;

        return PickStyle (offset, mark, isSelected, outStyle);
    });

    m_hex->GetHostEdit().SetIsChanged ([] (uint64_t offset, uint8_t mark)
    {
        (void) offset;

        return mark == BlockHexSource::kMarkChanged;
    });

    m_hex->SetTightRegionEdges (true);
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

bool BlockHexPane::PickStyle (uint64_t offset, uint8_t mark, bool isSelected, DxuiHexViewTypes::ByteStyle & outStyle) const
{
    bool      isB = false;
    uint32_t  at  = 0;



    outStyle = DxuiHexViewTypes::ByteStyle();

    if (!isSelected && mark == BlockHexSource::kMarkDiffers)
    {
        outStyle.underline = m_differenceArgb | 0xFF000000u;
    }

    if (!isSelected && m_isComparing && ToBlockOffset (offset, isB, at) && at < m_isMatch.size() && m_isMatch[at])
    {
        outStyle.ink = m_matchInkArgb;
    }

    //  The field under the pointer in the field list has the list's hover
    //  fill behind its bytes.
    if (!isSelected && mark == BlockHexSource::kMarkField)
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

    m_fields->SetDifferenceArgb (m_differenceArgb);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::ShowBytes
//
//  The block's bytes, or the header's, with their marks and fields. While
//  comparing, the other image's block too, and its fields beside this one's.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockHexPane::ShowBytes (BlockInspectorModel & model)
{
    BlockInspectorModel::Block  bytes   = {};
    BlockInspectorModel::Block  other   = {};
    vector<BlockField>          fields;
    vector<BlockField>          fieldsB;
    uint32_t                    block   = model.GetBlock();
    int64_t                     drawn   = (int64_t) block;
    bool                        isNew   = drawn != m_drawn;
    bool                        wasB    = m_isComparing;
    HRESULT                     hr      = S_OK;
    size_t                      i       = 0;



    hr = model.ReadBlock (block, bytes);
    IGNORE_RETURN_VALUE (hr, S_OK);

    model.GetFields (block, bytes, fields);
    m_fields->SetHeading   (L"Fields in block " + NumberFormat::FormatInteger (block));
    m_fields->SetEmptyText (L"There are no fields in this block.");

    m_isComparing = model.IsComparing() && model.IsOpen();
    m_bytesA.assign (bytes.begin(), bytes.end());
    m_marksA.assign (bytes.size(), BlockHexSource::kMarkNone);
    m_bytesB.clear();
    m_isMatch.clear();

    for (i = 0; i < bytes.size(); i++)
    {
        if (model.GetEdits().IsChanged (block, (int) i))
        {
            m_marksA[i] = BlockHexSource::kMarkChanged;
        }
    }

    if (m_isComparing)
    {
        hr = model.ReadOtherBlock (m_otherBlock == kSameBlock ? block : m_otherBlock, other);
        IGNORE_RETURN_VALUE (hr, S_OK);

        m_bytesB.assign (other.begin(), other.end());
        m_isMatch.assign (bytes.size(), true);
        //  B's fields from B's maps, at B's block.
        if (model.GetOtherModel() != nullptr)
        {
            model.GetOtherModel()->GetFields (m_otherBlock == kSameBlock ? block : m_otherBlock, other, fieldsB);
        }

        for (i = 0; i < bytes.size(); i++)
        {
            m_isMatch[i] = bytes[i] == other[i];

            if (!m_isMatch[i] && model.IsDifferent (block))
            {
                m_marksA[i] = BlockHexSource::kMarkDiffers;
            }
        }
    }

    for (const BlockField & field : fields)
    {
        if (field.link != BlockField::kNoLink)
        {
            MarkFieldBytes (m_marksA, field.offset, field.length, field.pairOffset, BlockHexSource::kMarkLink);
        }
    }

    //  The field under the pointer in the field list, marked again each time
    //  the marks are rebuilt; no field of a new block is under the pointer yet.
    if (isNew)
    {
        m_hoverField = {};
    }

    if (m_hoverField.length > 0)
    {
        MarkFieldBytes (m_marksA, m_hoverField.offset, m_hoverField.length, m_hoverField.pairOffset, BlockHexSource::kMarkField);
    }

    ComposeBytes();

    if (isNew)
    {
        m_fields->SetFields (std::move (fields));
        m_fieldTip.Hide();

        m_drawn = drawn;
        m_hex->GetHostEdit().ResetNibble();
    }
    else
    {
        m_fields->UpdateFields (std::move (fields));
    }

    m_fields->SetOtherFields (std::move (fieldsB));

    if (isNew || wasB != m_isComparing)
    {
        m_hex->SetSource (&m_source);
    }

    return isNew || wasB != m_isComparing;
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
//  BlockHexPane::ComposeBytes
//
//  The hex view's bytes from A's and B's blocks. Outside a comparison they
//  are A's block. While comparing they are BlockCompareRows' rows, each
//  as wide as the view's, a pair's B row with its differing bytes marked,
//  and the rest of a short row absent.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::ComposeBytes()
{
    uint32_t              width  = (uint32_t) std::max (1, m_hex->GetBytesPerRow());
    vector<Byte>          view;
    vector<uint8_t>       marks;
    vector<std::wstring>  labels;
    uint32_t              at     = 0;
    size_t                i      = 0;



    if (!m_isComparing)
    {
        m_composedRow = 0;
        m_source.SetBytes     (m_bytesA);
        m_source.SetRowLabels ({}, 1);

        for (i = 0; i < m_marksA.size(); i++)
        {
            m_source.SetMark (i, m_marksA[i]);
        }

        return;
    }

    m_composedRow = width;
    m_rows.Build (m_isMatch, width);

    view.assign  (m_rows.GetRowCount() * width, 0);
    marks.assign (view.size(), BlockHexSource::kMarkAbsent);

    for (size_t row = 0; row < m_rows.GetRowCount(); row++)
    {
        const BlockCompareRow  & r = m_rows.GetRow (row);

        labels.push_back (m_rows.GetRowLabel (row));

        for (uint32_t column = 0; column < r.count; column++)
        {
            at = r.first + column;
            i  = row * width + column;

            view[i]  = r.isB ? m_bytesB[at] : m_bytesA[at];
            marks[i] = !r.isB ? m_marksA[at] : m_isMatch[at] ? BlockHexSource::kMarkNone : BlockHexSource::kMarkDiffers;
        }
    }

    m_source.SetBytes     (view);
    m_source.SetRowLabels (std::move (labels), width);

    for (i = 0; i < marks.size(); i++)
    {
        m_source.SetMark (i, marks[i]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::ToBlockOffset
//
////////////////////////////////////////////////////////////////////////////////

bool BlockHexPane::ToBlockOffset (uint64_t viewOffset, bool & outIsB, uint32_t & outOffset) const
{
    if (!m_isComparing)
    {
        outIsB    = false;
        outOffset = (uint32_t) viewOffset;

        return viewOffset < m_bytesA.size();
    }

    return m_rows.ToBlock (viewOffset, outIsB, outOffset);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::ToViewOffset
//
////////////////////////////////////////////////////////////////////////////////

uint64_t BlockHexPane::ToViewOffset (uint32_t blockOffset) const
{
    return m_isComparing ? m_rows.ToView (blockOffset, false) : blockOffset;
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
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::Layout (const RECT & hexPx, const RECT & fieldsPx, const DxuiDpiScaler & scaler)
{
    m_hex->SetVisible    (true);
    m_fields->SetVisible (true);

    m_hex->Layout    (hexPx, scaler);
    m_fields->Layout (fieldsPx, scaler);
    FitRows ((int) (m_hex->GetBounds().right - m_hex->GetBounds().left), scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::RefitRows
//
////////////////////////////////////////////////////////////////////////////////

bool BlockHexPane::RefitRows (const DxuiDpiScaler & scaler)
{
    if (m_hex->GetContentWidthPx() == m_contentPx)
    {
        return false;
    }

    FitRows ((int) (m_hex->GetBounds().right - m_hex->GetBounds().left), scaler);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::FitRows
//
//  The most bytes in a row, of 16, 8 and 4, whose columns fit the hex
//  view's width, so no scroll bar across is drawn. Before the view has
//  measured its text, the rows stay as they are.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::FitRows (int widthPx, const DxuiDpiScaler & scaler)
{
    int  room  = widthPx - scaler.ToPx ((int) kHexScrollDip);
    int  bytes = m_hex->GetBytesPerRow();



    for (int count : { 16, 8, 4 })
    {
        m_hex->SetBytesPerRow (count);
        bytes = count;

        if (m_hex->GetContentWidthPx() == 0 || m_hex->GetContentWidthPx() <= room)
        {
            break;
        }
    }

    m_hex->SetBytesPerRow (bytes);
    m_contentPx = m_hex->GetContentWidthPx();

    if (m_isComparing && m_composedRow != (uint32_t) bytes)
    {
        ComposeBytes();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::MeasureMinHexPx
//
////////////////////////////////////////////////////////////////////////////////

int BlockHexPane::MeasureMinHexPx (const DxuiDpiScaler & scaler)
{
    int  bytes  = m_hex->GetBytesPerRow();
    int  width  = 0;



    m_hex->SetBytesPerRow (kMinHexBytes);
    width = m_hex->GetContentWidthPx() > 0 ? m_hex->GetContentWidthPx() + scaler.ToPx ((int) kHexScrollDip) : 0;
    m_hex->SetBytesPerRow (bytes);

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
//  A split pointer's high byte lies outside its field, at pairOffset. A
//  byte of the other image's block has the field at its offset in this
//  block, since the two blocks are compared byte for byte.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockHexPane::GetTooltip (POINT pointPx, const BlockInspectorModel & model, std::wstring & outText, RECT & outAnchorPx, vector<DxuiTooltipSwatch> & outSwatches) const
{
    DxuiHexView::HitResult  hit      = m_hex->IsVisible() ? m_hex->HitTestPoint (pointPx) : DxuiHexView::HitResult();
    uint8_t                 mark     = BlockHexSource::kMarkNone;
    const BlockField      * field    = nullptr;
    int                     noteLine = -1;
    bool                    isB      = false;
    uint32_t                at       = 0;



    if (!hit.hit || hit.offset >= m_source.GetByteCount() || !ToBlockOffset (hit.offset, isB, at))
    {
        return false;
    }

    m_source.ReadMarks (hit.offset, std::span<uint8_t> (&mark, 1));

    for (const BlockField & candidate : m_fields->GetFields())
    {
        if (field == nullptr && (candidate.Contains (at) || candidate.pairOffset == (int) at))
        {
            field = &candidate;
        }
    }

    outText = BlockHeaderText::BuildByteTip (at, mark, field, isB ? GetThisName (model) : BlockHeaderText::GetOtherName (model), noteLine);

    if (noteLine >= 0)
    {
        outSwatches = { { noteLine, GetMarkColor (mark) } };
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
//  BlockHexPane::GetThisName
//
//  This image's name beside the other image's, while comparing.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockHexPane::GetThisName (const BlockInspectorModel & model)
{
    if (!model.IsComparing() || !model.IsOpen())
    {
        return std::wstring();
    }

    return DiskComparer::GetSideNames (TextEncoding::Utf8ToWide (model.GetFile().GetPath()), TextEncoding::Utf8ToWide (model.GetOther()->GetPath())).a;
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



    if (ev.kind == DxuiMouseEventKind::Move && text != nullptr && theme != nullptr)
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
