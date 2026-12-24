#include "Pch.h"

#include "Ui/DiskInspector/Views/SectorsView.h"
#include "Ui/DiskInspector/Views/SectorHeaderPainter.h"
#include "Devices/Disk/Inspector/DiskComparer.h"
#include "Devices/Disk/Inspector/InspectorFormat.h"
#include "Devices/Disk/Rw18Format.h"
#include "Ui/DiskInspector/HexPairLayout.h"
#include "Ui/DiskInspector/InspectorText.h"
#include "Shell/InspectorStatusPublisher.h"
#include "Core/NumberFormat.h"
#include "Ui/DiskInspector/EditBar.h"





static constexpr float     s_kToggleDip      = 26.0f;   // the button that moves B's view, as tall as Edit and Copy sector
static constexpr float     s_kToggleGapDip   = 6.0f;

static constexpr uint8_t  s_kMarkNone     = InspectorHexLook::kMarkNone;
static constexpr uint8_t  s_kMarkDiffers  = InspectorHexLook::kMarkDiffers;
static constexpr uint8_t  s_kMarkHit      = InspectorHexLook::kMarkHit;
static constexpr uint8_t  s_kMarkChanged  = InspectorHexLook::kMarkChanged;
static constexpr uint8_t  s_kMarkConflict = InspectorHexLook::kMarkConflict;
static constexpr uint8_t  s_kMarkMatches  = InspectorHexLook::kMarkMatches;
static constexpr uint8_t  s_kMarkMissing  = InspectorHexLook::kMarkMissing;
static constexpr uint8_t  s_kMarkPad      = InspectorHexLook::kMarkPad;
static constexpr uint8_t  s_kMarkCurrent  = InspectorHexLook::kMarkCurrent;
static constexpr uint8_t  s_kMarkSuspect  = InspectorHexLook::kMarkSuspect;





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::SectorsView
//
//  Both hex views reserve the edit frame, so their columns line up; only
//  the main one is edited. Neither is in the window's tab order: the view
//  passes them its input.
//
////////////////////////////////////////////////////////////////////////////////

SectorsView::SectorsView (InspectorViewContext & context) :
    InspectorView (context)
{
    for (DxuiHexView * hex : { &m_hexA, &m_hexB })
    {
        hex->SetParent    (this);
        hex->SetFocusable (false);

        InspectorHexLook::InitView (*hex);
    }

    m_sourceA.SetAbsentMark (s_kMarkPad);
    m_sourceB.SetAbsentMark (s_kMarkPad);
    m_hexA.SetSource (&m_sourceA);
    m_hexB.SetSource (&m_sourceB);

    m_hexA.SetByteStyle ([this] (uint64_t offset, uint8_t mark, bool isSelected, DxuiHexViewTypes::Column, DxuiHexViewTypes::ByteStyle & outStyle)
    {
        return m_look.PickStyle (m_sourceA, offset, mark, isSelected, outStyle);
    });

    m_hexB.SetByteStyle ([this] (uint64_t offset, uint8_t mark, bool isSelected, DxuiHexViewTypes::Column, DxuiHexViewTypes::ByteStyle & outStyle)
    {
        return m_look.PickStyle (m_sourceB, offset, mark, isSelected, outStyle);
    });

    m_hexA.GetHostEdit().SetOnType ([this] (uint64_t offset, bool isHexColumn, bool isHighNibble, wchar_t ch)
    {
        int  edit = GetEdit();



        if (edit < 0 || m_selectedSlot < 0 || offset / m_slotLen != static_cast<uint64_t> (m_selectedSlot) || offset % m_slotLen >= DiskFieldFormat::kSectorBytes)
        {
            return false;
        }

        offset %= m_slotLen;

        return isHexColumn ? m_context.edits->TypeHexDigit (edit, static_cast<int> (offset), isHighNibble, ch)
                           : m_context.edits->TypeCharacter (edit, static_cast<int> (offset), ch);
    });

    m_hexB.GetHostEdit().SetOnType ([this] (uint64_t offset, bool isHexColumn, bool isHighNibble, wchar_t ch)
    {
        int  edit = GetEditB();



        if (edit < 0 || m_selectedSlot < 0 || offset / m_slotLen != static_cast<uint64_t> (m_selectedSlot) || offset % m_slotLen >= DiskFieldFormat::kSectorBytes)
        {
            return false;
        }

        offset %= m_slotLen;

        return isHexColumn ? m_context.edits->TypeHexDigit (edit, static_cast<int> (offset), isHighNibble, ch)
                           : m_context.edits->TypeCharacter (edit, static_cast<int> (offset), ch);
    });

    m_hexA.SetOnSelectionChanged ([this] () { TakeSelection(); CopySelection (m_hexA, m_hexB); });
    m_hexB.SetOnSelectionChanged ([this] () { KeepInSector (m_hexB); CopySelection (m_hexB, m_hexA); });

    m_link.Link (m_hexA, m_hexB);
    m_link.SetOnSettingsChanged ([this] () { PlaceBytes (m_isB); });

    m_hexA.SetOnBuildContextMenu ([this] (std::vector<DxuiPopupMenuItem> & items) { AddMenuItems (items, false); });
    m_hexB.SetOnBuildContextMenu ([this] (std::vector<DxuiPopupMenuItem> & items) { AddMenuItems (items, true); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::CopySelection
//
//  The other view's selection matches the one just changed, so the same
//  bytes are selected on both sides.
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::CopySelection (DxuiHexView & from, DxuiHexView & to)
{
    InspectorHexLook::CopySelection (from, to, m_isCopyingSel);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::KeepInSector
//
//  A selection ends at the edge of its anchor's sector, as the selection in
//  A's view does, since the commands act on one sector's bytes.
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::KeepInSector (DxuiHexView & view)
{
    uint64_t                   unit      = m_unitBytes;
    uint64_t                   anchor    = view.GetSelectionAnchor();
    uint64_t                   caret     = view.GetCaret();
    uint64_t                   base      = 0;
    uint64_t                   kept      = 0;



    if (!view.HasSelection() || m_slotLen == 0)
    {
        return;
    }

    base = anchor / m_slotLen * m_slotLen;
    kept = std::clamp (caret, base, base + unit - 1);

    if (kept != caret)
    {
        view.ExtendSelectionTo (kept);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::GetFullWidthPx
//
////////////////////////////////////////////////////////////////////////////////

int SectorsView::GetFullWidthPx (const DxuiDpiScaler & scaler)
{
    return GetViewWidthPx (scaler, kBytesPerRow);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::GetViewWidthPx
//
////////////////////////////////////////////////////////////////////////////////

int SectorsView::GetViewWidthPx (const DxuiDpiScaler & scaler, int bytesPerRow)
{
    return HexPairLayout::GetViewWidthPx (scaler, bytesPerRow);

}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::Layout
//
//  The header has a fixed number of lines, so the bytes don't move when
//  another sector is selected.
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    InspectorView::Layout (boundsDip, scaler);

    m_bytesTopPx = -1;
    PlaceEditRow();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::PlaceEditRow
//
//  The edit bar on the header's first line, left of the buttons there, when
//  its controls fit; otherwise on a row under the header. The bytes are
//  placed again when the row comes or goes.
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::PlaceEditRow()
{
    float  lineH   = m_scaler.ToPxf (static_cast<float> (kHeaderDip));
    int    y       = m_boundsDip.top + static_cast<int> (std::ceil (lineH * (kHeaderLines + 0.25f)));
    int    right   = static_cast<int> (GetButtonsLeftPx());
    int    inset   = m_scaler.ToPx (4);
    int    left    = right;
    RECT   inlined = { m_boundsDip.left + static_cast<LONG> (GetWidth() / 3.0f), m_boundsDip.top - inset, right, m_boundsDip.top - inset + m_scaler.ToPx (EditBar::kRowDip) };



    if (m_editRow)
    {
        y += m_editRow (inlined, { m_boundsDip.left, y, m_boundsDip.right, y }, left);
    }

    m_headerRightPx = static_cast<float> (left) - m_scaler.ToPxf (s_kToggleGapDip);

    if (y != m_bytesTopPx)
    {
        m_bytesTopPx = y;
        PlaceBytes (m_isB);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::GetButtonsLeftPx
//
//  Where the buttons at the right of the header's first line start: Edit and
//  Copy sector, and while comparing the button that moves B's view.
//
////////////////////////////////////////////////////////////////////////////////

float SectorsView::GetButtonsLeftPx() const
{
    float  toggle = (m_context.trackB != nullptr) ? m_scaler.ToPxf (s_kToggleDip + s_kToggleGapDip) : 0.0f;



    return m_boundsDip.right - m_headerReservePx - toggle - m_scaler.ToPxf (s_kToggleGapDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::PlaceBytes
//
//  The hex views below the header, filling the room there is, placed by
//  HexPairLayout.
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::PlaceBytes (bool isB)
{
    float                          pad = m_scaler.ToPxf (InspectorHexLook::kPanelRadiusDip);
    HexPairLayout::Inputs          in;
    HexPairLayout::Frames          f;



    in.area        = { m_boundsDip.left, (LONG) ((float) m_bytesTopPx + pad), m_boundsDip.right, std::max ((LONG) ((float) m_bytesTopPx + pad), (LONG) ((float) m_boundsDip.bottom - pad)) };
    in.isPair      = isB;
    in.arrangement = m_arrangement;
    in.rowDip      = kRowDip;
    in.unitBytes   = DiskFieldFormat::kSectorBytes;
    in.pickBytes   = [this] (float widthPx) { return PickBytesPerRow (widthPx); };

    f = HexPairLayout::Place (in, m_scaler);

    m_isB        = isB;
    m_isSide     = f.isSide;
    m_titleTopPx = (float) f.titleA.top;

    m_hexA.Layout (f.a, m_scaler);
    m_hexB.Layout (f.b, m_scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::PickBytesPerRow
//
//  The bytes across a row in a view `widthPx` wide: the columns chosen in
//  the hex view's menu, or as many as fit.
//
////////////////////////////////////////////////////////////////////////////////

int SectorsView::PickBytesPerRow (float widthPx) const
{
    if (m_hexA.GetColumns() == DxuiHexViewTypes::s_kFixedRowWidth)
    {
        return m_hexA.GetBytesPerRow();
    }

    if (m_hexA.GetColumns() > 0)
    {
        return m_hexA.GetColumns() * m_hexA.GetGrouping();
    }

    return HexPairLayout::FitBytesPerRow (m_scaler, widthPx, DiskFieldFormat::kSectorBytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::AddMenuItems
//
//  While comparing, "Copy sector from" the other image into the view's
//  image, and a "Second image" submenu, in the hex views' menu.
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::AddMenuItems (std::vector<DxuiPopupMenuItem> & items, bool isViewB)
{
    if (m_context.trackB != nullptr)
    {
        std::shared_ptr<DxuiCommand>  copy = std::make_shared<DxuiCommand>();



        copy->label     = L"Copy sector from \"" + m_context.GetSideName (isViewB ? 0 : 1) + L"\"";
        copy->isEnabled = [this, isViewB] () { return m_canCopySector && m_canCopySector (isViewB ? 1 : 0); };
        copy->dispatch  = [this, isViewB] () { if (m_copySector) { m_copySector (isViewB ? 1 : 0); } };

        items.push_back (DxuiPopupMenuItem::ForSeparator());
        items.push_back (DxuiPopupMenuItem::ForCommand (copy));

        InspectorHexLook::AddArrangementMenu (items, m_arrangement, [this] () { PlaceBytes (m_isB); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::TryGetContextMenu
//
//  For the keyboard, the bytes are the side's last clicked, and the menu
//  opens under the caret.
//
////////////////////////////////////////////////////////////////////////////////

bool SectorsView::TryGetContextMenu (const DxuiContextMenuRequest & request, std::vector<DxuiPopupMenuItem> & outItems, POINT & outAt)
{
    RECT           boundsA = m_hexA.GetBounds();
    RECT           boundsB = m_hexB.GetBounds();
    DxuiHexView  * view    = nullptr;
    bool           isShown = false;



    if (request.isKeyboard)
    {
        view    = (GetActiveSide() == 0) ? &m_hexA : &m_hexB;
        isShown = view->IsVisible() && view->TryGetContextMenu (request, outItems, outAt);
    }
    else
    {
        view = (m_hexA.IsVisible() && PtInRect (&boundsA, request.pointPx)) ? &m_hexA :
               (m_hexB.IsVisible() && PtInRect (&boundsB, request.pointPx)) ? &m_hexB : nullptr;

        if (view != nullptr)
        {
            view->BuildContextMenu (outItems);
            outAt   = request.pointPx;
            isShown = true;
        }
    }

    return isShown || InspectorView::TryGetContextMenu (request, outItems, outAt);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::PaintTitleRow
//
//  The row over the views while comparing: each image's title over its view
//  when the titles don't fit on the boxes, and at the right the button that
//  puts B's view below A's or beside it.
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::PaintTitleRow (IDxuiPainter & painter, IDxuiTextRenderer & text)
{
    SideNames  names  = (m_context.comparison != nullptr) ? m_context.comparison->names : SideNames();
    float      height = m_scaler.ToPxf (static_cast<float> (kRowDip)) * HexPairLayout::kTitleRows;



    PaintToggle (painter);

    for (int side = 0; side < 2; side++)
    {
        //  Each image's name over its view; stacked, B's goes in the gap over
        //  its view.
        RECT   view = (side == 0) ? m_hexA.GetBounds() : m_hexB.GetBounds();
        float  y    = (side == 1 && !m_isSide) ? view.top - height : m_titleTopPx;



        m_look.PaintTitle (text, names.Get (side), { view.left, (LONG) y, view.right, (LONG) (y + height) }, m_scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::PaintToggle
//
//  The button in the header's first line, left of Edit and Copy sector,
//  that puts B's view below A's or beside it, drawn by SplitToggleButton.
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::PaintToggle (IDxuiPainter & painter)
{
    float  size  = m_scaler.ToPxf (s_kToggleDip);
    float  right = m_boundsDip.right - m_headerReservePx - m_scaler.ToPxf (s_kToggleGapDip);
    float  y     = static_cast<float> (m_boundsDip.top);



    m_toggle.Place ({ static_cast<LONG> (right - size), static_cast<LONG> (y), static_cast<LONG> (right), static_cast<LONG> (y + size) });
    m_toggle.Paint (painter, m_isSide, m_look.GetPanelTheme().Background(), m_look.GetPanelTheme().Foreground(), m_scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::Paint
//
//  Every sector of the track with data, one after another, each starting a
//  row; the selected sector's header is above them.
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    const TrackAnalysis *   track   = m_context.GetTrack();
    const AnalyzedSector *  sector  = (track != nullptr) ? m_context.model->GetSector() : nullptr;
    float                   top     = static_cast<float> (m_bytesTopPx);
    float                   rowDip  = m_scaler.ToPxf (static_cast<float> (kRowDip));
    bool                    isB     = false;
    bool                    hasData = false;
    std::wstring            empty;



    m_hexA.SetVisible (false);
    m_hexB.SetVisible (false);

    if (!m_context.hasDisk || m_context.analysis == nullptr)
    {
        return;
    }

    PlaceEditRow();

    if (sector != nullptr)
    {
        SectorHeaderPainter::Paint ({ text, theme, m_scaler, m_context, m_boundsDip, m_headerRightPx }, *sector, *track);
    }

    for (size_t i = 0; track != nullptr && i < track->sectors.size(); i++)
    {
        hasData = hasData || track->sectors[i].dataField >= 0;
    }

    if (!hasData)
    {
        empty = InspectorText::FormatNoSectorData (m_context.analysis->entries[m_context.model->GetQuarterTrack()], track);
        text.DrawString (empty.c_str(), static_cast<float> (m_boundsDip.left), top, GetWidth(), rowDip * 3,
                         theme.Foreground(), m_scaler.ToPxf (kTextDip), DxuiTheme::kBodyFace, DxuiTextHAlign::Left, DxuiTextVAlign::Top, DxuiFontWeight::Normal, true);
        return;
    }

    isB = m_context.trackB != nullptr;

    if (isB != m_isB)
    {
        PlaceBytes (isB);
    }

    m_look.SetTheme   (GetPanelTheme (theme), m_context.palette.colors);
    m_look.PaintPanel (painter, { m_boundsDip.left, (LONG) top, m_boundsDip.right, m_boundsDip.bottom }, m_scaler);

    ShowBytes (*track);
    ScrollToSelectedIfMoved();
    FollowSelection();
    NoteKeptRow();

    m_hexA.GetHostEdit().SetEditing (m_isEditing && GetActiveSide() == 0 && GetEdit() >= 0);
    m_hexA.OnFocusChanged (m_isEditing && GetActiveSide() == 0 && GetEdit() >= 0 && m_hasKeys);
    m_hexB.GetHostEdit().SetEditing (m_isEditing && GetActiveSide() == 1 && GetEditB() >= 0);
    m_hexB.OnFocusChanged (m_isEditing && GetActiveSide() == 1 && GetEditB() >= 0 && m_hasKeys);
    m_hexA.SetVisible     (true);
    m_hexA.Paint          (painter, text, m_look.GetPanelTheme());

    if (isB)
    {
        m_hexB.SetVisible (true);

        //  A new row width or arrangement gives B's view its bytes again,
        //  which clears its selection while it is hidden for the frame.
        CopySelection (m_hexA, m_hexB);

        m_hexB.Paint      (painter, text, m_look.GetPanelTheme());
        PaintTitleRow     (painter, text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::ShowBytes
//
//  The track's sectors with data, in the order they pass the head, each in
//  a slot of whole rows, outlined and labeled with its number, the row
//  after its last byte padded: the pending edit's
//  bytes for a sector being edited, and the marks for a byte the guest also
//  wrote, a changed byte, a byte of a find hit and, while comparing, a byte
//  that differs from B's paired sector (FR-121). B's view has the paired
//  sectors in the same slots. The selected sector's outline is in the
//  accent color, and a sector whose data checksum failed has its outline in
//  the failure color.
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::ShowBytes (const TrackAnalysis & track)
{
    size_t                            unit      = GetUnitBytes (track);
    size_t                            perRow    = static_cast<size_t> (std::max (m_hexA.GetBytesPerRow(), 1));
    size_t                            slotLen   = (unit + perRow - 1) / perRow * perRow;
    bool                              isB       = m_context.trackB != nullptr;
    uint32_t                          edge      = m_look.GetEdgeArgb();
    uint32_t                          selected  = m_look.GetSelectedArgb();
    uint32_t                          failed    = m_look.GetFailedArgb();
    uint64_t                          countA    = m_sourceA.GetByteCount();
    uint64_t                          countB    = m_sourceB.GetByteCount();
    int                               current   = m_context.model->GetSectorIndex();
    vector<Byte>                      bytesA;
    vector<Byte>                      bytesB;
    vector<uint8_t>                   marksA;
    vector<uint8_t>                   marksB;
    vector<BlockHexSource::Region>    regionsA;
    vector<BlockHexSource::Region>    regionsB;
    uint64_t                          oldSlots  = 0;



    oldSlots       = (m_slotLen > 0) ? countA / m_slotLen : 0;
    m_slots.clear();
    m_selectedSlot = -1;
    m_slotLen      = slotLen;
    m_unitBytes    = unit;

    BuildSlots (track);

    for (size_t slot = 0; slot < m_slots.size(); slot++)
    {
        m_selectedSlot = (m_slots[slot].sector >= 0 && m_slots[slot].sector == current) ? static_cast<int> (slot) : m_selectedSlot;
        m_unpairedSlot = (m_pendingSectorB >= 0 && m_slots[slot].sector < 0 && m_slots[slot].sectorB == m_pendingSectorB) ? static_cast<int> (slot) : m_unpairedSlot;
    }

    m_pendingSectorB = -1;

    //  A slot with no sector of A stays selected until A's selection changes.
    if (m_unpairedSlot >= 0 && (m_unpairedSlot >= static_cast<int> (m_slots.size()) || m_slots[m_unpairedSlot].sector >= 0 || !(m_context.model->GetSelection() == m_unpairedAt)))
    {
        m_unpairedSlot = -1;
    }

    m_selectedSlot = (m_selectedSlot < 0) ? m_unpairedSlot : m_selectedSlot;

    bytesA.assign (m_slots.size() * slotLen, 0);
    marksA.assign (bytesA.size(), s_kMarkPad);
    bytesB.assign (isB ? bytesA.size() : 0, 0);
    marksB.assign (bytesB.size(), s_kMarkPad);

    for (size_t slot = 0; slot < m_slots.size(); slot++)
    {
        int                      index   = m_slots[slot].sector;
        int                      field   = m_slots[slot].field;
        std::span<const Byte>    data    = (field >= 0) ? track.fields[field].GetSectorBytes() : std::span<const Byte>();
        int                      edit    = (m_context.edits != nullptr && index >= 0) ? m_context.edits->Find (track, index) : -1;
        const PendingEdit *      change  = (edit >= 0) ? &m_context.edits->GetEdit (edit) : nullptr;
        std::span<const Byte>    shown   = (change != nullptr) ? std::span<const Byte> (change->bytes) : data;
        bool                     isLoose = false;
        int                      sectorB = m_slots[slot].sectorB;
        std::span<const Byte>    paired  = !isB ? std::span<const Byte>() : (index >= 0) ? GetPairedBytes (track, index, isLoose) :
                                           (field >= 0) ? GetLooseBBytes (track, slot, sectorB) : GetSectorBBytes (sectorB);
        size_t                   base    = slot * slotLen;
        bool                     isBad   = index >= 0 && track.sectors[index].isDataCheck && !track.sectors[index].isDataGood;
        bool                     isOddA  = isBad || index < 0;
        bool                     isOddB  = paired.empty() || isLoose;
        bool                     isSel   = static_cast<int> (slot) == m_selectedSlot;
        uint32_t                 argb    = !isSel ? edge : isOddA ? failed : selected;
        uint32_t                 argbB   = !isSel ? edge : isOddB ? failed : selected;
        std::wstring             label   = (index >= 0) ? std::format (L"Sector ${:02X}{}", track.sectors[index].sector, isBad ? L", checksum failed" : L"") :
                                           (sectorB < 0) ? std::wstring (L"Data field with no address field") :
                                           (field >= 0)  ? std::format (L"Sector ${:02X}: data field with no address field", m_context.trackB->sectors[sectorB].sector)
                                                         : std::format (L"Sector ${:02X}: none to pair", m_context.trackB->sectors[sectorB].sector);
        int                      editB   = (m_context.edits != nullptr && sectorB >= 0 && !isLoose) ? m_context.edits->Find (*m_context.trackB, sectorB, 1) : -1;
        const PendingEdit *      changeB = (editB >= 0) ? &m_context.edits->GetEdit (editB) : nullptr;



        //  With a pending edit on B's sector, B's view has its bytes, and A's
        //  bytes are compared with them.
        if (changeB != nullptr)
        {
            paired = changeB->bytes;
        }

        for (size_t i = 0; i < unit; i++)
        {
            int  at = static_cast<int> (i);

            bytesA[base + i] = (i < shown.size()) ? shown[i] : Byte (0);
            marksA[base + i] = (field < 0) ? s_kMarkMissing : (i < shown.size()) ? s_kMarkNone : s_kMarkPad;

            if (i >= shown.size())
            {
                continue;
            }

            if (change != nullptr && change->IsConflict (at))
            {
                marksA[base + i] = s_kMarkConflict;
            }
            else if (change != nullptr && change->IsChanged (at))
            {
                marksA[base + i] = s_kMarkChanged;
            }
            else if (index >= 0 && m_context.findMarks != nullptr && m_context.findMarks->IsByteMarked (&track, index, at))
            {
                marksA[base + i] = m_context.findMarks->IsByteCurrent (&track, index, at) ? s_kMarkCurrent : s_kMarkHit;
            }
            else if (isB && !paired.empty())
            {
                marksA[base + i] = (i >= paired.size() || paired[i] != shown[i]) ? s_kMarkDiffers : s_kMarkMatches;
            }
        }

        //  A byte with bits of a nibble outside the translate table.
        if (field >= 0 && track.fields[field].kind == DiskFieldKind::Rw18)
        {
            vector<int>  affected;

            for (int nibble : track.fields[field].invalidBody)
            {
                Rw18Format::GetNibbleBytes (nibble, affected);

                for (int at : affected)
                {
                    if (static_cast<size_t> (at) < shown.size() && marksA[base + at] == s_kMarkNone)
                    {
                        marksA[base + at] = s_kMarkSuspect;
                    }
                }
            }
        }

        if (field >= 0 && track.fields[field].kind == DiskFieldKind::Rw18)
        {
            for (int part = 0; part < Rw18Format::kPagesPerSector; part++)
            {
                regionsA.push_back ({ base + static_cast<size_t> (part) * Rw18Format::kPageBytes, static_cast<size_t> (Rw18Format::kPageBytes),
                                      InspectorText::FormatRw18PageLabel (track.sectors[index].sector, part, isBad), argb, isSel, isOddA ? failed : 0 });
            }
        }
        else
        {
            regionsA.push_back ({ base, static_cast<size_t> (DiskFieldFormat::kSectorBytes), label, argb, isSel, isOddA ? failed : 0 });
        }

        if (!isB)
        {
            continue;
        }

        for (size_t i = 0; i < unit; i++)
        {
            int  at = static_cast<int> (i);

            bytesB[base + i] = (i < paired.size()) ? paired[i] : Byte (0);
            marksB[base + i] = paired.empty()                                  ? s_kMarkMissing  :
                               (changeB != nullptr && changeB->IsConflict (at)) ? s_kMarkConflict :
                               (changeB != nullptr && changeB->IsChanged (at))  ? s_kMarkChanged  :
                               (sectorB >= 0 && m_context.findMarks != nullptr && m_context.findMarks->IsByteMarked (m_context.trackB, sectorB, at)) ? (m_context.findMarks->IsByteCurrent (m_context.trackB, sectorB, at) ? s_kMarkCurrent : s_kMarkHit) :
                               (i >= shown.size() || shown[i] != bytesB[base + i]) ? s_kMarkDiffers : s_kMarkMatches;
        }

        regionsB.push_back ({ base, unit,
                              paired.empty()  ? (index >= 0 ? std::format (L"Sector ${:02X}: none to pair", track.sectors[index].sector) : std::wstring (L"No sector to pair")) :
                              isLoose         ? std::format (L"Sector ${:02X}: data field with no address field", track.sectors[index].sector) :
                              (sectorB >= 0)  ? std::format (L"Sector ${:02X}", m_context.trackB->sectors[sectorB].sector) : label,
                              argbB, isSel, isOddB ? failed : 0 });
    }

    m_sourceA.SetBytes   (bytesA);
    m_sourceB.SetBytes   (bytesB);
    m_sourceA.SetRegions (std::move (regionsA));
    m_sourceB.SetRegions (std::move (regionsB));

    for (size_t i = 0; i < marksA.size(); i++)
    {
        m_sourceA.SetMark (i, marksA[i]);
    }

    for (size_t i = 0; i < marksB.size(); i++)
    {
        m_sourceB.SetMark (i, marksB[i]);
    }

    for (DxuiHexView * hex : { &m_hexA, &m_hexB })
    {
        if (hex->GetAddressSpace() != slotLen)
        {
            hex->SetAddressSpace (slotLen);
        }
    }

    //  A new count of sectors is a new set of sectors. A new row width alone
    //  changes the count of bytes, and the selection is kept in place then.
    if (m_sourceA.GetByteCount() != countA)
    {
        m_hexA.SetSource (&m_sourceA);
        m_shownSlot = (oldSlots == m_slots.size()) ? m_shownSlot : -1;
    }

    if (m_sourceB.GetByteCount() != countB)
    {
        m_hexB.SetSource (&m_sourceB);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::GetUnitBytes
//
//  The bytes of the track's largest sector, which every slot has room for:
//  768 on a track with an RW18 data field, 256 otherwise.
//
////////////////////////////////////////////////////////////////////////////////

size_t SectorsView::GetUnitBytes (const TrackAnalysis & track) const
{
    size_t  unit = DiskFieldFormat::kSectorBytes;



    for (const LocatedField & field : track.fields)
    {
        if (field.role == FieldRole::Data && field.kind == DiskFieldKind::Rw18)
        {
            unit = Rw18Format::kSectorBytes;
        }
    }

    return unit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::BuildSlots
//
//  A slot for each of A's data fields, in the order they pass the head:
//  with its sector when an address field leads it, and alone when none does.
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::BuildSlots (const TrackAnalysis & track)
{
    std::vector<int>  sectorOf (track.fields.size(), -1);



    m_slots.clear();

    for (size_t i = 0; i < track.sectors.size(); i++)
    {
        if (track.sectors[i].dataField >= 0)
        {
            sectorOf[track.sectors[i].dataField] = static_cast<int> (i);
        }
    }

    for (size_t f = 0; f < track.fields.size(); f++)
    {
        if (track.fields[f].role == FieldRole::Data && (sectorOf[f] >= 0 || !track.fields[f].data.bytes.empty()))
        {
            m_slots.push_back ({ sectorOf[f], static_cast<int> (f) });
        }
    }

    AddSectorsOnlyInB (track);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::AddSectorsOnlyInB
//
//  While comparing, a slot after A's for each of B's sectors that pairs with
//  none of A's sectors or data fields.
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::AddSectorsOnlyInB (const TrackAnalysis & track)
{
    const TrackAnalysis *  trackB = m_context.trackB;
    std::vector<bool>      isUsed (trackB != nullptr ? trackB->sectors.size() : 0, false);
    size_t                 countA = m_slots.size();



    if (trackB == nullptr)
    {
        return;
    }

    for (size_t slot = 0; slot < countA; slot++)
    {
        int  sectorB = -1;



        if (m_slots[slot].sector >= 0)
        {
            sectorB               = DiskComparer::FindPairedSector (track, m_slots[slot].sector, *trackB);
            m_slots[slot].sectorB = sectorB;
        }
        else
        {
            (void) GetLooseBBytes (track, slot, sectorB);
            m_slots[slot].sectorB = sectorB;
        }

        if (sectorB >= 0)
        {
            isUsed[sectorB] = true;
        }
    }

    for (size_t i = 0; i < trackB->sectors.size(); i++)
    {
        if (!isUsed[i] && trackB->sectors[i].dataField >= 0)
        {
            m_slots.push_back ({ -1, -1, static_cast<int> (i) });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::GetSectorBBytes
//
////////////////////////////////////////////////////////////////////////////////

std::span<const Byte> SectorsView::GetSectorBBytes (int sectorB) const
{
    const TrackAnalysis *  trackB = m_context.trackB;



    if (trackB == nullptr || sectorB < 0 || trackB->sectors[sectorB].dataField < 0)
    {
        return {};
    }

    return trackB->fields[trackB->sectors[sectorB].dataField].data.bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::GetLooseBBytes
//
//  B's bytes for A's data field in slot `slot` that no address field leads:
//  the nth such field of A pairs with the nth of B's sectors that aren't
//  paired with a sector of A. Sets outSectorB to that sector.
//
////////////////////////////////////////////////////////////////////////////////

std::span<const Byte> SectorsView::GetLooseBBytes (const TrackAnalysis & track, size_t slot, int & outSectorB) const
{
    const TrackAnalysis *  trackB = m_context.trackB;
    std::vector<bool>      isUsed (trackB != nullptr ? trackB->sectors.size() : 0, false);
    int                    nth    = 0;



    outSectorB = -1;

    for (size_t s = 0; s < slot; s++)
    {
        nth += (m_slots[s].sector < 0 && m_slots[s].field >= 0) ? 1 : 0;
    }

    for (size_t i = 0; trackB != nullptr && i < track.sectors.size(); i++)
    {
        int  paired = DiskComparer::FindPairedSector (track, static_cast<int> (i), *trackB);

        if (paired >= 0)
        {
            isUsed[paired] = true;
        }
    }

    for (size_t i = 0; trackB != nullptr && outSectorB < 0 && i < trackB->sectors.size(); i++)
    {
        if (!isUsed[i] && trackB->sectors[i].dataField >= 0 && nth-- == 0)
        {
            outSectorB = static_cast<int> (i);
        }
    }

    return (outSectorB >= 0) ? std::span<const Byte> (trackB->fields[trackB->sectors[outSectorB].dataField].data.bytes) : std::span<const Byte>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::ScrollToSelected
//
//  The selected sector's first row at the top of the views, at the next
//  paint, when the Sectors tab is opened.
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::ScrollToSelected()
{
    m_shownSlot = -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::ScrollToSelectedIfMoved
//
//  A sector selected anywhere but in the views, such as on the platter, is
//  scrolled to the top; one clicked in the views stays where it is. The
//  selected find hit in the sector is centered in the view instead. When
//  the row width changes, the selected byte stays on the same row of the
//  view, or the top byte at the top when the selection is out of view.
//  When B's view moves between beside A's and below it, the selected byte
//  is centered.
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::ScrollToSelectedIfMoved()
{
    int                 perRow = std::max (m_hexA.GetBytesPerRow(), 1);
    int                 hit    = -1;
    uint64_t            row    = 0;
    uint64_t            half   = static_cast<uint64_t> (std::max (m_hexA.GetRowCap(), 0) / 2);
    int                 side   = !m_isB ? -1 : m_isSide ? 1 : 0;



    if (m_selectedSlot >= 0 && m_context.findMarks != nullptr)
    {
        const SearchHit &  current = m_context.findMarks->GetCurrent();

        hit = (current.track == m_context.model->GetTrack() && current.sectorIndex >= 0 && current.sectorIndex == m_slots[static_cast<size_t> (m_selectedSlot)].sector) ? current.offset : -1;
    }

    if (m_selectedSlot >= 0 && m_selectedSlot == m_shownSlot && hit == m_shownHit && m_keptSlot >= 0 && side >= 0 && m_shownSide >= 0 && side != m_shownSide)
    {
        row = static_cast<uint64_t> (m_selectedSlot) * (m_slotLen / perRow) + static_cast<uint64_t> (std::max (m_context.model->GetFirstByte(), 0) / perRow);
        row = (row > half) ? row - half : 0;

        m_hexA.SetTopRow (row);
        m_shownPerRow = perRow;
    }
    else if (m_selectedSlot >= 0 && m_selectedSlot == m_shownSlot && hit == m_shownHit && perRow != m_shownPerRow && m_keptSlot >= 0)
    {
        row = static_cast<uint64_t> (m_keptSlot) * (m_slotLen / perRow) + m_keptByte / static_cast<uint64_t> (perRow);
        row = (row > m_keptScreenRow) ? row - m_keptScreenRow : 0;

        m_hexA.SetTopRow (row);
        m_shownPerRow = perRow;
    }
    else if (m_selectedSlot >= 0 && (m_selectedSlot != m_shownSlot || perRow != m_shownPerRow || hit != m_shownHit))
    {
        row = static_cast<uint64_t> (m_selectedSlot) * (m_slotLen / perRow);

        if (hit >= 0)
        {
            row += static_cast<uint64_t> (hit / perRow);
            row  = (row > half) ? row - half : 0;
        }

        m_hexA.SetTopRow (row);
        m_shownSlot    = m_selectedSlot;
        m_shownPerRow  = perRow;
        m_shownHit     = hit;
    }

    m_shownSide = side;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::NoteKeptRow
//
//  The byte to keep in place if the row width changes: the selected byte
//  when it is in view, otherwise the top row's first byte, with the row of
//  the view it is on.
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::NoteKeptRow()
{
    uint64_t  perRow = static_cast<uint64_t> (std::max (m_hexA.GetBytesPerRow(), 1));
    uint64_t  top    = m_hexA.GetTopRow();
    uint64_t  rows   = static_cast<uint64_t> (std::max (m_hexA.GetRowCap(), 1));
    uint64_t  caret  = m_hexA.GetCaret() / perRow;
    uint64_t  at     = (m_hexA.HasSelection() && caret >= top && caret < top + rows) ? m_hexA.GetCaret() : top * perRow;



    if (m_slotLen == 0)
    {
        m_keptSlot = -1;
        return;
    }

    m_keptSlot      = static_cast<int> (at / m_slotLen);
    m_keptByte      = at % m_slotLen;
    m_keptScreenRow = at / perRow - top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::GetPairedBytes
//
//  B's bytes for A's sector `index` while comparing, and whether they are a
//  data field no address field leads: the sector B pairs
//  with it on the same quarter track, when that sector has data.
//
////////////////////////////////////////////////////////////////////////////////

std::span<const Byte> SectorsView::GetPairedBytes (const TrackAnalysis & track, int index, bool & outIsLoose) const
{
    const TrackAnalysis *  trackB = m_context.trackB;
    int                    paired = (trackB != nullptr) ? DiskComparer::FindPairedSector (track, index, *trackB) : -1;
    int                    field  = -1;
    int                    nth    = 0;



    field      = (paired >= 0) ? trackB->sectors[paired].dataField : -1;
    outIsLoose = false;

    //  With no sector of the same number in B, as when B's address field is
    //  damaged, the nth of A's unpaired sectors pairs with the nth of B's
    //  data fields that no address field leads.
    if (trackB != nullptr && paired < 0 && index >= 0)
    {
        std::vector<bool>  isLed (trackB->fields.size(), false);



        for (int i = 0; i < index; i++)
        {
            nth += (DiskComparer::FindPairedSector (track, i, *trackB) < 0) ? 1 : 0;
        }

        for (const AnalyzedSector & sector : trackB->sectors)
        {
            if (sector.addressField >= 0 && sector.dataField >= 0)
            {
                isLed[sector.dataField] = true;
            }
        }

        for (size_t i = 0; field < 0 && i < trackB->fields.size(); i++)
        {
            if (trackB->fields[i].role == FieldRole::Data && !isLed[i] && !trackB->fields[i].data.bytes.empty() && nth-- == 0)
            {
                field      = static_cast<int> (i);
                outIsLoose = true;
            }
        }
    }

    return (field >= 0) ? std::span<const Byte> (trackB->fields[field].data.bytes) : std::span<const Byte>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::FollowSelection
//
//  The main hex view's selection and column from the view model's, in the
//  selected sector's slot. A selection of nibbles, as made in the strip,
//  selects the bytes whose high bits are in them.
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::FollowSelection()
{
    int                       first  = m_context.model->GetFirstByte();
    int                       count  = m_context.model->GetByteCount();
    int                       anchor = m_context.model->GetByteAnchor();
    DxuiHexViewTypes::Column  column = m_context.model->IsTextColumn() ? DxuiHexViewTypes::Column::Text : DxuiHexViewTypes::Column::Hex;
    uint64_t                  base   = static_cast<uint64_t> (std::max (m_selectedSlot, 0)) * m_slotLen;
    uint64_t                  from   = 0;
    uint64_t                  to     = 0;



    //  In a slot with no sector of A, the views' selection is left as it is,
    //  or moved into the slot when it is elsewhere.
    if (IsUnpairedSelected())
    {
        if (!m_hexA.HasSelection() || m_hexA.GetSelectionAnchor() / m_slotLen != static_cast<uint64_t> (m_selectedSlot))
        {
            m_isFollowing = true;
            m_hexA.SelectByte (base, column);
            m_isFollowing = false;
        }

        return;
    }

    m_isFollowing = true;

    if (m_selectedSlot < 0)
    {
        first = -1;
    }

    if ((first < 0 || count <= 0) && m_context.model->GetBytesOfNibbles (first, count))
    {
        anchor = first;
    }

    if (first < 0 || count <= 0)
    {
        if (m_hexA.HasSelection())
        {
            m_hexA.ClearSelection();
        }
    }
    else
    {
        from = base + ((anchor >= first && anchor < first + count) ? static_cast<uint64_t> (anchor) : static_cast<uint64_t> (first));
        to   = base + ((from == base + first) ? static_cast<uint64_t> (first + count - 1) : static_cast<uint64_t> (first));

        if (!m_hexA.HasSelection() || m_hexA.GetSelectionAnchor() != from || m_hexA.GetCaret() != to)
        {
            m_hexA.SelectByte (from, column);

            if (to != from)
            {
                m_hexA.ExtendSelectionTo (to);
            }
        }
    }

    if (m_hexA.GetActiveColumn() != column)
    {
        m_hexA.SetActiveColumn (column);
    }

    m_isFollowing = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::TakeSelection
//
//  The view model's byte selection from the main hex view's, after a click,
//  a drag, a key or typing changes it there. A byte in another sector's slot
//  selects that sector, and a selection stays in its anchor's sector.
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::TakeSelection()
{
    uint64_t                   unit      = m_unitBytes;
    uint64_t                   anchor    = m_hexA.GetSelectionAnchor();
    uint64_t                   caret     = m_hexA.GetCaret();
    int                        slot      = static_cast<int> (anchor / m_slotLen);
    uint64_t                   base      = static_cast<uint64_t> (slot) * m_slotLen;



    if (m_isFollowing || !m_hexA.HasSelection() || slot >= static_cast<int> (m_slots.size()))
    {
        return;
    }

    if (slot != m_selectedSlot && m_slots[slot].sector >= 0)
    {
        m_context.model->SelectSector (m_context.model->GetQuarterTrack(), m_slots[slot].sector);
        m_selectedSlot = slot;
        m_shownSlot    = slot;
        m_shownPerRow  = std::max (m_hexA.GetBytesPerRow(), 1);
        m_unpairedSlot = -1;
    }

    //  A slot with no sector of A has its bytes selected in the views alone.
    if (m_slots[slot].sector < 0)
    {
        if (slot != m_selectedSlot)
        {
            SelectUnpairedSlot (slot);
        }

        return;
    }

    anchor = std::min (anchor, base + unit - 1);
    caret  = std::clamp (caret, base, base + unit - 1);

    m_context.model->SelectBytes (static_cast<int> (anchor - base), 1, m_hexA.GetActiveColumn() == DxuiHexViewTypes::Column::Text);

    if (caret != anchor)
    {
        m_context.model->ExtendBytes (static_cast<int> (caret - base));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::SelectUnpairedSlot
//
//  A slot with no sector of A: A's data field with no address field, its
//  nibbles selected, or a sector only B has, with A's selection cleared.
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::SelectUnpairedSlot (int slot)
{
    const TrackAnalysis *  track = m_context.model->GetTrack();
    int                    field = m_slots[static_cast<size_t> (slot)].field;



    if (track != nullptr && field >= 0 && field < static_cast<int> (track->fields.size()))
    {
        m_context.model->SelectNibbles (m_context.model->GetQuarterTrack(), track->fields[static_cast<size_t> (field)].firstNibble, track->fields[static_cast<size_t> (field)].nibbleCount);
    }
    else
    {
        m_context.model->ClearSelection();
    }

    m_unpairedAt   = m_context.model->GetSelection();
    m_unpairedSlot = slot;
    m_selectedSlot = slot;
    m_shownSlot    = slot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::IsUnpairedSelected
//
////////////////////////////////////////////////////////////////////////////////

bool SectorsView::IsUnpairedSelected() const
{
    return m_unpairedSlot >= 0 && m_selectedSlot == m_unpairedSlot && m_context.model->GetSelection() == m_unpairedAt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::SelectSectorB
//
//  The slot is found when the slots are laid out for the track.
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::SelectSectorB (int sectorB)
{
    m_context.model->ClearSelection();

    m_pendingSectorB = sectorB;
    m_unpairedAt     = m_context.model->GetSelection();
    m_shownSlot      = -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::OnMouse
//
//  A press on a byte in either column selects it, Shift extends the
//  selection to it, and a drag extends it as it goes (FR-043). The main hex
//  view takes the press, and the drag until the button is released. A
//  right-press selects the byte under it, for the menu.
//
////////////////////////////////////////////////////////////////////////////////

bool SectorsView::OnMouse (const DxuiMouseEvent & ev)
{
    RECT           boundsA   = m_hexA.GetBounds();
    RECT           boundsB   = m_hexB.GetBounds();
    bool           isOverA   = m_hexA.IsVisible() && PtInRect (&boundsA, ev.positionDip);
    bool           isOverB   = m_hexB.IsVisible() && PtInRect (&boundsB, ev.positionDip);
    DxuiHexView  * over      = isOverA ? &m_hexA : isOverB ? &m_hexB : nullptr;
    bool           isHandled = false;



    if (m_isB && m_toggle.IsPress (ev))
    {
        m_arrangement = HexPairLayout::GetToggled (m_isSide);
        isHandled     = true;

        PlaceBytes (m_isB);
    }
    else if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left && (isOverA || isOverB))
    {
        DxuiHexView &  view     = isOverA ? m_hexA : m_hexB;
        int            side     = isOverA ? 0 : 1;
        int            at       = HitTest (view, ev.positionDip);
        int64_t        nowMs    = static_cast<int64_t> (GetTickCount64());
        bool           isDouble = at >= 0 && at == m_pressAt && side == m_pressSide && m_pressMs != 0 && nowMs - m_pressMs <= static_cast<int64_t> (GetDoubleClickTime());

        m_dragView   = isDouble ? nullptr : &view;
        m_activeSide = side;
        m_pressSide  = side;
        isHandled    = true;
        m_pressAt    = at;
        m_pressMs    = isDouble ? 0 : nowMs;

        (void) view.OnMouse (ev);

        if (isDouble && m_onOpen)
        {
            m_onOpen (static_cast<int> (std::min<uint64_t> (static_cast<uint64_t> (at) % m_slotLen, m_unitBytes - 1)));
        }
    }
    else if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Right && over != nullptr && m_dragView == nullptr)
    {
        m_activeSide = isOverA ? 0 : 1;
        isHandled    = over->OnMouse (ev);
    }
    else if ((ev.kind == DxuiMouseEventKind::Move || (ev.kind == DxuiMouseEventKind::Up && ev.button == DxuiMouseButton::Left)) && m_dragView != nullptr)
    {
        DxuiHexView *  view = m_dragView;

        m_dragView = (ev.kind == DxuiMouseEventKind::Move) ? view : nullptr;
        isHandled  = true;

        (void) view->OnMouse (ev);
    }
    else if (ev.kind == DxuiMouseEventKind::Wheel && over != nullptr)
    {
        isHandled = over->OnMouse (ev);
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::OnFocusEntered
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::OnFocusEntered (bool forward)
{
    int  first = m_context.model->GetFirstByte();



    m_context.model->SelectBytes ((std::max) (0, first), (first >= 0) ? m_context.model->GetByteCount() : 1, !forward);
    FollowSelection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::GoToByte
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::GoToByte (int offset)
{
    m_context.model->SelectBytes (offset, 1, false);
    FollowSelection();
    m_hexA.GoToOffset (static_cast<uint64_t> (std::max (m_selectedSlot, 0)) * m_slotLen + static_cast<uint64_t> (offset));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::SetEditing
//
////////////////////////////////////////////////////////////////////////////////

void SectorsView::SetEditing (bool isEditing)
{
    m_isEditing = isEditing;
    m_hexA.GetHostEdit().ResetNibble();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::GetEdit
//
//  The selected sector's pending edit, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int SectorsView::GetEdit() const
{
    const TrackAnalysis *  track = m_context.GetTrack();



    return (m_context.edits != nullptr && track != nullptr) ? m_context.edits->Find (*track, m_context.model->GetSectorIndex()) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::GetEditB
//
//  The pending edit of B's sector in the selected sector's slot, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int SectorsView::GetEditB() const
{
    int  sectorB = GetSelectedSectorB();



    return (m_context.edits != nullptr && sectorB >= 0) ? m_context.edits->Find (*m_context.trackB, sectorB, 1) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::GetSelectedSectorB
//
////////////////////////////////////////////////////////////////////////////////

int SectorsView::GetSelectedSectorB() const
{
    bool  isSlot = m_context.trackB != nullptr && m_selectedSlot >= 0 && m_selectedSlot < static_cast<int> (m_slots.size());



    return isSlot ? m_slots[m_selectedSlot].sectorB : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::OnEditKey
//
//  While the sector is edited, typing and the keys that move the caret go
//  to the main hex view: the arrows by a byte and by a row, Home and End to
//  the row's ends, and Tab between the columns.
//
////////////////////////////////////////////////////////////////////////////////

bool SectorsView::OnEditKey (const DxuiKeyEvent & ev)
{
    bool  isCaretKey = ev.kind == DxuiKeyEventKind::Down && (ev.vk == VK_LEFT || ev.vk == VK_RIGHT || ev.vk == VK_UP || ev.vk == VK_DOWN ||
                                                              ev.vk == VK_HOME || ev.vk == VK_END || ev.vk == VK_TAB);



    if (!m_isEditing || (GetActiveSide() == 0 ? GetEdit() : GetEditB()) < 0 || (m_context.model->GetFirstByte() < 0 && !IsUnpairedSelected()) || ev.ctrl || ev.alt)
    {
        return false;
    }

    if (ev.kind != DxuiKeyEventKind::Char && !isCaretKey)
    {
        return false;
    }

    FollowSelection();

    return (GetActiveSide() == 0) ? m_hexA.OnKey (ev) : m_hexB.OnKey (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::HitTest
//
//  The byte of the main hex view under a point, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int SectorsView::HitTest (POINT pointPx) const
{
    return HitTest (m_hexA, pointPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::HitTest
//
//  The byte of a hex view under a point, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int SectorsView::HitTest (const DxuiHexView & view, POINT pointPx)
{
    DxuiHexViewTypes::HitResult  hit = view.IsVisible() ? view.HitTestPoint (pointPx) : DxuiHexViewTypes::HitResult();



    return hit.hit ? static_cast<int> (hit.offset) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::GetTooltip
//
//  A byte of a find hit has a tip (FR-056): its offset, and the hit. A
//  sector's label cut off at the view's right has its full text as a tip.
//
////////////////////////////////////////////////////////////////////////////////

bool SectorsView::GetTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx) const
{
    const TrackAnalysis *  track  = m_context.GetTrack();
    int                    at     = HitTest (pointPx);
    int                    slot   = (at >= 0) ? static_cast<int> (at / m_slotLen) : -1;
    int                    sector = (slot >= 0 && slot < static_cast<int> (m_slots.size())) ? m_slots[slot].sector : -1;
    int                    index  = (at >= 0) ? static_cast<int> (at % m_slotLen) : -1;
    bool                   hasTip = index >= 0 && sector >= 0 && m_context.findMarks != nullptr && m_context.findMarks->IsByteMarked (track, sector, index);



    if (m_isB && m_toggle.IsHit (pointPx))
    {
        outText     = m_isSide ? L"Show the second image below" : L"Show the second image side by side";
        outAnchorPx = m_toggle.GetRect();
        return true;
    }

    for (const DxuiHexView * hex : { &m_hexA, &m_hexB })
    {
        if (hex->IsVisible() && hex->TryGetLabelTipAt (pointPx, outAnchorPx, outText))
        {
            return true;
        }
    }

    if (hasTip)
    {
        outText     = std::format (L"Byte ${:02X}\n{}", index, m_context.findMarks->FormatHitLine (1));
        outAnchorPx = { pointPx.x, pointPx.y, pointPx.x + 1, pointPx.y + 1 };
    }

    return hasTip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorsView::GetTooltipSwatches
//
////////////////////////////////////////////////////////////////////////////////

bool SectorsView::GetTooltipSwatches (POINT pointPx, vector<DxuiTooltipSwatch> & outSwatches) const
{
    std::wstring  text;
    RECT          anchor = {};
    bool          hasTip = !(m_isB && m_toggle.IsHit (pointPx)) && GetTooltip (pointPx, text, anchor);



    if (hasTip)
    {
        outSwatches = { { 1, m_context.palette.colors.findHit } };
    }

    return hasTip;
}
