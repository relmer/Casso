#include "Pch.h"
#include "Core/LongPath.h"

#include "DiskImage.h"
#include "DamagedMountReport.h"
#include "DiskImageStore.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/Disk/Containers/TwoImgContainer.h"
#include "Devices/Disk/Store/DiskFileCommit.h"
#include "Machines/Apple2/Common/Denibblizer.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "Machines/Apple2/Common/TrackstarImageCodec.h"
#include "Machines/Apple2/Common/WozLoader.h"





// Source of DiskImage identities. Shared by every image, so an identity is
// never reused within the process, whichever thread loads the medium.
static std::atomic<uint64_t>  s_nextImageId { 0 };





////////////////////////////////////////////////////////////////////////////////
//
//  FormatQuarterTrack
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskImage::FormatQuarterTrack (int quarterTrack)
{
    static constexpr const char *  kFractions[kQuarterTracksPerWholeTrack] = { "", ".25", ".5", ".75" };



    return std::format ("{}{}", quarterTrack / kQuarterTracksPerWholeTrack, kFractions[quarterTrack % kQuarterTracksPerWholeTrack]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImage::DiskImage
//
//  Construct an empty disk: 35 tracks of zero-length bit streams. Load()
//  resizes individual tracks to hold their nibblized bit data.
//
////////////////////////////////////////////////////////////////////////////////

DiskImage::DiskImage()
{
    ClearTracks();
    RenewIdentity();
}





////////////////////////////////////////////////////////////////////////////////
//
//  InitWholeTrackMap
//
//  Default quarter-track map for sector images: every quarter-track
//  resolves to its whole track (qt / 4). WOZ loads overwrite this with the
//  image's TMAP so half/quarter-track-formatted tracks resolve to distinct
//  storage slots.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::InitWholeTrackMap()
{
    int   qt = 0;



    m_quarterTrackMap.assign  (kQuarterTrackCount, -1);
    m_isWriteCenter.assign    (kQuarterTrackCount, false);
    m_isWrittenByDrive.assign (m_isWrittenByDrive.size(), false);
    m_layoutGeneration++;

    for (qt = 0; qt < kQuarterTrackCount; qt++)
    {
        m_quarterTrackMap[qt] = qt / kQuarterTracksPerWholeTrack;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearTracks
//
//  A write between two whole tracks adds a slot after the last one, and the
//  whole-track map has an entry for the same index. So the slots of one disk
//  must be removed before the next one is loaded.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::ClearTracks()
{
    m_trackBits.assign            (kDefaultTrackCount, vector<Byte> ());
    m_trackBitCounts.assign       (kDefaultTrackCount, 0);
    m_trackDirty.assign           (kDefaultTrackCount, false);
    m_trackChangedByWriter.assign (kDefaultTrackCount, false);
    m_trackGuestWritten.assign    (kDefaultTrackCount, false);
    m_isWrittenByDrive.assign     (kDefaultTrackCount, false);
    m_guestWriteCounts.assign     (kDefaultTrackCount, 0);
    m_slotKind.assign             (kDefaultTrackCount, TrackKind::Bits);
    m_fluxTracks.assign           (kDefaultTrackCount, FluxTrack());
    InitWholeTrackMap();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolveQuarterTrack
//
//  Maps a head quarter-track position to its backing storage slot, or -1
//  when the position holds no data (unformatted: an out-of-range slot or a
//  zero-length stream). Callers treat -1 as no flux under the head.
//
//  WORTH KNOWING BEFORE WRITING A TEST THAT MOVES THE HEAD. On a WOZ the map
//  comes from the image's own TMAP, so distinct quarter-tracks address distinct
//  flux and a head parked between tracks reads what a real drive would. On a
//  sector image it is the synthetic qt / 4 default, because .dsk and .po
//  physically cannot carry half-track data -- there is nothing else it could
//  be, and this is a property of the format rather than a defect here.
//
//  The consequence lands on tests, not on the product: against a sector image
//  an off-track head resolves to the neighboring whole track and reads it
//  perfectly, so a stepper that leaves the head in the wrong place stays
//  invisible to the guest, where a real drive would be off-track and read
//  nothing. A stepper mutation survived a direct-boot gate for exactly this
//  reason and was caught only by a structural assertion. Gates that are meant
//  to be sensitive to head positioning belong on a WOZ.
//
////////////////////////////////////////////////////////////////////////////////

int DiskImage::ResolveQuarterTrack (int quarterTrack) const
{
    int  slot = 0;



    bool  inMap = (quarterTrack >= 0
                   && quarterTrack < static_cast<int> (m_quarterTrackMap.size()));
    slot = inMap ? m_quarterTrackMap[quarterTrack] : -1;



    // Three ways to hold no data -- off the end of the map, an unmapped or
    // out-of-range slot, or a slot whose stream is empty -- and callers
    // treat them identically, so they all fold into the one -1. A flux slot
    // keeps its bit buffer empty, so it counts as data by its kind instead.
    if (slot < 0 || slot >= static_cast<int> (m_trackBitCounts.size()))
    {
        slot = -1;
    }
    else if (m_trackBitCounts[slot] == 0 && m_slotKind[slot] != TrackKind::Flux)
    {
        slot = -1;
    }

    return slot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImage::ResolveHeadSlot
//
//  On two real drives, a track written at 5.5 with 4.5 to 6.5 erased first read
//  in full at 5 arriving from above, and at 6 arriving from below. From the
//  other side, 5 and 6 read nothing, as 4.75 and 6.25 did from both sides.
//
//  Only a slot with no flux at all goes by the step. A position with a track of
//  its data reads that track from both sides, as a real one does.
//
////////////////////////////////////////////////////////////////////////////////

int DiskImage::ResolveHeadSlot (int quarterTrack, int step) const
{
    int  slot   = ResolveQuarterTrack (quarterTrack);
    int  beside = -1;



    if (step != 0 && IsErasedByWrite (slot))
    {
        beside = ResolveQuarterTrack (quarterTrack - step);
        slot   = HasFlux (beside) ? beside : slot;
    }

    return slot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImage::ResolveSavedSlot
//
////////////////////////////////////////////////////////////////////////////////

int DiskImage::ResolveSavedSlot (int quarterTrack) const
{
    int   slot      = ResolveQuarterTrack (quarterTrack);
    int   fromBelow = ResolveHeadSlot (quarterTrack, 1);
    int   fromAbove = ResolveHeadSlot (quarterTrack, -1);
    bool  isWhole   = quarterTrack % kQuarterTracksPerWholeTrack == 0;



    if (isWhole && fromBelow != slot && (fromAbove == slot || fromAbove == fromBelow))
    {
        slot = fromBelow;
    }
    else if (isWhole && fromAbove != slot && fromBelow == slot)
    {
        slot = fromAbove;
    }

    return slot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImage::HasFlux
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImage::HasFlux (int slot) const
{
    bool  hasFlux = false;



    if (slot < 0)
    {
        return false;
    }

    if (GetTrackKind (slot) == TrackKind::Flux)
    {
        hasFlux = m_fluxTracks[slot].HasTransitions();
    }
    else
    {
        hasFlux = std::ranges::any_of (m_trackBits[slot], [] (Byte bits) { return bits != 0; });
    }

    return hasFlux;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImage::IsErasedByWrite
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImage::IsErasedByWrite (int slot) const
{
    return slot >= 0 && m_isWrittenByDrive[slot] && !HasFlux (slot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImage::ResolveWholeTrack
//
////////////////////////////////////////////////////////////////////////////////

int DiskImage::ResolveWholeTrack (int track) const
{
    return ResolveQuarterTrack (track * kQuarterTracksPerWholeTrack);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetMappedSlot
//
////////////////////////////////////////////////////////////////////////////////

int DiskImage::GetMappedSlot (int quarterTrack) const
{
    bool  inMap = (quarterTrack >= 0 && quarterTrack < static_cast<int> (m_quarterTrackMap.size()));



    return inMap ? m_quarterTrackMap[quarterTrack] : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrepareQuarterTrackWrite
//
//  In this model, a write at track 2.5 erases only the stretch it passes of
//  tracks 2 and 3 (TrimNeighborBands). On a sector image every quarter track
//  of a whole track maps to one slot, and a write at 2.5 into it would replace
//  track 2. Here a write gets a new slot when its slot is also mapped from two
//  or more quarter tracks away. The quarter tracks on either side of a write
//  map to its slot, except one a write was centered on, which reads that
//  write. On real drives, the later write destroys that one.
//
////////////////////////////////////////////////////////////////////////////////

int DiskImage::PrepareQuarterTrackWrite (int quarterTrack, size_t blankBitCount)
{
    int   slot      = -1;
    int   center    = -1;
    int   neighbor  = 0;
    int   qt        = 0;
    bool  inMap     = (quarterTrack >= 0 && quarterTrack < static_cast<int> (m_quarterTrackMap.size()));
    bool  ownsSlot  = false;
    bool  changed   = false;



    if (!inMap)
    {
        return -1;
    }

    slot     = ResolveQuarterTrack (quarterTrack);
    center   = GetSlotCenter (slot);
    ownsSlot = (slot >= 0) && (center == quarterTrack || IsSlotWithinBand (slot, quarterTrack));

    if (!ownsSlot)
    {
        slot = CreateWriteSlot (quarterTrack, slot, blankBitCount);

        if (slot < 0)
        {
            return ResolveQuarterTrack (quarterTrack);
        }

        m_quarterTrackMap[quarterTrack] = slot;
        changed                         = true;
    }

    for (qt = 0; qt < static_cast<int> (m_quarterTrackMap.size()); qt++)
    {
        if (m_quarterTrackMap[qt] == slot)
        {
            m_isWriteCenter[qt] = false;
        }
    }

    m_isWriteCenter[quarterTrack] = true;
    m_isWrittenByDrive[slot]      = true;

    for (neighbor = quarterTrack - 1; neighbor <= quarterTrack + 1; neighbor += 2)
    {
        bool  inRange = (neighbor >= 0 && neighbor < static_cast<int> (m_quarterTrackMap.size()));

        if (!inRange || m_quarterTrackMap[neighbor] == slot)
        {
            continue;
        }

        if (GetSlotCenter (ResolveQuarterTrack (neighbor)) != neighbor)
        {
            m_quarterTrackMap[neighbor] = slot;
            m_isWriteCenter[neighbor]   = false;
            changed                     = true;
        }
    }

    if (changed)
    {
        m_layoutGeneration++;
    }

    return slot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetNearestPoint
//
//  The end of one write and the start of the next are the same point, but the
//  two are added up differently and can be apart by the last digit of a
//  double. The nudge puts a point halfway between two cells on the same one
//  for both.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DiskImage::GetNearestPoint (double turns, uint64_t length)
{
    constexpr double  kHalf  = 0.5;
    constexpr double  kNudge = 1e-6;



    return static_cast<uint64_t> (turns * static_cast<double> (length) + kHalf + kNudge);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrimNeighborBands
//
//  In this model, a write erases the stretch it passes of the data centered
//  two quarter tracks to either side: `start` and `share` are the write's
//  first cell and length as parts of a turn. On real drives, a whole track
//  above a write at a half track can survive in part or in full. A position
//  that maps to the written slot, or to a slot centered elsewhere, is
//  skipped, so a write to a whole track of a sector image trims nothing.
//
//  The two ends of the stretch are rounded, not its length, so a write that is
//  ended and started again at the next cell trims one stretch with no cells
//  between its parts.
//
//  A save during a write trims the stretch so far, and the end of the write
//  trims all of it. A track with nothing left to erase isn't marked dirty.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::TrimNeighborBands (int quarterTrack, double start, double share)
{
    constexpr int  kBandReach = 2;
    int            written    = ResolveQuarterTrack (quarterTrack);
    int            neighbor   = 0;
    int            slot       = -1;
    size_t         bits       = 0;
    size_t         first      = 0;
    size_t         count      = 0;
    size_t         i          = 0;
    size_t         at         = 0;
    uint64_t       turn       = 0;
    uint64_t       startUnits = 0;
    bool           hadFlux    = false;
    bool           isErased   = false;
    Byte           mask       = 0;



    if (IsWriteProtected() || share <= 0.0)
    {
        return;
    }

    for (neighbor = quarterTrack - kBandReach; neighbor <= quarterTrack + kBandReach; neighbor += 2 * kBandReach)
    {
        slot = ResolveQuarterTrack (neighbor);

        if (slot < 0 || slot == written || GetSlotCenter (slot) != neighbor)
        {
            continue;
        }

        hadFlux                  = HasFlux (slot);
        m_isWrittenByDrive[slot] = m_isWrittenByDrive[slot] || hadFlux;

        if (GetTrackKind (slot) == TrackKind::Flux)
        {
            turn       = m_fluxTracks[slot].GetRevolutionTicks() * FluxTrack::kCellDenominator;
            startUnits = GetNearestPoint (start, turn);

            isErased   = m_fluxTracks[slot].EraseStretch (startUnits, GetNearestPoint (start + share, turn) - startUnits);

            if (isErased)
            {
                MarkTrackDirty (slot);
                m_layoutGeneration++;
            }

            continue;
        }

        bits  = m_trackBitCounts[slot];
        first = static_cast<size_t> (GetNearestPoint (start, bits));
        count = std::min (bits, static_cast<size_t> (GetNearestPoint (start + share, bits)) - first);

        isErased = false;

        for (i = 0; i < count; i++)
        {
            at       = (first + i) % bits;
            mask     = static_cast<Byte> (0x80 >> (at & 7));
            isErased = isErased || (m_trackBits[slot][at >> 3] & mask) != 0;

            m_trackBits[slot][at >> 3] = static_cast<Byte> (m_trackBits[slot][at >> 3] & ~mask);
        }

        if (isErased)
        {
            m_trackDirty[slot]        = true;
            m_trackGuestWritten[slot] = true;
            m_dirty                   = true;

            TouchTrack (slot);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasWriteOutsideTracks
//
//  A slot the file has a track for is one that maps to that track's first
//  quarter track. PrepareQuarterTrackWrite adds the others. An added slot
//  whose cells were all erased again, as a format of the tracks beside it
//  does, has no data to lose.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImage::HasWriteOutsideTracks (int trackCount, int quarterTracksPerTrack) const
{
    std::set<int>  stored;
    int            slot    = -1;
    int            qt      = 0;
    bool           isFound = false;



    for (qt = 0; qt < trackCount * quarterTracksPerTrack; qt += quarterTracksPerTrack)
    {
        stored.insert (ResolveQuarterTrack (qt));
    }

    for (qt = 0; !isFound && qt < static_cast<int> (m_quarterTrackMap.size()); qt++)
    {
        slot    = ResolveQuarterTrack (qt);
        isFound = slot >= 0 && m_trackGuestWritten[slot] && !stored.contains (slot) &&
                  std::ranges::any_of (m_trackBits[slot], [] (Byte cells) { return cells != 0; });
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSlotCenter
//
//  A half track of an 80-track .app maps from two quarter tracks, the half
//  track and the quarter track after it, and its center is the first of them.
//
////////////////////////////////////////////////////////////////////////////////

int DiskImage::GetSlotCenter (int slot) const
{
    constexpr int  kQuarterTracksPerHalfTrack = kQuarterTracksPerWholeTrack / 2;
    vector<int>    players;
    int            center                     = -1;
    int            half                       = -1;
    int            qt                         = 0;



    if (slot < 0)
    {
        return -1;
    }

    for (qt = 0; qt < static_cast<int> (m_quarterTrackMap.size()); qt++)
    {
        if (m_quarterTrackMap[qt] != slot)
        {
            continue;
        }

        if (m_isWriteCenter[qt])
        {
            return qt;
        }

        if (center < 0 && qt % kQuarterTracksPerWholeTrack == 0)
        {
            center = qt;
        }

        if (half < 0 && qt % kQuarterTracksPerHalfTrack == 0)
        {
            half = qt;
        }

        players.push_back (qt);
    }

    if (center < 0)
    {
        center = half;
    }

    if (center < 0 && !players.empty())
    {
        center = players[players.size() / 2];
    }

    return center;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsSlotWithinBand
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImage::IsSlotWithinBand (int slot, int quarterTrack) const
{
    bool  within = true;
    int   qt     = 0;



    for (qt = 0; within && qt < static_cast<int> (m_quarterTrackMap.size()); qt++)
    {
        within = (m_quarterTrackMap[qt] != slot) || std::abs (qt - quarterTrack) <= 1;
    }

    return within;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CreateWriteSlot
//
//  The new slot goes after the last. A sector image's map has entries for
//  whole tracks with no slot, past the last one. Entries for the new slot's
//  index are cleared first, or those quarter tracks would read it.
//
//  A WOZ has room for one slot per quarter track. When the image has them all,
//  the write goes into a slot that no other quarter track maps to. There is
//  always one, because a write needs a new slot only where its quarter track
//  has no data or shares a slot.
//
////////////////////////////////////////////////////////////////////////////////

int DiskImage::CreateWriteSlot (int quarterTrack, int fromSlot, size_t blankBitCount)
{
    int  slot = GetTrackCount();
    int  qt   = 0;



    if (slot >= kQuarterTrackCount)
    {
        slot = FindFreeSlot (quarterTrack);
    }

    if (slot < 0)
    {
        return -1;
    }

    for (qt = 0; qt < static_cast<int> (m_quarterTrackMap.size()); qt++)
    {
        if (m_quarterTrackMap[qt] == slot)
        {
            m_quarterTrackMap[qt] = -1;
            m_isWriteCenter[qt]   = false;
        }
    }

    EnsureTrackSlots (slot + 1);

    if (fromSlot >= 0)
    {
        m_trackBits[slot]      = m_trackBits[fromSlot];
        m_trackBitCounts[slot] = m_trackBitCounts[fromSlot];
        m_slotKind[slot]       = m_slotKind[fromSlot];
        m_fluxTracks[slot]     = m_fluxTracks[fromSlot];
    }
    else
    {
        ResizeTrack (slot, blankBitCount);
    }

    m_guestWriteCounts[slot] = 0;
    MarkTrackDirty (slot);

    return slot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindFreeSlot
//
//  A slot with data that no quarter track maps to can be a bit record that a
//  FLUX map entry overrides, so a slot with no data is used first.
//
////////////////////////////////////////////////////////////////////////////////

int DiskImage::FindFreeSlot (int quarterTrack) const
{
    vector<bool>  isMapped (kQuarterTrackCount, false);
    int           count    = std::min (GetTrackCount(), kQuarterTrackCount);
    int           usable   = -1;
    int           slot     = 0;
    int           qt       = 0;



    for (qt = 0; qt < static_cast<int> (m_quarterTrackMap.size()); qt++)
    {
        slot = m_quarterTrackMap[qt];

        if (qt != quarterTrack && slot >= 0 && slot < kQuarterTrackCount)
        {
            isMapped[slot] = true;
        }
    }

    for (slot = 0; slot < count; slot++)
    {
        if (isMapped[slot])
        {
            continue;
        }

        if (m_trackBitCounts[slot] == 0 && m_slotKind[slot] != TrackKind::Flux)
        {
            return slot;
        }

        usable = (usable < 0) ? slot : usable;
    }

    return usable;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTrackKind
//
////////////////////////////////////////////////////////////////////////////////

TrackKind DiskImage::GetTrackKind (int slot) const
{
    bool  inRange = (slot >= 0 && slot < static_cast<int> (m_slotKind.size()));



    return inRange ? m_slotKind[slot] : TrackKind::Bits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetFluxTrack
//
//  Makes a slot a flux track holding these bytes. Its bit buffer is emptied,
//  so nothing that reads bits can mistake leftover bits for the track.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::SetFluxTrack (int slot, const vector<Byte> & fluxBytes)
{
    if (slot < 0 || slot >= static_cast<int> (m_slotKind.size()))
    {
        return;
    }

    m_trackBits[slot].clear();
    m_trackBitCounts[slot] = 0;
    m_slotKind[slot]       = TrackKind::Flux;
    m_fluxTracks[slot].Assign (fluxBytes);
    m_layoutGeneration++;

    TouchTrack (slot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasFluxTracks
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImage::HasFluxTracks() const
{
    bool    found = false;
    size_t  i     = 0;



    for (i = 0; !found && i < m_slotKind.size(); i++)
    {
        found = (m_slotKind[i] == TrackKind::Flux);
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SpliceFluxWrite
//
//  The flux counterpart of WriteBit, for a whole write at once. Protection is
//  checked first for the same reason WriteBit checks it first: a refused write
//  must never mark the track dirty.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::SpliceFluxWrite (int slot, uint64_t startUnits, const vector<uint8_t> & bits)
{
    if (IsWriteProtected())
    {
        return;
    }

    SpliceFluxBulk (slot, startUnits, bits);

    if (!bits.empty() && GetTrackKind (slot) == TrackKind::Flux)
    {
        m_trackGuestWritten[slot] = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SpliceFluxBulk
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::SpliceFluxBulk (int slot, uint64_t startUnits, const vector<uint8_t> & bits)
{
    bool  isFluxSlot = (GetTrackKind (slot) == TrackKind::Flux);



    if (!isFluxSlot || bits.empty())
    {
        return;
    }

    m_fluxTracks[slot].SpliceWrite (startUnits, bits);
    MarkTrackDirty (slot);
    m_layoutGeneration++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommitPendingWrite
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::CommitPendingWrite()
{
    if (m_pendingWriteOwner != nullptr)
    {
        m_pendingWriteOwner->CommitPendingWrite();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EndPendingWrite
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::EndPendingWrite()
{
    if (m_pendingWriteOwner != nullptr)
    {
        m_pendingWriteOwner->EndPendingWrite();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearQuarterTrackMap / SetQuarterTrackSlot / EnsureTrackSlots
//
//  Bulk-loader surface (WozLoader). ClearQuarterTrackMap marks every
//  quarter-track unformatted; SetQuarterTrackSlot points one quarter-track
//  at a storage slot; EnsureTrackSlots grows the slot storage to hold at
//  least slotCount distinct bit streams.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::ClearQuarterTrackMap()
{
    m_quarterTrackMap.assign  (kQuarterTrackCount, -1);
    m_isWriteCenter.assign    (kQuarterTrackCount, false);
    m_isWrittenByDrive.assign (m_isWrittenByDrive.size(), false);
    m_layoutGeneration++;
}


void DiskImage::SetQuarterTrackSlot (int quarterTrack, int slot)
{
    if (quarterTrack >= 0 && quarterTrack < static_cast<int> (m_quarterTrackMap.size()))
    {
        m_quarterTrackMap[quarterTrack] = slot;
        m_isWriteCenter[quarterTrack]   = false;
        m_layoutGeneration++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EnsureTrackSlots
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::EnsureTrackSlots (int slotCount)
{
    // Grow only -- the slot vectors are index-parallel and shrinking one
    // would orphan the quarter-track map entries pointing past the new end.
    if (slotCount > static_cast<int> (m_trackBits.size()))
    {
        m_trackBits.resize            (slotCount);
        m_trackBitCounts.resize       (slotCount, 0);
        m_trackDirty.resize           (slotCount, false);
        m_trackChangedByWriter.resize (slotCount, false);
        m_trackGuestWritten.resize    (slotCount, false);
        m_trackGeneration.resize      (slotCount, 0);
        m_isWrittenByDrive.resize     (slotCount, false);
        m_guestWriteCounts.resize     (slotCount, 0);
        m_slotKind.resize             (slotCount, TrackKind::Bits);
        m_fluxTracks.resize           (slotCount);
        m_layoutGeneration++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTrackSlotCount
//
//  Grows or shrinks every slot vector to a count, for a load that also
//  replaces the quarter-track map, so no map entry is left past the end.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::SetTrackSlotCount (int slotCount)
{
    m_trackBits.resize            (slotCount);
    m_trackBitCounts.resize       (slotCount, 0);
    m_trackDirty.resize           (slotCount, false);
    m_trackChangedByWriter.resize (slotCount, false);
    m_trackGuestWritten.resize    (slotCount, false);
    m_trackGeneration.resize      (slotCount, 0);
    m_isWrittenByDrive.resize     (slotCount, false);
    m_guestWriteCounts.resize     (slotCount, 0);
    m_slotKind.resize             (slotCount, TrackKind::Bits);
    m_fluxTracks.resize           (slotCount);
    m_layoutGeneration++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTrackCount
//
////////////////////////////////////////////////////////////////////////////////

int DiskImage::GetTrackCount() const
{
    return static_cast<int> (m_trackBits.size());
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTrackBitCount
//
////////////////////////////////////////////////////////////////////////////////

size_t DiskImage::GetTrackBitCount (int track) const
{
    bool  inRange = (track >= 0 && track < static_cast<int> (m_trackBitCounts.size()));



    // An absent track is indistinguishable from an unformatted one: 0 bits.
    return inRange ? m_trackBitCounts[track] : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryLocateBit
//
//  The bit-addressing arithmetic ReadBit and WriteBit both need. Wrapping
//  the index by the track's own bit count is what makes the head circle
//  the track instead of running off its end.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImage::TryLocateBit (int track, size_t bitIndex, size_t & byteIdx, int & shift) const
{
    bool    located   = (track >= 0 && track < static_cast<int> (m_trackBits.size()));
    size_t  trackBits = 0;
    size_t  wrapped   = 0;



    if (located)
    {
        trackBits = m_trackBitCounts[track];
        located   = (trackBits != 0);
    }

    if (located)
    {
        wrapped = bitIndex % trackBits;
        byteIdx = wrapped >> 3;
        shift   = 7 - static_cast<int> (wrapped & 7);
    }

    return located;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadBit
//
////////////////////////////////////////////////////////////////////////////////

uint8_t DiskImage::ReadBit (int track, size_t bitIndex) const
{
    size_t   byteIdx = 0;
    int      shift   = 0;
    uint8_t  bit     = 0;



    // Out of range or unformatted: no flux under the head, which reads as 0.
    if (TryLocateBit (track, bitIndex, byteIdx, shift))
    {
        bit = static_cast<uint8_t> ((m_trackBits[track][byteIdx] >> shift) & 1);
    }

    return bit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteBit
//
//  Writes one bit into a track's bitstream and marks it dirty.
//
//  A single BIT, not a byte, because the Disk II has no byte concept on the
//  media -- the drive writes a serial flux stream and the controller shifts
//  bits out one at a time. Modelling the write at that granularity is what
//  lets copy-protected formats with non-byte-aligned data work.
//
//  Write protection is checked BEFORE locating the bit, so a protected image
//  can never mark a track dirty however valid the address -- otherwise a
//  rejected write would still cause a flush.
//
//  Both a per-track and a whole-image dirty flag are set: the track flag says
//  what to re-encode, and the image flag says whether to write anything at
//  all.
//
//  An out-of-range track or bit index is silently ignored, matching the
//  hardware -- a head positioned off the media writes nowhere and reports
//  nothing.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::WriteBit (int track, size_t bitIndex, uint8_t bit)
{
    size_t   byteIdx = 0;
    int      shift   = 0;
    Byte     mask    = 0;



    // Write-protect is checked before locating so a protected image never
    // marks a track dirty, however valid the address.
    if (!IsWriteProtected() && TryLocateBit (track, bitIndex, byteIdx, shift))
    {
        mask = static_cast<Byte> (1 << shift);

        if (bit & 1)
        {
            m_trackBits[track][byteIdx] = static_cast<Byte> (m_trackBits[track][byteIdx] | mask);
        }
        else
        {
            m_trackBits[track][byteIdx] = static_cast<Byte> (m_trackBits[track][byteIdx] & ~mask);
        }

        m_trackDirty[track]        = true;
        m_trackGuestWritten[track] = true;
        m_dirty                    = true;

        TouchTrack (track);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsDirty / IsWriteProtected / GetWriteProtectInfo / GetSourceFormat /
//  IsTrackDirty / ClearDirty
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImage::IsDirty() const
{
    return m_dirty;
}


bool DiskImage::IsWriteProtected() const
{
    return m_imageWriteProtected
        || m_userWriteProtected
        || m_fileReadOnly
        || m_fileNoPermission
        || IsDamaged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetWriteProtectInfo
//
////////////////////////////////////////////////////////////////////////////////

WriteProtectInfo DiskImage::GetWriteProtectInfo() const
{
    WriteProtectInfo  info;



    info.imageFlag        = m_imageWriteProtected;
    info.userSetting      = m_userWriteProtected;
    info.readOnlyFile     = m_fileReadOnly;
    info.noPermission     = m_fileNoPermission;
    info.checksumMismatch = m_sourceCrcMismatch;
    info.damagedTracks    = HasDamagedTracks();
    info.flagKind         = m_isTwoImg                  ? WriteProtectFlagKind::TwoImg
                          : m_format == DiskFormat::Woz ? WriteProtectFlagKind::Woz
                                                        : WriteProtectFlagKind::None;

    if (info.damagedTracks)
    {
        info.damagedQuarterTracks = DamagedMountReport::GetDamagedQuarterTracks (*this);
    }

    return info;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSourceFormat
//
////////////////////////////////////////////////////////////////////////////////

DiskFormat DiskImage::GetSourceFormat() const
{
    return m_format;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsTrackDirty
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImage::IsTrackDirty (int track) const
{
    // Short-circuit order guards the lookup; a track that does not exist
    // cannot have unsaved changes.
    return track >= 0
           && track < static_cast<int> (m_trackDirty.size())
           && m_trackDirty[track];
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImage::MarkTrackDirty
//
//  Says a track's bits were replaced by something other than WriteBit.
//
//  THE BULK WRITERS NEED THIS AND THE GUEST DOES NOT. WriteBit records the
//  change as it makes it; the bulk paths take the buffer through
//  GetTrackBitsForWrite and write into it directly, so nothing records
//  anything. That was invisible for as long as the only serializer rebuilt
//  every track regardless -- and stopped being invisible the moment one of
//  them copied clean tracks and re-derived dirty ones, which read a freshly
//  re-encoded track as untouched and copied the old bytes over the edit.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::MarkTrackDirty (int track)
{
    if (track >= 0 && track < static_cast<int> (m_trackDirty.size()))
    {
        m_trackDirty[track] = true;
        m_dirty             = true;

        TouchTrack (track);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImage::MarkTrackChangedByWriter
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::MarkTrackChangedByWriter (int slot)
{
    if (slot >= 0 && slot < static_cast<int> (m_trackChangedByWriter.size()))
    {
        m_trackChangedByWriter[slot] = true;
        MarkTrackDirty (slot);
        m_layoutGeneration++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImage::IsTrackChangedOnlyByWriter
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImage::IsTrackChangedOnlyByWriter (int slot) const
{
    bool  inRange = slot >= 0 && slot < static_cast<int> (m_trackChangedByWriter.size());



    return inRange && m_trackChangedByWriter[slot] && !m_trackGuestWritten[slot];
}





////////////////////////////////////////////////////////////////////////////////
//
//  CountGuestWrite
//
//  One nibble the guest loaded into the write latch over this record. The
//  counts start over when a disk is inserted or reloaded, never on a save.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::CountGuestWrite (int slot)
{
    if (slot >= 0 && slot < static_cast<int> (m_guestWriteCounts.size()))
    {
        m_guestWriteCounts[slot]++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetGuestWriteCount
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DiskImage::GetGuestWriteCount (int slot) const
{
    return (slot >= 0 && slot < static_cast<int> (m_guestWriteCounts.size())) ? m_guestWriteCounts[slot] : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearDirty
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::ClearDirty()
{

    m_dirty = false;

    // vector<bool> hands out a proxy, so a range-for element would have to be
    // auto&& to write through it -- and a plain `auto` would silently clear a
    // copy. assign says the whole thing in one line and dodges that entirely.
    m_trackDirty.assign           (m_trackDirty.size(), false);
    m_trackChangedByWriter.assign (m_trackChangedByWriter.size(), false);
    m_trackGuestWritten.assign    (m_trackGuestWritten.size(), false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MarkSaved
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::MarkSaved (const vector<Byte> & savedBytes)
{
    if (!m_insertedBytes.has_value())
    {
        m_insertedBytes = move (m_rawSourceBytes);
    }

    m_rawSourceBytes  = savedBytes;
    m_isSourceCurrent = true;

    ClearDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConvertToWoz
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::ConvertToWoz()
{
    m_format   = DiskFormat::Woz;
    m_isTwoImg = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearDirtyIfSaved
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::ClearDirtyIfSaved()
{
    HRESULT       hr = S_OK;
    vector<Byte>  bytes;



    BAIL_OUT_IF (!m_dirty || !m_isSourceCurrent, S_OK);

    hr = Serialize (bytes);
    BAIL_OUT_IF (FAILED (hr), S_OK);

    if (bytes == m_rawSourceBytes)
    {
        ClearDirty();
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Serialize
//
//  The bytes of the disk's file: a 2IMG file for a disk that came from one.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImage::Serialize (vector<Byte> & outBytes) const
{
    return m_isTwoImg ? SerializeTwoImg (m_rawSourceBytes, outBytes) : SerializeDisk (m_rawSourceBytes, outBytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerializeTwoImg
//
//  The disk goes into the file's payload, and the write-protect flag into
//  its header. The rest of the file is copied.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImage::SerializeTwoImg (const vector<Byte> & source, vector<Byte> & outBytes) const
{
    HRESULT       hr     = S_OK;
    DiskFormat    format = DiskFormat::Dsk;
    TwoImgHeader  header;
    vector<Byte>  prior;
    vector<Byte>  disk;
    vector<Byte>  file   = source;
    std::string   error;



    hr = TwoImgContainer::Extract525 (source, header, prior, format, error);
    CHR (hr);

    hr = SerializeDisk (prior, disk);
    CHR (hr);

    hr = TwoImgContainer::ReplacePayload (file, disk);
    CHR (hr);

    hr = TwoImgContainer::SetLocked (file, m_imageWriteProtected);
    CHR (hr);

    outBytes = std::move (file);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SerializeDisk
//
//  For sector-based formats (DSK/DO/PO) this calls back into the
//  Denibblizer to recover the flat sector image. For WOZ images it
//  re-emits a WOZ v2 byte image from the live per-track bit streams via
//  WozLoader::Serialize, so guest writes round-trip on flush.
//
//  Only a WOZ and an 80-track Trackstar file have a place for a write between
//  two whole tracks, so this fails for any other file with one, as it does for
//  a .dsk with a track that lost sectors. The disk store then saves the disk as
//  a recovered WOZ.
//
//  The tracks beside the write lose no sectors until the drive ends it, so a
//  .dsk ejected in the middle of one is found by the same check.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImage::SerializeDisk (const vector<Byte> & source, vector<Byte> & outBytes) const
{
    HRESULT   hr           = S_OK;
    bool      hasLostWrite = false;



    switch (m_format)
    {
        case DiskFormat::Dsk:
        case DiskFormat::Do:
        case DiskFormat::Po:
            hasLostWrite = HasWriteOutsideTracks (NibbleFormat::kTrackCount, kQuarterTracksPerWholeTrack);
            CBR (!hasLostWrite);

            hr = Denibblizer::Denibblize (*this, m_format, outBytes);
            break;

        case DiskFormat::Woz:
            hr = WozLoader::Serialize (*this, outBytes);
            break;

        case DiskFormat::Nib:
            //  NOT through Denibblize. A nibble image's file format IS the byte
            //  stream, so writing one back means re-deriving bytes and nothing
            //  else -- no sector decode is involved. That is what makes a track
            //  which does not decode to standard sectors cost this path nothing,
            //  which matters because such tracks are much of the point of the
            //  format. The source bytes go in so untouched tracks are copied
            //  rather than re-derived.
            hasLostWrite = HasWriteOutsideTracks (NibbleImageCodec::kTrackCount, kQuarterTracksPerWholeTrack);
            CBR (!hasLostWrite);

            hr = NibbleImageCodec::Serialize (*this, source, outBytes);
            break;

        case DiskFormat::App:
            hasLostWrite = TrackstarImageCodec::HasWriteBetweenTracks (*this, source);
            CBR (!hasLostWrite);

            hr = TrackstarImageCodec::Serialize (*this, source, outBytes);
            break;

        case DiskFormat::D13:
            hasLostWrite = HasWriteOutsideTracks (NibbleFormat::kTrackCount, kQuarterTracksPerWholeTrack);
            CBR (!hasLostWrite);

            hr = ThirteenSectorCodec::Serialize (*this, outBytes);
            break;

        default:
            hr = E_NOTIMPL;
            break;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResizeTrack
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::ResizeTrack (int track, size_t bitCount)
{
    size_t   bytesNeeded = 0;



    if (track < 0 || track >= static_cast<int> (m_trackBits.size()))
    {
        return;
    }

    bytesNeeded = (bitCount + 7) / 8;

    // Sizing a bit buffer makes the slot a bit track, whatever it held before.
    m_trackBits[track].assign (bytesNeeded, 0);
    m_trackBitCounts[track] = bitCount;
    m_slotKind[track]       = TrackKind::Bits;
    m_fluxTracks[track]     = FluxTrack();
    m_layoutGeneration++;

    TouchTrack (track);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTrackBitCount
//
//  Used by bulk loaders that hand-pack the byte buffer (WozLoader). The
//  caller already filled m_trackBits[track] via GetTrackBitsForWrite or a
//  swap; this records the bit-count so ReadBit/WriteBit honor the actual
//  track length.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::SetTrackBitCount (int track, size_t bitCount)
{
    if (track < 0 || track >= static_cast<int> (m_trackBitCounts.size()))
    {
        return;
    }

    m_trackBitCounts[track] = bitCount;
    m_layoutGeneration++;

    TouchTrack (track);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetLoadedForTest
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::SetLoadedForTest (bool loaded, bool dirty)
{
    m_loaded = loaded;
    m_dirty  = dirty;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadFromBytes
//
//  In-memory load entry point used by DiskImageStore and unit tests. The
//  raw bytes are routed through the appropriate loader (Nibblizer for
//  DSK/DO/PO; WozLoader for WOZ). The cached raw bytes are the file's bytes
//  as last read or written (MarkSaved), and the .nib serializer copies clean
//  tracks from them.
//
//  A 2IMG file is found by its header, whatever `fmt` is, and its payload
//  loads in the header's format. Only a file taken for a WOZ isn't checked
//  for one, since ImageClassifier doesn't either.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::LoadFromBytes (DiskFormat fmt, const vector<Byte> & raw, const string & sourcePath)
{
    constexpr uint32_t     kLowByte = 0xFF;
    HRESULT                hr       = S_OK;
    TwoImgHeader           header;
    vector<Byte>           payload;
    std::string            error;
    std::optional<Byte>    volume;
    const vector<Byte>   * disk     = &raw;



    m_filePath       = sourcePath;
    m_format         = fmt;
    m_loaded         = false;
    m_dirty          = false;
    m_rawSourceBytes = raw;
    m_isTwoImg       = fmt != DiskFormat::Woz && TwoImgContainer::IsTwoImg (raw);
    m_insertedBytes.reset();
    m_wozMetadata.Clear();
    m_damagedTracks.clear();
    m_damagedQuarterTracks.clear();
    m_saveCount       = 0;
    m_isSourceCurrent = true;
    ClearTracks();
    RenewIdentity();

    if (m_isTwoImg)
    {
        hr = TwoImgContainer::Extract525 (raw, header, payload, fmt, error);
        CHR (hr);

        disk                  = &payload;
        m_format              = fmt;
        m_imageWriteProtected = (header.flags & TwoImgHeader::kFlagLocked) != 0;

        if ((header.flags & TwoImgHeader::kFlagVolumeValid) != 0)
        {
            volume = static_cast<Byte> (header.flags & kLowByte);
        }
    }

    switch (fmt)
    {
        case DiskFormat::Dsk:
        case DiskFormat::Do:
        case DiskFormat::Po:
            hr = Nibblizer::Nibblize (*disk, fmt, *this, volume);
            break;

        case DiskFormat::Woz:
            hr = WozLoader::Load (*disk, *this);
            break;

        case DiskFormat::Nib:
            hr = NibbleImageCodec::Load (*disk, *this);
            break;

        case DiskFormat::App:
            hr = TrackstarImageCodec::Load (*disk, *this);
            break;

        case DiskFormat::D13:
            hr = ThirteenSectorCodec::Nibblize (*disk, ThirteenSectorCodec::GetImageVolume (*disk), *this);
            break;

        default:
            hr = E_INVALIDARG;
            break;
    }

    CHR (hr);

    m_loaded = true;

Error:
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Load
//
//  Reads a disk image from the host filesystem. The .dsk path remains the
//  primary route used by the controller; full extension routing lives in
//  DiskImageStore::Mount.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImage::Load (const string & filePath)
{
    HRESULT       hr        = S_OK;
    streamsize    bytesRead = 0;
    bool          fileOk    = false;
    vector<Byte>  raw;



    {
        ifstream file (fs::path (LongPath::ToWin32 (filePath)), ios::binary);
        fileOk = file.good();
        CBR (fileOk);

        raw.resize (kDos33ImageSize);
        file.read (reinterpret_cast<char *> (raw.data()), kDos33ImageSize);
        bytesRead = file.gcount();
        CBR (bytesRead == kDos33ImageSize);
    }

    ClearTracks();

    hr = LoadDsk (raw);
    CHR (hr);

    m_filePath       = filePath;
    m_loaded         = true;
    m_dirty          = false;
    m_format         = DiskFormat::Dsk;
    m_rawSourceBytes = move (raw);
    m_isTwoImg       = false;
    m_insertedBytes.reset();
    m_wozMetadata.Clear();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadDsk
//
//  Calls Nibblizer::NibblizeDsk.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImage::LoadDsk (const vector<Byte> & raw)
{
    return Nibblizer::NibblizeDsk (raw, *this);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Eject
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::Eject()
{
    HRESULT   hr = S_OK;



    CommitPendingWrite();

    if (m_dirty && !IsWriteProtected())
    {
        hr = Flush();
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    m_filePath.clear();
    m_rawSourceBytes.clear();
    m_insertedBytes.reset();
    m_wozMetadata.Clear();
    ClearTracks();
    RenewIdentity();
    m_saveCount           = 0;
    m_isSourceCurrent     = true;
    m_isTwoImg            = false;
    m_loaded              = false;
    m_dirty               = false;
    m_imageWriteProtected = false;
    m_userWriteProtected  = false;
    m_fileReadOnly        = false;
    m_fileNoPermission    = false;
    m_sourceCrcMismatch   = false;
    m_damagedTracks.clear();
    m_damagedQuarterTracks.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Flush
//
//  Serializes dirty track state back to the original file using the
//  appropriate inverse path. A synthesized image with no backing file has
//  nothing to write and simply stops being dirty.
//
//  Two behaviors here used to lose data. The write opened the target
//  directly, which truncates it before the first byte lands, and never
//  checked the stream afterwards -- so a full volume replaced a working
//  image with a truncated one and reported success. And a failed Serialize
//  fell back to writing the file's PRE-SESSION bytes over the user's disk,
//  returning S_OK: every guest write of that session silently reverted.
//
//  Both are gone. The bytes go through WriteFileAtomically, and a failed
//  serialize fails loudly and leaves the image dirty so a later flush
//  retries. A WOZ whose Serialize fails now refuses to save and says so,
//  where it used to quietly revert the file -- which is the point: writing
//  stale bytes and calling it success is never the right answer.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImage::Flush()
{
    HRESULT       hr       = S_OK;
    bool          hasPath  = false;
    vector<Byte>  bytes;



    CommitPendingWrite();

    BAIL_OUT_IF (!m_dirty, S_OK);

    hasPath = !m_filePath.empty();

    if (hasPath)
    {
        hr = Serialize (bytes);
        CHR (hr);

        hr = DiskFileCommit::WriteFileAtomically (m_filePath, bytes);
        CHR (hr);

        MarkSaved (bytes);
    }
    else
    {
        ClearDirty();
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TouchTrack
//
//  Gives a track a generation no earlier state of this medium had, so a
//  snapshot taken before the change no longer matches it. The counter only
//  ever rises, which keeps that true after a snapshot is restored and the
//  machine runs a different way from there.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::TouchTrack (int track)
{
    if (track >= 0 && track < static_cast<int> (m_trackGeneration.size()))
    {
        m_trackGeneration[track] = ++m_lastGeneration;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RenewIdentity
//
//  A new medium (or none): no snapshot of the old one may share its buffers.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::RenewIdentity()
{
    m_imageId        = ++s_nextImageId;
    m_lastGeneration = 0;

    m_trackGeneration.assign (m_trackBits.size(), 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetImageId
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::SetImageId (uint64_t id)
{
    uint64_t  handedOut = s_nextImageId.load();



    m_imageId = id;

    while (handedOut < id && !s_nextImageId.compare_exchange_weak (handedOut, id))
    {
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTrackGeneration
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DiskImage::GetTrackGeneration (int track) const
{
    bool  inRange = (track >= 0 && track < static_cast<int> (m_trackGeneration.size()));



    return inRange ? m_trackGeneration[track] : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
//  Every track in full: its bits, then whether it is a flux track and, if it
//  is, its flux bytes. A sharing writer gets each track as buffers kept until
//  the track's next write, so saves in between share them rather than copy
//  them, and the blob is the same either way. Then the quarter-track map
//  and the write centers, which a write between whole tracks changes, and
//  the slots written since the load, which change what an erased one reads.
//
//  The dirty flags are not here. They say what the host file lacks, which a
//  flush changes without the machine changing, so a snapshot that held them
//  would differ between a run that flushed and its replay that did not.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImage::SaveState (StateWriter & writer) const
{
    constexpr size_t  kHeaderBytes = sizeof (uint64_t) + sizeof (uint32_t);
    Byte              header[kHeaderBytes];
    size_t            track        = 0;
    size_t            qt           = 0;
    bool              isFlux       = false;



    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteBool   (m_loaded);
    writer.WriteUInt32 (static_cast<uint32_t> (m_trackBits.size()));

    for (track = 0; track < m_trackBits.size(); track++)
    {
        const vector<Byte>  & flux = m_fluxTracks[track].GetBytes();



        // The bit count and the byte count, as WriteUInt64 and WriteUInt32
        // would put them, in one write: a ring checkpoint saves every track,
        // so this runs dozens of times a frame.
        MakeTrackHeader (m_trackBitCounts[track], static_cast<uint32_t> (m_trackBits[track].size()), header);

        writer.WriteBytes (header, kHeaderBytes);

        if (writer.IsSharing())
        {
            writer.WriteShared (GetSharedTrack (track).bits, m_trackBits[track].data());
        }
        else
        {
            writer.WriteBytes (m_trackBits[track].data(), m_trackBits[track].size());
        }

        isFlux = (m_slotKind[track] == TrackKind::Flux);

        writer.WriteBool (isFlux);

        if (!isFlux)
        {
            continue;
        }

        writer.WriteUInt32 (static_cast<uint32_t> (flux.size()));

        if (writer.IsSharing())
        {
            writer.WriteShared (GetSharedTrack (track).flux, flux.data());
        }
        else
        {
            writer.WriteBytes (flux.data(), flux.size());
        }

        writer.WriteUInt64 (m_fluxTracks[track].GetIndexTick());
    }

    writer.WriteBool (m_imageWriteProtected);
    writer.WriteBool (m_userWriteProtected);

    writer.WriteUInt32 (static_cast<uint32_t> (m_quarterTrackMap.size()));

    for (qt = 0; qt < m_quarterTrackMap.size(); qt++)
    {
        writer.WriteUInt32 (static_cast<uint32_t> (m_quarterTrackMap[qt]));
        writer.WriteBool   (m_isWriteCenter[qt]);
    }

    writer.WriteBool (m_fileReadOnly);
    writer.WriteBool (m_fileNoPermission);

    for (track = 0; track < m_isWrittenByDrive.size(); track++)
    {
        writer.WriteBool (m_isWrittenByDrive[track]);
    }

    return writer.EndSection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeTrackHeader
//
//  One track's header in SaveState's stream form: the bit count as eight
//  bytes and the byte count as four, little-endian.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::MakeTrackHeader (
    uint64_t    bitCount,
    uint32_t    byteCount,
    Byte      * outHeader)
{
    size_t  i = 0;



    for (i = 0; i < sizeof (bitCount); i++)
    {
        outHeader[i] = static_cast<Byte> (bitCount >> (i * CHAR_BIT));
    }

    for (i = 0; i < sizeof (byteCount); i++)
    {
        outHeader[sizeof (bitCount) + i] = static_cast<Byte> (byteCount >> (i * CHAR_BIT));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSharedTrack
//
//  The track's bits and flux bytes as immutable buffers: the ones made last
//  time while the medium and the track's generation are unchanged, since a
//  generation is renewed on every write, or fresh copies.
//
////////////////////////////////////////////////////////////////////////////////

const DiskImage::SharedTrack & DiskImage::GetSharedTrack (size_t track) const
{
    SharedTrack  * shared = nullptr;



    if (m_sharedImageId != m_imageId || m_sharedTracks.size() != m_trackBits.size())
    {
        m_sharedTracks.assign (m_trackBits.size(), SharedTrack());
        m_sharedImageId = m_imageId;
    }

    shared = &m_sharedTracks[track];

    if (shared->bits == nullptr || shared->generation != m_trackGeneration[track])
    {
        shared->bits       = make_shared<const vector<Byte>> (m_trackBits[track]);
        shared->flux       = make_shared<const vector<Byte>> (m_fluxTracks[track].GetBytes());
        shared->generation = m_trackGeneration[track];
    }

    return *shared;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
//  The medium must already be mounted: a saved state whose loaded flag
//  differs from this image's is from another disk. A version 3 state has
//  no quarter-track map, so its track count must match. From version 4 the
//  slots and the map are as saved, which can add or remove the slots that
//  writes between whole tracks made. From version 5 the host file's
//  protection is as saved too; after an older state's load it is the file's
//  present protection. A state before version 6 loads with no slot written
//  since the load. Each track's byte size is capped before
//  it is allocated, its bit count must fit in its bytes, and a flux track's
//  bytes must be a whole stream, so a corrupt blob cannot size a buffer or
//  send a reader past one. The tracks are read into a staging copy and
//  committed only after the section closes cleanly.
//
//  A track whose bits or flux the load changes is marked dirty, and the dirty
//  flags of the rest are kept: the host file holds what the disk held before
//  the load, so a track that now differs from it is one the next flush must
//  write. That is what makes a flush after a step back write the disk at that
//  position.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImage::LoadState (StateReader & reader)
{
    HRESULT               hr                  = S_OK;
    uint16_t              version             = 0;
    bool                  loaded              = false;
    uint32_t              trackCount          = 0;
    uint32_t              track               = 0;
    bool                  imageWriteProtected = false;
    bool                  userWriteProtected  = false;
    bool                  fileReadOnly        = m_fileReadOnly;
    bool                  fileNoPermission    = m_fileNoPermission;
    vector<vector<Byte>>  trackBits;
    vector<size_t>        trackBitCounts;
    vector<TrackKind>     slotKinds;
    vector<FluxTrack>     fluxTracks;
    uint32_t              diskTracks          = static_cast<uint32_t> (m_trackBits.size());
    uint32_t              mapCount            = 0;
    uint32_t              diskMapCount        = static_cast<uint32_t> (m_quarterTrackMap.size());
    uint32_t              mapSlot             = 0;
    uint32_t              qt                  = 0;
    bool                  isCenter            = false;
    bool                  hasMap              = false;
    vector<int>           quarterTrackMap;
    vector<bool>          isWriteCenter;
    vector<bool>          isWrittenByDrive;
    bool                  isWritten           = false;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    // Version 1 had the dirty flags and version 2 had no flux tracks; neither
    // was released, so neither loads.
    CBREx (version >= kOldestStateVersion, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    reader.ReadBool   (loaded);
    reader.ReadUInt32 (trackCount);

    hasMap = (version >= 4);

    CBREx (loaded == m_loaded, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (trackCount == diskTracks || (hasMap && trackCount <= static_cast<uint32_t> (kQuarterTrackCount)), HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    trackBits.resize      (trackCount);
    trackBitCounts.resize (trackCount, 0);
    slotKinds.resize      (trackCount, TrackKind::Bits);
    fluxTracks.resize     (trackCount);

    for (track = 0; track < trackCount; track++)
    {
        hr = ReadStateTrack (reader, version, trackBits[track], trackBitCounts[track], slotKinds[track], fluxTracks[track]);
        CHR (hr);
    }

    reader.ReadBool (imageWriteProtected);
    reader.ReadBool (userWriteProtected);

    if (hasMap)
    {
        reader.ReadUInt32 (mapCount);
        CBREx (mapCount == diskMapCount, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        quarterTrackMap.resize (mapCount, -1);
        isWriteCenter.resize   (mapCount, false);

        for (qt = 0; qt < mapCount; qt++)
        {
            reader.ReadUInt32 (mapSlot);
            reader.ReadBool   (isCenter);

            // An empty quarter track is -1, saved as its unsigned bits.
            quarterTrackMap[qt] = static_cast<int> (mapSlot);
            isWriteCenter[qt]   = isCenter;

            CBREx (quarterTrackMap[qt] >= -1 && quarterTrackMap[qt] < kQuarterTrackCount, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
        }
    }

    if (version >= 5)
    {
        reader.ReadBool (fileReadOnly);
        reader.ReadBool (fileNoPermission);
    }

    isWrittenByDrive.resize (trackCount, false);

    if (version >= 6)
    {
        for (track = 0; track < trackCount; track++)
        {
            reader.ReadBool (isWritten);
            isWrittenByDrive[track] = isWritten;
        }
    }

    hr = reader.EndSection();
    CHR (hr);

    if (hasMap)
    {
        // A state from before a write added a slot drops the slot, so the
        // disk no longer matches a file that has it.
        if (trackCount != diskTracks || quarterTrackMap != m_quarterTrackMap)
        {
            m_dirty = true;
        }

        SetTrackSlotCount (static_cast<int> (trackCount));

        m_quarterTrackMap.swap (quarterTrackMap);
        m_isWriteCenter.swap   (isWriteCenter);
    }

    for (track = 0; track < trackCount; track++)
    {
        CommitStateTrack (static_cast<int> (track), trackBits[track], trackBitCounts[track], slotKinds[track], fluxTracks[track]);
    }

    m_trackBits.swap        (trackBits);
    m_trackBitCounts.swap   (trackBitCounts);
    m_isWrittenByDrive.swap (isWrittenByDrive);

    m_imageWriteProtected = imageWriteProtected;
    m_userWriteProtected  = userWriteProtected;
    m_fileReadOnly        = fileReadOnly;
    m_fileNoPermission    = fileNoPermission;

    for (track = 0; track < trackCount; track++)
    {
        TouchTrack (static_cast<int> (track));
    }

    m_layoutGeneration++;
Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadStateTrack
//
//  One track of a saved state, as SaveState wrote it, checked as LoadState
//  describes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImage::ReadStateTrack (
    StateReader   & reader,
    uint16_t        version,
    vector<Byte>  & outBits,
    size_t        & outBitCount,
    TrackKind     & outKind,
    FluxTrack     & outFlux)
{
    HRESULT       hr         = S_OK;
    uint32_t      byteCount  = 0;
    uint64_t      bitCount   = 0;
    uint64_t      maxBits    = 0;
    uint64_t      indexTick  = 0;
    bool          isFlux     = false;
    bool          isWhole    = false;
    bool          isInTrack  = false;
    vector<Byte>  fluxBytes;



    reader.ReadUInt64 (bitCount);
    reader.ReadUInt32 (byteCount);

    maxBits = static_cast<uint64_t> (byteCount) * CHAR_BIT;

    CBREx (byteCount <= kMaxStateTrackSize, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (bitCount  <= maxBits,            HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outBits.resize (byteCount);
    reader.ReadBytes (outBits.data(), byteCount);

    outBitCount = static_cast<size_t> (bitCount);

    reader.ReadBool (isFlux);

    outKind = isFlux ? TrackKind::Flux : TrackKind::Bits;

    BAIL_OUT_IF (!isFlux, S_OK);

    reader.ReadUInt32 (byteCount);
    CBREx (byteCount <= kMaxStateTrackSize, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    fluxBytes.resize (byteCount);
    reader.ReadBytes (fluxBytes.data(), byteCount);

    isWhole = FluxTrack::IsValidStream (fluxBytes);
    CBREx (isWhole, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    // Versions before 7 load as a track whose bytes start at the index.
    if (version >= kIndexStateVersion)
    {
        reader.ReadUInt64 (indexTick);
    }

    outFlux.Assign (fluxBytes);

    isInTrack = outFlux.TrySetIndexTick (indexTick);
    CBREx (isInTrack, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommitStateTrack
//
//  Marks a track dirty when the loaded bits, kind or flux differ from what it
//  holds, and puts the loaded kind and flux in. The bits themselves are
//  swapped in by the caller, all tracks at once.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImage::CommitStateTrack (
    int                   track,
    const vector<Byte>  & bits,
    size_t                bitCount,
    TrackKind             kind,
    const FluxTrack     & flux)
{
    bool  isFlux        = (kind == TrackKind::Flux);
    bool  isFluxChanged = (kind != m_slotKind[track]) || (isFlux && flux.GetBytes() != m_fluxTracks[track].GetBytes());
    bool  isChanged     = isFluxChanged || bitCount != m_trackBitCounts[track] || bits != m_trackBits[track];



    if (isChanged)
    {
        m_trackDirty[track] = true;
        m_dirty             = true;
    }

    //  The index tick can be the only difference. It is not in the file, so the
    //  track isn't marked dirty for it.
    m_slotKind[track]   = kind;
    m_fluxTracks[track] = flux;
}

