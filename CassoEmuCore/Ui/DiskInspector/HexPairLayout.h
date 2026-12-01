#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HexPairLayout
//
//  Where an inspector's hex views go while two images are compared: A's
//  view, then B's beside it whenever each fits kMinSidePerRow bytes across
//  and below it otherwise, or as chosen, with each image's title over its
//  view. With one image, A's view fills the area. The Sector data tab and the block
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
    static constexpr int    kMinSidePerRow = 8;       // the fewest bytes across each view for side by side

    using PickBytesFn = std::function<int (float widthPx)>;
    using ViewWidthFn = std::function<int (int bytesPerRow)>;

    struct Inputs
    {
        RECT         area        = {};
        bool         isPair      = false;
        Arrangement  arrangement = Arrangement::Auto;
        int          rowDip      = 18;
        int          unitBytes   = 256;      // the most bytes worth showing at once
        PickBytesFn  pickBytes;              // the bytes across a row in a view this wide
        ViewWidthFn  viewWidth;              // a view's width for this many bytes across, as measured; GetViewWidthPx's estimate when not set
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

    //  True when each view fits kMinSidePerRow bytes across with B's view
    //  beside A's.
    static bool  IsSideFitting (const Inputs & in, const DxuiDpiScaler & scaler);
};
