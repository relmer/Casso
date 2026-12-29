#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/CommGraph.h"
#include "Ui/Debugger/Panes/InterruptTimeline.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLanes
//
//  The interrupt log's lanes, from its timeline:
//
//      a device            on during its request
//      Interrupts disabled on while the CPU ignores IRQs, in another color while
//                          a request waits for that
//      In handler          the handlers that haven't returned, one level each,
//                          with the CPU's and the ROM's part in gray, and a color
//                          each for an IRQ, an NMI, and a BRK
//      Handler stack       the most bytes each handler had on the stack
//      Jitter              how far each handler of a timer's interrupt is from
//                          the timer's interval
//      Entry scanline      the beam's scanline when each interrupt began
//      Warnings            missed ticks, and what InterruptService::Warning has
//      BRK and reset       each one, once the log has any
//
////////////////////////////////////////////////////////////////////////////////

class InterruptLanes
{
public:
    using Rows = InterruptTimeline::Rows;

    static void    Build (const Rows & rows, const InterruptTimeline & timeline, uint64_t before, uint64_t first, uint64_t last, std::vector<CommLane> & outLanes);

    //  The lane of the handlers, and "In handler 12.5%" for its label.
    static constexpr const wchar_t  * kHandlerLane = L"In handler";

    static std::wstring  GetHandlerLabel (const InterruptTimeline & timeline, uint64_t first, uint64_t last);

    //  The part of the cycles [first, last) in which the CPU was in a handler,
    //  0 to 1.
    static double        GetHandlerShare (const InterruptTimeline & timeline, uint64_t first, uint64_t last);

private:
    using Range = std::pair<uint64_t, uint64_t>;

    //  A mark is at least this part of the graph wide, so the pointer can be on it.
    static constexpr uint64_t  kMarksAcross = 500;

    static void      AddDevices  (const InterruptTimeline & timeline, Range range, std::vector<CommLane> & lanes);
    static CommLane  MakeMask    (const InterruptTimeline & timeline, Range range);
    static CommLane  MakeHandler (const InterruptTimeline & timeline, Range range);
    static CommLane  MakeStack   (const InterruptTimeline & timeline, Range range);
    static CommLane  MakeJitter  (const InterruptTimeline & timeline, Range range);
    static CommLane  MakeBeam    (const InterruptTimeline & timeline, Range range);
    static CommLane  MakeWarning (const InterruptTimeline & timeline, Range range);
    static CommLane  MakeBreaks  (const Rows & rows, const InterruptTimeline & timeline, uint64_t before, Range range);

    static std::vector<Range>  GetWaits     (const InterruptTimeline & timeline, uint64_t last);
    static uint64_t            GetEnd       (const InterruptService & service, uint64_t last);
    static uint64_t            GetMarkWidth (Range range) { return std::max<uint64_t> (1, (range.second - range.first) / kMarksAcross); }
    static void                AddMark      (uint64_t cycle, Range range, const std::wstring & note, CommLane & lane);
    static void                AddSegment   (CommSegment segment, Range range, CommLane & lane);
    static std::wstring        GetNote      (const InterruptService & service);
    static std::wstring        GetWarning   (const InterruptService & service);
};
