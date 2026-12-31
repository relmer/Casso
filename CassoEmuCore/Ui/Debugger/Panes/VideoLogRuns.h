#pragma once

#include "Pch.h"

#include "Debugger/Events/DebugLogDelta.h"





////////////////////////////////////////////////////////////////////////////////
//
//  VideoLogRuns
//
//  The video log's rows that repeat in every frame. A row is in the run of an
//  earlier one when the same instruction made the same change one frame after
//  it, at the same place on the screen to within a scanline. The list has the
//  first row of a run, with the count of frames in it.
//
//  Two reads of the VBL switch can be two frames apart and in one run, since
//  the first read after a keyframe has no row.
//
////////////////////////////////////////////////////////////////////////////////

class VideoLogRuns
{
public:
    using Rows = std::vector<IoLogRow>;

    //  The runs of the rows before the machine's position `before`. With
    //  `isRestart`, or fewer rows than earlier, every run is made again. True
    //  when the count of a row passed in earlier changed.
    bool    Build     (const Rows & rows, uint64_t before, bool isRestart);

    //  The first row of a row's run, and the count of frames it is over. A
    //  frame whose read has no row is in the count.
    size_t  GetFirst  (size_t index) const { return (index < m_first.size()) ? m_first[index] : index; }
    bool    IsFirst   (size_t index) const { return GetFirst (index) == index; }
    size_t  GetCount  (size_t index) const { return (index < m_counts.size()) ? m_counts[GetFirst (index)] : 1; }

    //  The last row of the run a row is the first of.
    size_t  GetLast   (size_t first) const { return (first < m_last.size()) ? m_last[first] : first; }

    //  Whether any row is in a run with another.
    bool    HasRepeats () const { return m_hasRepeats; }

private:
    //  The change, the instruction and the scanline a run was last at.
    using Key = std::tuple<IoEventKind, Word, uint32_t, uint32_t, uint32_t>;

    struct Run
    {
        size_t    first      = 0;
        uint64_t  firstCycle = 0;
        uint64_t  lastCycle  = 0;
    };

    static Key   MakeKey   (const IoEvent & event, uint32_t scanline);
    static bool  IsNext    (const IoEvent & event, uint64_t lastCycle);
    bool         TryExtend (const IoEvent & event, size_t index);
    void         AddRun    (const IoEvent & event, size_t first, uint64_t firstCycle);

    //  The runs last on a scanline. A loop can make one change several times
    //  on it, each in a run apart.
    std::map<Key, std::vector<Run>>  m_runs;
    std::vector<size_t>              m_first;     // each row's run's first row
    std::vector<size_t>              m_counts;    // and at a first row, the frames in its run
    std::vector<size_t>              m_last;      // and the run's last row
    bool                             m_hasRepeats = false;
};
