#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/Floppy35/Apple2cSmartPort.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cSmartPort
//
////////////////////////////////////////////////////////////////////////////////

Apple2cSmartPort::Apple2cSmartPort (bool hasFloppyAfter) : m_hasFloppyAfter (hasFloppyAfter)
{
    m_port.GetIwm().AttachDrive (0, &m_drives[0]);
    m_port.GetIwm().AttachDrive (1, &m_drives[1]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AttachFloppies
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cSmartPort::AttachFloppies (IDiskDriveBus & driveOne, IDiskDriveBus & driveTwo)
{
    m_floppies = { &driveOne, &driveTwo };
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsFloppyDriven
//
////////////////////////////////////////////////////////////////////////////////

bool Apple2cSmartPort::IsFloppyDriven()
{
    int  drive = m_port.GetIwm().GetDrive();



    return IsFloppy (drive, GetDriven (drive));
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDriven
//
//  What IWM drive `drive` (0 or 1) is connected to: drive 1 to the built-in
//  drive, and drive 2 to the bus while it has the port.
//
////////////////////////////////////////////////////////////////////////////////

IDiskDriveBus & Apple2cSmartPort::GetDriven (int drive)
{
    IDiskDriveBus  * floppy = m_floppies[(size_t) drive];
    SmartPortBus   & bus    = m_port.GetBus();
    bool             isBus  = m_port.GetDriveCount() > 0 && (!m_hasFloppyAfter || bus.IsEnabledAt (0) || bus.IsReset());



    if (floppy == nullptr || (drive == kDriveTwo && isBus))
    {
        return bus;
    }

    return *floppy;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncEnables
//
//  A 5.25-inch drive is enabled while the IWM enables its drive and it is
//  connected.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cSmartPort::SyncEnables()
{
    for (int drive = 0; drive < Iwm::kDrives; drive++)
    {
        IDiskDriveBus  * floppy = m_floppies[(size_t) drive];



        if (floppy != nullptr)
        {
            floppy->SetEnabled (m_iwmEnabled[(size_t) drive] && IsFloppy (drive, GetDriven (drive)));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortDrive::Sync
//
//  A 5.25-inch drive newly connected gets the phases, less those already on.
//
////////////////////////////////////////////////////////////////////////////////

IDiskDriveBus & Apple2cSmartPort::PortDrive::Sync()
{
    IDiskDriveBus            & driven = m_smartPort.GetDriven (m_drive);
    FloppyPhaseGate          & gate   = m_smartPort.m_gates[(size_t) m_drive];
    FloppyPhaseGate::Phases    phases = {};



    if (&driven != m_driven)
    {
        m_driven = &driven;

        if (m_smartPort.IsFloppy (m_drive, driven))
        {
            gate.Connect (m_smartPort.m_phases);
            phases = gate.Filter (m_smartPort.m_phases);
            driven.SetPhases (phases[0], phases[1], phases[2], phases[3]);
        }

        m_smartPort.SyncEnables();
    }

    return driven;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortDrive::SetPhases
//
//  The bus gets the phases first, since they can change whether it has the
//  port.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cSmartPort::PortDrive::SetPhases (bool ph0, bool ph1, bool ph2, bool ph3)
{
    FloppyPhaseGate::Phases    phases = { ph0, ph1, ph2, ph3 };
    IDiskDriveBus            * driven = nullptr;



    m_smartPort.m_phases = phases;
    m_smartPort.m_port.GetBus().SetPhases (ph0, ph1, ph2, ph3);

    driven = &Sync();

    if (m_smartPort.IsFloppy (m_drive, *driven))
    {
        phases = m_smartPort.m_gates[(size_t) m_drive].Filter (phases);
        driven->SetPhases (phases[0], phases[1], phases[2], phases[3]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortDrive::GetSense
//
////////////////////////////////////////////////////////////////////////////////

bool Apple2cSmartPort::PortDrive::GetSense() const
{
    return m_smartPort.GetDriven (m_drive).GetSense();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortDrive::ReadCell
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple2cSmartPort::PortDrive::ReadCell (uint64_t cellEndNs)
{
    return Sync().ReadCell (cellEndNs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortDrive::WriteCell
//
//  A cell written to a 5.25-inch drive goes on the bus too.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cSmartPort::PortDrive::WriteCell (Byte bit, uint64_t cellEndNs)
{
    IDiskDriveBus  & driven = Sync();



    driven.WriteCell (bit, cellEndNs);

    if (m_smartPort.IsFloppy (m_drive, driven))
    {
        m_smartPort.m_port.GetBus().WriteCell (bit, cellEndNs);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortDrive::Advance
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cSmartPort::PortDrive::Advance (uint64_t elapsedNs)
{
    m_smartPort.GetDriven (m_drive).Advance (elapsedNs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortDrive::GetCellNs
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Apple2cSmartPort::PortDrive::GetCellNs() const
{
    return m_smartPort.GetDriven (m_drive).GetCellNs();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortDrive::GetQuietUntil
//
////////////////////////////////////////////////////////////////////////////////

uint64_t Apple2cSmartPort::PortDrive::GetQuietUntil() const
{
    return m_smartPort.GetDriven (m_drive).GetQuietUntil();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortDrive::SetEnabled
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cSmartPort::PortDrive::SetEnabled (bool isEnabled)
{
    m_smartPort.m_iwmEnabled[(size_t) m_drive] = isEnabled;
    m_smartPort.SyncEnables();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cSmartPort::GetReplayMedia
//
//  Each UniDisk 3.5 on the chain.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cSmartPort::GetReplayMedia (std::vector<IReplayMedia *> & outDrives)
{
    size_t  i = 0;



    for (i = 0; i < m_port.GetDriveCount(); i++)
    {
        outDrives.push_back (&m_port.GetDrive (i).GetMechanism());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cSmartPort::SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple2cSmartPort::SaveState (StateWriter & writer) const
{
    HRESULT  hr = S_OK;



    writer.BeginSection (kStateTag, kStateVersion);

    hr = m_port.SaveState (writer);
    CHR (hr);

    for (const PortDrive & drive : m_drives)
    {
        writer.WriteByte (drive.GetDrivenId());
    }

    for (bool phase : m_phases)
    {
        writer.WriteBool (phase);
    }

    for (bool enabled : m_iwmEnabled)
    {
        writer.WriteBool (enabled);
    }

    for (const FloppyPhaseGate & gate : m_gates)
    {
        for (bool ignored : gate.GetIgnored())
        {
            writer.WriteBool (ignored);
        }
    }

    hr = writer.EndSection();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cSmartPort::LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple2cSmartPort::LoadState (StateReader & reader)
{
    HRESULT                  hr       = S_OK;
    uint16_t                 version  = 0;
    Byte                     drivenId = 0;
    FloppyPhaseGate::Phases  ignored  = {};



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    CBREx (version >= kOldestStateVersion, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = m_port.LoadState (reader);
    CHR (hr);

    for (PortDrive & drive : m_drives)
    {
        reader.ReadByte (drivenId);

        hr = reader.GetResult();
        CHR (hr);

        hr = drive.SetDrivenId (drivenId);
        CHR (hr);
    }

    for (bool & phase : m_phases)
    {
        reader.ReadBool (phase);
    }

    for (bool & enabled : m_iwmEnabled)
    {
        reader.ReadBool (enabled);
    }

    for (FloppyPhaseGate & gate : m_gates)
    {
        for (bool & phase : ignored)
        {
            reader.ReadBool (phase);
        }

        gate.Connect (ignored);
    }

    hr = reader.EndSection();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortDrive::GetDrivenId
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple2cSmartPort::PortDrive::GetDrivenId() const
{
    Byte  id = kDrivenBus;



    if (m_driven == nullptr)
    {
        id = kDrivenNone;
    }
    else if (m_smartPort.IsFloppy (m_drive, *m_driven))
    {
        id = kDrivenFloppy;
    }

    return id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortDrive::SetDrivenId
//
//  An ID that isn't one GetDrivenId returns is bad data, and so is a
//  5.25-inch drive on a port with none attached.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple2cSmartPort::PortDrive::SetDrivenId (Byte id)
{
    HRESULT          hr     = S_OK;
    IDiskDriveBus  * floppy = m_smartPort.m_floppies[(size_t) m_drive];



    CBREx (id <= kDrivenFloppy,                      HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (id != kDrivenFloppy || floppy != nullptr, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    switch (id)
    {
        case kDrivenNone:   m_driven = nullptr;                        break;
        case kDrivenFloppy: m_driven = floppy;                         break;
        default:            m_driven = &m_smartPort.m_port.GetBus();   break;
    }

Error:
    return hr;
}
