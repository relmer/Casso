#include "Pch.h"

#include "DiskTrackSnapshot.h"
#include "DiskImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Capture
//
//  A track is shared with `previous` only when both come from the same
//  medium and the track's generation has not moved, which DiskImage
//  guarantees means the bits and length are identical. Everything else is
//  copied.
//
////////////////////////////////////////////////////////////////////////////////

void DiskTrackSnapshot::Capture (const DiskImage & disk, const DiskTrackSnapshot * previous)
{
    size_t  trackCount = disk.m_trackBits.size();
    size_t  track      = 0;
    bool    sameMedium = (previous != nullptr && previous->m_imageId == disk.m_imageId);
    bool    canShare   = false;



    m_imageId             = disk.m_imageId;
    m_loaded              = disk.m_loaded;
    m_dirty               = disk.m_dirty;
    m_imageWriteProtected = disk.m_imageWriteProtected;
    m_userWriteProtected  = disk.m_userWriteProtected;
    m_quarterTrackMap     = disk.m_quarterTrackMap;
    m_isWriteCenter       = disk.m_isWriteCenter;
    m_fileReadOnly        = disk.m_fileReadOnly;
    m_fileNoPermission    = disk.m_fileNoPermission;

    m_tracks.assign (trackCount, Track());

    for (track = 0; track < trackCount; track++)
    {
        canShare = sameMedium
                   && track < previous->m_tracks.size()
                   && previous->m_tracks[track].generation == disk.m_trackGeneration[track];

        m_tracks[track].bitCount   = disk.m_trackBitCounts[track];
        m_tracks[track].generation = disk.m_trackGeneration[track];
        m_tracks[track].dirty      = disk.m_trackDirty[track];
        m_tracks[track].kind       = disk.m_slotKind[track];
        m_tracks[track].bits       = canShare
                                     ? previous->m_tracks[track].bits
                                     : make_shared<const vector<Byte>> (disk.m_trackBits[track]);

        if (disk.m_slotKind[track] == TrackKind::Flux)
        {
            m_tracks[track].flux = canShare
                                   ? previous->m_tracks[track].flux
                                   : make_shared<const FluxTrack> (disk.m_fluxTracks[track]);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Restore
//
//  Fails with ERROR_INVALID_DATA, changing nothing, when the disk now in the
//  drive is a different kind of medium (another loaded state, or another
//  medium with a different track count). On the same medium a guest write
//  can add a slot, so the slot count and the quarter-track map are put back
//  too. A track whose generation matches is already identical and is
//  skipped. On the same medium a restored track takes back its saved
//  generation, so the next Capture can share it again; on another medium it
//  takes a fresh one.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskTrackSnapshot::Restore (DiskImage & disk) const
{
    HRESULT  hr         = S_OK;
    size_t   trackCount = m_tracks.size();
    size_t   diskTracks = disk.m_trackBits.size();
    size_t   track      = 0;
    bool     sameMedium = (m_imageId == disk.m_imageId);
    bool     sameMap    = (m_quarterTrackMap.size() == disk.m_quarterTrackMap.size());



    CBREx (m_loaded == disk.m_loaded,              HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (sameMedium || trackCount == diskTracks, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (sameMap,                                HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (trackCount != diskTracks)
    {
        disk.SetTrackSlotCount (static_cast<int> (trackCount));
    }

    for (track = 0; track < trackCount; track++)
    {
        disk.m_trackDirty[track] = m_tracks[track].dirty;

        if (sameMedium && disk.m_trackGeneration[track] == m_tracks[track].generation)
        {
            continue;
        }

        disk.m_trackBits[track]       = *m_tracks[track].bits;
        disk.m_trackBitCounts[track]  = m_tracks[track].bitCount;
        disk.m_slotKind[track]        = m_tracks[track].kind;
        disk.m_fluxTracks[track]      = (m_tracks[track].flux != nullptr) ? *m_tracks[track].flux : FluxTrack();
        disk.m_trackGeneration[track] = sameMedium ? m_tracks[track].generation : ++disk.m_lastGeneration;
    }

    disk.m_quarterTrackMap = m_quarterTrackMap;
    disk.m_isWriteCenter   = m_isWriteCenter;

    //  A restore can take a track back to no data or put data in one, which
    //  changes what its quarter tracks resolve to, so a drive that cached the
    //  slot looks it up again.
    disk.m_layoutGeneration++;

    disk.m_dirty               = m_dirty;
    disk.m_imageWriteProtected = m_imageWriteProtected;
    disk.m_userWriteProtected  = m_userWriteProtected;
    disk.m_fileReadOnly        = m_fileReadOnly;
    disk.m_fileNoPermission    = m_fileNoPermission;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsTrackSharedWith
//
////////////////////////////////////////////////////////////////////////////////

bool DiskTrackSnapshot::IsTrackSharedWith (int track, const DiskTrackSnapshot & other) const
{
    bool  inRange = track >= 0
                    && track < static_cast<int> (m_tracks.size())
                    && track < static_cast<int> (other.m_tracks.size());



    return inRange && m_tracks[track].bits == other.m_tracks[track].bits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTrackSnapshot::HasSameTracks
//
////////////////////////////////////////////////////////////////////////////////

bool DiskTrackSnapshot::HasSameTracks (const DiskTrackSnapshot & other) const
{
    bool    isSame = m_tracks.size() == other.m_tracks.size() && m_quarterTrackMap == other.m_quarterTrackMap;
    size_t  track  = 0;



    for (track = 0; track < m_tracks.size() && isSame; track++)
    {
        const Track  & left  = m_tracks[track];
        const Track  & right = other.m_tracks[track];



        isSame = left.kind == right.kind
              && left.bitCount == right.bitCount
              && *left.bits == *right.bits
              && (left.flux == nullptr) == (right.flux == nullptr)
              && (left.flux == nullptr || left.flux->GetBytes() == right.flux->GetBytes());
    }

    return isSame;
}
