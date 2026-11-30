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
    m_hexB   = parent.CreateChild<BlockHexView>();
    m_fields = parent.CreateChild<BlockFieldsView>();

    for (BlockHexView * hex : { m_hex, m_hexB })
    {
        hex->SetBytesPerRow  (kBytesPerRow);
        hex->SetTextEncoding (DxuiHexView::TextEncoding::AppleHighBit);
        hex->SetMarkColor    ([this] (uint8_t mark, uint32_t & outArgb)
        {
            outArgb = GetMarkColor (mark);

            return mark != BlockHexSource::kMarkNone && mark != BlockHexSource::kMarkDiffers && mark != BlockHexSource::kMarkField;
        });
        hex->SetByteStyle    ([this] (uint64_t offset, uint8_t mark, bool isSelected, DxuiHexViewTypes::Column column, DxuiHexViewTypes::ByteStyle & outStyle)
        {
            (void) column;

            return PickStyle (offset, mark, isSelected, outStyle);
        });
    }

    m_hex->GetHostEdit().SetIsChanged ([] (uint64_t offset, uint8_t mark)
    {
        (void) offset;

        return mark == BlockHexSource::kMarkChanged;
    });

    m_hexB->GetHostEdit().SetEditable (false);
    m_hexB->SetVisible          (false);
    m_hexB->SetShowRegions      (true);
    m_hexB->SetTightRegionEdges (true);
    m_hex->SetTightRegionEdges  (true);

    m_link.Link (*m_hex, *m_hexB);
    m_hex->SetOnSelectionChanged  ([this] () { CopySelection (*m_hex, *m_hexB); });
    m_hexB->SetOnSelectionChanged ([this] () { CopySelection (*m_hexB, *m_hex); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::PickStyle
//
//  While comparing, a byte that matches the other image's is dimmed, as in
//  the Sectors tab, and one that differs has a band under it. The field
//  under the pointer has a fill behind it. The two views have bytes at the
//  same offsets, so one set of matches serves both.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockHexPane::PickStyle (uint64_t offset, uint8_t mark, bool isSelected, DxuiHexViewTypes::ByteStyle & outStyle) const
{
    outStyle = DxuiHexViewTypes::ByteStyle();

    if (!isSelected && mark == BlockHexSource::kMarkDiffers)
    {
        outStyle.underline = m_differenceArgb | 0xFF000000u;
    }

    if (!isSelected && m_isComparing && offset < m_isMatch.size() && m_isMatch[(size_t) offset])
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
//  BlockHexPane::CopySelection
//
//  One view's selection, copied to the other while comparing.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::CopySelection (DxuiHexView & from, DxuiHexView & to)
{
    if (m_isCopyingSel || !to.IsVisible())
    {
        return;
    }

    m_isCopyingSel = true;

    if (!from.HasSelection())
    {
        if (to.HasSelection())
        {
            to.ClearSelection();
        }
    }
    else if (!to.HasSelection() || to.GetSelectionAnchor() != from.GetSelectionAnchor() || to.GetCaret() != from.GetCaret())
    {
        to.SelectByte (from.GetSelectionAnchor(), from.GetActiveColumn());

        if (from.GetCaret() != from.GetSelectionAnchor())
        {
            to.ExtendSelectionTo (from.GetCaret());
        }
    }

    m_isCopyingSel = false;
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
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::ShowBytes
//
//  The block's bytes, or the header's, with their marks and fields.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockHexPane::ShowBytes (BlockInspectorModel & model)
{
    BlockInspectorModel::Block  bytes  = {};
    BlockInspectorModel::Block  other  = {};
    vector<BlockField>          fields;
    uint32_t                    block  = model.GetBlock();
    int64_t                     drawn  = (int64_t) block;
    bool                        isNew  = drawn != m_drawn;
    bool                        wasB   = m_isComparing;
    HRESULT                     hr     = S_OK;
    size_t                      i      = 0;



    hr = model.ReadBlock (block, bytes);
    IGNORE_RETURN_VALUE (hr, S_OK);

    m_source.SetBytes (bytes);
    model.GetFields (block, bytes, fields);
    m_fields->SetHeading   (L"Fields in block " + NumberFormat::FormatInteger (block));
    m_fields->SetEmptyText (L"There are no fields in this block.");

    for (i = 0; i < bytes.size(); i++)
    {
        if (model.GetEdits().IsChanged (block, (int) i))
        {
            m_source.SetMark (i, BlockHexSource::kMarkChanged);
        }
    }

    m_isMatch.clear();

    if (model.IsComparing())
    {
        hr = model.ReadOtherBlock (block, other);
        IGNORE_RETURN_VALUE (hr, S_OK);

        m_isMatch.assign (bytes.size(), true);

        for (i = 0; i < bytes.size(); i++)
        {
            m_isMatch[i] = bytes[i] == other[i];

            if (!m_isMatch[i] && model.IsDifferent (block))
            {
                m_source.SetMark (i, BlockHexSource::kMarkDiffers);
            }
        }
    }

    ShowOtherBytes (model, block, bytes);

    for (const BlockField & field : fields)
    {
        if (field.link == BlockField::kNoLink)
        {
            continue;
        }

        for (i = field.offset; i < (size_t) field.offset + field.length; i++)
        {
            m_source.SetMark (i, BlockHexSource::kMarkLink);
        }

        if (field.pairOffset >= 0)
        {
            m_source.SetMark ((uint64_t) field.pairOffset, BlockHexSource::kMarkLink);
        }
    }

    //  The field under the pointer in the field list, marked again each time
    //  the marks are rebuilt; a new block has none under the pointer yet.
    if (isNew)
    {
        m_hoverField = {};
    }

    for (i = m_hoverField.offset; i < m_hoverField.offset + m_hoverField.length && i < bytes.size(); i++)
    {
        m_source.SetMark (i, BlockHexSource::kMarkField);
    }

    if (m_hoverField.length > 0 && m_hoverField.pairOffset >= 0)
    {
        m_source.SetMark ((uint64_t) m_hoverField.pairOffset, BlockHexSource::kMarkField);
    }

    if (isNew)
    {
        m_fields->SetFields (std::move (fields));
        m_fieldTip.Hide();

        m_drawn = drawn;
        m_hex->SetSource (&m_source);
        m_hex->GetHostEdit().ResetNibble();
    }
    else
    {
        m_fields->UpdateFields (std::move (fields));
    }

    return isNew || wasB != m_isComparing;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::ShowOtherBytes
//
//  While comparing, the other image's block in the second view, with the
//  bytes that differ from this block's marked, and each view's block
//  outlined with its image's name. Otherwise the second view is hidden.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::ShowOtherBytes (BlockInspectorModel & model, uint32_t block, std::span<const Byte> bytes)
{
    BlockInspectorModel::Block  other = {};
    SideNames                   names;
    HRESULT                     hr    = S_OK;
    bool                        isNew = false;



    m_isComparing = model.IsComparing() && model.IsOpen();

    //  This image's block is outlined only while comparing.
    m_hex->SetShowRegions (m_isComparing);

    if (!m_isComparing)
    {
        m_source.SetRegions ({});
        m_hexB->SetVisible (false);
        return;
    }

    hr = model.ReadOtherBlock (block, other);
    IGNORE_RETURN_VALUE (hr, S_OK);

    names = DiskComparer::GetSideNames (TextEncoding::Utf8ToWide (model.GetFile().GetPath()), TextEncoding::Utf8ToWide (model.GetOther()->GetPath()));
    isNew = m_sourceB.GetByteCount() != other.size() || m_drawn != (int64_t) block;

    m_sourceB.SetBytes (other);

    for (size_t i = 0; i < other.size(); i++)
    {
        if (i >= bytes.size() || bytes[i] != other[i])
        {
            m_sourceB.SetMark (i, BlockHexSource::kMarkDiffers);
        }
    }

    m_source.SetRegions  ({ { 0, bytes.size(), names.a, s_kEdgeColor } });
    m_sourceB.SetRegions ({ { 0, other.size(), names.b, s_kEdgeColor } });

    if (isNew || !m_hexB->IsVisible())
    {
        m_hexB->SetSource (&m_sourceB);
        DxuiHexViewLink::CopySettings (*m_hex, *m_hexB);
    }

    m_hexB->SetVisible (true);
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
//  While comparing, the other image's view takes the lower half of the hex
//  area, under a gap.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::Layout (const RECT & hexPx, const RECT & fieldsPx, const DxuiDpiScaler & scaler)
{
    RECT  top    = hexPx;
    RECT  bottom = hexPx;
    LONG  gap    = scaler.ToPx ((int) s_kViewGapDip);



    if (m_isComparing)
    {
        top.bottom = hexPx.top + (hexPx.bottom - hexPx.top - gap) / 2;
        bottom.top = top.bottom + gap;
    }

    m_hex->SetVisible    (true);
    m_hexB->SetVisible   (m_isComparing);
    m_fields->SetVisible (true);

    m_hex->Layout    (top, scaler);
    m_hexB->Layout   (bottom, scaler);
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

    m_hex->SetBytesPerRow  (bytes);
    m_hexB->SetBytesPerRow (bytes);
    m_contentPx = m_hex->GetContentWidthPx();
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
    const BlockHexSource  * source   = &m_source;
    uint8_t                 mark     = BlockHexSource::kMarkNone;
    const BlockField      * field    = nullptr;
    int                     noteLine = -1;



    if (!hit.hit && m_hexB->IsVisible())
    {
        hit    = m_hexB->HitTestPoint (pointPx);
        source = &m_sourceB;
    }

    if (!hit.hit || hit.offset >= source->GetByteCount())
    {
        return false;
    }

    source->ReadMarks (hit.offset, std::span<uint8_t> (&mark, 1));

    for (const BlockField & candidate : m_fields->GetFields())
    {
        if (field == nullptr && (candidate.Contains ((uint32_t) hit.offset) || candidate.pairOffset == (int) hit.offset))
        {
            field = &candidate;
        }
    }

    outText = BlockHeaderText::BuildByteTip (hit.offset, mark, field, (source == &m_sourceB) ? GetThisName (model) : BlockHeaderText::GetOtherName (model), noteLine);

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
