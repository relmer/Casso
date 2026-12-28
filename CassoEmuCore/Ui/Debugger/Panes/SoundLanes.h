#pragma once

#include "Pch.h"

#include "Debugger/Events/DebugLogDelta.h"
#include "Ui/Debugger/Panes/CommGraph.h"
#include "Ui/Debugger/Panes/SoundLogGrouper.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLanes
//
//  The sound log's lanes: one for the speaker, and one for each channel of
//  each AY-3-8910 a program wrote to. A lane is up while its channel sounds,
//  and higher for a higher note.
//
//  A channel has a note once the log has its volume and its period. Without the
//  mixer's setting in the log, its tone counts as on.
//
////////////////////////////////////////////////////////////////////////////////

class SoundLanes
{
public:
    using Rows    = std::vector<IoLogRow>;
    using ChipKey = SoundLogGrouper::ChipKey;

    //  The lanes over [first, last), from the rows near `anchor`, with the
    //  sounds found in them.
    static void  Build (const Rows & rows, const SoundLogGrouper & sounds, size_t anchor, uint64_t before, uint64_t first, uint64_t last, std::vector<CommLane> & outLanes);

    //  A note's height in its lane, of kMaxLevel.
    static int   GetLevel (double hz);

    static constexpr int  kMaxLevel = 72;

private:
    static constexpr int       kChannels   = 3;
    static constexpr int       kBaseLevel  = 12;        // of C1, and of a sound with no note
    static constexpr uint64_t  kMaxGap     = 2'000;     // cycles between writes of one update

    struct Sound
    {
        std::wstring  note;                             // empty while silent
        int           level = 0;

        bool  operator== (const Sound &) const = default;
    };

    struct Channel
    {
        Sound     sound;
        uint64_t  since = 0;
    };

    struct Chip
    {
        SoundLogGrouper::Registers      registers;
        uint64_t                        updateCycle  = 0;
        uint64_t                        lastCycle    = 0;
        bool                            isUpdating   = false;
        std::array<Channel, kChannels>  channels;
    };

    static Sound  GetSound  (const Chip & chip, int channel);
    static void   EndUpdate (Chip & chip, uint64_t first, CommLane * lanes);
    static void   AddSound  (const Channel & channel, uint64_t first, uint64_t last, CommLane & lane);

    static void   AddSpeaker (const std::map<size_t, ToggleRuns::Run> & runs, std::pair<size_t, size_t> entries, uint64_t first, uint64_t last, CommLane & lane);
};
