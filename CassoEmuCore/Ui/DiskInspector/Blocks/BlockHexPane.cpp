#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Ui/DiskInspector/Blocks/BlockFieldsView.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderText.h"
#include "Ui/DiskInspector/Blocks/BlockHexPane.h"
#include "Ui/DiskInspector/Blocks/BlockHexView.h"
#include "Core/NumberFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::Create
//
//  Typing in A's view changes A's image, and typing in B's view changes
//  B's image. The link copies A's
//  settings and scroll to B's view and back, and the same bytes are
//  selected in both, as in the Sector data tab.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::Create (DxuiPanel & parent)
{
    m_hexA   = parent.CreateChild<BlockHexView>();
    m_hexB   = parent.CreateChild<BlockHexView>();
    m_fields = parent.CreateChild<BlockFieldsView>();

    InitView (*m_hexA, m_streamA);
    InitView (*m_hexB, m_streamB);

    m_hexB->SetVisible (false);

    m_link.Link (*m_hexA, *m_hexB);
    m_link.SetOnScrolled ([this] (bool fromFirst)
    {
        (void) fromFirst;

        OnViewMoved();
    });

    m_hexA->SetOnSelectionChanged ([this] () { InspectorHexLook::CopySelection (*m_hexA, *m_hexB, m_isCopyingSel); OnViewMoved(); });
    m_hexB->SetOnSelectionChanged ([this] () { InspectorHexLook::CopySelection (*m_hexB, *m_hexA, m_isCopyingSel); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::InitView
//
//  The Sector data tab's view settings, with a fixed row width the pane
//  fits to the view.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::InitView (BlockHexView & view, BoxedHexStream & stream)
{
    InspectorHexLook::InitView (view);

    stream.SetAbsentMark (InspectorHexLook::kMarkPad);
    stream.SetLabel      ([] (uint32_t block) { return L"Block " + NumberFormat::FormatInteger (block); });
    stream.SetStyle      ([this] (uint32_t block) { return GetBoxStyle (block); });

    view.SetSource      (&stream);
    view.SetBytesPerRow (kBytesPerRow);
    view.SetPaintTheme  (&m_look.GetPanelTheme());
    view.SetByteStyle   ([this, &stream] (uint64_t offset, uint8_t mark, bool isSelected, DxuiHexViewTypes::Column column, DxuiHexViewTypes::ByteStyle & outStyle)
    {
        (void) column;

        return m_look.PickStyle (stream, offset, mark, isSelected, outStyle);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::GetBoxStyle
//
//  The current block's box is raised and in the accent color, as the Sector
//  data tab draws the selected sector's. The blocks highlighted on the map
//  are outlined in the accent color too; any other box has a plain edge.
//
////////////////////////////////////////////////////////////////////////////////

BoxedHexStream::BoxStyle BlockHexPane::GetBoxStyle (uint32_t block) const
{
    BoxedHexStream::BoxStyle  style;
    bool                      isLit = std::find (m_highlighted.begin(), m_highlighted.end(), block) != m_highlighted.end();



    style.isRaised = block == m_current;
    style.argb     = (style.isRaised || isLit) ? m_look.GetSelectedArgb() : m_look.GetEdgeArgb();

    return style;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::SetTheme
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::SetTheme (const IDxuiTheme & theme, const DiskInspectorColors & colors)
{
    m_look.SetTheme (theme, colors);
    m_fields->SetDifferenceArgb (colors.difference);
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
    m_streamB.SetLayout (m_isComparing && modelB != nullptr ? std::max (model.GetBlockCount(), modelB->GetBlockCount()) : 0, (uint32_t) BlockInspectorModel::kBlockBytes);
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
        m_hexB->GetHostEdit().ResetNibble();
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
//  BlockHexPane::PickMark
//
//  A byte's one mark, the first that applies: a pending edit, the field
//  under the pointer, a byte that differs from the other image's in a
//  block that is different, a link, or, while comparing, a byte that
//  matches.
//
////////////////////////////////////////////////////////////////////////////////

uint8_t BlockHexPane::PickMark (bool isChanged, bool isCompared, bool isSame, bool isDifferent, uint8_t fieldMark)
{
    if (isChanged)
    {
        return InspectorHexLook::kMarkChanged;
    }

    if (fieldMark == InspectorHexLook::kMarkField)
    {
        return fieldMark;
    }

    if (isCompared && !isSame && isDifferent)
    {
        return InspectorHexLook::kMarkDiffers;
    }

    if (fieldMark != InspectorHexLook::kMarkNone)
    {
        return fieldMark;
    }

    return (isCompared && isSame) ? InspectorHexLook::kMarkMatches : InspectorHexLook::kMarkNone;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::CopyBlock
//
//  A block's bytes into A's stream, with their pending edits, marked by
//  PickMark. While comparing, B's block of the same number goes into B's
//  stream with B's pending edits, marked the same way, so a byte that
//  differs is marked in both.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::CopyBlock (BlockInspectorModel & model, uint32_t block)
{
    BlockInspectorModel::Block    bytes    = {};
    BlockInspectorModel::Block    other    = {};
    vector<uint8_t>               fieldOf (BlockInspectorModel::kBlockBytes, InspectorHexLook::kMarkNone);
    vector<uint8_t>               marks   (BlockInspectorModel::kBlockBytes, InspectorHexLook::kMarkNone);
    vector<uint8_t>               marksB  (BlockInspectorModel::kBlockBytes, InspectorHexLook::kMarkNone);
    vector<BlockField>            fields;
    BlockInspectorModel         * modelB   = model.GetOtherModel();
    bool                          isOther  = m_isComparing && modelB != nullptr && block < m_streamB.GetBoxCount();
    bool                          isDiffer = model.IsDifferent (block);
    bool                          isSame   = false;
    HRESULT                       hr       = S_OK;



    hr = model.ReadBlock (block, bytes);
    IGNORE_RETURN_VALUE (hr, S_OK);

    if (model.IsHighlighted (block))
    {
        m_highlighted.push_back (block);
    }

    model.GetFields (block, bytes, fields);

    for (const BlockField & field : fields)
    {
        if (field.link != BlockField::kNoLink)
        {
            MarkFieldBytes (fieldOf, field.offset, field.length, field.pairOffset, InspectorHexLook::kMarkLink);
        }
    }

    if (block == m_current && m_hoverField.length > 0)
    {
        MarkFieldBytes (fieldOf, m_hoverField.offset, m_hoverField.length, m_hoverField.pairOffset, InspectorHexLook::kMarkField);
    }

    if (isOther)
    {
        hr = model.ReadOtherBlock (block, other);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    for (size_t i = 0; i < marks.size(); i++)
    {
        isSame    = bytes[i] == other[i];
        marks[i]  = PickMark (model.GetEdits().IsChanged (block, (int) i), isOther, isSame, isDiffer, fieldOf[i]);
        marksB[i] = PickMark (isOther && modelB->GetEdits().IsChanged (block, (int) i), isOther, isSame, isDiffer, InspectorHexLook::kMarkNone);
    }

    if (isOther)
    {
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
    if (viewOffset >= std::max (m_streamA.GetByteCount(), m_streamB.GetByteCount()))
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
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::GetShownBlocks (uint32_t & outFirst, uint32_t & outLast) const
{
    ShownRows  rows;
    RECT       bounds = m_hexA->GetBounds();



    rows.topRow     = m_hexA->GetTopRow();
    rows.perRow     = (uint64_t) std::max (1, m_hexA->GetBytesPerRow());
    rows.rowCap     = m_hexA->GetRowCap();
    rows.heightPx   = (int) (bounds.bottom - bounds.top);
    rows.rowGuessPx = m_rowGuessPx;

    FindShownBlocks (rows, m_streamA.GetBoxBytes(), m_streamA.GetBoxCount(), outFirst, outLast);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::FindShownBlocks
//
//  GetRowCap counts whole rows only, and is 0 before the view measures a
//  row; the row partly in view at the bottom is drawn too.
//  Before the view has measured a row, its rows are guessed from its height,
//  so every block it will draw is loaded with the first.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::FindShownBlocks (const ShownRows & rows, uint32_t boxBytes, uint32_t boxCount, uint32_t & outFirst, uint32_t & outLast)
{
    uint64_t  perRow  = std::max<uint64_t> (rows.perRow, 1);
    uint64_t  inView  = 1;
    uint64_t  top     = rows.topRow * perRow;
    uint64_t  end     = 0;
    uint64_t  box     = std::max<uint64_t> (boxBytes, 1);



    if (rows.rowCap > 0)
    {
        inView = (uint64_t) rows.rowCap + 1;
    }
    else if (rows.rowGuessPx > 0 && rows.heightPx > 0)
    {
        inView = (uint64_t) (rows.heightPx / rows.rowGuessPx) + 1;
    }

    end      = top + inView * perRow - 1;
    outFirst = (uint32_t) std::min<uint64_t> (top / box, boxCount > 0 ? boxCount - 1 : 0);
    outLast  = (uint32_t) std::min<uint64_t> (end / box, boxCount > 0 ? boxCount - 1 : 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::IsMissingBlocks
//
////////////////////////////////////////////////////////////////////////////////

bool BlockHexPane::IsMissingBlocks() const
{
    uint32_t  first = 0;
    uint32_t  last  = 0;



    if (m_streamA.GetBoxCount() == 0 || !m_hexA->IsVisible())
    {
        return false;
    }

    GetShownBlocks (first, last);

    for (uint32_t block = first; block <= last; block++)
    {
        if (!m_streamA.HasBox (block))
        {
            return true;
        }
    }

    return false;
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
//  The views sit on the panel as the Sector data tab's do, inset by the
//  panel's corner radius at the top and bottom and by its padding at the
//  left. While comparing, they go side by side or stacked, whichever fits
//  more of a block at once or as chosen, with a title row over each.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::Layout (const RECT & hexPx, const RECT & fieldsPx, const DxuiDpiScaler & scaler)
{
    int                    pad    = scaler.ToPx ((int) InspectorHexLook::kPanelPadDip);
    int                    radius = scaler.ToPx ((int) InspectorHexLook::kPanelRadiusDip);
    HexPairLayout::Inputs  in;



    m_area       = hexPx;
    m_rowGuessPx = scaler.ToPx (InspectorHexLook::kRowDip);

    in.area        = { std::min (hexPx.left + pad, hexPx.right), hexPx.top + radius, hexPx.right, std::max (hexPx.top + radius, hexPx.bottom - radius) };
    in.isPair      = m_isComparing;
    in.arrangement = m_arrangement;
    in.rowDip      = InspectorHexLook::kRowDip;
    in.unitBytes   = (int) BlockInspectorModel::kBlockBytes;
    in.pickBytes   = [&scaler] (float widthPx) { return HexPairLayout::FitBytesPerRow (scaler, widthPx, kBytesPerRow); };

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
    width = m_hexA->GetContentWidthPx() > 0 ? m_hexA->GetContentWidthPx() + scaler.ToPx ((int) kHexScrollDip) + scaler.ToPx ((int) InspectorHexLook::kPanelPadDip) : 0;
    m_hexA->SetBytesPerRow (bytes);

    return width;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::FitHexWidthPx
//
//  The frame is counted whether or not the block is edited, so entering
//  and leaving edit mode doesn't move the views. The panel's padding is
//  at the left of the views.
//
////////////////////////////////////////////////////////////////////////////////

int BlockHexPane::FitHexWidthPx (int widthPx, const DxuiDpiScaler & scaler)
{
    int  frame = std::max (1, scaler.ToPx (DxuiHexHostEdit::kEditFrameDip));
    int  pad   = scaler.ToPx ((int) InspectorHexLook::kPanelPadDip);



    if (m_isComparing)
    {
        return widthPx;
    }

    FitRows (widthPx - 2 * frame - pad, scaler);

    if (m_contentPx == 0)
    {
        return widthPx;
    }

    return std::min (widthPx, m_contentPx + scaler.ToPx ((int) kHexScrollDip) + 2 * frame + pad);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::GetTooltip
//
//  A box's label the view cuts off has its full text as a tip, as in the
//  Sector data tab. A split pointer's high byte lies outside its field, at
//  pairOffset. The fields are the current block's, so a byte of another
//  block has no field in the tip.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockHexPane::GetTooltip (POINT pointPx, const BlockInspectorModel & model, std::wstring & outText, RECT & outAnchorPx, vector<DxuiTooltipSwatch> & outSwatches) const
{
    RECT                    boundsB  = m_hexB->GetBounds();
    bool                    isB      = m_hexB->IsVisible() && PtInRect (&boundsB, pointPx) != FALSE;
    const BlockHexView    & view     = isB ? *m_hexB : *m_hexA;
    DxuiHexView::HitResult  hit      = view.IsVisible() ? view.HitTestPoint (pointPx) : DxuiHexView::HitResult();
    uint8_t                 mark     = InspectorHexLook::kMarkNone;
    const BlockField      * field    = nullptr;
    int                     noteLine = -1;
    uint32_t                block    = 0;
    uint32_t                at       = 0;
    std::wstring            side;



    if (view.IsVisible() && view.TryGetLabelTipAt (pointPx, outAnchorPx, outText))
    {
        outSwatches.clear();
        return true;
    }

    if (!hit.hit || !ToBlockOffset (hit.offset, block, at) || view.GetSource()->IsByteAbsent (hit.offset))
    {
        return false;
    }

    view.GetSource()->ReadMarks (hit.offset, std::span<uint8_t> (&mark, 1));

    for (const BlockField & candidate : m_fields->GetFields())
    {
        if (block == m_current && !isB && field == nullptr && (candidate.Contains (at) || candidate.pairOffset == (int) at))
        {
            field = &candidate;
        }
    }

    if (m_isComparing)
    {
        side = isB ? BlockHeaderText::GetSideNames (model).a : BlockHeaderText::GetSideNames (model).b;
    }

    outText = L"Block " + NumberFormat::FormatInteger (block) + L"\n"
            + BlockHeaderText::BuildByteTip (at, mark, field, side, noteLine);

    if (noteLine >= 0)
    {
        outSwatches = { { noteLine + 1, m_look.GetMarkArgb (mark) } };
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
//  BlockHexPane::PaintPanel
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::PaintPanel (IDxuiPainter & painter, const DxuiDpiScaler & scaler) const
{
    int  pad = scaler.ToPx ((int) InspectorHexLook::kPanelPadDip);



    if (IsRectEmpty (&m_area))
    {
        return;
    }

    m_look.PaintPanel (painter, { std::min (m_area.left + pad, m_area.right), m_area.top, m_area.right, m_area.bottom }, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::PaintTitles
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::PaintTitles (IDxuiTextRenderer & text, const BlockInspectorModel & model, const DxuiDpiScaler & scaler) const
{
    SideNames  names = BlockHeaderText::GetSideNames (model);



    if (!m_isComparing)
    {
        return;
    }

    m_look.PaintTitle (text, names.a, m_pair.titleA, scaler);
    m_look.PaintTitle (text, names.b, m_pair.titleB, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::AddArrangementMenu
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::AddArrangementMenu (std::vector<DxuiPopupMenuItem> & items, std::function<void()> onChanged)
{
    if (m_isComparing)
    {
        InspectorHexLook::AddArrangementMenu (items, m_arrangement, std::move (onChanged));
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
