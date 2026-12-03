#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/SplitToggleButton.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockAreaButtons
//
//  The buttons over the block area: at the top right of the fields area,
//  the button that moves the fields beside the hex views or below them;
//  and while comparing, at the top right of the hex area, the button that
//  puts the two images' views side by side or stacked. Each is a
//  SplitToggleButton, as the Sector data tab's button for B's view is.
//
////////////////////////////////////////////////////////////////////////////////

class BlockAreaButtons
{
public:
    static constexpr float  kSizeDip  = 22.0f;
    static constexpr float  kInsetDip = 2.0f;

    enum class Press { None, Fields, Images };

    //  What the glyphs and the tips are drawn from: where the fields are,
    //  and whether the images' views are side by side.
    struct State
    {
        bool  isFieldsBeside = true;
        bool  isSide         = false;
    };

    //  The fields' button in `fieldsPx`, and while comparing, the images'
    //  button in the hex area's title row, which starts at `titleTopPx`.
    //  An empty fields area has no button.
    void  Layout (const RECT & hexPx, const RECT & fieldsPx, bool isComparing, int titleTopPx, const DxuiDpiScaler & scaler);

    //  The fields' button in the window's colors, and the images' button in
    //  the hex panel's.
    void  Paint (IDxuiPainter & painter, const State & state, const IDxuiTheme & theme, const IDxuiTheme & panelTheme, const DxuiDpiScaler & scaler) const;

    //  The button a left press is on.
    Press  GetPress (const DxuiMouseEvent & ev) const;

    //  The tip for the button under a point.
    bool  GetTooltip (POINT pointPx, const State & state, std::wstring & outText, RECT & outAnchorPx) const;

    static std::wstring  GetFieldsTip (bool isFieldsBeside);
    static std::wstring  GetImagesTip (bool isSide);

    const SplitToggleButton &  GetFieldsButton () const { return m_fields; }
    const SplitToggleButton &  GetImagesButton () const { return m_images; }

private:
    static RECT  MakeTopRight (const RECT & area, int top, const DxuiDpiScaler & scaler);

    SplitToggleButton  m_fields;
    SplitToggleButton  m_images;
};
