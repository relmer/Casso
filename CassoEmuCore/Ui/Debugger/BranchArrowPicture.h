#pragma once

class DxuiDpiScaler;
class IDxuiTextRenderer;
class IDxuiTheme;





////////////////////////////////////////////////////////////////////////////////
//
//  BranchArrowPicture
//
//  The branch arrows walkthrough step's picture: three short stretches of
//  code side by side, one with a branch that will be taken, one with a
//  branch that won't, and one with the dotted arrow from a branch just
//  taken. The arrows are drawn by BranchArrow's geometry in the
//  disassembly's colors, so the picture matches the theme.
//
////////////////////////////////////////////////////////////////////////////////

class BranchArrowPicture
{
public:
    static constexpr float  kHeightDip = 92.0f;

    static void  Paint (IDxuiTextRenderer & text, const IDxuiTheme & theme, const DxuiDpiScaler & scaler, const RECT & rectPx);

private:
    struct Sample
    {
        LPCWSTR  caption   = L"";
        LPCWSTR  rows[4]   = {};
        int      source    = 0;
        int      target    = 0;
        bool     isTaken   = true;
        bool     isDotted  = false;
    };

    static void  PaintSample (IDxuiTextRenderer & text, const IDxuiTheme & theme, const DxuiDpiScaler & scaler, const RECT & rectPx, const Sample & sample);
};
