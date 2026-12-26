#include "Pch.h"

#include "Core/MachineConfig.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Machines/Apple2/Common/Disk2Clock.h"
#include "Machines/Apple2/Common/Disk2IwmPort.h"
#include "Machines/Apple2/Common/Disk2Lines.h"
#include "Machines/Apple2/Common/Disk2Recorder.h"
#include "Machines/Apple2/Common/Disk2Signals.h"
#include "Machines/Apple2/Common/IDiskPort.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmPort::Disk2IwmPort
//
////////////////////////////////////////////////////////////////////////////////

Disk2IwmPort::Disk2IwmPort (
    Disk2Lines     & lines,
    Disk2Drives    & drives,
    Disk2Signals   & signals,
    Disk2Recorder  & recorder,
    Disk2Clock     & clock) :
    m_lines    (lines),
    m_drives   (drives),
    m_signals  (signals),
    m_recorder (recorder),
    m_clock    (clock),
    m_buses    { Disk2IwmDriveBus { lines, drives[0], *this, 0 }, Disk2IwmDriveBus { lines, drives[1], *this, 1 } }
{
    m_builtInIwm.AttachDrive (0, &m_buses[0]);
    m_builtInIwm.AttachDrive (1, &m_buses[1]);
    m_builtInClock.SetSource (nullptr, kAppleCpuClock);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmPort::SetPort
//
//  The port's IWM replaces the one here, and the controller's drives are the
//  port's 5.25-inch drives.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2IwmPort::SetPort (IDiskPort * port)
{
    m_port = port;
    m_iwm  = &port->GetIwm();

    port->AttachFloppies (m_buses[0], m_buses[1]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmPort::GetIwmClock
//
//  The clock the IWM runs on: the port's, when there is one.
//
////////////////////////////////////////////////////////////////////////////////

CycleClock & Disk2IwmPort::GetIwmClock()
{
    return (m_port != nullptr) ? m_port->GetClock() : m_builtInClock;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmPort::GetClockHz
//
//  The IWM clock's rate, or the //c's for a clock that isn't running.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Disk2IwmPort::GetClockHz() const
{
    uint32_t  hz = (m_port != nullptr) ? m_port->GetClock().GetHz() : m_builtInClock.GetHz();



    return (hz != 0) ? hz : kAppleCpuClock;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmPort::IsFloppyDriven
//
//  Whether the IWM's selected drive is a 5.25-inch drive, as it always is
//  with no chain on the port.
//
////////////////////////////////////////////////////////////////////////////////

bool Disk2IwmPort::IsFloppyDriven() const
{
    return m_port == nullptr || m_port->IsFloppyDriven();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmPort::IsDriveWriting
//
//  Whether the IWM is in write mode with the 5.25-inch drive enabled.
//
////////////////////////////////////////////////////////////////////////////////

bool Disk2IwmPort::IsDriveWriting (int drive) const
{
    return m_buses[(size_t) drive].IsEnabled() && IsFloppyDriven() && m_iwm->IsWriting();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmPort::Access
//
//  An access to the //c's IWM, through the port when there is one. The
//  motor, the drive select signals and the write latch follow the IWM only
//  while a 5.25-inch drive is driven. A byte the CPU stored in write mode
//  with the motor on is a latch load. A byte the IWM finished reading goes
//  to the recorder on a data read of a 5.25-inch drive, and is dropped while
//  another device is driven.
//
////////////////////////////////////////////////////////////////////////////////

Byte Disk2IwmPort::Access (int offset, bool isWrite, Byte value)
{
    Byte          result     = 0;
    Byte          fresh      = 0;
    bool          isFloppy   = false;
    bool          isDataRead = false;
    bool          hasByte    = false;
    Disk2Drive  * drive      = nullptr;



    if (m_port != nullptr)
    {
        result = m_port->Access (offset, isWrite, value);
    }
    else
    {
        result = m_iwm->Access (offset, isWrite, value, m_builtInClock.GetNowNs());
    }

    isFloppy   = IsFloppyDriven();
    isDataRead = !isWrite && !m_iwm->IsQ6() && !m_iwm->IsWriting();

    m_lines.SelectDrive (m_iwm->GetDrive());
    m_lines.SetQ6       (m_iwm->IsQ6());
    m_lines.SetQ7       (m_iwm->IsWriting());

    if (isFloppy)
    {
        ReportSwitch (offset);
    }

    SyncMotor();

    drive = &m_lines.GetActive();

    if (isFloppy && isWrite && m_iwm->IsQ6() && m_iwm->IsWriting() && m_iwm->IsMotorSwitchOn())
    {
        drive->LoadWriteLatch (value, m_lines.IsMotorOn());
        m_recorder.NoteWrite (*drive, m_lines.GetActiveDrive(), value, m_lines.IsMotorOn());
    }

    if (!isFloppy || isDataRead)
    {
        hasByte = m_iwm->ConsumeFreshByte (fresh);
    }

    if (isFloppy && isDataRead && hasByte)
    {
        drive->GetEngine().CountReadNibble();
        m_recorder.NoteRead (*drive, m_lines.GetActiveDrive(), fresh, 0, m_clock.GetNow());
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmPort::TryPeek
//
//  Access's byte for a read: the IWM's, whatever device it drives. False
//  where the IWM cannot work it out.
//
////////////////////////////////////////////////////////////////////////////////

bool Disk2IwmPort::TryPeek (int offset, Byte & value) const
{
    value = 0;

    return m_iwm->TryPeekAccess (offset, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmPort::Tick
//
//  While a 5.25-inch drive is driven and enabled, its cells move with the
//  CPU, so its motor stops when the IWM's timer runs out. While another
//  device is driven, the port moves the IWM at each access and between
//  frames, since that device must catch up first. With no cycle source, the
//  IWM's time moves here.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2IwmPort::Tick (uint32_t cpuCycles)
{
    CycleClock  & clock = GetIwmClock();



    if (!m_clock.HasSource())
    {
        clock.Advance (cpuCycles);
    }

    if (m_iwm->IsEnabled() && IsFloppyDriven())
    {
        m_iwm->AdvanceTo (clock.GetNowNs());
    }

    SyncMotor();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmPort::Reset
//
////////////////////////////////////////////////////////////////////////////////

void Disk2IwmPort::Reset()
{
    m_buses[0].Restore (false, 0);
    m_buses[1].Restore (false, 0);
    m_iwm->Reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmPort::SaveState
//
//  Both drives' enables and cell remainders. A chain's IWM is in the port's
//  state section, and the one here, not in use then, is saved as it is.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2IwmPort::SaveState (StateWriter & writer) const
{
    m_builtInClock.SaveState (writer);
    m_builtInIwm.SaveState   (writer, m_builtInClock.GetLastNs());

    for (const Disk2IwmDriveBus & bus : m_buses)
    {
        writer.WriteBool   (bus.IsEnabled());
        writer.WriteUInt64 (bus.GetCarry());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmPort::LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Disk2IwmPort::LoadState (StateReader & reader)
{
    HRESULT   hr        = S_OK;
    bool      isEnabled = false;
    uint64_t  carry     = 0;



    m_builtInClock.LoadState (reader);

    hr = m_builtInIwm.LoadState (reader, m_builtInClock.GetLastNs());
    CHR (hr);

    for (Disk2IwmDriveBus & bus : m_buses)
    {
        reader.ReadBool   (isEnabled);
        reader.ReadUInt64 (carry);

        hr = reader.GetResult();
        CHR (hr);

        bus.Restore (isEnabled, carry);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmPort::SyncMotor
//
//  The motor runs while either drive is enabled. This runs after an access
//  rather than at each enable, since a drive select disables one drive
//  before it enables the other.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2IwmPort::SyncMotor()
{
    bool  isOn = m_buses[0].IsEnabled() || m_buses[1].IsEnabled();



    if (isOn && !m_lines.IsMotorOn())
    {
        m_lines.SetMotorOn (true);
        m_signals.OnMotorEngaged();
    }
    else if (!isOn && m_lines.IsMotorOn())
    {
        m_lines.SetMotorOn (false);

        for (Disk2Drive & drive : m_drives)
        {
            drive.EndRead();
        }

        m_signals.OnMotorDisengaged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmPort::ReportSwitch
//
//  The motor and drive select switches, for the event sinks.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2IwmPort::ReportSwitch (int offset)
{
    constexpr int  kMotorOff = 0x8;
    constexpr int  kMotorOn  = 0x9;
    constexpr int  kDrive1   = 0xA;
    constexpr int  kDrive2   = 0xB;



    if (offset == kMotorOff || offset == kMotorOn)
    {
        m_signals.OnMotorCommand (offset == kMotorOn);
    }
    else if (offset == kDrive1 || offset == kDrive2)
    {
        m_signals.OnDriveSelect (m_lines.GetActiveDrive());
    }
}
