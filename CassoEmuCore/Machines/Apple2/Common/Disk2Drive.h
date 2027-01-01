#pragma once

#include "Pch.h"

#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/Disk2NibbleEngine.h"
#include "Machines/Apple2/Common/DiskAccessLog.h"
#include "Machines/Apple2/Common/DriveFaultModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2HeadMove
//
//  Where a drive's head was and is after the phases moved it, and whether it
//  hit a travel stop.
//
////////////////////////////////////////////////////////////////////////////////

struct Disk2HeadMove
{
    int   from     = 0;
    int   to       = 0;
    bool  isBumped = false;

    bool  IsMoved() const { return from != to || isBumped; }
};





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2Drive
//
//  One Disk II drive: its head, the engine that streams its disk's bits, the
//  disk in it, and what the guest did with it since that disk went in. The
//  drive has an empty disk, which is the one in it when no other is
//  attached.
//
////////////////////////////////////////////////////////////////////////////////

class Disk2Drive
{
public:
    static constexpr int  kPerController   = 2;     // drives on one controller
    static constexpr int  kPhaseCount      = 4;

    //  The outer stop: the last half-track detent of the quarter-track map,
    //  quarter track 158, on track 39. Every stepper move is a half track,
    //  so at an odd stop the head would rest between detents.
    static constexpr int  kMaxQuarterTrack = DiskImage::kQuarterTrackCount - 2;

    // A phase's magnets are a half track (two quarter tracks) from the next
    // phase's.
    static constexpr int  kQuarterTracksPerHalfTrack = 2;

    // How far, in quarter tracks, the energized phases move a head at
    // quarterTrack.
    static int  GetPull (uint8_t phases, int quarterTrack);

    Disk2Drive();

    Disk2Drive (const Disk2Drive &)             = delete;
    Disk2Drive & operator= (const Disk2Drive &) = delete;

    Disk2HeadMove  MoveHead        (uint8_t phases);

    // Puts the head and its fault state back where they were, as a move.
    Disk2HeadMove  ReturnHead      (int quarterTrack, const FaultHeadState & head);

    void           SetQuarterTrack (int quarterTrack);
    int            GetQuarterTrack () const { return m_quarterTrack; }

    HRESULT            Mount            (const string & path);
    void               Eject            ();
    void               SetExternalDisk  (DiskImage * external);
    bool               HasExternalDisk  () const { return m_active != &m_disk; }
    DiskImage        * GetDisk          ()       { return m_active; }
    const DiskImage  * GetDisk          () const { return m_active; }
    bool               HasDisk          () const { return m_active->IsLoaded(); }
    bool               IsWriteProtected () const { return m_active->IsWriteProtected(); }

    //  The write protect sensor, which a disk going in or out also covers.
    bool               IsSensorOn       () const { return m_engine.IsSensorCovered() || IsWriteProtected(); }

    void  NoteRead       (Byte nibble);
    void  LoadWriteLatch (Byte nibble, bool isMotorOn);
    void  EndRead        () { m_access.EndRead(); }
    void  Reset          ();

    // A detached drive's port reads as one with no drive on it.
    void  SetAttached  (bool isAttached) { m_isDetached = !isAttached; }
    bool  IsDetached   () const          { return m_isDetached; }

    // A test's drive faults, and the head and the read lag with them applied.
    void                     SetFaults           (const DriveFaultModel & faults);
    const DriveFaultModel  & GetFaults           () const { return m_faults; }
    const FaultHeadState   & GetHeadState        () const { return m_headState; }
    int                      GetHeadQuarterTrack () const;
    void                     UpdateEngineTrack   ();
    void                     SetReadLag          (int cells);

    //  What the guest did since the disk went in, for the disk inspector:
    //  arrivals of the head at each quarter track, where it read and wrote,
    //  and whether its last write was dropped because the disk cannot be
    //  written.
    uint32_t               GetVisitCount  (int quarterTrack) const;
    const DiskAccessLog  & GetAccessLog   () const { return m_access; }
    bool                   IsWriteBlocked () const { return m_isWriteBlocked; }

    Disk2NibbleEngine        & GetEngine()       { return m_engine; }
    const Disk2NibbleEngine  & GetEngine() const { return m_engine; }

private:
    void           CountLatchLoad ();
    void           ApplyReadLag   ();
    Disk2HeadMove  FinishMove     (Disk2HeadMove move);

    int                                             m_quarterTrack   = 0;
    DiskImage                                       m_disk;
    DiskImage                                     * m_active         = nullptr;
    Disk2NibbleEngine                               m_engine;
    std::array<uint32_t, kMaxQuarterTrack + 1>      m_visits         = {};
    DiskAccessLog                                   m_access;
    bool                                            m_isWriteBlocked = false;
    bool                                            m_isDetached     = false;
    int                                             m_readLagCells   = 0;      // with no speed fault
    DriveFaultModel                                 m_faults;
    FaultHeadState                                  m_headState;               // the step history the head faults depend on
};





//  A controller's drives, by index.
using Disk2Drives = std::array<Disk2Drive, Disk2Drive::kPerController>;
