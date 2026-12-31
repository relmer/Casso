#include "Pch.h"

#include "Machines/Apple2/Common/Disk2IwmDriveBus.h"
#include "Machines/Apple2/Common/Disk2Drive.h"
#include "Machines/Apple2/Common/Disk2IwmPort.h"
#include "Machines/Apple2/Common/Disk2Lines.h"
#include "Devices/Floppy35/Iwm.h"




static constexpr uint64_t  s_kNsPerSec = 1'000'000'000;





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmDriveBus::Disk2IwmDriveBus
//
////////////////////////////////////////////////////////////////////////////////

Disk2IwmDriveBus::Disk2IwmDriveBus (Disk2Lines & lines, Disk2Drive & drive, const Disk2IwmPort & port, int index) :
    m_lines (lines),
    m_drive (drive),
    m_port  (port),
    m_index (index)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmDriveBus::GetCellNs
//
//  Four CPU cycles at the IWM clock's rate, rounded down, the quotient plus
//  a nanosecond when this cell's remainder completes one. A read cell is
//  longer by the drive lag. The value is the same until the cell ends,
//  since the IWM calls this more than once per cell.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Disk2IwmDriveBus::GetCellNs() const
{
    uint64_t                 hz        = m_port.GetClockHz();
    uint64_t                 cellNs    = Disk2NibbleEngine::kCyclesPerBit * s_kNsPerSec / hz;
    uint64_t                 remainder = Disk2NibbleEngine::kCyclesPerBit * s_kNsPerSec % hz;
    bool                     isReading = !m_port.GetIwm().IsWriting();
    bool                     isLagging = m_isDriveLagOn && isReading;
    const DriveFaultModel  & faults    = m_drive.GetFaults();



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
        cellNs += kLagNs;
    }

    return static_cast<uint32_t> (cellNs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmDriveBus::EndCell
//
//  Adds the cell's remainder to the sum of remainders, and subtracts the
//  clock rate once the sum is at least the clock rate.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2IwmDriveBus::EndCell()
{
    uint64_t  hz = m_port.GetClockHz();



    m_carry += Disk2NibbleEngine::kCyclesPerBit * s_kNsPerSec % hz;

    if (m_carry >= hz)
    {
        m_carry -= hz;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmDriveBus::SetPhases
//
//  The IWM sets the phases of the drive it selected, so the drive becomes
//  the controller's selected one, and each phase that changed steps its
//  head.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2IwmDriveBus::SetPhases (bool ph0, bool ph1, bool ph2, bool ph3)
{
    uint8_t  phases = static_cast<uint8_t> ((ph0 ? 1 : 0) | (ph1 ? 2 : 0) | (ph2 ? 4 : 0) | (ph3 ? 8 : 0));



    m_lines.SelectDrive (m_index);
    m_lines.SetPhases (phases);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmDriveBus::GetSense
//
////////////////////////////////////////////////////////////////////////////////

bool Disk2IwmDriveBus::GetSense() const
{
    return m_drive.IsWriteProtected();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmDriveBus::ReadCell
//
////////////////////////////////////////////////////////////////////////////////

Byte Disk2IwmDriveBus::ReadCell (uint64_t cellEndNs)
{
    UNREFERENCED_PARAMETER (cellEndNs);

    EndCell();

    if (m_drive.IsDetached())
    {
        return 0;
    }

    return m_drive.GetEngine().StepCell (false, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmDriveBus::WriteCell
//
////////////////////////////////////////////////////////////////////////////////

void Disk2IwmDriveBus::WriteCell (Byte bit, uint64_t cellEndNs)
{
    UNREFERENCED_PARAMETER (cellEndNs);

    EndCell();

    (void) m_drive.GetEngine().StepCell (true, bit);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2IwmDriveBus::SetEnabled
//
////////////////////////////////////////////////////////////////////////////////

void Disk2IwmDriveBus::SetEnabled (bool isEnabled)
{
    //  The cells start at the enable, so the remainders do too.
    if (isEnabled && !m_isEnabled)
    {
        m_carry = 0;
    }

    m_isEnabled = isEnabled;
    m_drive.GetEngine().SetMotorOn (isEnabled);
}
