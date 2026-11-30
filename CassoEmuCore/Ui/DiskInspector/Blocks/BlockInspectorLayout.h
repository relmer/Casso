#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorLayout
//
//  Where block mode's content goes under its menus. The toolbar row is
//  across the top. Under it, the map column is at the left: the image tabs while comparing, the partition bar for a card,
//  then the map with its legend, chips and zoom. A splitter divides it from
//  the right column: any infobar, the tab row with the search box at its
//  right end, the tab's content, a splitter, the file strip, the block's
//  header line, and the hex view beside the fields with a splitter between
//  them. The header line, the hex view and the fields are always on screen.
//
////////////////////////////////////////////////////////////////////////////////

class BlockInspectorLayout
{
public:
    static constexpr float  kPadDip      = 8.0f;
    static constexpr float  kSplitterDip = 6.0f;

    struct Inputs
    {
        RECT    bounds      = {};
        int     toolbarPx   = 0;        // the toolbar row across the top; 0 for none
        float   mapShare    = 0.5f;     // the map column's share of the content's width
        float   tabsShare   = 0.45f;    // the tab content's share of the height under the tab row
        float   hexShare    = 0.6f;     // the hex view's share of the block area's width
        int     hexMaxPx    = 0;        // the widest the hex view is drawn; 0 for no limit
        bool    isComparing = false;    // the image tabs over the map
        bool    isCard      = false;    // the partition bar over the map
        int     stripPx     = 0;        // the file strip's height; 0 for none
        int     noticePx    = 0;        // the infobar over the tabs; 0 for none
        int     headerPx    = 0;        // the block's header line
    };

    struct Frames
    {
        RECT  toolbar        = {};
        RECT  mapColumn      = {};
        RECT  imageTabs      = {};
        RECT  partitionBar   = {};
        RECT  map            = {};
        RECT  columnSplitter = {};
        RECT  rightColumn    = {};
        RECT  notice         = {};
        RECT  tabRow         = {};
        RECT  tabs           = {};
        RECT  search         = {};
        RECT  tabContent     = {};
        RECT  tabsSplitter   = {};
        RECT  strip          = {};
        RECT  header         = {};
        RECT  blockArea      = {};
        RECT  hex            = {};
        RECT  hexSplitter    = {};
        RECT  fields         = {};
    };

    //  Every rect is inside the bounds, none has a negative size, and none
    //  overlaps another, however small the bounds are. A part that doesn't
    //  fit is empty.
    static Frames  Plan (const Inputs & in, const DxuiDpiScaler & scaler);

private:
    static constexpr int  kImageTabsDip    = 56;
    static constexpr int  kPartitionBarDip = 28;
    static constexpr int  kTabRowDip       = 32;
    static constexpr int  kSearchDip       = 220;

    //  The strip of `size` at an edge of `area`, cut to what `area` has, and
    //  `area` made smaller by it.
    static RECT  TakeTop   (RECT & area, int size);
    static RECT  TakeLeft  (RECT & area, int size);
    static RECT  TakeRight (RECT & area, int size);
    static int   GetShare  (int length, float share);
};
