#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HexPairLayout
//
//  Where an inspector's hex views go while two images are compared: A's
//  view, then B's beside it or below it, whichever fits more bytes at
//  once, or as chosen, with each image's title over its view. With one
//  image, A's view fills the area. The Sector data tab and the block
//  inspector place their views by this rule.
//
////////////////////////////////////////////////////////////////////////////////

class HexPairLayout
{
public:
    enum class Arrangement { Auto, SideBySide, Stacked };

    static constexpr float  kByteCells     = 4.0f;    // the hex view's character cells for each byte across a row
    static constexpr float  kRowCells      = 10.0f;   // and for the address and the gaps between the columns
    static constexpr float  kCellDip       = 8.0f;
    static constexpr float  kScrollbarDip  = 12.0f;
    static constexpr float  kViewGapDip    = 16.0f;
    static constexpr float  kTitleRows     = 1.4f;    // a title row, in rows of the bytes
    static constexpr int    kMinSidePerRow = 16;      // the fewest bytes across each view for side by side

    using PickBytesFn = std::function<int (float widthPx)>;

    struct Inputs
    {
        RECT         area        = {};
        bool         isPair      = false;
        Arrangement  arrangement = Arrangement::Auto;
        int          rowDip      = 18;
        float        rowPx       = 0.0f;     // a row of bytes as measured, or 0 for rowDip
        int          unitBytes   = 256;      // the most bytes worth showing at once
        PickBytesFn  pickBytes;              // the bytes across a row in a view this wide
    };

    struct Frames
    {
        RECT  a      = {};
        RECT  b      = {};
        RECT  titleA = {};
        RECT  titleB = {};
        bool  isSide = false;
    };

    static Frames  Place (const Inputs & in, const DxuiDpiScaler & scaler);

    //  The arrangement after a press on the views' toggle button: stacked
    //  for views side by side, and side by side for stacked views.
    static Arrangement  GetToggled (bool isSide) { return isSide ? Arrangement::Stacked : Arrangement::SideBySide; }

    //  The width a hex view takes with `bytesPerRow` bytes across, its edit
    //  frame and its scroll bar.
    static int  GetViewWidthPx (const DxuiDpiScaler & scaler, int bytesPerRow);

    //  The most bytes across a row, up to `most`, whose view fits `widthPx`.
    static int  FitBytesPerRow (const DxuiDpiScaler & scaler, float widthPx, int most);

    //  The bytes visible in each view at once, up to unitBytes, with B's view
    //  beside A's or below it.
    static int  CountShown (const Inputs & in, const DxuiDpiScaler & scaler, bool isSide, float roomPx);
};
