#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/InterruptTimeline.h"
#include "Ui/Debugger/Panes/LogGraphPart.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptGraphPart
//
//  The interrupt log's graph, with InterruptLanes' lanes from the log's pane.
//  The share of the CPU's time in handlers, beside that lane, is of the selected
//  region, or with none, of the graph.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class InterruptGraphPart : public LogGraphPart
{
public:
    explicit InterruptGraphPart (const DebuggerPaneParts & parts) : LogGraphPart (parts, IoLogKind::Interrupt, L"Interrupt graph") {}

    //  The log's interrupts, from its pane.
    void  SetTimeline    (const InterruptTimeline * timeline) { m_timeline = timeline; }

protected:
    void  AddLanes       (const Rows & rows, uint64_t before, uint64_t first, uint64_t last,
                          std::vector<CommLane> & outLanes, std::vector<bool> & outShown) override;
    bool  HasRegionLanes () const override { return true; }

private:
    const InterruptTimeline  * m_timeline = nullptr;
};
