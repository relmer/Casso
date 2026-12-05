#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockFieldList.h"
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

    InitView (*m_hexA, m_streamA, false);
    InitView (*m_hexB, m_streamB, true);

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
//  The Sector data tab's view settings, with as many bytes across as fit,
//  or the columns chosen in the view's menu. A block that differs has why
//  after its number, both in the difference's color.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::InitView (BlockHexView & view, BoxedHexStream & stream, bool isB)
{
    InspectorHexLook::InitView (view);

    stream.SetAbsentMark (InspectorHexLook::kMarkPad);
    stream.SetLabel      ([this, isB] (uint32_t block) { return GetBoxLabel (block, isB).full; });
    stream.SetShortLabel ([this, isB] (uint32_t block) { return GetBoxLabel (block, isB).brief; });
    stream.SetStyle      ([this, isB] (uint32_t block)
    {
        BoxedHexStream::BoxStyle  style = GetBoxStyle (block);
        std::wstring              reason;



        if (m_describe)
        {
            (void) m_describe (block, isB, reason, style.labelArgb);
        }

        return style;
    });

    view.SetSource      (&stream);
    view.SetPaintTheme  (&m_look.GetPanelTheme());
    view.SetByteStyle   ([this, &stream] (uint64_t offset, uint8_t mark, bool isSelected, DxuiHexViewTypes::Column column, DxuiHexViewTypes::ByteStyle & outStyle)
    {
        (void) column;

        return m_look.PickStyle (stream, offset, mark, isSelected, outStyle);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::GetBoxLabel
//
////////////////////////////////////////////////////////////////////////////////

BlockBoxLabel BlockHexPane::GetBoxLabel (uint32_t block, bool isB) const
{
    std::wstring  reason;
    uint32_t      argb   = 0;



    if (m_describe)
    {
        (void) m_describe (block, isB, reason, argb);
    }

    if (m_boxLabel)
    {
        return m_boxLabel (block, isB, reason);
    }

    return BlockHeaderText::FormatBoxLabel (block, std::wstring(), std::wstring(), reason);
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
//  BlockHexPane::SelectField
//
//  The views share the stream's layout, so a byte of the block has the
//  same offset in both.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::SelectField (uint32_t block, const BlockField & field)
{
    uint64_t  first = ToViewOffset (block, field.offset);
    uint64_t  last  = first + std::max<uint32_t> (field.length, 1) - 1;



    for (BlockHexView * view : { m_hexA, m_hexB })
    {
        if (view == m_hexB && !m_isComparing)
        {
            continue;
        }

        view->SelectByte        (first, DxuiHexView::Column::Hex);
        view->ExtendSelectionTo (last);
        view->EnsureByteVisible (first);
    }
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
//  block is scrolled to, with the caret on its first byte. True for the
//  first block drawn and when the comparison starts or ends, so the views
//  are laid out again only then, not for each new block. After a scroll,
//  isScroll keeps the blocks already copied, and only the blocks newly in
//  view and the old and new current blocks are copied.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockHexPane::ShowBytes (BlockInspectorModel & model, bool isScroll)
{
    BlockInspectorModel::Block    bytes   = {};
    BlockInspectorModel::Block    other   = {};
    vector<BlockField>            fields;
    vector<BlockField>            fieldsB;
    BlockInspectorModel         * modelB  = model.GetOtherModel();
    uint32_t                      block   = model.GetBlock();
    bool                          isNew   = (int64_t) block != m_drawn;
    bool                          isFirst = m_drawn < 0;
    int64_t                       drawn   = m_drawn;
    bool                          wasB    = m_isComparing;
    uint32_t                      first   = 0;
    uint32_t                      last    = 0;
    HRESULT                       hr      = S_OK;



    m_isComparing = model.IsComparing() && model.IsOpen();
    m_current     = block;

    m_streamA.SetLayout (model.GetBlockCount(), (uint32_t) BlockInspectorModel::kBlockBytes);
    m_streamB.SetLayout (m_isComparing && modelB != nullptr ? std::max (model.GetBlockCount(), modelB->GetBlockCount()) : 0, (uint32_t) BlockInspectorModel::kBlockBytes);
    if (!isScroll)
    {
        m_streamA.ClearBoxes();
        m_streamB.ClearBoxes();
        m_highlighted.clear();
    }

    hr = model.ReadBlock (block, bytes);
    IGNORE_RETURN_VALUE (hr, S_OK);

    model.GetFields (block, bytes, fields);
    m_fields->SetHeading   (std::format (L"{} {} in block {}", fields.empty() ? std::wstring (L"No") : NumberFormat::FormatInteger (fields.size()), fields.size() == 1 ? L"field" : L"fields", NumberFormat::FormatInteger (block)));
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
        if (shown != block && model.IsLoaded (shown) && (!isScroll || !m_streamA.HasBox (shown)))
        {
            CopyBlock (model, shown);
        }
    }

    if (isScroll && drawn >= 0 && drawn != (int64_t) block && m_streamA.HasBox ((uint32_t) drawn))
    {
        CopyBlock (model, (uint32_t) drawn);
    }

    CopyBlock (model, block);

    if (isNew)
    {
        m_fields->SetFields (std::move (fields));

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

    return isFirst || wasB != m_isComparing;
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
//  differs and the field under the pointer are marked in both.
//
////////////////////////////////////////////////////////////////////////////////

void BlockHexPane::CopyBlock (BlockInspectorModel & model, uint32_t block)
{
    BlockInspectorModel::Block    bytes    = {};
    BlockInspectorModel::Block    other    = {};
    vector<uint8_t>               fieldOf (BlockInspectorModel::kBlockBytes, InspectorHexLook::kMarkNone);
    vector<uint8_t>               hoverOf (BlockInspectorModel::kBlockBytes, InspectorHexLook::kMarkNone);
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

    if (model.IsHighlighted (block) && std::find (m_highlighted.begin(), m_highlighted.end(), block) == m_highlighted.end())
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
        MarkFieldBytes (hoverOf, m_hoverField.offset, m_hoverField.length, m_hoverField.pairOffset, InspectorHexLook::kMarkField);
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
        marksB[i] = PickMark (isOther && modelB->GetEdits().IsChanged (block, (int) i), isOther, isSame, isDiffer, hoverOf[i]);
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
    const BoxedHexStream  & longer = m_streamB.GetBoxCount() > m_streamA.GetBoxCount() ? m_streamB : m_streamA;



    return longer.TryGetBoxOffset (viewOffset, outBlock, outOffset);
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

    FindShownBlocks (rows, m_streamA.GetSlotBytes(), m_streamA.GetBoxCount(), outFirst, outLast);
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
    bool  isSynced = m_hexA->GetBytesPerRow() == (int) m_streamA.GetRowBytes();



    //  A view whose width changed as it painted has rows the streams don't
    //  have yet, so its top row is no block's until SyncRows.
    if (!m_isQuiet && isSynced && m_onViewBlock)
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
//  left. While comparing, they go side by side or stacked, as
//  HexPairLayout places them or as chosen, with a title row over each.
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
    in.pickBytes   = [this, &scaler] (float widthPx) { return PickBytesPerRow (widthPx, scaler); };
    in.viewWidth   = [this, &scaler] (int bytes)
    {
        int  content = m_hexA->GetContentWidthPxFor (bytes);

        return content > 0 ? content + GetChromePx (scaler) : HexPairLayout::GetViewWidthPx (scaler, bytes);
    };

    m_pair = HexPairLayout::Place (in, scaler);

    m_isQuiet = true;

    m_hexA->SetVisible   (true);
    m_hexB->SetVisible   (m_isComparing);
    m_fields->SetVisible (!IsRectEmpty (&fieldsPx));

    m_hexA->Layout   (m_pair.a, scaler);
    m_hexB->Layout   (m_isComparing ? m_pair.b : RECT {}, scaler);
    m_fields->Layout (fieldsPx, scaler);
    (void) SyncRows();

    m_isQuiet = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::RefitRows
//
//  A view with automatic columns finds how many fit once it has measured
//  its text, so the streams' rows follow the view's as it paints.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockHexPane::RefitRows()
{
    return SyncRows();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::SyncRows
//
//  Each block starts a row of A's width, so a block's rows begin at 000
//  whatever the bytes across. The view has already taken the new width
//  when this is called, so its top row no longer finds a block; the
//  current block is put at the top instead, and the caret stays on the
//  same byte.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockHexPane::SyncRows()
{
    uint32_t  perRow  = (uint32_t) std::max (1, m_hexA->GetBytesPerRow());
    uint32_t  box     = 0;
    uint32_t  at      = 0;
    bool      isCaret = m_hexA->HasSelection() && m_streamA.TryGetBoxOffset (m_hexA->GetCaret(), box, at);
    bool      quiet   = m_isQuiet;



    if (perRow == m_streamA.GetRowBytes())
    {
        return false;
    }

    m_isQuiet = true;

    m_streamA.SetRowBytes (perRow);
    m_streamB.SetRowBytes (perRow);
    m_hexA->SetTopRow (m_streamA.GetBoxStart (m_current) / perRow);

    if (isCaret)
    {
        m_hexA->SelectByte (m_streamA.GetBoxStart (box) + at, m_hexA->GetActiveColumn());
    }

    DxuiHexViewLink::CopyScroll (*m_hexA, *m_hexB);

    m_isQuiet = quiet;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::PickBytesPerRow
//
//  The bytes across a row in a view `widthPx` wide: the columns chosen in
//  the hex view's menu, or as many as fit, by the view's measured width
//  once it has measured its text.
//
////////////////////////////////////////////////////////////////////////////////

int BlockHexPane::PickBytesPerRow (float widthPx, const DxuiDpiScaler & scaler) const
{
    int  count  = (int) BlockInspectorModel::kBlockBytes;
    int  chrome = GetChromePx (scaler);



    if (m_hexA->GetColumns() == DxuiHexViewTypes::s_kFixedRowWidth)
    {
        return m_hexA->GetBytesPerRow();
    }

    if (m_hexA->GetColumns() > 0)
    {
        return m_hexA->GetColumns() * m_hexA->GetGrouping();
    }

    //  Before the view has measured its text, the bytes are estimated.
    if (m_hexA->GetContentWidthPxFor (1) <= 0)
    {
        return HexPairLayout::FitBytesPerRow (scaler, widthPx, count);
    }

    while (count > 1 && (float) (m_hexA->GetContentWidthPxFor (count) + chrome) > widthPx)
    {
        count--;
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::MeasureMinHexPx
//
////////////////////////////////////////////////////////////////////////////////

int BlockHexPane::MeasureMinHexPx (const DxuiDpiScaler & scaler) const
{
    int  content = m_hexA->GetContentWidthPxFor (kMinHexBytes);



    return content > 0 ? content + scaler.ToPx ((int) kHexScrollDip) + scaler.ToPx ((int) InspectorHexLook::kPanelPadDip) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::FitHexWidthPx
//
//  With automatic columns, the view fills its share with as many bytes
//  across as fit. With columns chosen in the menu, it is as wide as they
//  are. The frame is counted whether or not the block is edited, so
//  entering and leaving edit mode doesn't move the views. The panel's
//  padding is at the left of the views.
//
////////////////////////////////////////////////////////////////////////////////

int BlockHexPane::FitHexWidthPx (int widthPx, const DxuiDpiScaler & scaler) const
{
    int  content = 0;



    if (m_isComparing || m_hexA->GetColumns() == 0)
    {
        return widthPx;
    }

    content = m_hexA->GetContentWidthPxFor (PickBytesPerRow ((float) widthPx, scaler));

    if (content == 0)
    {
        return widthPx;
    }

    return std::min (widthPx, content + GetChromePx (scaler));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::GetChromePx
//
//  A view's width past its content: its scroll bar, the edit frame on both
//  sides, and the panel's padding at its left.
//
////////////////////////////////////////////////////////////////////////////////

int BlockHexPane::GetChromePx (const DxuiDpiScaler & scaler)
{
    int  frame = std::max (1, scaler.ToPx (DxuiHexHostEdit::kEditFrameDip));



    return scaler.ToPx ((int) kHexScrollDip) + 2 * frame + scaler.ToPx ((int) InspectorHexLook::kPanelPadDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::TryFindField
//
//  The block's fields are read from the bytes copied into the view's stream,
//  so a block other than the current one has its fields too. A split
//  pointer's high byte lies outside its field, at pairOffset.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockHexPane::TryFindField (const BlockInspectorModel & model, bool isB, uint32_t block, uint32_t at, BlockField & outField) const
{
    const BoxedHexStream       & stream = isB ? m_streamB : m_streamA;
    const BlockInspectorModel  * image  = isB ? model.GetOtherModel() : &model;
    BlockInspectorModel::Block   bytes  = {};
    vector<BlockField>           fields;



    if (image == nullptr || !stream.HasBox (block) || block >= image->GetBlockCount())
    {
        return false;
    }

    stream.ReadBytes (stream.GetBoxStart (block), bytes);
    image->GetFields (block, bytes, fields);

    for (const BlockField & candidate : fields)
    {
        if (candidate.Contains (at) || candidate.pairOffset == (int) at)
        {
            outField = candidate;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexPane::GetTooltip
//
//  A box's label the view shortens or cuts off has its full text as a tip,
//  as in the Sector data tab. A byte of any block in view has its field in
//  the tip.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockHexPane::GetTooltip (POINT pointPx, const BlockInspectorModel & model, std::wstring & outText, RECT & outAnchorPx, vector<DxuiTooltipSwatch> & outSwatches) const
{
    RECT                    boundsB  = m_hexB->GetBounds();
    bool                    isB      = m_hexB->IsVisible() && PtInRect (&boundsB, pointPx) != FALSE;
    const BlockHexView    & view     = isB ? *m_hexB : *m_hexA;
    DxuiHexView::HitResult  hit      = view.IsVisible() ? view.HitTestPoint (pointPx) : DxuiHexView::HitResult();
    uint8_t                 mark     = InspectorHexLook::kMarkNone;
    BlockField              field;
    bool                    hasField = false;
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

    hasField = TryFindField (model, isB, block, at, field);

    if (m_isComparing)
    {
        side = isB ? BlockHeaderText::GetSideNames (model).a : BlockHeaderText::GetSideNames (model).b;
    }

    outText = L"Block " + NumberFormat::FormatInteger (block) + L"\n"
            + BlockHeaderText::BuildByteTip (at, mark, hasField ? &field : nullptr, side, noteLine);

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
