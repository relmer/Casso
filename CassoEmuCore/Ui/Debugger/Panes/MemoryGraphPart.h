#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/LogGraphPart.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryGraphPart
//
//
//  The memory log's graph, with a lane for each switch of the memory map. The
//  language card's lanes are always in it, and any other switch's once the
//  graph has covered a time it was on.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class MemoryGraphPart : public LogGraphPart
{
public:
    explicit MemoryGraphPart (const DebuggerPaneParts & parts) : LogGraphPart (parts, L"Memory graph") {}

protected:
    bool  IsGraphRow (const IoLogRow & row) const override;
    void  AddLanes   (const Rows & rows, size_t anchor, uint64_t before, uint64_t first, uint64_t last,
                      std::vector<CommLane> & outLanes, std::vector<bool> & outShown) override;

private:
    static constexpr uint16_t  kAlwaysShown = IoEventLog::kMapLcRead | IoEventLog::kMapLcWrite | IoEventLog::kMapLcBank2;

    uint16_t  m_seen = kAlwaysShown;     // the switches with a lane shown
};
