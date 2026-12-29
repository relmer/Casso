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
    explicit SoundGraphPart (const DebuggerPaneParts & parts) : LogGraphPart (parts, L"Sound graph", kSpan) {}

    //  The log's sounds, from its pane.
    void  SetSounds  (const SoundLogGrouper * sounds) { m_sounds = sounds; }

protected:
    bool  IsGraphRow (const IoLogRow & row) const override;
    void  AddLanes   (const Rows & rows, size_t anchor, uint64_t before, uint64_t first, uint64_t last,
                      std::vector<CommLane> & outLanes, std::vector<bool> & outShown) override;

private:
    static constexpr uint64_t  kSpan = 2'000'000;     // about two seconds

    const SoundLogGrouper  * m_sounds = nullptr;
};
