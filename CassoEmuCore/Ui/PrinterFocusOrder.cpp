#include "Pch.h"

#include "Ui/PrinterFocusOrder.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterFocusOrder::MakeStops
//
////////////////////////////////////////////////////////////////////////////////

std::vector<bool> PrinterFocusOrder::MakeStops (const std::vector<bool> & entries, bool isCompassShown)
{
    std::vector<bool>  stops = entries;



    stops.push_back (true);
    stops.push_back (isCompassShown);

    return stops;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterFocusOrder::GetNext
//
//  Walks at most `count` stops from `current`, so a wrapping walk that finds
//  nothing else enabled comes back to `current` itself.
//
////////////////////////////////////////////////////////////////////////////////

int PrinterFocusOrder::GetNext (const std::vector<bool> & canFocus,
                                int                       count,
                                int                       current,
                                bool                      isForward,
                                bool                      doesWrap)
{
    int   stepCount = (std::min) (count, (int) canFocus.size());
    int   step      = isForward ? 1 : -1;
    int   at        = current;
    int   result    = (current >= 0 && current < stepCount) ? current : kNone;
    bool  isFound   = false;
    int   stepIndex = 0;



    if (current == kNone)
    {
        at = isForward ? -1 : stepCount;
    }

    for (stepIndex = 0; stepIndex < stepCount && !isFound; stepIndex++)
    {
        at += step;

        if (at < 0 || at >= stepCount)
        {
            if (!doesWrap)
            {
                break;
            }

            at = (at + stepCount) % stepCount;
        }

        if (canFocus[(size_t) at])
        {
            result  = at;
            isFound = true;
        }
    }

    return result;
}
