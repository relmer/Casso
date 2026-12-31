#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/DiskPicture.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPictureLegend
//
//  A line of the cells a DiskPicture has, each with its text.
//
////////////////////////////////////////////////////////////////////////////////

class DiskPictureLegend : public IDxuiControl
{
public:
    static constexpr int    kHeightDip = 20;
    static constexpr float  kFontDip   = 12.0f;
    static constexpr float  kSwatchDip = 10.0f;
    static constexpr float  kGapDip    = 5.0f;
    static constexpr float  kItemDip   = 14.0f;

    struct Item
    {
        DiskPictureMark  mark = DiskPictureMark::Empty;
        std::wstring     text;
    };

    void  SetItems   (const std::vector<Item> & items) { m_items = items; }
    void  SetPalette (DiskPicture::PaletteFn fn)       { m_getPalette = std::move (fn); }

    void  Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    DxuiDpiScaler           m_scaler;
    std::vector<Item>       m_items;
    DiskPicture::PaletteFn  m_getPalette;
};

