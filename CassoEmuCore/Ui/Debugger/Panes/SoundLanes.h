#pragma once

#include "Pch.h"

#include "Debugger/Events/DebugLogDelta.h"
#include "Ui/Debugger/Panes/CommGraph.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLanes
//
//
//  The sound log's lanes: one for the speaker, and one for each channel of
//  each AY-3-8910 a program wrote to. A lane is up while its channel sounds,
//  and higher for a higher note.
//
//  A channel has a note once the log has its volume, its period and the mixer.
//
////////////////////////////////////////////////////////////////////////////////

class SoundLanes
{
public:
    using Rows    = std::vector<IoLogRow>;
    using ChipKey = std::pair<Byte, Byte>;     // the slot and the chip

    //  The lanes over [first, last), from the rows near `anchor`. `chips` has
    //  the chips with lanes, and any others found in the rows are added to it.
    static void  Build (const Rows & rows, size_t anchor, uint64_t before, uint64_t first, uint64_t last, std::set<ChipKey> & chips, std::vector<CommLane> & outLanes);

    //  A note's height in its lane, of kMaxLevel.
    static int   GetLevel (double hz);

    static constexpr int  kMaxLevel = 96;

private:
    static constexpr int       kRegisters  = 16;
    static constexpr int       kChannels   = 3;
    static constexpr int       kBaseLevel  = 24;        // of C1, and of a sound with no note
    static constexpr size_t    kMaxEarlier = 5'000;     // rows before the span to find the registers in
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
        std::array<Byte, kRegisters>    registers    = {};
        uint16_t                        known        = 0;
        uint64_t                        updateCycle  = 0;
        uint64_t                        lastCycle    = 0;
        bool                            isUpdating   = false;
        std::array<Channel, kChannels>  channels;
    };

    static Sound  GetSound  (const Chip & chip, int channel);
    static void   EndUpdate (Chip & chip, uint64_t first, CommLane * lanes);
    static void   AddSound  (const Channel & channel, uint64_t first, uint64_t last, CommLane & lane);
};
