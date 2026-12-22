#include "Pch.h"

#include "Debugger/HeatHistory.h"

#include "Debugger/HeatCountDelta.h"
#include "Debugger/HeatKeyframeSide.h"
#include "Shell/MachineHost.h"
#include "Shell/MachineStorage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::HeatHistory
//
////////////////////////////////////////////////////////////////////////////////

HeatHistory::HeatHistory (
    MachineHost    & machine,
    AccessHeatMap  & map) :
    m_machine (machine),
    m_map     (map)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::~HeatHistory
//
////////////////////////////////////////////////////////////////////////////////

HeatHistory::~HeatHistory()
{
    Attach (nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::Attach
//
//  The history to keep counts in, or none. A store attached afresh holds no
//  counts whose totals are known here, so the anchor waits for the next
//  keyframe the machine stands at.
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::Attach (KeyframeStore * keyframes)
{
    if (keyframes == m_keyframes)
    {
        return;
    }

    if (m_keyframes != nullptr)
    {
        m_keyframes->SetDropListener (this, nullptr);
    }

    m_keyframes = keyframes;

    DropAnchor();

    if (m_keyframes != nullptr)
    {
        m_keyframes->SetDropListener (this, [this] (KeyframeDrop drop) { OnKeyframeDrop (drop); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::OnMapStarted
//
//  The map counts from here on, so every keyframe at or before here stands
//  at no count at all: the newest of them is the anchor, with totals of
//  zero. The heat starts from here too.
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::OnMapStarted()
{
    uint64_t  position = m_machine.GetRunner().GetPosition();
    size_t    index    = 0;
    bool      isFound  = false;



    m_heatFrom     = position;
    m_isRebuildDue = false;
    m_isDragging   = false;
    m_awaited      = 0;

    m_lookups.clear();
    m_boundaryHeat.clear();
    DropAnchor();

    isFound = m_keyframes != nullptr && m_keyframes->GetArena().TryFindByPosition (position, index);

    if (isFound)
    {
        m_now.assign (AccessHeatMap::kEntryCount, 0);
        SetAnchor (m_keyframes->GetArena().GetInfo (index).position, m_now);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::OnMapStopped
//
//  The totals and heat are gone with the map, and so is the memory held
//  for them here.
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::OnMapStopped()
{
    if (m_rebuilder != nullptr && m_awaited != 0)
    {
        m_rebuilder->Cancel();
    }

    m_awaited      = 0;
    m_isRebuildDue = false;
    m_isDragging   = false;

    DropAnchor();

    m_anchorTotals = std::vector<int64_t>();
    m_now          = std::vector<int64_t>();
    m_walk         = std::vector<int64_t>();
    m_bits         = std::vector<uint64_t>();
    m_oldestBits   = std::vector<uint64_t>();

    m_diskCopier.ReleaseImages();
    m_lookups.clear();
    m_boundaryHeat.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::Reset
//
//  The totals start over where the machine stands: every keyframe's totals,
//  the anchor's included, lose the totals here, so a later position counts
//  from here and an earlier one falls below zero, which reads as none. The
//  heat starts over from here as well, and a rebuild in flight is dropped.
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::Reset()
{
    if (m_map.IsOn() && m_hasAnchor)
    {
        m_map.GetTotalsNow (m_now);

        for (size_t i = 0; i < m_anchorTotals.size(); i++)
        {
            m_anchorTotals[i] -= m_now[i];
        }
    }

    m_map.Reset();

    if (m_rebuilder != nullptr && m_awaited != 0)
    {
        m_rebuilder->Cancel();
    }

    m_heatFrom     = m_machine.GetRunner().GetPosition();
    m_awaited      = 0;
    m_isRebuildDue = false;

    m_lookups.clear();
    m_boundaryHeat.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::OnKeyframeAdding
//
//  The counts made since the keyframe before, which is the newest held:
//  the totals now less the totals there, followed from the anchor. They wait
//  with the stretches not yet kept until there are enough for a record,
//  which goes beside this keyframe; until then the keyframe keeps a mark
//  that its counts are in a later record. The new keyframe becomes the
//  anchor. The written bits go beside them, or a note that they have not
//  changed since the keyframe before.
//
//  This runs on the thread that runs the machine, at every keyframe, over
//  all 1.3 million totals, so nothing is copied that need not be: an anchor
//  that is already the newest keyframe needs no walk, and the totals now
//  become the anchor's by a swap.
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::OnKeyframeAdding (
    uint64_t             position,
    std::vector<Byte>  & outSide)
{
    HRESULT                         hr        = S_OK;
    size_t                          anchor    = 0;
    size_t                          newest    = 0;
    bool                            hasWalk   = false;
    bool                            isChanged = false;
    const std::vector<int64_t>    * earlier   = nullptr;



    outSide.clear();
    m_counts.clear();

    if (!m_map.IsOn() || m_keyframes == nullptr)
    {
        DropAnchor();
        return;
    }

    m_map.GetTotalsNow (m_now);

    if (m_machine.GetCpu() != nullptr)
    {
        DropOldBoundaries (m_machine.GetCpu()->GetHistoryCycles());
    }

    if (m_hasAnchor && m_keyframes->GetArena().GetCount() > 0 && TryFindKeyframe (m_anchorPosition, anchor))
    {
        newest  = m_keyframes->GetArena().GetCount() - 1;
        earlier = &m_anchorTotals;
        hasWalk = true;

        if (anchor != newest)
        {
            m_walk  = m_anchorTotals;
            earlier = &m_walk;
            hasWalk = TryWalk (anchor, newest, m_walk);
        }
    }

    if (hasWalk && earlier->size() == m_now.size())
    {
        HeatCountDelta::Encode (m_now.data(), earlier->data(), m_now.size(), m_delta);

        m_pending.push_back ({ position, m_delta });
        m_counts.assign (1, HeatCountDelta::kLaterMark);

        if (m_pending.size() >= HeatCountDelta::kRecordStretches)
        {
            hr = HeatCountDelta::MakeRecord (position, m_pending, m_compressor, m_counts);
            IGNORE_RETURN_VALUE (hr, S_OK);

            m_pending.clear();
        }
    }

    isChanged = m_map.TakeKeptChange() || m_keyframes->GetArena().GetCount() == 0;

    if (isChanged)
    {
        m_map.GetKeptBits (m_bits);
    }

    hr = HeatKeyframeSide::Make (m_counts, isChanged ? &m_bits : nullptr, m_compressor, outSide);
    IGNORE_RETURN_VALUE (hr, S_OK);

    m_anchorTotals.swap (m_now);
    m_anchorPosition = position;
    m_hasAnchor      = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::OnBoundaryTaken
//
//  A rebuild's window stops at a boundary keyframe, but the live map has
//  the heat from before it, so the heat as of the boundary is kept here for
//  a rebuild to start from. Only the warm entries are kept.
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::OnBoundaryTaken (uint64_t position)
{
    const EmuCpu              * cpu  = m_machine.GetCpu();
    const std::vector<float>  * heat = nullptr;
    BoundaryHeat                kept;



    if (!m_map.IsOn() || cpu == nullptr)
    {
        return;
    }

    kept.position = position;
    kept.cycle    = cpu->GetHistoryCycles();

    m_map.Fold (kept.cycle);

    heat = &m_map.GetHeatTable();

    for (size_t i = 0; i < heat->size(); i++)
    {
        if ((*heat)[i] != 0.0f)
        {
            kept.entries.push_back ((uint32_t) i);
            kept.heat.push_back ((*heat)[i]);
        }
    }

    std::erase_if (m_boundaryHeat, [position] (const BoundaryHeat & boundary) { return boundary.position >= position; });

    DropOldBoundaries (kept.cycle);

    m_boundaryHeat.push_back (std::move (kept));
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::DropOldBoundaries
//
//  The heat at a boundary further back from cycle than a rebuild's window
//  reaches has faded from any rebuild, so it goes.
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::DropOldBoundaries (uint64_t cycle)
{
    uint64_t  window = (uint64_t) (GetWindowSeconds() * AccessHeatMap::kCyclesPerSecond);



    std::erase_if (m_boundaryHeat, [cycle, window] (const BoundaryHeat & boundary) { return boundary.cycle <= cycle && cycle - boundary.cycle >= window; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::AddBoundaryHeat
//
//  The heat kept at the boundary keyframe at position, faded from its cycle
//  to cycle, is added to ioHeat; false when none is kept there or it is from
//  before where the heat began.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatHistory::AddBoundaryHeat (
    uint64_t               position,
    uint64_t               cycle,
    std::vector<float>   & ioHeat) const
{
    float  fade = 1.0f;



    if (position <= m_heatFrom)
    {
        return false;
    }

    for (const BoundaryHeat & boundary : m_boundaryHeat)
    {
        if (boundary.position != position)
        {
            continue;
        }

        fade = (float) std::pow (m_map.GetFadePerFrame(), (double) (cycle - std::min (boundary.cycle, cycle)) / (double) AccessHeatMap::kCyclesPerFrame);

        for (size_t i = 0; i < boundary.entries.size(); i++)
        {
            if (boundary.entries[i] < ioHeat.size())
            {
                ioHeat[boundary.entries[i]] += boundary.heat[i] * fade;
            }
        }

        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::OnKeyframeLoaded
//
//  A replay put the machine back at a keyframe: the totals become that
//  keyframe's, followed from the anchor, and the keyframe the anchor.
//  Without an anchor to follow from, the totals stand as they are. The
//  written bits become the keyframe's.
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::OnKeyframeLoaded (uint64_t position)
{
    size_t  index   = 0;
    size_t  anchor  = 0;
    bool    hasWalk = false;



    if (!m_map.IsOn() || m_keyframes == nullptr || !TryFindKeyframe (position, index))
    {
        return;
    }

    GetKeptAt (index, m_bits);
    m_map.SetKeptBits (m_bits);

    if (m_hasAnchor && TryFindKeyframe (m_anchorPosition, anchor))
    {
        m_walk  = m_anchorTotals;
        hasWalk = TryWalk (anchor, index, m_walk);
    }

    if (!hasWalk)
    {
        m_map.GetTotalsNow (m_walk);
    }

    m_map.SetTotals (m_walk);

    SetAnchor (position, m_walk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::TryGetTotalsAt
//
////////////////////////////////////////////////////////////////////////////////

bool HeatHistory::TryGetTotalsAt (
    uint64_t                keyframePosition,
    std::vector<int64_t>  & outTotals)
{
    size_t  index  = 0;
    size_t  anchor = 0;



    if (!m_hasAnchor || m_keyframes == nullptr || !TryFindKeyframe (keyframePosition, index) || !TryFindKeyframe (m_anchorPosition, anchor))
    {
        return false;
    }

    outTotals = m_anchorTotals;

    return TryWalk (anchor, index, outTotals);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::LookUpLastAccess
//
//  The map's record when it is one as of here; otherwise what history holds,
//  looked up once for each position the machine stands at.
//
////////////////////////////////////////////////////////////////////////////////

HeatAccessState HeatHistory::LookUpLastAccess (
    HeatSpace          space,
    bool               isWrite,
    Word               address,
    HeatLastAccess   & outAccess)
{
    HeatAccessState        state    = m_map.GetLastAccess (space, isWrite, address, outAccess);
    uint64_t               position = m_machine.GetRunner().GetPosition();
    size_t                 entry    = AccessHeatMap::GetLastIndex (space, isWrite, address);
    HeatRebuildJob::Query  query;



    if (state != HeatAccessState::Unknown || m_finder == nullptr || m_keyframes == nullptr)
    {
        return state;
    }

    if (m_lookupsAt != position)
    {
        m_lookups.clear();
        m_lookupsAt = position;
    }

    if (m_lookups.contains (entry))
    {
        outAccess = m_lookups[entry].second;
        return m_lookups[entry].first;
    }

    query.isSet   = true;
    query.space   = space;
    query.isWrite = isWrite;
    query.address = address;

    state = SearchHistory (query, outAccess);

    m_lookups[entry] = { state, outAccess };

    return state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::SearchHistory
//
//  First the stretch the machine stands in, from its keyframe up to the
//  machine, unless the counts kept for it show no access there; then each
//  stretch before it, newest first, by its counts, down to where the map
//  started counting, and the first with an access is replayed. A stretch
//  with no counts kept, or a replay that cannot reach its end, leaves the
//  access unknown, as does history running out before the map started.
//
////////////////////////////////////////////////////////////////////////////////

HeatAccessState HeatHistory::SearchHistory (
    const HeatRebuildJob::Query  & query,
    HeatLastAccess               & outAccess)
{
    HRESULT          hr       = S_OK;
    const EmuCpu   * cpu      = m_machine.GetCpu();
    uint64_t         position = m_machine.GetRunner().GetPosition();
    size_t           entry    = AccessHeatMap::GetIndex (query.space, query.isWrite ? HeatKind::Write : HeatKind::Read, query.address);
    size_t           here     = 0;
    bool             isFound  = false;
    bool             hasCount = false;
    bool             hasSide  = false;
    HeatAccessState  state    = HeatAccessState::Unknown;



    outAccess = HeatLastAccess();

    CBRA (cpu);

    hr = m_keyframes->WaitForPending();
    CHR (hr);

    isFound = m_keyframes->GetArena().TryFindByPosition (position, here);
    BAIL_OUT_IF (!isFound, S_OK);

    hasCount = here + 1 >= m_keyframes->GetArena().GetCount() || HasCountIn (here + 1, entry, hasSide) || !hasSide;

    if (hasCount && m_keyframes->GetArena().GetInfo (here).position < position)
    {
        hr = FindInStretch (here, position, cpu->GetHistoryCycles(), query, isFound, outAccess);
        CHR (hr);

        BAIL_OUT_IF (isFound, S_OK);
    }

    for (size_t index = here; index > 0; index--)
    {
        if (m_keyframes->GetArena().GetInfo (index).position <= m_heatFrom)
        {
            state = HeatAccessState::None;
            break;
        }

        hasCount = HasCountIn (index, entry, hasSide);

        BAIL_OUT_IF (!hasSide, S_OK);

        if (!hasCount)
        {
            continue;
        }

        hr = FindInStretch (index - 1, m_keyframes->GetArena().GetInfo (index).position, m_keyframes->GetArena().GetInfo (index).cycle, query, isFound, outAccess);
        CHR (hr);

        //  A stretch the map started counting partway through has counts
        //  that include accesses before that. The replay counts only from
        //  where the map started, so finding none there means none since.
        if (m_keyframes->GetArena().GetInfo (index - 1).position <= m_heatFrom)
        {
            state = HeatAccessState::None;
        }

        BAIL_OUT_IF (true, S_OK);
    }

    if (m_keyframes->GetArena().GetInfo (0).position <= m_heatFrom)
    {
        state = HeatAccessState::None;
    }

Error:
    if (FAILED (hr))
    {
        state = HeatAccessState::Unknown;
    }

    return isFound ? HeatAccessState::Found : state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::HasCountIn
//
//  Whether the counts kept with keyframe index, those of the stretch from
//  the keyframe before it, include the entry; and whether it kept counts.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatHistory::HasCountIn (
    size_t    index,
    size_t    entry,
    bool    & outHasSide)
{
    HRESULT                     hr      = S_OK;
    const std::vector<Byte>   * delta   = nullptr;
    uint64_t                    count   = 0;
    bool                        isRead  = false;



    outHasSide = TryGetCounts (index, delta);

    BAIL_OUT_IF (!outHasSide, S_OK);

    isRead = HeatCountDelta::TryGetCount (delta->data(), delta->size(), entry, count);
    CBREx (isRead, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    if (FAILED (hr))
    {
        outHasSide = false;
    }

    return SUCCEEDED (hr) && count > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::FindInStretch
//
//  Replays from keyframe index to the end given on the finder's machine,
//  with the map there counting from where this one started, and takes the
//  last access the query asks for that the replay made.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT HeatHistory::FindInStretch (
    size_t                          index,
    uint64_t                        endPosition,
    uint64_t                        endCycle,
    const HeatRebuildJob::Query   & query,
    bool                          & outIsFound,
    HeatLastAccess                & outAccess)
{
    HRESULT            hr = S_OK;
    HeatRebuildJob     job;
    HeatRebuildResult  result;



    outIsFound = false;

    hr = AddPart (index, endPosition, endCycle, job);
    CHR (hr);

    job.inputsFrom  = m_keyframes->GetArena().GetInfo (index).journalIndex;
    job.countFrom   = m_heatFrom;
    job.fadeSeconds = m_map.GetFadeSeconds();
    job.generation  = ++m_generation;
    job.query       = query;

    hr = CopyInputs (job.inputsFrom, endPosition, job.inputs);
    CHR (hr);

    hr = m_diskCopier.Copy (m_machine.GetDiskStore(), job.disks);
    CHR (hr);

    hr = m_machine.GetStorage().CopyReplayMedia (job.blockMedia);
    CHR (hr);

    hr = m_finder->FindAccess (job, result);
    CHR (hr);

    outIsFound = result.hasAccess;
    outAccess  = result.access;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::OnKeyframeDrop
//
//  History is about to drop a keyframe: the heat kept at it goes, the
//  anchor follows, then the stretches not yet kept. On a switch to another
//  branch, each keyframe off the path has been dropped already.
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::OnKeyframeDrop (KeyframeDrop drop)
{
    size_t    count = m_keyframes->GetArena().GetCount();
    uint64_t  gone  = 0;



    if (drop == KeyframeDrop::All || count == 0)
    {
        m_boundaryHeat.clear();
    }
    else if (drop != KeyframeDrop::PathChanged)
    {
        gone = m_keyframes->GetArena().GetInfo ((drop == KeyframeDrop::Oldest) ? 0 : count - 1).position;
        std::erase_if (m_boundaryHeat, [gone] (const BoundaryHeat & boundary) { return boundary.position == gone; });
    }

    FollowDrop (drop);

    if (drop == KeyframeDrop::PathChanged)
    {
        RestoreParked();
    }
    else
    {
        TrimPending (drop);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::TrimPending
//
//  The stretches not yet kept lose the keyframe that goes. A newest that
//  kept a record gives its stretches before it back to wait for the next
//  one, since its record goes with it. A newest with no record may be going
//  to a branch, so its stretch is parked for a switch back to it.
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::TrimPending (KeyframeDrop drop)
{
    size_t                                  count  = m_keyframes->GetArena().GetCount();
    size_t                                  index  = 0;
    uint64_t                                gone   = 0;
    std::vector<HeatCountDelta::Stretch>    record;



    m_recordAt = UINT64_MAX;

    if (drop == KeyframeDrop::All || count == 0)
    {
        m_pending.clear();
        m_parked.clear();
        return;
    }

    if (drop == KeyframeDrop::Oldest)
    {
        gone = m_keyframes->GetArena().GetInfo (0).position;
        std::erase_if (m_pending, [gone] (const HeatCountDelta::Stretch & stretch) { return stretch.position == gone; });
        return;
    }

    gone = m_keyframes->GetArena().GetInfo (count - 1).position;

    if (!m_pending.empty())
    {
        ParkPending (gone, m_keyframes->GetArena().GetInfo (count - 1).checksum);
        return;
    }

    if (TryLoadRecord (count - 1))
    {
        record.swap (m_record);
        m_recordAt = UINT64_MAX;

        for (HeatCountDelta::Stretch & stretch : record)
        {
            if (stretch.position != gone && TryFindKeyframe (stretch.position, index))
            {
                m_pending.push_back (std::move (stretch));
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::ParkPending
//
//  The stretch ending at the keyframe at position moves out of the ones not
//  yet kept, with the keyframe's checksum, since a keyframe on another
//  branch can have the same position. The oldest parked goes past
//  kMaxParked, which is enough for every branch history keeps.
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::ParkPending (
    uint64_t  position,
    uint64_t  checksum)
{
    for (HeatCountDelta::Stretch & stretch : m_pending)
    {
        if (stretch.position == position)
        {
            m_parked.push_back ({ checksum, std::move (stretch) });
            break;
        }
    }

    std::erase_if (m_pending, [position] (const HeatCountDelta::Stretch & stretch) { return stretch.position == position; });

    if (m_parked.size() > kMaxParked)
    {
        m_parked.erase (m_parked.begin());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::RestoreParked
//
//  After a switch to another branch: the parked stretches of the keyframes
//  now on the path go back to the ones not yet kept, oldest first. A stretch
//  from before the fork that a record on the path has leaves them, so no
//  second record is made of it.
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::RestoreParked()
{
    size_t                      index = 0;
    std::vector<ParkedStretch>  parked;



    m_recordAt = UINT64_MAX;

    std::erase_if (m_pending, [this] (const HeatCountDelta::Stretch & stretch) { return HasRecordOf (stretch.position); });

    parked.swap (m_parked);

    for (ParkedStretch & each : parked)
    {
        if (TryFindKeyframe (each.stretch.position, index) && m_keyframes->GetArena().GetInfo (index).checksum == each.checksum)
        {
            m_pending.push_back (std::move (each.stretch));
        }
        else
        {
            m_parked.push_back (std::move (each));
        }
    }

    std::sort (m_pending.begin(), m_pending.end(), [] (const HeatCountDelta::Stretch & a, const HeatCountDelta::Stretch & b) { return a.position < b.position; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::HasRecordOf
//
//  Whether the first record at or after the keyframe at position has its
//  stretch.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatHistory::HasRecordOf (uint64_t position)
{
    size_t                  index  = 0;
    const Byte            * side   = nullptr;
    size_t                  size   = 0;
    HeatKeyframeSide::Part  counts;
    HeatKeyframeSide::Part  written;



    if (!TryFindKeyframe (position, index))
    {
        return false;
    }

    for (; index < m_keyframes->GetArena().GetCount(); index++)
    {
        m_keyframes->GetSide (index, side, size);

        if (HeatKeyframeSide::TrySplit (side, size, counts, written) && counts.size != 0 && !HeatCountDelta::IsLaterMark (counts.bytes, counts.size))
        {
            return TryLoadRecord (index) &&
                   std::any_of (m_record.begin(), m_record.end(), [position] (const HeatCountDelta::Stretch & stretch) { return stretch.position == position; });
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::FollowDrop
//
//  When the keyframe about to go is the anchor, the anchor moves to the
//  neighbor that stays, by the counts of the stretch between, which are
//  there to read. Dropping everything drops the anchor. On a switch to
//  another branch, the map's access entries from the switch's fork position
//  are dropped, and so is the anchor unless the drops of the keyframes from
//  the fork on moved it to a keyframe before the fork, which is on both
//  paths.
//  Dropping the newest drops a future, and the map's records from it, from
//  the keyframe before it or the machine, whichever is earlier, are
//  forgotten. Dropping the oldest keeps the written bits at the keyframe
//  that becomes the oldest, which may note them only as unchanged.
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::FollowDrop (KeyframeDrop drop)
{
    size_t    count     = m_keyframes->GetArena().GetCount();
    size_t    index     = (drop == KeyframeDrop::Oldest) ? 0 : count - 1;
    bool      isApplied = false;
    bool      isShared  = false;
    uint64_t  cut       = m_machine.GetRunner().GetPosition();



    if (drop == KeyframeDrop::Oldest && count >= 2 && m_map.IsOn())
    {
        GetKeptAt (1, m_bits);

        m_oldestBits.swap (m_bits);
        m_oldestBitsAt = m_keyframes->GetArena().GetInfo (1).position;
    }
    else if (drop == KeyframeDrop::All || drop == KeyframeDrop::PathChanged)
    {
        m_oldestBits.clear();
    }

    if (drop != KeyframeDrop::Oldest)
    {
        if (drop == KeyframeDrop::Newest && count >= 2)
        {
            cut = std::min (cut, m_keyframes->GetArena().GetInfo (count - 2).position);
        }
        else if (drop == KeyframeDrop::PathChanged)
        {
            cut = std::min (cut, m_keyframes->GetArena().GetPathChangePosition());
        }

        m_map.ForgetAccessesFrom (cut);
        m_lookups.clear();
    }

    if (drop == KeyframeDrop::PathChanged)
    {
        isShared = m_hasAnchor && m_anchorPosition < m_keyframes->GetArena().GetPathChangePosition() && TryFindKeyframe (m_anchorPosition, index);

        if (!isShared)
        {
            DropAnchor();
        }

        return;
    }

    if (!m_hasAnchor || drop == KeyframeDrop::All)
    {
        DropAnchor();
        return;
    }

    if (count == 0 || m_keyframes->GetArena().GetInfo (index).position != m_anchorPosition)
    {
        return;
    }

    if (count < 2)
    {
        DropAnchor();
        return;
    }

    if (drop == KeyframeDrop::Oldest)
    {
        isApplied        = TryApplyStretch (1, false, m_anchorTotals);
        m_anchorPosition = m_keyframes->GetArena().GetInfo (1).position;
    }
    else
    {
        isApplied        = TryApplyStretch (index, true, m_anchorTotals);
        m_anchorPosition = m_keyframes->GetArena().GetInfo (index - 1).position;
    }

    if (!isApplied)
    {
        DropAnchor();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::TryFindKeyframe
//
////////////////////////////////////////////////////////////////////////////////

bool HeatHistory::TryFindKeyframe (
    uint64_t   position,
    size_t   & outIndex) const
{
    return m_keyframes->GetArena().TryFindByPosition (position, outIndex) && m_keyframes->GetArena().GetInfo (outIndex).position == position;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::TryWalk
//
//  The totals at keyframe from become those at keyframe to.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatHistory::TryWalk (
    size_t                  from,
    size_t                  to,
    std::vector<int64_t>  & ioTotals)
{
    bool    isApplied = true;
    size_t  k         = 0;



    for (k = from + 1; isApplied && k <= to; k++)
    {
        isApplied = TryApplyStretch (k, false, ioTotals);
    }

    for (k = from; isApplied && k > to; k--)
    {
        isApplied = TryApplyStretch (k, true, ioTotals);
    }

    return isApplied;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::TryApplyStretch
//
//  Adds, or takes away, the counts kept with keyframe index: those made
//  from the keyframe before it to it. A stretch recorded while the map was
//  off has none and adds nothing.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatHistory::TryApplyStretch (
    size_t                  index,
    bool                    isSubtracting,
    std::vector<int64_t>  & ioTotals)
{
    const std::vector<Byte>  * delta     = nullptr;
    bool                       isApplied = true;



    if (TryGetCounts (index, delta))
    {
        isApplied = HeatCountDelta::TryApply (delta->data(), delta->size(), isSubtracting, ioTotals.data(), ioTotals.size());
    }

    return isApplied;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::TryGetCounts
//
//  The counts of the stretch ending at keyframe index; false when it kept
//  none. A keyframe marked as having them in a later record finds them with
//  the stretches not yet kept, or in the first record after it.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatHistory::TryGetCounts (
    size_t                       index,
    const std::vector<Byte>   *& outDelta)
{
    const Byte              * side     = nullptr;
    size_t                    size     = 0;
    size_t                    holder   = index;
    size_t                    count    = m_keyframes->GetArena().GetCount();
    uint64_t                  position = m_keyframes->GetArena().GetInfo (index).position;
    bool                      isMarked = false;
    HeatKeyframeSide::Part    counts;
    HeatKeyframeSide::Part    written;



    outDelta = nullptr;

    m_keyframes->GetSide (index, side, size);

    if (!HeatKeyframeSide::TrySplit (side, size, counts, written) || counts.size == 0)
    {
        return false;
    }

    isMarked = HeatCountDelta::IsLaterMark (counts.bytes, counts.size);

    if (isMarked)
    {
        for (const HeatCountDelta::Stretch & stretch : m_pending)
        {
            if (stretch.position == position)
            {
                outDelta = &stretch.delta;
                return true;
            }
        }

        do
        {
            holder++;

            if (holder >= count)
            {
                return false;
            }

            m_keyframes->GetSide (holder, side, size);

            if (!HeatKeyframeSide::TrySplit (side, size, counts, written))
            {
                return false;
            }
        }
        while (counts.size == 0 || HeatCountDelta::IsLaterMark (counts.bytes, counts.size));
    }

    if (!TryLoadRecord (holder))
    {
        return false;
    }

    for (const HeatCountDelta::Stretch & stretch : m_record)
    {
        if (stretch.position == position)
        {
            outDelta = &stretch.delta;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::TryLoadRecord
//
//  The record kept with keyframe holder becomes the one last read, unless
//  it is already.
//
////////////////////////////////////////////////////////////////////////////////

bool HeatHistory::TryLoadRecord (size_t holder)
{
    HRESULT                   hr       = S_OK;
    const Byte              * side     = nullptr;
    size_t                    size     = 0;
    uint64_t                  position = m_keyframes->GetArena().GetInfo (holder).position;
    bool                      isSplit  = false;
    HeatKeyframeSide::Part    counts;
    HeatKeyframeSide::Part    written;



    BAIL_OUT_IF (m_recordAt == position, S_OK);

    m_recordAt = UINT64_MAX;

    m_keyframes->GetSide (holder, side, size);

    isSplit = HeatKeyframeSide::TrySplit (side, size, counts, written);
    CBREx (isSplit, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = HeatCountDelta::ReadRecord (counts.bytes, counts.size, position, m_compressor, m_record);
    CHR (hr);

    m_recordAt = position;

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::GetKeptAt
//
//  From the keyframe back to the newest that kept the bits themselves; one
//  at or before where the map started counting, or with nothing kept, stands
//  at the bits the map started with, as does history that does not reach
//  back to bits at all. The oldest keyframe's are the ones kept as it
//  became the oldest when it notes them unchanged.
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::GetKeptAt (
    size_t                   index,
    std::vector<uint64_t>  & outBits)
{
    HRESULT                   hr      = S_OK;
    const Byte              * side    = nullptr;
    size_t                    size    = 0;
    size_t                    k       = index + 1;
    bool                      isFound = false;
    HeatKeyframeSide::Part    counts;
    HeatKeyframeSide::Part    written;



    outBits.clear();

    while (!isFound && k > 0 && m_keyframes != nullptr && k <= m_keyframes->GetArena().GetCount())
    {
        k--;

        if (m_keyframes->GetArena().GetInfo (k).position <= m_map.GetCountFrom())
        {
            break;
        }

        m_keyframes->GetSide (k, side, size);

        if (size == 0 || !HeatKeyframeSide::TrySplit (side, size, counts, written))
        {
            break;
        }

        if (written.size != 0)
        {
            hr      = HeatKeyframeSide::UnpackWritten (written, m_compressor, outBits);
            isFound = SUCCEEDED (hr);
            break;
        }

        if (k == 0 && !m_oldestBits.empty() && m_oldestBitsAt == m_keyframes->GetArena().GetInfo (0).position)
        {
            outBits = m_oldestBits;
            isFound = true;
        }
    }

    if (!isFound)
    {
        AccessHeatMap::MakeKeptBits (!m_map.IsStartedClear(), outBits);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::SetAnchor
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::SetAnchor (
    uint64_t                      position,
    const std::vector<int64_t>  & totals)
{
    m_anchorPosition = position;
    m_anchorTotals   = totals;
    m_hasAnchor      = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::DropAnchor
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::DropAnchor()
{
    m_hasAnchor      = false;
    m_anchorPosition = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::OnMoved
//
//  The heat counted on the way here is the totals' alone. The heat shown
//  stays until a rebuild for here replaces it; a rebuild still running is
//  for where the machine was, and is dropped. During a drag the rebuild
//  waits for the drag to end.
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::OnMoved (bool isInterim)
{
    const EmuCpu  * cpu = m_machine.GetCpu();



    if (!m_map.IsOn() || cpu == nullptr)
    {
        return;
    }

    SetHeatAside (cpu->GetHistoryCycles());

    if (m_rebuilder != nullptr && m_awaited != 0)
    {
        m_rebuilder->Cancel();
    }

    m_awaited      = 0;
    m_isRebuildDue = true;
    m_isDragging   = isInterim;

    Service();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::Service
//
//  Each part of the rebuild for the move last asked about is merged into
//  the heat gathered since as it comes in, the newest first; a part of any
//  other is stale. A rebuild that is due goes out once no drag holds it and
//  the map fades.
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::Service()
{
    HeatRebuildResult  result;
    bool               isTaken = false;
    bool               isOurs  = false;



    if (m_rebuilder == nullptr)
    {
        m_isRebuildDue = false;
        return;
    }

    isTaken = m_rebuilder->TryTakeResult (result);

    while (isTaken)
    {
        isOurs = m_awaited != 0 && result.generation == m_awaited;

        if (isOurs && SUCCEEDED (result.hr) && result.heat.size() == m_rebuilt.size())
        {
            float  fade = (float) std::pow (m_map.GetFadePerFrame(), (double) (m_asideCycle - std::min (result.cycle, m_asideCycle)) / (double) AccessHeatMap::kCyclesPerFrame);



            for (size_t i = 0; i < m_rebuilt.size(); i++)
            {
                m_rebuilt[i] += result.heat[i] * fade;
            }
        }

        if (isOurs && result.isLast)
        {
            //  The map holds the heat set aside plus what was gathered since;
            //  the rebuilt heat less the heat set aside leaves the rebuilt
            //  heat plus what was gathered since.
            for (size_t i = 0; i < m_rebuilt.size() && i < m_aside.size(); i++)
            {
                m_rebuilt[i] -= m_aside[i];
            }

            m_map.MergeHeat (m_rebuilt, m_asideCycle);

            m_awaited = 0;
            m_aside.clear();
            m_rebuilt.clear();
        }

        isTaken = m_rebuilder->TryTakeResult (result);
    }

    if (m_isRebuildDue && !m_isDragging && !m_isCumulative && m_awaited == 0)
    {
        RequestRebuild();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::RequestRebuild
//
//  The heat shown is set aside as of now, since the rebuild covers
//  everything up to here, and the rebuild goes out; with nothing in history
//  to replay up to here, the heat simply starts from here. A window that
//  starts at a boundary starts from the heat kept there.
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::RequestRebuild()
{
    HRESULT                          hr        = S_OK;
    const EmuCpu                   * cpu       = m_machine.GetCpu();
    std::shared_ptr<HeatRebuildJob>  job;
    bool                             hasWindow = false;



    m_isRebuildDue = false;

    BAIL_OUT_IF (!m_map.IsOn() || cpu == nullptr || m_keyframes == nullptr, S_OK);

    SetHeatAside (cpu->GetHistoryCycles());

    job = std::make_shared<HeatRebuildJob>();
    CPRA (job);

    hr = MakeRebuildJob (*job, hasWindow);
    CHR (hr);

    if (!hasWindow)
    {
        m_map.ClearHeat (cpu->GetHistoryCycles());
        m_aside.clear();

        m_rebuilt.assign (m_map.GetHeatTable().size(), 0.0f);

        if (AddBoundaryHeat (m_machine.GetRunner().GetPosition(), m_asideCycle, m_rebuilt))
        {
            m_map.MergeHeat (m_rebuilt, m_asideCycle);
        }

        m_rebuilt.clear();
        BAIL_OUT_IF (true, S_OK);
    }

    m_rebuilt.assign (m_aside.size(), 0.0f);

    AddBoundaryHeat (job->parts.back().startPosition, m_asideCycle, m_rebuilt);

    hr = m_rebuilder->Submit (job);
    CHR (hr);

    m_awaited = job->generation;

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::SetHeatAside
//
//  The counts not yet folded go to the totals alone, and the heat shown is
//  kept as of cycle, to be replaced by a rebuild for here.
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::SetHeatAside (uint64_t cycle)
{
    m_aside = m_map.GetHeatTable();

    m_map.ClearHeat (cycle);
    m_map.MergeHeat (m_aside, cycle);

    m_aside      = m_map.GetHeatTable();
    m_asideCycle = cycle;
    m_rebuilt.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::MakeRebuildJob
//
//  The window ends where the machine stands and reaches back kWindowFades
//  fade times of machine time, to the keyframe at or before its start; it
//  reaches no further back than history, than a keyframe the replay loads
//  rather than reaches, or than where the heat began. It is cut into parts
//  at keyframes, newest first, so the heat nearest the machine comes in
//  first.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT HeatHistory::MakeRebuildJob (
    HeatRebuildJob  & outJob,
    bool            & outHasWindow)
{
    HRESULT              hr       = S_OK;
    const EmuCpu       * cpu      = m_machine.GetCpu();
    uint64_t             position = m_machine.GetRunner().GetPosition();
    uint64_t             cycle    = 0;
    size_t               target   = 0;
    size_t               start    = 0;
    bool                 isFound  = false;
    std::vector<size_t>  starts;



    outHasWindow = false;
    outJob       = HeatRebuildJob();

    CBRA (cpu);
    CBRA (m_keyframes);

    cycle = cpu->GetHistoryCycles();

    hr = m_keyframes->WaitForPending();
    CHR (hr);

    isFound = m_keyframes->GetArena().TryFindByPosition (position, target);
    BAIL_OUT_IF (!isFound, S_OK);

    start = FindWindowStart (target, cycle);

    BAIL_OUT_IF (m_keyframes->GetArena().GetInfo (start).position >= position, S_OK);

    FindPartStarts (start, target, position, cycle, starts);

    for (size_t part = 0; part < starts.size(); part++)
    {
        hr = AddPart (starts[part], (part == 0) ? position : outJob.parts.back().startPosition, (part == 0) ? cycle : outJob.parts.back().startCycle, outJob);
        CHR (hr);
    }

    outJob.inputsFrom  = m_keyframes->GetArena().GetInfo (start).journalIndex;
    outJob.countFrom   = m_heatFrom;
    outJob.fadeSeconds = m_map.GetFadeSeconds();
    outJob.generation  = ++m_generation;

    hr = CopyInputs (outJob.inputsFrom, position, outJob.inputs);
    CHR (hr);

    hr = m_diskCopier.Copy (m_machine.GetDiskStore(), outJob.disks);
    CHR (hr);

    hr = m_machine.GetStorage().CopyReplayMedia (outJob.blockMedia);
    CHR (hr);

    outHasWindow = true;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::FindPartStarts
//
//  The keyframes the parts begin at, newest first: the newest at or before
//  each of kPartSeconds before the machine's cycle that lies after the
//  window's start and before the machine, then the window's start.
//
////////////////////////////////////////////////////////////////////////////////

void HeatHistory::FindPartStarts (
    size_t                 start,
    size_t                 target,
    uint64_t               position,
    uint64_t               cycle,
    std::vector<size_t>  & outStarts) const
{
    size_t    cut      = 0;
    uint64_t  cutCycle = 0;



    outStarts.clear();

    for (int age : kPartSeconds)
    {
        cutCycle = (uint64_t) (age * AccessHeatMap::kCyclesPerSecond);

        if ((double) age >= GetWindowSeconds() || cutCycle >= cycle)
        {
            break;
        }

        cutCycle = cycle - cutCycle;
        cut      = target;

        while (cut > start && m_keyframes->GetArena().GetInfo (cut).cycle > cutCycle)
        {
            cut--;
        }

        if (cut <= start)
        {
            break;
        }

        if (m_keyframes->GetArena().GetInfo (cut).position >= position || (!outStarts.empty() && cut >= outStarts.back()))
        {
            continue;
        }

        outStarts.push_back (cut);
    }

    outStarts.push_back (start);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::AddPart
//
//  The part from keyframe index to the end given, its keyframe copied out
//  still packed, with the written bits as of it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT HeatHistory::AddPart (
    size_t             index,
    uint64_t           endPosition,
    uint64_t           endCycle,
    HeatRebuildJob   & ioJob)
{
    HRESULT               hr   = S_OK;
    const KeyframeInfo  & info = m_keyframes->GetArena().GetInfo (index);
    KeyframeCopy          copy = KeyframeCopy::Gone;
    HeatRebuildPart       part;



    hr = m_keyframes->CopyPacked (info.position, m_noUnpacker, part.start, copy);
    CHR (hr);

    CBRA (copy == KeyframeCopy::Copied);

    part.startPosition = info.position;
    part.startCycle    = info.cycle;
    part.journalIndex  = info.journalIndex;
    part.endPosition   = endPosition;
    part.endCycle      = endCycle;

    GetKeptAt (index, part.kept);

    ioJob.parts.push_back (std::move (part));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::FindWindowStart
//
//  From the keyframe at or before the target back: the first keyframe at or
//  before the window's first cycle, or the oldest, a keyframe a replay loads,
//  or one at or before where the heat began, whichever comes first.
//
////////////////////////////////////////////////////////////////////////////////

size_t HeatHistory::FindWindowStart (
    size_t    target,
    uint64_t  cycle) const
{
    uint64_t              window = (uint64_t) (GetWindowSeconds() * AccessHeatMap::kCyclesPerSecond);
    size_t                start  = target;
    const KeyframeInfo  * info   = nullptr;



    while (start > 0)
    {
        info = &m_keyframes->GetArena().GetInfo (start);

        if (info->isBoundary || info->cycle > cycle || cycle - info->cycle >= window || info->position <= m_heatFrom)
        {
            break;
        }

        start--;
    }

    return start;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatHistory::CopyInputs
//
//  The recorded inputs from the window's keyframe on, through the target's
//  position.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT HeatHistory::CopyInputs (
    size_t                      journalIndex,
    uint64_t                    position,
    std::vector<InputRecord>  & outInputs) const
{
    HRESULT  hr       = S_OK;
    bool     isCopied = false;



    isCopied = m_machine.GetHostInput().GetJournal().TryCopyRecords (journalIndex, position, outInputs);
    CBRA (isCopied);

Error:
    return hr;
}





