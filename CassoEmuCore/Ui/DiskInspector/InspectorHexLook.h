#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/HexPairLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorHexLook
//
//  The look of the disk inspector's hex views, which the Sector data tab
//  and the block inspector both draw with: the views' settings, the
//  near-black panel behind the bytes, each box's edge, the colors of a
//  byte's mark, each image's title over its view, and the hex menu's
//  "Second image" choices. A view's bytes have one mark each, the first of
//  the marks below that applies. A block is drawn the way a sector is.
//
////////////////////////////////////////////////////////////////////////////////

class InspectorHexLook
{
public:
    static constexpr uint8_t  kMarkNone     = 0;
    static constexpr uint8_t  kMarkDiffers  = 1;     // differs from the other image's byte
    static constexpr uint8_t  kMarkHit      = 2;     // a byte of a Find hit
    static constexpr uint8_t  kMarkChanged  = 3;     // a pending edit
    static constexpr uint8_t  kMarkConflict = 4;     // a pending edit of a byte the guest also wrote
    static constexpr uint8_t  kMarkMatches  = 5;     // matches the other image's byte
    static constexpr uint8_t  kMarkMissing  = 6;     // the other image has no bytes to pair
    static constexpr uint8_t  kMarkPad      = 7;     // past a box's last byte, to the end of its row
    static constexpr uint8_t  kMarkCurrent  = 8;     // the selected Find hit
    static constexpr uint8_t  kMarkLink     = 9;     // a field that links to another block
    static constexpr uint8_t  kMarkField    = 10;    // the field under the pointer in the fields list
    static constexpr uint8_t  kMarkSuspect  = 11;    // has bits of a nibble outside the translate table

    static constexpr uint32_t  kPanelArgb      = 0xFF0E121Au;
    static constexpr float     kPanelRadiusDip = 6.0f;
    static constexpr float     kPanelPadDip    = 8.0f;
    static constexpr int       kRowDip         = 18;
    static constexpr float     kTitleTextDip   = 11.0f;

    using Arrangement = HexPairLayout::Arrangement;

    //  A view's settings: editable, as many bytes across as fit, Apple text,
    //  the boxes drawn, and a pending edit's bytes drawn as changed.
    static void  InitView (DxuiHexView & view);

    //  The colors from the surface's theme and the inspector's palette.
    void  SetTheme (const IDxuiTheme & surface, const DiskInspectorColors & colors);

    const DxuiTheme &  GetPanelTheme   () const { return m_panelTheme; }
    uint32_t           GetEdgeArgb     () const;
    uint32_t           GetSelectedArgb () const { return m_panelTheme.Accent() | 0xFF000000u; }
    uint32_t           GetFailedArgb   () const { return m_failedArgb; }

    //  The color a tip's swatch has for a mark.
    uint32_t  GetMarkArgb (uint8_t mark) const;

    //  The fill, ink, outline and band under a byte for its mark.
    bool  PickStyle (const IDxuiHexSource & source, uint64_t offset, uint8_t mark, bool isSelected, DxuiHexViewTypes::ByteStyle & outStyle) const;

    //  The panel behind views whose left edge is `area`'s.
    void  PaintPanel (IDxuiPainter & painter, const RECT & area, const DxuiDpiScaler & scaler) const;

    //  An image's file name over its view.
    void  PaintTitle (IDxuiTextRenderer & text, const std::wstring & name, const RECT & row, const DxuiDpiScaler & scaler) const;

    //  The hex menu's "Second image" submenu, which sets where B's view goes.
    static void  AddArrangementMenu (std::vector<DxuiPopupMenuItem> & items, Arrangement & ioArrangement, std::function<void()> onChanged);

    //  The other view's selection set to the one just changed, so the same
    //  bytes are selected on both sides. `ioIsCopying` stops the copy from
    //  coming back.
    static void  CopySelection (DxuiHexView & from, DxuiHexView & to, bool & ioIsCopying);

private:
    static constexpr float     kRegionShare   = 0.45f;
    static constexpr float     kMatchInkShare = 0.35f;   // a matching byte's ink, from the panel toward the text
    static constexpr float     kHitShare      = 0.45f;
    static constexpr float     kConflictShare = 0.25f;
    static constexpr uint32_t  kOtherHitArgb  = 0xFF5A3E1Bu;   // a Find hit that isn't the selected one

    DxuiTheme  m_panelTheme     = DxuiTheme::Dark();
    uint32_t   m_differenceArgb = 0xFFC030A0u;
    uint32_t   m_changedArgb    = 0xFFE0A030u;
    uint32_t   m_findHitArgb    = 0xFFE0C040u;
    uint32_t   m_failedArgb     = 0xFFE04040u;
    uint32_t   m_hoverArgb      = 0;
};
