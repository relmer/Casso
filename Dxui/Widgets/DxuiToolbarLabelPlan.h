#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbarLabelPlan
//
//  Which toolbar labels to draw at a given width. Every label starts drawn;
//  while the row is wider than the space, the drawn label with the lowest
//  priority is dropped, the rightmost first among equals. Once no label is
//  left to drop, the row takes its tight spacing if that is narrower.
//
//  Pure arithmetic over widths, so a test runs it without a window.
//
////////////////////////////////////////////////////////////////////////////////

struct DxuiToolbarPlanItem
{
    int   labeledPx   = 0;       // the entry's width with its label
    int   iconPx      = 0;       // and without
    int   priority    = 0;       // a lower priority drops its label first
    bool  collapsible = false;   // whether the label can be dropped at all
};


class DxuiToolbarLabelPlan
{
public:
    struct Result
    {
        std::vector<bool>  labeled;
        bool               tight   = false;   // the tight spacing is in use
        int                widthPx = 0;       // the row's width as planned
    };

    //  `spacingPx` is the row's padding and gaps at its normal spacing, and
    //  `tightSpacingPx` at its tight spacing.
    static Result  Plan (std::span<const DxuiToolbarPlanItem> items, int spacingPx, int tightSpacingPx, int availablePx);
};
