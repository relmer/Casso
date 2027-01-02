#pragma once

#include "Pch.h"
#include "Debugger/DiagnosticsSnapshot.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CharacterSetView
//
//  The glyphs of a character generator RAM as a grid, code $00 at the top
//  left and sixteen glyphs to a row. Each glyph is drawn dot by dot, bit 0 of
//  a row leftmost. The tip over a glyph has its code.
//
//  Bounds are pixels, like every Dxui control; the view scales only its own
//  metrics.
//
////////////////////////////////////////////////////////////////////////////////

class CharacterSetView : public IDxuiControl
{
public:
    static constexpr int  kColumns = 16;
    static constexpr int  kDots    = 7;
    static constexpr int  kGapDip  = 3;

    void                             SetCharacterSet (const DiagnosticsCharacterSet & set) { m_set = set; }
    const DiagnosticsCharacterSet &  GetCharacterSet () const                              { return m_set; }

    //  The side of one dot, in pixels, for a width: the widest that fits
    //  sixteen glyphs and the gaps between them.
    static int                       GetDotPx             (int widthPx, const DxuiDpiScaler & scaler);
    int                              GetPreferredHeightPx (int widthPx, const DxuiDpiScaler & scaler) const;

    //  The code of the glyph at a point, or false off the glyphs.
    bool                             TryGetCodeAt         (POINT point, int & code) const;
    bool                             TryGetTipAt          (POINT point, std::wstring & text) const;

    void                Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Custom; }
    std::wstring        GetAccessibleName () const override { return L"Character set"; }

private:
    int  GetCellWidthPx  () const;
    int  GetCellHeightPx () const;

    DiagnosticsCharacterSet  m_set;
    DxuiDpiScaler            m_scaler;
};
