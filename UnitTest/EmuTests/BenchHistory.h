#pragma once

#include "Pch.h"

class DiskImageStore;





////////////////////////////////////////////////////////////////////////////////
//
//  BenchHistory
//
//  Moves one bay's disk through the machine's history, with the store calls
//  that ReverseSeeker, ReverseController and MachineStateStream make. There is
//  no emulated machine, and one point of history to go back to.
//
////////////////////////////////////////////////////////////////////////////////

class BenchHistory
{
public:
    BenchHistory (DiskImageStore & store, int slot, int drive);

    //  Starts recording, on the first call, and saves the disk as it is now.
    void      SetPoint        ();

    //  The machine goes to the saved point, and back to live.
    void      GoBack          ();
    void      GoLive          ();

    //  The machine is at live again, with the disk of the earlier point, as
    //  after a keyframe that wasn't stored.
    void      GoLiveOlder     ();

    //  The machine is live where it is, with the history after that dropped: the
    //  user agreed to it, or a disk went in or out.
    void      GoOn            ();

    //  A replay to live failed, so history ends where the machine is.
    void      Cut             ();

    //  Recording stops, as when Casso closes with the machine behind live.
    void      Stop            ();

    //  The live end can't be stored, so the machine stays live.
    void      FailToLeave     ();

    //  The machine is live at the end of the history that the last GoOn or
    //  SwitchBranch left.
    void      SwitchBranch    ();

    //  Drops the disks that history no longer needs.
    void      Prune           ();

    bool      IsBehind        () const { return m_isBehind; }

private:
    struct Point
    {
        uint64_t      position = 0;
        uint64_t      mediaId  = 0;
        std::string   path;
        vector<Byte>  state;
    };

    Point     Capture         () const;
    void      Load            (const Point & point);
    void      BecomeLive      ();

    DiskImageStore  & m_store;
    int               m_slot        = 0;
    int               m_drive       = 0;
    uint64_t          m_position    = 0;
    bool              m_isBehind    = false;
    bool              m_isRecording = false;
    Point             m_past;
    Point             m_live;
    Point             m_other;
};
