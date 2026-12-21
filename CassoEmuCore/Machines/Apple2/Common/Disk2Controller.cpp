#include "Pch.h"

#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Audio/IDriveAudioSink.h"
#include "Machines/Apple2/Common/IDisk2EventSink.h"
#include "Machines/Apple2/Common/IDiskPort.h"
#include "Core/Prng.h"




static constexpr uint64_t  s_kNsPerSec = 1'000'000'000;





////////////////////////////////////////////////////////////////////////////////
//
//  Phase-mask → energized-phase resolution
//
//  Real Disk II steppers read the 4-bit phase mask and walk the head one
//  quarter-track per energized neighbor. Phase 9 keeps the simpler
//  "highest-set phase chooses direction" model from Phase 8 — sufficient
//  for the tests; precise quarter-track stepping arrives
//  with Phase 11.
//
////////////////////////////////////////////////////////////////////////////////

static int FindHighestPhase (uint8_t phases)
{
    int   i      = 0;
    int   result = -1;



    for (i = 0; i < Disk2Controller::kPhaseCount; i++)
    {
        if (phases & (1 << i))
        {
            result = i;
        }
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2Controller
//
////////////////////////////////////////////////////////////////////////////////

Disk2Controller::Disk2Controller (int slot)
    : m_slot    (slot),
      m_ioStart (static_cast<Word> (0xC080 + slot * 16)),
      m_ioEnd   (static_cast<Word> (0xC08F + slot * 16))
{
    m_activeDisk[0] = &m_disks[0];
    m_activeDisk[1] = &m_disks[1];
    m_engine[0].SetDiskImage (m_activeDisk[0]);
    m_engine[1].SetDiskImage (m_activeDisk[1]);
    m_clock.SetSource (nullptr, kAppleCpuClock);

    SetDriveLag (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetIwmMode
//
//  IWM mode creates the controller's IWM, unless a port's IWM is in use.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::SetIwmMode (bool v)
{
    m_iwmMode = v;

    if (v && m_iwm == nullptr)
    {
        m_ownedIwm = std::make_unique<Iwm>();
        m_iwm      = m_ownedIwm.get();
        m_iwm->AttachDrive (0, &m_iwmDrives[0]);
        m_iwm->AttachDrive (1, &m_iwmDrives[1]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetPort
//
//  The port's IWM replaces the controller's, and the controller's drives
//  are the port's 5.25-inch drives.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::SetPort (IDiskPort * port)
{
    m_port = port;
    m_ownedIwm.reset();
    m_iwm  = &port->GetIwm();

    port->AttachFloppies (m_iwmDrives[0], m_iwmDrives[1]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetCpuCycleSource
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::SetCpuCycleSource (const uint64_t * cycleSource, uint32_t clockHz) noexcept
{
    m_cpuCycleSource = cycleSource;
    m_lastCpuSync    = (cycleSource != nullptr) ? *cycleSource : 0;

    m_clock.SetSource (cycleSource, clockHz);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDriveLag
//
//  Turns the drive lag on or off for both drives. The Disk II engines take
//  it as a read lag; the IWM takes it through GetIwmCellNs.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::SetDriveLag (bool isOn)
{
    int  drive = 0;



    m_isDriveLagOn = isOn;

    for (drive = 0; drive < kDriveCount; drive++)
    {
        ApplyReadLag (drive);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyReadLag
//
//  Sets a drive engine's read lag: the speed fault's when the drive has
//  one, else the drive lag.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::ApplyReadLag (int drive)
{
    const DriveFaultModel  & faults = m_faults[(size_t) drive];
    int                      cells  = m_isDriveLagOn ? kDriveLagCells : 0;



    if (faults.HasSpeedOffset())
    {
        cells = faults.GetReadLagCells();
    }

    m_engine[drive].SetReadLagCells (cells);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDriveFaults
//
//  Sets a drive's faults for a test. The engine filters bits only while
//  the drive has bit faults, so a drive without them reads at full speed.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::SetDriveFaults (int drive, const DriveFaultModel & faults)
{
    size_t  index = static_cast<size_t> (std::clamp (drive, 0, kDriveCount - 1));



    m_faults[index]    = faults;
    m_headState[index] = {};

    m_engine[index].SetFaults (m_faults[index].HasBitFaults() ? &m_faults[index] : nullptr);
    UpdateEngineTrack ((int) index);
    ApplyReadLag ((int) index);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetHeadQuarterTrack
//
//  Where a drive's head is: the stepper position, moved by the head faults.
//
////////////////////////////////////////////////////////////////////////////////

int Disk2Controller::GetHeadQuarterTrack (int drive) const
{
    return m_faults[(size_t) drive].GetEffectiveQuarterTrack (m_quarterTrack[drive], m_headState[(size_t) drive]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateEngineTrack
//
//  Moves a drive's engine to the quarter tracks its head reads.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::UpdateEngineTrack (int drive)
{
    int  track      = 0;
    int  splitTrack = -1;



    m_faults[(size_t) drive].GetReadTracks (GetHeadQuarterTrack (drive), track, splitTrack);

    m_engine[drive].SetCurrentTrack (track);
    m_engine[drive].SetSplitTrack   (splitTrack);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDriveCellNs
//
//  An IWM drive's cell length: the speed fault's while reading when the
//  drive has one, else the IWM's.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Disk2Controller::GetDriveCellNs (int drive) const
{
    return m_iwmDrives[(size_t) drive].GetCellNs();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetIwmCellNs
//
//  The selected drive's cell length.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Disk2Controller::GetIwmCellNs() const
{
    return m_iwmDrives[(size_t) m_activeDrive].GetCellNs();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
//  Apply soft-switch side effects then dispatch the data path per Q6/Q7.
//  With the drives not enabled, only the drive select, Q6 and Q7 change.
//
////////////////////////////////////////////////////////////////////////////////

Byte Disk2Controller::Read (Word address)
{
    int   offset = (address - m_ioStart) & 0x0F;
    Byte  value  = 0;



    if (m_iwmMode)
    {
        value = AccessIwm (offset, false, 0);
    }
    else
    {
        CatchUpToCpu();
        HandleSwitch (offset);

        value = HandleReadDispatch();

        NoteAccess (true);
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Write
//
//  Soft-switch side effects fire on writes too. When Q7=1 + Q6=1, the
//  written value loads the engine's write latch (data field write path).
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::Write (Word address, Byte value)
{
    int   offset = (address - m_ioStart) & 0x0F;



    if (m_iwmMode)
    {
        (void) AccessIwm (offset, true, value);
    }
    else
    {
        CatchUpToCpu();
        HandleSwitch (offset);

        if (m_q7 && m_q6)
        {
            m_engine[m_activeDrive].WriteLatch (value);
            OnLatchLoad();
        }

        NoteAccess (true);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessIwm
//
//  An access to the //c's IWM, through the port when there is one. The
//  motor, the drive select events and the write latch follow the IWM only
//  while a 5.25-inch drive is driven. A byte the IWM finished reading goes
//  to the address mark watcher and the access log on a data read of a
//  5.25-inch drive, and is dropped while another device is driven.
//
////////////////////////////////////////////////////////////////////////////////

Byte Disk2Controller::AccessIwm (int offset, bool isWrite, Byte value)
{
    Byte  result     = 0;
    Byte  fresh      = 0;
    bool  isFloppy   = false;
    bool  isDataRead = false;
    bool  hasByte    = false;



    if (m_port != nullptr)
    {
        result = m_port->Access (offset, isWrite, value);
    }
    else
    {
        result = m_iwm->Access (offset, isWrite, value, m_clock.GetNowNs());
    }

    isFloppy      = IsFloppyDriven();
    m_activeDrive = m_iwm->GetDrive();
    m_q6          = m_iwm->IsQ6();
    m_q7          = m_iwm->IsWriting();
    isDataRead    = !isWrite && !m_q6 && !m_q7;

    if (isFloppy && m_eventSink != nullptr)
    {
        if (offset == 0x8)
        {
            m_eventSink->OnMotorCommandOff();
        }
        else if (offset == 0x9)
        {
            m_eventSink->OnMotorCommandOn();
        }
        else if (offset == 0xA || offset == 0xB)
        {
            m_eventSink->OnDriveSelect (m_activeDrive);
        }
    }

    SyncIwmMotor();
    NoteAccess (isFloppy && m_iwm->IsMotorSwitchOn());

    if (isFloppy && isWrite && m_q6 && m_q7 && m_iwm->IsMotorSwitchOn())
    {
        m_engine[m_activeDrive].WriteLatch (value);
        OnLatchLoad();
    }

    if (!isFloppy || isDataRead)
    {
        hasByte = m_iwm->ConsumeFreshByte (fresh);
    }

    if (isFloppy && isDataRead && hasByte)
    {
        m_engine[m_activeDrive].CountReadNibble();
        m_addrMarkWatcher.ObserveNibble (fresh);
        m_access[m_activeDrive].ObserveRead (m_quarterTrack[m_activeDrive], fresh, static_cast<uint32_t> (m_engine[m_activeDrive].GetBitPosition()),
                                             static_cast<uint32_t> (m_engine[m_activeDrive].GetCurrentTrackBits()));
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetIwmClock
//
//  The clock the IWM runs on: the port's, when there is one.
//
////////////////////////////////////////////////////////////////////////////////

CycleClock & Disk2Controller::GetIwmClock()
{
    return (m_port != nullptr) ? m_port->GetClock() : m_clock;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetIwmHz
//
//  The IWM clock's rate, or the //c's for a clock that isn't running.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Disk2Controller::GetIwmHz() const
{
    uint32_t  hz = (m_port != nullptr) ? m_port->GetClock().GetHz() : m_clock.GetHz();



    return (hz != 0) ? hz : kAppleCpuClock;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsFloppyDriven
//
////////////////////////////////////////////////////////////////////////////////

bool Disk2Controller::IsFloppyDriven() const
{
    return m_port == nullptr || m_port->IsFloppyDriven();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TickIwm
//
//  While a 5.25-inch drive is driven and enabled, its cells move with the
//  CPU, so its motor stops when the IWM's timer runs out. While another
//  device is driven, the port moves the IWM at each access and between
//  frames, since that device must catch up first.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::TickIwm (uint32_t cpuCycles)
{
    CycleClock  & clock = GetIwmClock();



    if (m_cpuCycleSource == nullptr)
    {
        clock.Advance (cpuCycles);
    }

    if (m_iwm->IsEnabled() && IsFloppyDriven())
    {
        m_iwm->AdvanceTo (clock.GetNowNs());
    }

    SyncIwmMotor();
    PumpIdleCallback (cpuCycles);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnIwmPhases
//
//  Each phase line that changed steps the drive's head.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::OnIwmPhases (int drive, uint8_t phases)
{
    uint8_t  changed = static_cast<uint8_t> (phases ^ m_phases);



    m_activeDrive = drive;

    for (int phase = 0; phase < kPhaseCount; phase++)
    {
        if ((changed & (1 << phase)) != 0)
        {
            HandlePhase (phase, (phases & (1 << phase)) != 0);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnIwmEnable
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::OnIwmEnable (int drive, bool isEnabled)
{
    m_iwmEnabled[(size_t) drive] = isEnabled;
    m_engine[drive].SetMotorOn (isEnabled);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncIwmMotor
//
//  The motor runs while either drive is enabled. Checked after an access
//  rather than at each enable, since a drive select disables one drive
//  before it enables the other.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::SyncIwmMotor()
{
    bool  isOn = m_iwmEnabled[0] || m_iwmEnabled[1];



    if (isOn && !m_motorOn)
    {
        m_motorOn = true;

        if (m_audioSink != nullptr)
        {
            m_audioSink->OnMotorEngaged();
        }

        if (m_eventSink != nullptr)
        {
            m_eventSink->OnMotorEngaged();
        }
    }
    else if (!isOn && m_motorOn)
    {
        m_motorOn = false;
        m_access[0].EndRead();
        m_access[1].EndRead();

        if (m_audioSink != nullptr)
        {
            m_audioSink->OnMotorDisengaged();
        }

        if (m_eventSink != nullptr)
        {
            m_eventSink->OnMotorDisengaged();
        }

        if (m_motorOffFlushCallback)
        {
            m_motorOffFlushCallback();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IwmDrive::SetPhases
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::IwmDrive::SetPhases (bool ph0, bool ph1, bool ph2, bool ph3)
{
    m_controller.OnIwmPhases (m_drive, static_cast<uint8_t> ((ph0 ? 1 : 0) | (ph1 ? 2 : 0) | (ph2 ? 4 : 0) | (ph3 ? 8 : 0)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  IwmDrive::GetSense
//
////////////////////////////////////////////////////////////////////////////////

bool Disk2Controller::IwmDrive::GetSense() const
{
    return m_controller.m_activeDisk[m_drive]->IsWriteProtected();
}





////////////////////////////////////////////////////////////////////////////////
//
//  IwmDrive::ReadCell
//
////////////////////////////////////////////////////////////////////////////////

Byte Disk2Controller::IwmDrive::ReadCell (uint64_t cellEndNs)
{
    UNREFERENCED_PARAMETER (cellEndNs);

    EndCell();

    if (m_controller.m_isDetached[(size_t) m_drive])
    {
        return 0;
    }

    return m_controller.m_engine[m_drive].StepCell (false, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IwmDrive::WriteCell
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::IwmDrive::WriteCell (Byte bit, uint64_t cellEndNs)
{
    UNREFERENCED_PARAMETER (cellEndNs);

    EndCell();

    (void) m_controller.m_engine[m_drive].StepCell (true, bit);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IwmDrive::GetCellNs
//
//  Four CPU cycles at the IWM clock's rate, rounded down, the quotient plus
//  a nanosecond when this cell's remainder completes one. A read cell is
//  longer by the drive lag. The value is the same until the cell ends,
//  since the IWM calls this more than once per cell.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Disk2Controller::IwmDrive::GetCellNs() const
{
    uint64_t                 hz        = m_controller.GetIwmHz();
    uint64_t                 cellNs    = Disk2NibbleEngine::kCyclesPerBit * s_kNsPerSec / hz;
    uint64_t                 remainder = Disk2NibbleEngine::kCyclesPerBit * s_kNsPerSec % hz;
    bool                     isReading = m_controller.m_iwm != nullptr && !m_controller.m_iwm->IsWriting();
    bool                     isLagging = m_controller.m_isDriveLagOn && isReading;
    const DriveFaultModel  & faults    = m_controller.m_faults[(size_t) m_drive];



    if (m_carry + remainder >= hz)
    {
        cellNs++;
    }

    //  A drive turning at the wrong speed reads cells of another length.
    if (isReading && faults.HasSpeedOffset())
    {
        return faults.GetCellNs (static_cast<uint32_t> (cellNs));
    }

    if (isLagging)
    {
        cellNs += kIwmLagNs;
    }

    return static_cast<uint32_t> (cellNs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IwmDrive::EndCell
//
//  Adds the cell's remainder to the sum of remainders, and subtracts the
//  clock rate once the sum is at least the clock rate.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::IwmDrive::EndCell()
{
    uint64_t  hz = m_controller.GetIwmHz();



    m_carry += Disk2NibbleEngine::kCyclesPerBit * s_kNsPerSec % hz;

    if (m_carry >= hz)
    {
        m_carry -= hz;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IwmDrive::SetEnabled
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::IwmDrive::SetEnabled (bool isEnabled)
{
    //  The cells start at the enable, so the remainders do too.
    if (isEnabled && !m_isEnabled)
    {
        m_carry = 0;
    }

    m_isEnabled = isEnabled;
    m_controller.OnIwmEnable (m_drive, isEnabled);
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteAccess
//
//  Sets the activity flag for any access to the controller's switches with a
//  floppy enabled and its motor on: a data read or write, a head step, a
//  drive select or the motor switch. A motor left on with no access, and the
//  spindown after the last one, don't set it. Neither does an empty drive,
//  which the boot ROM reads forever while it waits for a disk, nor a drive
//  set to load at real speed.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::NoteAccess (bool isEnabled)
{
    const DiskImage  * disk    = m_activeDisk[(size_t) m_activeDrive];
    bool               hasDisk = disk != nullptr && disk->IsLoaded();



    if (isEnabled && hasDisk && m_motorOn && !m_isRealSpeed[(size_t) m_activeDrive])
    {
        m_hasActivity = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleSwitch
//
//  Decode the 16-byte slot soft-switch page into the controller's state
//  machine: phase magnets, motor, drive select, Q6/Q7 latches.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::HandleSwitch (int offset)
{
    switch (offset)
    {
        case 0x0: HandlePhase (0, false); break;
        case 0x1: HandlePhase (0, true);  break;
        case 0x2: HandlePhase (1, false); break;
        case 0x3: HandlePhase (1, true);  break;
        case 0x4: HandlePhase (2, false); break;
        case 0x5: HandlePhase (2, true);  break;
        case 0x6: HandlePhase (3, false); break;
        case 0x7: HandlePhase (3, true);  break;
        case 0x8:
            // Motor-off command: real Disk II keeps the disk physically
            // spinning for ~1 second after this so DOS RWTS retries and
            // back-to-back command sequences don't lose rotational
            // sync (UTAIIe ch. 9). Arm a spindown timer rather than
            // killing the engine immediately; the visible m_motorOn
            // flag flips once the timer expires in Tick().
            if (m_motorOn && m_motorSpindownCycles == 0)
            {
                m_motorSpindownCycles = kMotorSpindownCycles;
            }

            UpdateEngineWriteMode();

            // Spec-006 FR-006: every $C0E8 strobe is a logical
            // "motor command off" event, including no-op strobes
            // (when the motor is already off or already spinning
            // down). OnMotorDisengaged fires later from Tick() when
            // the spindown timer actually expires.
            if (m_eventSink != nullptr)
            {
                m_eventSink->OnMotorCommandOff();
            }

            break;
        case 0x9:
            // Motor-on command: cancel any pending spindown so the
            // engine keeps producing nibbles continuously across the
            // motor-off / motor-on toggle DOS issues between sectors.
            //
            // Audio sink (FR-001): fire OnMotorEngaged only on the
            // off->on edge so brief intra-sector toggles inside the
            // spindown window don't restart the motor sound. (Renamed
            // from OnMotorStart in spec-006 to align with the new
            // four-event motor lifecycle on IDisk2EventSink.)
            //
            // Issue #67: on a true off->on edge (motor genuinely cold,
            // not just inside the spindown window), arm the spin-up
            // window so reads return zeros for ~70 ms while the
            // physical disk reaches reading speed. During spindown
            // the disk is still spinning at 300 RPM, so a motor-on
            // that merely cancels a pending spindown does NOT need
            // a fresh spin-up.
            {
                bool  edge = (!m_motorOn);

                m_motorSpindownCycles = 0;
                m_motorOn = true;
                m_engine[m_activeDrive].SetMotorOn (true);
                UpdateEngineWriteMode();

                if (edge)
                {
                    m_motorSpinupRemaining = kMotorSpinupCycles;
                }

                if (edge && m_audioSink != nullptr)
                {
                    m_audioSink->OnMotorEngaged();
                }

                // Spec-006 FR-006: OnMotorCommandOn fires on every
                // $C0E9 strobe (including no-op re-strobes on an
                // already-engaged motor); OnMotorEngaged fires only
                // on the off->on edge, co-located with the audio
                // edge detector above.
                if (m_eventSink != nullptr)
                {
                    m_eventSink->OnMotorCommandOn();

                    if (edge)
                    {
                        m_eventSink->OnMotorEngaged();
                    }
                }
            }

            break;
        case 0xA:
            m_activeDrive = 0;
            UpdateEngineSelection();

            // Spec-006 FR-006: drive-select event fires after the
            // engine selection has been propagated.
            if (m_eventSink != nullptr)
            {
                m_eventSink->OnDriveSelect (m_activeDrive);
            }

            break;
        case 0xB:
            m_activeDrive = 1;
            UpdateEngineSelection();

            if (m_eventSink != nullptr)
            {
                m_eventSink->OnDriveSelect (m_activeDrive);
            }

            break;
        case 0xC:
            m_q6 = false;
            m_engine[m_activeDrive].SetShiftLoadMode (false);
            break;
        case 0xD:
            m_q6 = true;
            m_engine[m_activeDrive].SetShiftLoadMode (true);
            break;
        case 0xE:
            m_q7 = false;
            UpdateEngineWriteMode();
            break;
        case 0xF:
            m_q7 = true;
            UpdateEngineWriteMode();
            break;
        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDriveAttached
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::SetDriveAttached (int drive, bool isAttached)
{
    if (drive >= 0 && drive < kDriveCount)
    {
        m_isDetached[(size_t) drive] = !isAttached;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleReadDispatch
//
//  Q7=0, Q6=0: read data latch (returns next assembled nibble).
//  Q7=0, Q6=1: sense write protect (bit 7 = WP state).
//  Q7=1, Q6=0: shift-load (real HW prepares the write latch). Phase 9
//              returns 0 — the LSS write path uses Q7=1+Q6=1 + Write().
//  Q7=1, Q6=1: write mode read returns 0 (write-only path).
//
////////////////////////////////////////////////////////////////////////////////

Byte Disk2Controller::HandleReadDispatch()
{
    Byte     nibble = 0;
    Byte     sense  = 0;
    Byte     result = 0;      // Q7=1 (both shift-load and write mode) reads 0
    uint8_t  fresh  = 0;



    if (!m_q6 && !m_q7)
    {
        // Issue #67 deliverable 1: during the LSS-stability window
        // after the motor's off->on edge, force the CPU-visible
        // latch to 0x80 (MSB set, but data is garbage). The bit
        // cursor and address-mark watcher still run normally so
        // rotational position and sync detection stay correct;
        // only the byte the CPU reads is overridden. Matches
        // AppleWin's MOTOR_ON_UNTIL_LSS_STABLE_CYCLES path
        // (GH#864).
        nibble = m_engine[m_activeDrive].ReadLatch();

        // Spec-006 T032 / FR-008: feed the passive watcher exactly
        // one nibble per LSS "byte ready" rising edge -- NOT every
        // CPU poll. ReadLatch is a pure sample with no consume
        // side effect (the 6502 spins LDA $C0EC / BPL until MSB),
        // so feeding its return value here would flood the
        // address-mark state machine with repeated bytes and
        // partial-assembly garbage, and zero real prologues would
        // ever match. ConsumeFreshNibble gates on the engine's
        // own rising-edge marker so each assembled nibble reaches
        // the watcher exactly once, in order. Byte-identical for
        // the CPU-visible read path.
        if (m_engine[m_activeDrive].ConsumeFreshNibble (fresh))
        {
            m_addrMarkWatcher.ObserveNibble (fresh);
            m_access[m_activeDrive].ObserveRead (m_quarterTrack[m_activeDrive], fresh, static_cast<uint32_t> (m_engine[m_activeDrive].GetBitPosition()),
                                                 static_cast<uint32_t> (m_engine[m_activeDrive].GetCurrentTrackBits()));
        }

        // During the spin-up window the CPU sees 0x80 (MSB set, data garbage)
        // while the real latch value above still drove the watcher.
        result = (m_motorSpinupRemaining > 0 || m_isDetached[(size_t) m_activeDrive]) ? 0x80 : nibble;
    }
    else if (m_q6 && !m_q7)
    {
        sense  = m_activeDisk[m_activeDrive]->IsWriteProtected() ? 0x80 : 0x00;
        result = sense;
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandlePhase
//
//  Update the phase mask, move the selected drive's head to where the
//  energized phases pull it, clamp to legal range, then push the resulting
//  quarter-track index into the active drive's engine.
//
//  The head follows the magnets that are on (UTAIIe ch. 9, Sather p. 9-12).
//  Phase p's magnets sit at the quarter tracks where qt mod 8 is 2p. With
//  one phase on, the head rests on that phase's track. With two adjacent
//  phases on, it rests on the quarter track between them, the only way to a
//  quarter track. A phase turned off can move the head as well as one
//  turned on: a DOS seek turns the next phase on before it turns the last
//  one off, so the head stops on the quarter track between, and the last
//  one going off finishes the half-track step. A fast seek with three
//  phases on centers the head on the middle one.
//
//  The arm takes milliseconds to move. When the last phase goes off within
//  kArmReleaseCycles of the one before it, the arm had no time to follow the
//  phase left on between the two, so the head is back where it was.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::HandlePhase (int phase, bool on)
{
    int   & quarterTrack = m_quarterTrack[m_activeDrive];
    int     prevQt       = quarterTrack;
    int     qtDelta      = 0;
    int     postRaw      = prevQt;
    bool    isReleased   = false;



    if (on)
    {
        m_phases = static_cast<uint8_t> (m_phases | (1 << phase));
    }
    else
    {
        m_phases = static_cast<uint8_t> (m_phases & ~(1 << phase));
    }

    isReleased = !on && m_phases == 0 && m_release.drive == m_activeDrive && m_cpuCycleSource != nullptr
                 && *m_cpuCycleSource - m_release.cycle <= kArmReleaseCycles;

    qtDelta      = isReleased ? m_release.quarterTrack - prevQt : GetPull (m_phases, prevQt);
    postRaw      = prevQt + qtDelta;
    quarterTrack = std::clamp (postRaw, 0, kMaxQuarterTrack);

    if (on || isReleased)
    {
        m_release.drive = -1;
    }
    else if (quarterTrack != prevQt && m_cpuCycleSource != nullptr)
    {
        m_release = { m_activeDrive, prevQt, *m_cpuCycleSource, m_headState[(size_t) m_activeDrive] };
    }

    if (isReleased)
    {
        m_headState[(size_t) m_activeDrive] = m_release.head;
    }
    else if (quarterTrack != prevQt)
    {
        m_headState[(size_t) m_activeDrive] = m_faults[(size_t) m_activeDrive].AdvanceHead (m_headState[(size_t) m_activeDrive], prevQt, quarterTrack);
    }

    UpdateEngineTrack (m_activeDrive);

    //  Each arrival at a quarter track counts once per drive, for the
    //  inspector's Reads marks.
    if (quarterTrack != prevQt)
    {
        m_visits[m_activeDrive][quarterTrack]++;
    }

    // Audio sink (FR-003 / FR-004). Fire only when the head actually
    // moved (qtDelta != 0). Distinguish a normal step from a track-0 /
    // max-track bump by checking the *unclamped* target position
    // against the legal range -- if the raw move would have walked
    // past a travel stop, the stepper is energized but the head can't
    // move, producing the audible "thunk." Mutually exclusive: a
    // single phase event produces either a step or a bump, never both.
    if (qtDelta != 0 && m_audioSink != nullptr)
    {
        bool  bumped = (postRaw < 0) || (postRaw > kMaxQuarterTrack);

        if (bumped)
        {
            m_audioSink->OnHeadBump();
        }
        else
        {
            m_audioSink->OnHeadStep (quarterTrack);
        }
    }

    // Spec-006 FR-006: head-step / head-bump are mutually exclusive
    // for any single HandlePhase invocation. Reuses the same bumped
    // discriminator the audio sink uses above so the two sinks stay
    // semantically aligned (a real bump is a bump for both).
    if (qtDelta != 0 && m_eventSink != nullptr)
    {
        bool  bumped = (postRaw < 0) || (postRaw > kMaxQuarterTrack);

        if (bumped)
        {
            m_eventSink->OnHeadBump (quarterTrack);
        }
        else
        {
            m_eventSink->OnHeadStep (prevQt, quarterTrack);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPull
//
//  How far, in quarter tracks, the energized phases move a head at
//  quarterTrack: the average of each phase's distance to its nearest
//  magnet, rounded to the nearest quarter track. A phase four quarter tracks
//  away, directly opposite, is left out, since it pulls neither way. With
//  none on, or with two opposite ones, the head doesn't move.
//
////////////////////////////////////////////////////////////////////////////////

int Disk2Controller::GetPull (uint8_t phases, int quarterTrack)
{
    constexpr int  kMagnetCycle = kPhaseCount * 2;
    constexpr int  kOpposite    = kMagnetCycle / 2;
    int            sum          = 0;
    int            count        = 0;
    int            distance     = 0;
    int            phase        = 0;



    for (phase = 0; phase < kPhaseCount; phase++)
    {
        if ((phases & (1 << phase)) == 0)
        {
            continue;
        }

        distance = ((phase * 2 - quarterTrack) % kMagnetCycle + kMagnetCycle) % kMagnetCycle;

        if (distance == kOpposite)
        {
            continue;
        }

        sum += (distance > kOpposite) ? distance - kMagnetCycle : distance;
        count++;
    }

    if (count == 0)
    {
        return 0;
    }

    return (2 * sum + ((sum >= 0) ? count : -count)) / (2 * count);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateEngineSelection
//
//  Drive select changes which engine sees motor-on. The non-selected
//  engine freezes; the selected engine is set to the controller's motor
//  state and to its own drive's head position. Each Disk II drive has its
//  own stepper, so selecting a drive moves neither head.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::UpdateEngineSelection()
{
    int   other = m_activeDrive ^ 1;



    m_engine[other].SetMotorOn (false);
    m_engine[m_activeDrive].SetMotorOn (m_motorOn);
    UpdateEngineTrack (m_activeDrive);
    m_engine[m_activeDrive].SetShiftLoadMode (m_q6);
    UpdateEngineWriteMode();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateEngineWriteMode
//
//  Whether the selected drive takes the cells the data latch shifts out: Q7
//  high. A Disk II card's drive is enabled through the spin-down, so it
//  writes there.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::UpdateEngineWriteMode()
{
    m_engine[m_activeDrive].SetWriteMode (m_q7);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Tick
//
//  Pumps the active drive's engine. Inactive drive's engine sits idle
//  (motor off via SetMotorOn (false)).
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::Tick (uint32_t cpuCycles)
{
    if (m_iwmMode)
    {
        TickIwm (cpuCycles);
        return;
    }

    // Issue #67 deliverable 1: drain the spin-up counter before any
    // other state advances. The bit cursor inside the per-drive
    // engine still ticks normally (rotational position must be
    // correct when the window closes) -- only the CPU-visible read
    // dispatch suppresses real data during this window.
    if (m_motorSpinupRemaining > 0)
    {
        if (cpuCycles >= m_motorSpinupRemaining)
        {
            m_motorSpinupRemaining = 0;
        }
        else
        {
            m_motorSpinupRemaining -= cpuCycles;
        }
    }

    if (m_motorSpindownCycles > 0)
    {
        if (cpuCycles >= m_motorSpindownCycles)
        {
            m_motorSpindownCycles = 0;
            m_motorOn             = false;
            m_engine[0].SetMotorOn (false);
            m_engine[1].SetMotorOn (false);
            m_access[0].EndRead();
            m_access[1].EndRead();

            // FR-002: motor sound fades out only when the spindown
            // timer actually expires -- NOT at the raw $C0E8 access.
            // (Renamed from OnMotorStop in spec-006.)
            if (m_audioSink != nullptr)
            {
                m_audioSink->OnMotorDisengaged();
            }

            // Spec-006 FR-006: OnMotorDisengaged fires on the
            // true->false motor transition, which happens only here
            // when the spindown counter actually expires.
            if (m_eventSink != nullptr)
            {
                m_eventSink->OnMotorDisengaged();
            }

            // Motor-idle auto-flush: the operation is complete and this is
            // the CPU thread that owns the disk writes, so it's a race-free
            // moment to persist any dirty images (see
            // SetMotorOffFlushCallback). Fires after the sinks so a
            // debug-panel observer still records MotorDisengaged first.
            if (m_motorOffFlushCallback)
            {
                m_motorOffFlushCallback();
            }
        }
        else
        {
            m_motorSpindownCycles -= cpuCycles;
        }
    }

    // When a CPU cycle source is attached, the engine bit cursor is
    // driven exclusively via CatchUpToCpu at each $C0Ex access. Skip the
    // per-instruction engine advance here to avoid double-counting
    // cycles. Motor spin-up/spindown timers above still run off the bulk
    // per-instruction count -- they're coarse-grained and don't need
    // sub-instruction precision.
    if (m_cpuCycleSource == nullptr)
    {
        AdvanceEngine (cpuCycles);
    }

    PumpIdleCallback (cpuCycles);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PumpIdleCallback
//
//  Offers the CPU thread to whoever wants a quiet moment on it.
//
//  THE SPINDOWN HOOK CANNOT SERVE THIS. It fires on a motor-on to motor-off
//  transition, so a guest that never touched the drive -- a machine sitting at
//  a BASIC prompt, which is where a build loop leaves it -- reaches it never.
//
//  "NO OPERATION IN FLIGHT" IS SPIN-UP AND NOTHING ELSE. The controller has no
//  notion of a transfer in progress; what it has is a window during which reads
//  are suppressed because the drive has not come up to speed, and that window
//  is precisely the moment when swapping the bytes under the guest would be
//  seen. Between accesses with the motor running is otherwise as quiet a moment
//  as the motor being off.
//
//  RATE-LIMITED, because Tick is pumped per instruction and the condition is
//  nearly always true. Without the gate this would be an indirect call on
//  essentially every instruction the machine executes.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::PumpIdleCallback (uint32_t cpuCycles)
{
    bool  quiet = false;



    //  Remembered across the whole window, not sampled at its end. Spin-up
    //  lasts a few hundred cycles and the window is a frame, so a sample at
    //  the boundary would nearly always find the drive quiet again and hand
    //  out a turn in the middle of the very operation this avoids.
    if (m_motorSpinupRemaining > 0)
    {
        m_busySinceIdleCallback = true;
    }

    m_cyclesSinceIdleCallback += cpuCycles;

    if (m_cyclesSinceIdleCallback >= kIdleCallbackCycles)
    {
        quiet = !m_busySinceIdleCallback;

        m_cyclesSinceIdleCallback = 0;
        m_busySinceIdleCallback   = false;

        if (quiet && m_idleCallback)
        {
            m_idleCallback();
        }
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CatchUpToCpu
//
//  Issue #67. When a CPU cycle source is attached, pull the active
//  drive's bit-stream engine forward to the CPU's current cycle count.
//  Called from the top of Read/Write so by the time HandleSwitch /
//  HandleReadDispatch run, the engine's m_bitPos reflects elapsed CPU
//  time since the last access. The source is the sub-instruction bus
//  cycle (Cpu6502::m_busCycle), current to the in-flight $C0Ex access
//  rather than the instruction boundary -- matching AppleWin attributing
//  the disk update to the exact bus cycle.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::CatchUpToCpu()
{
    uint64_t  now   = 0;
    uint64_t  delta = 0;



    // With no cycle source attached, Tick() drives the engine off the bulk
    // per-instruction count instead and there is nothing to catch up to.
    if (m_cpuCycleSource != nullptr)
    {
        now = *m_cpuCycleSource;

        // A power cycle zeroes the CPU cycle counter (m_totalCycles, and
        // hence the m_busCycle source this anchor tracks) but does NOT
        // rewind m_lastCpuSync. Without re-anchoring, every catch-up after
        // a power cycle sees now < m_lastCpuSync and bails, freezing the
        // bit cursor until the counter climbs back past the stale anchor --
        // a dead disk for as long as the prior session ran (the boot ROM
        // spins on $C0EC reading a non-advancing latch the whole time).
        // Re-anchor on any non-forward move so the next access resumes the
        // normal forward advance. The == case is a same-cycle no-op.
        if (now <= m_lastCpuSync)
        {
            m_lastCpuSync = now;
        }
        else
        {
            delta         = now - m_lastCpuSync;
            m_lastCpuSync = now;

            AdvanceEngine (static_cast<uint32_t> (delta));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AdvanceEngine
//
//  Moves the active drive's engine on by `cycles`, and with it the time
//  since the CPU last loaded the write latch, which the IWM's HANDSHAKE
//  register reports.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::AdvanceEngine (uint32_t cycles)
{
    m_engine[m_activeDrive].Tick (cycles);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MountDisk / EjectDisk / GetDisk
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Disk2Controller::MountDisk (int drive, const string & path)
{
    HRESULT   hr = S_OK;



    CBRAEx (drive >= 0 && drive < kDriveCount, E_INVALIDARG);

    hr = m_disks[drive].Load (path);
    CHR (hr);

    m_activeDisk[drive] = &m_disks[drive];
    m_engine[drive].SetDiskImage (m_activeDisk[drive]);

    // Spec-006 FR-006: disk-insert event fires after the mount
    // succeeds. Place before the Error label so we don't fire on a
    // failed mount.
    if (m_eventSink != nullptr)
    {
        m_eventSink->OnDiskInserted (drive);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EjectDisk
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::EjectDisk (int drive)
{
    if (drive < 0 || drive >= kDriveCount)
    {
        return;
    }

    m_disks[drive].Eject();
    m_activeDisk[drive] = &m_disks[drive];
    m_engine[drive].SetDiskImage (m_activeDisk[drive]);

    // Spec-006 FR-006: disk-eject event fires after the slot has
    // been physically detached and the engine repointed.
    if (m_eventSink != nullptr)
    {
        m_eventSink->OnDiskEjected (drive);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDisk
//
////////////////////////////////////////////////////////////////////////////////

DiskImage * Disk2Controller::GetDisk (int drive)
{
    bool  inRange = (drive >= 0 && drive < kDriveCount);



    return inRange ? m_activeDisk[drive] : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetExternalDisk
//
//  Phase 11 / T097. Re-points drive `drive` at an externally-owned
//  DiskImage (typically owned by EmulatorShell's DiskImageStore so the
//  store can drive auto-flush on eject / machine switch / power cycle /
//  shutdown). Pass nullptr to restore the controller's internal disk.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::SetExternalDisk (int drive, DiskImage * external)
{
    DiskImage *  next = nullptr;



    if (drive >= 0 && drive < kDriveCount)
    {
        next = (external != nullptr) ? external : &m_disks[drive];

        //  Every call is a bay change: another disk, an eject, or the same
        //  file reloaded into the same image object at the same address.
        //  Each starts the counts over.
        m_visits[drive].fill (0);
        m_access[drive].Clear();
        m_isWriteBlocked[drive] = false;

        m_activeDisk[drive] = next;
        m_engine[drive].SetDiskImage (m_activeDisk[drive]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnLatchLoad
//
//  The CPU loaded the write latch. With the motor running, spin-down
//  included, the nibble goes to the record under the head and counts there;
//  on a disk that cannot be written it goes nowhere, counts nothing, and
//  the drive shows the write blocked. With the motor stopped nothing reaches
//  the disk, and the //c's mode-register load never comes here.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::OnLatchLoad()
{
    DiskImage *  disk = m_activeDisk[m_activeDrive];



    if (m_motorOn && disk != nullptr && disk->IsLoaded())
    {
        m_isWriteBlocked[m_activeDrive] = disk->IsWriteProtected();

        if (!m_isWriteBlocked[m_activeDrive])
        {
            disk->CountGuestWrite (m_engine[m_activeDrive].GetSlot());
            m_access[m_activeDrive].ObserveWrite (m_quarterTrack[m_activeDrive], static_cast<uint32_t> (m_engine[m_activeDrive].GetBitPosition()));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetVisitCount
//
//  How many times the head arrived at a quarter track of a drive since its
//  disk went in.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Disk2Controller::GetVisitCount (int drive, int quarterTrack) const
{
    bool  isIn = drive >= 0 && drive < kDriveCount && quarterTrack >= 0 && quarterTrack <= kMaxQuarterTrack;



    return isIn ? m_visits[drive][quarterTrack] : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsWriteBlocked
//
//  True once the guest's last write to the drive was dropped because the
//  disk cannot be written.
//
////////////////////////////////////////////////////////////////////////////////

bool Disk2Controller::IsWriteBlocked (int drive) const
{
    return drive >= 0 && drive < kDriveCount && m_isWriteBlocked[drive];
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasExternalDisk
//
////////////////////////////////////////////////////////////////////////////////

bool Disk2Controller::HasExternalDisk (int drive) const
{
    // An out-of-range drive has no disk at all, external or otherwise.
    return drive >= 0
        && drive < kDriveCount
        && m_activeDisk[drive] != &m_disks[drive];
}





////////////////////////////////////////////////////////////////////////////////
//
//  NotifyDiskInserted / NotifyDiskEjected
//
//  Spec-006 bug 14b. Fires the IDisk2EventSink hooks without touching
//  controller state. Used by EmulatorShell on the DiskImageStore +
//  SetExternalDisk hot path so the debug window still sees user-facing
//  insert / eject events on disks mounted outside MountDisk.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::NotifyDiskInserted (int drive)
{
    if (drive < 0 || drive >= kDriveCount)
    {
        return;
    }

    if (m_eventSink != nullptr)
    {
        m_eventSink->OnDiskInserted (drive);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NotifyDiskEjected
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::NotifyDiskEjected (int drive)
{
    if (drive < 0 || drive >= kDriveCount)
    {
        return;
    }

    if (m_eventSink != nullptr)
    {
        m_eventSink->OnDiskEjected (drive);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::Reset()
{
    int   i = 0;



    m_phases       = 0;
    m_motorOn      = false;
    m_motorSpindownCycles = 0;
    m_motorSpinupRemaining = 0;
    m_activeDrive  = 0;
    m_q6           = false;
    m_q7           = false;
    m_iwmEnabled.fill (false);

    if (m_iwm != nullptr)
    {
        m_iwm->Reset();
    }

    for (i = 0; i < kDriveCount; i++)
    {
        m_quarterTrack[i] = 0;
        m_headState[(size_t) i] = {};

        m_engine[i].Reset();
        m_engine[i].SetDiskImage (m_activeDisk[i]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftReset
//
//  Phase 4 / FR-034: //e soft reset clears the controller hardware state
//  but PRESERVES the disk mounts. Dirty images flush back to host storage
//  so a reset doesn't lose user writes (audit §10).
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::SoftReset()
{
    HRESULT   hrFlush = S_OK;
    int       drive   = 0;



    Reset();

    for (drive = 0; drive < kDriveCount; drive++)
    {
        if (m_activeDisk[drive]->IsLoaded())
        {
            hrFlush = m_activeDisk[drive]->Flush();
            IGNORE_RETURN_VALUE (hrFlush, S_OK);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PowerCycle
//
//  Clears the controller hardware state and ejects the controller's internal
//  disks, then selects them in both drives. A disk attached through
//  SetExternalDisk is mounted in the DiskImageStore, which this call doesn't
//  change; MachineHost::PowerCycle reconnects the drives to it afterward.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::PowerCycle (Prng & prng)
{
    int   drive = 0;



    UNREFERENCED_PARAMETER (prng);

    Reset();

    for (drive = 0; drive < kDriveCount; drive++)
    {
        m_disks[drive].Eject();
        m_activeDisk[drive] = &m_disks[drive];
        m_engine[drive].SetDiskImage (m_activeDisk[drive]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Create
//
////////////////////////////////////////////////////////////////////////////////

unique_ptr<MemoryDevice> Disk2Controller::Create (const DeviceConfig & config, MemoryBus & bus)
{
    int   slot = config.hasSlot ? config.slot : 6;



    UNREFERENCED_PARAMETER (bus);

    return make_unique<Disk2Controller> (slot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetEventSink
//
//  Spec-006 FR-007: caller-owned IDisk2EventSink pointer (default
//  nullptr). The controller never deletes it and never invokes
//  anything on it from outside its own fire sites. Sink is also
//  propagated to the embedded Disk2AddressMarkWatcher so the
//  watcher fires its OnAddressMark / OnDataMarkRead notifications
//  through the same sink, keeping the event stream chronologically
//  interleaved on the dialog's ring.
//
//  Safe to call from the UI thread between CPU slices (mirrors the
//  spec-005 audio-sink attach pattern). Pass nullptr to detach.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2Controller::SetEventSink (IDisk2EventSink * sink) noexcept
{
    m_eventSink = sink;
    m_addrMarkWatcher.SetEventSink (sink);
}

