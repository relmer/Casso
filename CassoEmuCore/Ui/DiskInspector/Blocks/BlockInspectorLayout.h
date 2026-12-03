#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorLayout
//
//  Where block mode's content goes under its menus. The toolbar row is
//  across the top. Under it, the left column has any infobar, the tab row
//  with the search box at its right end, the tab's content, a splitter,
//  the image tabs while comparing, the partition bar for a card, and the
//  map with its legend, chips and zoom. A splitter divides it from the
//  right column: the block's header line, the file strip, and the hex view
//  with the fields beside it when the column is wide enough for both, else
//  under it. A splitter divides the hex view from the fields, and the
//  fields can be collapsed to that splitter alone.
//
////////////////////////////////////////////////////////////////////////////////

class BlockInspectorLayout
{
public:
    static constexpr float  kPadDip      = 8.0f;
    static constexpr float  kSplitterDip = 6.0f;

    //  Where the fields go: Auto and Below put them under the hex view, and
    //  Beside, chosen with the button over them, puts them beside it.
    enum class FieldsPlace { Auto, Beside, Below };

    //  A saved place, with any value that isn't one read as Auto.
    static FieldsPlace  ToFieldsPlace (int value);

    struct Inputs
    {
        FieldsPlace  fieldsPlace = FieldsPlace::Auto;
        RECT         bounds      = {};
        int          toolbarPx   = 0;   // the toolbar row across the top; 0 for none
        float        mapShare    = 0.5f;   // the map column's share of the content's width
        int          mapPx       = 0;      // the map column's width in place of mapShare; 0 uses the share
        float        tabsShare   = 0.45f;   // the tab content's share of the height under the tab row
        float        hexShare    = 0.6f;   // the hex view's share of the block area's width, or of its height with the fields under it
        int          hexMaxPx    = 0;   // the widest the hex view is drawn beside the fields; 0 for no limit
        int          hexMinPx    = 0;   // the narrowest hex view beside the fields
        int          fieldsMinPx = 0;   // the narrowest fields list beside the hex view
        bool         isCollapsed = false;   // the fields are collapsed to their splitter
        bool         isComparing = false;   // the image tabs over the map
        bool         isCard      = false;   // the partition bar over the map
        int          stripPx     = 0;   // the file strip's height; 0 for none
        int          noticePx    = 0;   // the infobar over the tabs; 0 for none
        int          headerPx    = 0;   // the block's header line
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
        bool  isFieldsBeside = true;    // the fields are beside the hex view, not under it
    };

    //  Every rect is inside the bounds, none has a negative size, and none
    //  overlaps another, however small the bounds are. A part that doesn't
    //  fit is empty.
    static Frames  Plan (const Inputs & in, const DxuiDpiScaler & scaler);

    //  True when the fields go beside the hex view, as chosen with the
    //  button; otherwise they go under it.
    static bool  IsFieldsBeside (const Inputs & in);

private:
    static constexpr int  kImageTabsDip    = 36;
    static constexpr int  kPartitionBarDip = 28;
    static constexpr int  kTabRowDip       = 32;
    static constexpr int  kSearchDip       = 220;

    //  The strip of `size` at an edge of `area`, cut to what `area` has, and
    //  `area` made smaller by it.
    static RECT  TakeTop       (RECT & area, int size);
    static RECT  TakeLeft      (RECT & area, int size);
    static RECT  TakeRight     (RECT & area, int size);
    static RECT  TakeBottom    (RECT & area, int size);
    static int   GetShare      (int length, float share);
    static void  PlanBlockArea (const Inputs & in, int splitter, Frames & f);
};
