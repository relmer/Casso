#pragma once

class DxuiListView;





////////////////////////////////////////////////////////////////////////////////
//
//  DensePaneList
//
//  The look every debugger pane's list has: its font, row and header
//  heights, cell padding, and keyboard selection.
//
////////////////////////////////////////////////////////////////////////////////

class DensePaneList
{
public:
    //  The pane font and rows at the usual text size.
    static constexpr float  kFontDip   = 12.0f;
    static constexpr int    kRowDip    = 16;
    static constexpr int    kHeaderDip = 22;
    static constexpr int    kPadDip    = 4;

    static void  MakeDense (DxuiListView * list);

    //  Every column but a stretched one fitted to its rows at the next paint,
    //  narrower as well as wider, when the rows changed while the machine is
    //  paused. A running machine changes nothing.
    static void  FitColumnsWhilePaused (DxuiListView * list, bool isPaused, std::wstring & fittedText);

    //  The column of a list at a point, counted from the list's pane lead.
    static int   GetColumnAt (const DxuiListView * list, int xPx);
};
