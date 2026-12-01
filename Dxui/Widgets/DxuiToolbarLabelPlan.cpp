#include "Pch.h"

#include "DxuiToolbarLabelPlan.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbarLabelPlan::Plan
//
////////////////////////////////////////////////////////////////////////////////

DxuiToolbarLabelPlan::Result DxuiToolbarLabelPlan::Plan (
    std::span<const DxuiToolbarPlanItem>  items,
    int                                   spacingPx,
    int                                   tightSpacingPx,
    int                                   availablePx)
{
    Result  result;
    int     contentPx = 0;



    result.labeled.assign (items.size(), true);

    for (const DxuiToolbarPlanItem & item : items)
    {
        contentPx += item.labeledPx;
    }

    while (contentPx + spacingPx > availablePx)
    {
        int  victim = -1;

        for (size_t i = 0; i < items.size(); i++)
        {
            if (!items[i].collapsible || !result.labeled[i])
            {
                continue;
            }

            if (victim < 0 || items[i].priority <= items[(size_t) victim].priority)
            {
                victim = (int) i;
            }
        }

        if (victim < 0)
        {
            break;
        }

        result.labeled[(size_t) victim]  = false;
        contentPx                       -= items[(size_t) victim].labeledPx - items[(size_t) victim].iconPx;
    }

    result.tight   = contentPx + spacingPx > availablePx && tightSpacingPx < spacingPx;
    result.widthPx = contentPx + (result.tight ? tightSpacingPx : spacingPx);

    return result;
}
