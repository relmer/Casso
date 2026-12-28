#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/LogGraphPart.h"
#include "Ui/Debugger/Panes/SoundLanes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SoundGraphPart
//
//
//  The sound log's graph, with SoundLanes' lanes. A chip has lanes from its
//  first write on.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class SoundGraphPart : public LogGraphPart
{
public:
    explicit SoundGraphPart (const DebuggerPaneParts & parts) : LogGraphPart (parts, L"Sound graph") {}

protected:
    bool  IsGraphRow (const IoLogRow & row) const override;
    void  AddLanes   (const Rows & rows, size_t anchor, uint64_t before, uint64_t first, uint64_t last,
                      std::vector<CommLane> & outLanes, std::vector<bool> & outShown) override;

private:
    std::set<SoundLanes::ChipKey>  m_chips;
};
