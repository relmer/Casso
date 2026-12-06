#pragma once

#include "Pch.h"

#include "Devices/Disk/Store/DiskBay.h"
#include "Devices/Disk/Store/DiskStoreInterfaces.h"

class BayWatchRegistry;
class DiskBayTable;





////////////////////////////////////////////////////////////////////////////////
//
//  RetainedMedia
//
//  The disks kept in memory after they leave their bays, so a snapshot
//  taken while one was in a drive can put it back.
//
////////////////////////////////////////////////////////////////////////////////

class RetainedMedia
{
public:
    using Entry = DiskBay;

    RetainedMedia (DiskBayTable & bays, BayWatchRegistry & watches, IBayChangeEvents & events) :
        m_bays    (bays),
        m_watches (watches),
        m_events  (events)
    {
    }

    //  With retention on, a disk that leaves a bay is kept in memory, with
    //  any unsaved writes, so a snapshot taken while it was in the drive can
    //  put it back. Turning retention off releases every kept disk.
    void           SetMediaRetention  (bool isOn);
    bool           IsRetaining        () const { return m_isRetaining; }
    size_t         GetRetainedCount   () const { return m_retained.size(); }

    //  The machine's instruction count, which stamps when a disk left its bay.
    void           SetPositionSource  (const uint64_t * source) { m_positionSource = source; }
    uint64_t       GetPosition        () const { return (m_positionSource != nullptr) ? *m_positionSource : 0; }

    //  Whether SeatMedia could put mediaId in the bay, and putting it there:
    //  the bay's current disk is kept (or dropped, without retention) and the
    //  kept disk with that identity takes its place. Zero empties the bay.
    //  Nothing is flushed and nothing is reported as a bay change.
    bool           CanSeatMedia       (int slot, int drive, uint64_t mediaId) const;
    HRESULT        SeatMedia          (int slot, int drive, uint64_t mediaId, bool & outChanged);

    //  Emits the bay change that took a bay from previousMediaId to the disk
    //  it has now, after SeatMedia, which emits none. A bay with the same
    //  disk emits nothing.
    void           ReportSeatedMedia  (int slot, int drive, uint64_t previousMediaId);

    //  Drops kept disks that left their bay before oldestPosition, which no
    //  snapshot in history can contain.
    void           PruneRetainedMedia (uint64_t oldestPosition);

    //  Moves a bay's disk into the kept list (or drops it without retention)
    //  and leaves the bay empty. No flush, no bay change.
    void           RetireBay          (Entry & entry);

private:
    DiskBayTable        & m_bays;
    BayWatchRegistry    & m_watches;
    IBayChangeEvents    & m_events;

    std::vector<Entry>    m_retained;
    const uint64_t      * m_positionSource = nullptr;
    bool                  m_isRetaining    = false;
};