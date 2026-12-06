#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorMetrics
//
//  Sizes the window and its components lay out with, in DIPs at the window's
//  zoom.
//
////////////////////////////////////////////////////////////////////////////////

namespace InspectorMetrics
{
    static constexpr int     kRowDip           = 28;
    static constexpr int     kMarginDip        = 8;
    static constexpr int     kButtonDip        = 32;
    static constexpr int     kExportButtonDip  = 80;
    static constexpr double  kCharWidthDip     = 6.6;
    static constexpr double  kZoomStep         = 1.25;

    //  A segmented control's height, and a segment's width: its label's,
    //  padded, with room for a count badge, and never less than the least.
    static constexpr int     kSelectorDip      = 26;
    static constexpr int     kMinSegmentDip    = 64;
    static constexpr int     kSegmentPadDip    = 24;
    static constexpr int     kBadgeRoomDip     = 30;
}
