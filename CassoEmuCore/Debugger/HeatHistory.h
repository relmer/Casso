#pragma once

#include "Pch.h"

#include "Debugger/AccessHeatMap.h"
#include "Debugger/HeatCountDelta.h"
#include "Debugger/HeatRebuildJob.h"
#include "Debugger/Reverse/IHistoryObserver.h"
#include "Debugger/Reverse/KeyframeStore.h"
#include "Debugger/Reverse/SnapshotCompressor.h"
#include "Debugger/Reverse/ReplayDiskCopier.h"

class MachineHost;





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory
//
//  Keeps the heat map where the machine stands in reverse execution's
//  history, not where the host's clock has reached.
//
//  The totals. With every keyframe taken live, the counts made since the
//  keyframe before go beside it in the history, packed (HeatCountDelta), so
//  the totals at any keyframe follow from the totals at any other: add the
//  counts of the stretches between going forward, take them away going
//  back. The anchor is the last keyframe the machine stood at, taken or
//  loaded, with its totals. When a replay loads a keyframe, the totals are
//  set to that keyframe's, and the replay from it to where it stops counts
//  the rest, so after any seek, step or run the totals are those at the
//  position landed on, and stepping or running forward counts on from
//  there. A reset subtracts the totals at its position from the anchor's,
//  so the totals after it are counted from the reset; a position before it
//  shows none. When history drops a keyframe the anchor stands at, the
//  anchor moves to the neighbor kept, by the counts of the stretch between.
//
//  The map counts only from the position it was turned on at, and so does
//  a replay of the past; the keyframe at or before that position stands at
//  totals of zero, and one before it at or below zero, which reads as none.
//  Stretches recorded while the map was off have nothing kept and add
//  nothing. A run on from the past takes its totals from history at every
//  keyframe it reaches.
//
//  The last accesses. The map keeps, for every address, the latest access
//  up to the furthest the machine has run, which is the last access as of
//  any earlier position whenever it is from before that position. Where it
//  is not, the last access before the machine is found in history at the
//  moment it is asked for (LookUpLastAccess), and nothing more is stored for
//  it: the counts kept beside each keyframe say which stretch it was in, the
//  newest stretch whose counts include the address, and that one stretch is
//  replayed on a second machine (IHeatAccessFinder) to find the instruction.
//  The partial stretch the machine stands in is replayed first, up to the
//  machine, unless its counts show no access there. A record from a future
//  history drops is forgotten, and found the same way.
//
//  Which RAM had been written. Beside each keyframe taken live the map's
//  written bits are kept too (HeatKeyframeSide), or a note that they are as
//  they were at the keyframe before, and a keyframe loaded puts them back,
//  so a read counts as a read before written exactly as it did when the
//  machine first ran it, and a rebuild's replay starts from them. A keyframe
//  at or before where the map started counting stands at the bits the map
//  started with. When history drops the oldest keyframe, the bits there are
//  kept here, for a keyframe after it that only notes them unchanged.
//
//  The heat. A move through history clears it, and the heat at the landing
//  is rebuilt by replaying three fade times before it, on a second machine
//  (IHeatRebuilder), so neither the machine nor the debugger waits; heat
//  gathered meanwhile is kept and the rebuilt heat merged into it. The
//  window is replayed in parts, the newest seconds first, each merged as it
//  comes in, so a long fade time shows the recent heat at once and the
//  older fills in after. A window stops at a boundary keyframe, which a
//  replay loads, so the heat as of each boundary a window can reach is
//  kept, and a rebuild from one starts from it, faded, as the live map
//  does. During a drag of the timeline, the rebuild waits for the drag to
//  end; in cumulative mode, for fading mode to be chosen.
//
//  Everything here runs on the thread that runs the machine.
//
////////////////////////////////////////////////////////////////////////////////

class HeatHistory : public IHistoryObserver
{
public:
    HeatHistory (MachineHost & machine, AccessHeatMap & map);
    ~HeatHistory() override;

    HeatHistory             (const HeatHistory &) = delete;
    HeatHistory & operator= (const HeatHistory &) = delete;

    void      Attach            (KeyframeStore * keyframes);
    void      SetRebuilder      (IHeatRebuilder * rebuilder) { m_rebuilder = rebuilder; }
    void      SetAccessFinder   (IHeatAccessFinder * finder) { m_finder = finder; }
    void      SetCumulative     (bool isCumulative)          { m_isCumulative = isCumulative; }
    bool      IsAttached        () const                     { return m_keyframes != nullptr; }

    //  The map was turned on or off; the user reset its counts.
    void      OnMapStarted      ();
    void      OnMapStopped      ();
    void      Reset             ();

    //  The machine moved through history and stands where it landed;
    //  isInterim while a drag of the timeline goes on.
    void      OnMoved           (bool isInterim);

    //  Merges a rebuilt heat that has come in, and requests one now due;
    //  whether, fading, the heat still waits on one.
    void      Service           ();
    bool      IsRebuilding      () const { return !m_isCumulative && (m_isRebuildDue || m_awaited != 0); }

    //  The rebuild of the heat at where the machine stands; false when
    //  history holds nothing to replay up to it.
    HRESULT   MakeRebuildJob    (HeatRebuildJob & outJob, bool & outHasWindow);

    //  The totals at a keyframe, from the counts history keeps.
    bool      TryGetTotalsAt    (uint64_t keyframePosition, std::vector<int64_t> & outTotals);

    //  The map's written bits as of keyframe index.
    void      GetKeptAt      (size_t index, std::vector<uint64_t> & outBits);

    //  The instruction that last wrote or read an address in a space as of
    //  where the machine stands, looked up in history where the map does not
    //  hold it; unknown when history does not reach back to it either.
    HeatAccessState  LookUpLastAccess (HeatSpace space, bool isWrite, Word address, HeatLastAccess & outAccess);

    void      OnKeyframeAdding  (uint64_t position, std::vector<Byte> & outSide) override;
    void      OnBoundaryTaken   (uint64_t position) override;
    void      OnKeyframeLoaded  (uint64_t position) override;

private:
    //  The heat as of a boundary keyframe's cycle, as entries and their
    //  heat, for a rebuild whose window starts there.
    struct BoundaryHeat
    {
        uint64_t               position = 0;
        uint64_t               cycle    = 0;
        std::vector<uint32_t>  entries;
        std::vector<float>     heat;
    };

    //  The counts of a keyframe that went, perhaps to a branch, before a
    //  record had them.
    struct ParkedStretch
    {
        uint64_t                 checksum = 0;   // the keyframe's
        HeatCountDelta::Stretch  stretch;
    };

    static constexpr size_t  kMaxParked = 64;

    //  Where, in seconds of machine time before the machine, a rebuild's
    //  window is cut into parts, so its newest part is short and comes in
    //  at once.
    static constexpr std::array<int, 4>  kPartSeconds = { 2, 10, 30, 90 };

    //  How many fade times a rebuild replays. A single access is cold after
    //  one, but an address touched a thousand times stays warm for about
    //  two and a half, so one fade time would lose what a busy stretch just
    //  before it left on the map.
    static constexpr double  kWindowFades = 3.0;

    double    GetWindowSeconds  () const { return m_map.GetFadeSeconds() * kWindowFades; }

    void      OnKeyframeDrop    (KeyframeDrop drop);
    void      FollowDrop        (KeyframeDrop drop);
    void      TrimPending       (KeyframeDrop drop);
    void      ParkPending       (uint64_t position, uint64_t checksum);
    void      RestoreParked     ();
    bool      HasRecordOf       (uint64_t position);
    bool      TryFindKeyframe   (uint64_t position, size_t & outIndex) const;
    bool      TryWalk           (size_t from, size_t to, std::vector<int64_t> & ioTotals);
    bool      TryApplyStretch   (size_t index, bool isSubtracting, std::vector<int64_t> & ioTotals);
    void      SetAnchor         (uint64_t position, const std::vector<int64_t> & totals);
    void      DropAnchor        ();
    void      RequestRebuild    ();
    void      SetHeatAside      (uint64_t cycle);
    void      DropOldBoundaries (uint64_t cycle);
    bool      AddBoundaryHeat   (uint64_t position, uint64_t cycle, std::vector<float> & ioHeat) const;
    size_t    FindWindowStart   (size_t target, uint64_t cycle) const;
    void      FindPartStarts    (size_t start, size_t target, uint64_t position, uint64_t cycle, std::vector<size_t> & outStarts) const;
    HRESULT   AddPart           (size_t index, uint64_t endPosition, uint64_t endCycle, HeatRebuildJob & ioJob);
    HRESULT   CopyInputs        (size_t journalIndex, uint64_t position, std::vector<InputRecord> & outInputs) const;
    HRESULT   FindInStretch     (size_t index, uint64_t endPosition, uint64_t endCycle, const HeatRebuildJob::Query & query, bool & outIsFound, HeatLastAccess & outAccess);
    bool      HasCountIn        (size_t index, size_t entry, bool & outHasSide);
    bool      TryGetCounts      (size_t index, const std::vector<Byte> *& outDelta);
    bool      TryLoadRecord     (size_t holder);

    //  The last access a query asks for, in the stretches before the machine.
    HeatAccessState  SearchHistory (const HeatRebuildJob::Query & query, HeatLastAccess & outAccess);

    MachineHost                    & m_machine;
    AccessHeatMap                  & m_map;
    KeyframeStore                  * m_keyframes      = nullptr;
    IHeatRebuilder                 * m_rebuilder      = nullptr;
    IHeatAccessFinder              * m_finder         = nullptr;
    KeyframeUnpacker                 m_noUnpacker;                   // holds nothing, so every copy includes its whole snapshot

    bool                             m_hasAnchor      = false;
    uint64_t                         m_anchorPosition = 0;
    std::vector<int64_t>             m_anchorTotals;
    std::vector<int64_t>             m_now;
    std::vector<int64_t>             m_walk;
    std::vector<Byte>                m_delta;

    //  The stretches not yet in a record, oldest first, and the record last
    //  read, by the position of the keyframe it is kept with.
    std::vector<HeatCountDelta::Stretch>  m_pending;
    std::vector<HeatCountDelta::Stretch>  m_record;
    uint64_t                              m_recordAt   = UINT64_MAX;
    std::vector<ParkedStretch>            m_parked;
    std::vector<Byte>                     m_counts;
    std::vector<uint64_t>                 m_bits;
    SnapshotCompressor                    m_compressor;

    //  The written bits at the oldest keyframe, kept as history dropped the
    //  one before it, and that keyframe's position; none while empty.
    std::vector<uint64_t>            m_oldestBits;
    uint64_t                         m_oldestBitsAt = 0;

    uint64_t                         m_heatFrom       = 0;           // where the map was turned on or last reset
    uint64_t                         m_generation     = 0;
    uint64_t                         m_awaited        = 0;           // the rebuild in flight, 0 for none
    bool                             m_isRebuildDue   = false;
    bool                             m_isDragging     = false;
    bool                             m_isCumulative   = false;

    //  The heat shown when the rebuild in flight went out, as of m_asideCycle,
    //  and the parts of the rebuild merged so far, faded to that cycle. The
    //  shown heat stays on the map until the last part is in, then the
    //  rebuilt heat takes its place in one step.
    std::vector<float>               m_aside;
    std::vector<float>               m_rebuilt;
    uint64_t                         m_asideCycle     = 0;

    //  The heat at each boundary keyframe a rebuild's window can still reach,
    //  oldest first. A rebuild stops at a boundary, and the live map has
    //  the heat from before it, so the rebuild starts from this heat.
    std::vector<BoundaryHeat>        m_boundaryHeat;

    //  Last accesses looked up in history, by entry, for the position they
    //  were looked up at.
    std::unordered_map<size_t, std::pair<HeatAccessState, HeatLastAccess>>  m_lookups;
    uint64_t                                                                m_lookupsAt = UINT64_MAX;

    ReplayDiskCopier                                                        m_diskCopier;
};
