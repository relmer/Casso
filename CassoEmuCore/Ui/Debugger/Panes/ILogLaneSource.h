#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/CommGraph.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ILogLaneSource
//
//  A log whose graph's lanes another log's graph can have too.
//
////////////////////////////////////////////////////////////////////////////////

class ILogLaneSource
{
public:
    virtual ~ILogLaneSource() = default;

    //  The log's name in the options, and in the Lanes menu.
    virtual const char      * GetLaneLogName  () const = 0;
    virtual std::wstring      GetLaneLogTitle () const = 0;

    //  While a graph uses the lanes, the log's rows arrive with its pane closed.
    virtual void              UseLanes        (const void * user, bool isUsed) = 0;

    //  A number that is different after its rows change.
    virtual uint64_t          GetLaneRevision () const = 0;

    //  The cycle its rows begin at, 0 when they begin where history does, or none
    //  without any rows; and a request for older rows, back to a cycle.
    virtual std::optional<uint64_t>  GetFirstLaneCycle () const = 0;
    virtual void                     RequestLanes      (uint64_t first) = 0;

    //  The lanes over [first, last).
    virtual void              BuildLanes      (uint64_t first, uint64_t last, std::vector<CommLane> & outLanes) = 0;
};
