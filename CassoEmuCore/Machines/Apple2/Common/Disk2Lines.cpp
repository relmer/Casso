#include "Pch.h"

#include "Machines/Apple2/Common/Disk2Lines.h"
#include "Machines/Apple2/Common/Disk2Clock.h"
#include "Machines/Apple2/Common/Disk2Recorder.h"
#include "Machines/Apple2/Common/Disk2Signals.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2Lines::Disk2Lines
//
////////////////////////////////////////////////////////////////////////////////

Disk2Lines::Disk2Lines (Disk2Drives & drives, Disk2Recorder & recorder, Disk2Signals & signals, const Disk2Clock & clock) :
    m_drives   (drives),
    m_recorder (recorder),
    m_signals  (signals),
    m_clock    (clock)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2Lines::SetPhase
//
//  Latches one phase magnet and, while the motor runs, moves the selected
//  drive's head to where the phases now pull it.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Lines::SetPhase (int phase, bool isOn)
{
    if (isOn)
    {
        m_phases = static_cast<uint8_t> (m_phases | (1 << phase));
        m_phase  = phase;

        m_release.drive = -1;
    }
    else
    {
        m_phases = static_cast<uint8_t> (m_phases & ~(1 << phase));
    }

    if (!m_motorOn)
    {
        return;
    }

    if (isOn)
    {
        PullHead();
    }
    else if (IsArmReleased())
    {
        ReleaseArm();
    }
    else
    {
        FollowPhaseOff();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2Lines::SetPhases
//
//  The //c's IWM sets all four magnets of a drive at once: each one that
//  changed is set in turn, lowest first.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Lines::SetPhases (uint8_t phases)
{
    uint8_t  changed = static_cast<uint8_t> (phases ^ m_phases);
    int      phase   = 0;



    for (phase = 0; phase < Disk2Drive::kPhaseCount; phase++)
    {
        if ((changed & (1 << phase)) != 0)
        {
            SetPhase (phase, (phases & (1 << phase)) != 0);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2Lines::PullHead
//
//  Moves the selected drive's head to where the energized phases pull it;
//  the other drive's head stays where it is.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Lines::PullHead()
{
    ReportMove (GetActive().MoveHead (m_phases));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2Lines::FollowPhaseOff
//
//  A phase went off: the head follows the phases left on. Where it was before
//  that goes in m_release, for ReleaseArm.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Lines::FollowPhaseOff()
{
    Disk2Drive     & drive = GetActive();
    ArmRelease       before;
    Disk2HeadMove    move;



    before.drive        = m_activeDrive;
    before.quarterTrack = drive.GetQuarterTrack();
    before.cycle        = m_clock.GetNow();
    before.head         = drive.GetHeadState();

    move = drive.MoveHead (m_phases);

    if (move.to != move.from && m_clock.HasSource())
    {
        m_release = before;
    }

    ReportMove (move);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2Lines::IsArmReleased
//
//  Whether the last phase went off soon enough after the one before it that
//  the arm had no time to follow the phase left on between the two.
//
////////////////////////////////////////////////////////////////////////////////

bool Disk2Lines::IsArmReleased() const
{
    return m_phases == 0 && m_release.drive == m_activeDrive && m_clock.HasSource() && m_clock.GetNow() - m_release.cycle <= kArmReleaseCycles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2Lines::ReleaseArm
//
//  Puts the head back where it was before the first of the two phases went off.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Lines::ReleaseArm()
{
    ReportMove (GetActive().ReturnHead (m_release.quarterTrack, m_release.head));
    m_release.drive = -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2Lines::ReportMove
//
//  A move goes to the address-mark watcher and the signals.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Lines::ReportMove (const Disk2HeadMove & move)
{
    if (!move.IsMoved())
    {
        return;
    }

    m_recorder.NoteHeadMoved (move.to);
    m_signals.OnHeadMoved (move);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2Lines::Reset
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Lines::Reset()
{
    Restore (0, 0, false, 0, false, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2Lines::Restore
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Lines::Restore (uint8_t phases, int phase, bool isMotorOn, int activeDrive, bool q6, bool q7)
{
    m_phases      = phases;
    m_phase       = phase;
    m_motorOn     = isMotorOn;
    m_activeDrive = activeDrive;
    m_q6          = q6;
    m_q7          = q7;
    m_release     = {};
}
