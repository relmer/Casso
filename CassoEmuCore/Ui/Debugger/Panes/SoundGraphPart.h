#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/LogGraphPart.h"
#include "Ui/Debugger/Panes/SoundLanes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SoundGraphPart
//
//  The sound log's graph, with SoundLanes' lanes from the log's pane. A chip has
//  lanes from its first write on.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class SoundGraphPart : public LogGraphPart
{
public:
    explicit SoundGraphPart (const DebuggerPaneParts & parts) : LogGraphPart (parts, IoLogKind::Sound, L"Sound graph") {}

    //  The log's sounds, from its pane.
    void  SetSounds  (const SoundLogGrouper * sounds) { m_sounds = sounds; }

protected:
    void  AddLanes   (const Rows & rows, uint64_t before, uint64_t first, uint64_t last,
                      std::vector<CommLane> & outLanes, std::vector<bool> & outShown) override;

private:
    const SoundLogGrouper  * m_sounds = nullptr;
};
