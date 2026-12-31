#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/Disk2Drive.h"

class Disk2Clock;
class Disk2Recorder;
class Disk2Signals;





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2Lines
//
//  The lines between a Disk II controller and its drives that both front
//  ends set: the phase magnets, the motor, the drive select, and Q6 and Q7.
//  The //c's IWM has a separate copy of the select, Q6 and Q7 and sets these
//  after each access, so diagnostics and the saved state read one place in
//  either mode.
//
//  A DRIVE'S STEPPER WORKS ONLY WHILE THE DRIVE IS ENABLED: ENABLE' low,
//  which is the motor running, its spin-down included (Sather, Understanding
//  the Apple IIe, chapter 9, "The Drive ENABLE' Input"). The phases are
//  latched either way, so the ones on when the drive is next enabled pull
//  its head then (GH #176).
//
//  THE ARM TAKES MILLISECONDS TO MOVE. When the last phase goes off within
//  kArmReleaseCycles of the one before it, the arm had no time to follow the
//  phase left on between the two, so the head is back where it was.
//
////////////////////////////////////////////////////////////////////////////////

class Disk2Lines
{
public:
    // The longest time between two phases going off together, in CPU cycles.
    static constexpr uint64_t  kArmReleaseCycles = 100;

    // The head before the last phase that went off and moved it: the drive, or
    // -1 for none, the quarter track, the CPU's cycle then, and the head's
    // faults.
    struct ArmRelease
    {
        int             drive        = -1;
        int             quarterTrack = 0;
        uint64_t        cycle        = 0;
        FaultHeadState  head;
    };

    Disk2Lines (Disk2Drives & drives, Disk2Recorder & recorder, Disk2Signals & signals, const Disk2Clock & clock);

    Disk2Lines (const Disk2Lines &)             = delete;
    Disk2Lines & operator= (const Disk2Lines &) = delete;

    void  SetPhase    (int phase, bool isOn);
    void  SetPhases   (uint8_t phases);
    void  PullHead    ();
    void  SelectDrive (int drive)  { m_activeDrive = drive; }
    void  SetMotorOn  (bool isOn)  { m_motorOn = isOn; }
    void  SetQ6       (bool isOn)  { m_q6 = isOn; }
    void  SetQ7       (bool isOn)  { m_q7 = isOn; }
    void  Reset       ();

    uint8_t        GetPhases       () const { return m_phases; }
    int            GetPhase        () const { return m_phase; }
    bool           IsMotorOn       () const { return m_motorOn; }
    int            GetActiveDrive  () const { return m_activeDrive; }
    bool           IsQ6            () const { return m_q6; }
    bool           IsQ7            () const { return m_q7; }
    int            GetQuarterTrack () const { return m_drives[(size_t) m_activeDrive].GetQuarterTrack(); }
    int            GetCurrentTrack () const { return GetQuarterTrack() / kQuarterTracksPerTrack; }

    Disk2Drive        & GetActive()       { return m_drives[(size_t) m_activeDrive]; }
    const Disk2Drive  & GetActive() const { return m_drives[(size_t) m_activeDrive]; }

    //  The fields as a saved state has them, already checked.
    void  Restore (uint8_t phases, int phase, bool isMotorOn, int activeDrive, bool q6, bool q7);

    const ArmRelease  & GetRelease () const                       { return m_release; }
    void                SetRelease (const ArmRelease & release)   { m_release = release; }

private:
    static constexpr int  kQuarterTracksPerTrack = 4;

    bool  IsArmReleased  () const;
    void  ReleaseArm     ();
    void  FollowPhaseOff ();
    void  ReportMove     (const Disk2HeadMove & move);

    Disk2Drives       & m_drives;
    Disk2Recorder     & m_recorder;
    Disk2Signals      & m_signals;
    const Disk2Clock  & m_clock;

    uint8_t             m_phases      = 0;
    int                 m_phase       = 0;
    bool                m_motorOn     = false;
    int                 m_activeDrive = 0;
    bool                m_q6          = false;
    bool                m_q7          = false;
    ArmRelease          m_release;
};
