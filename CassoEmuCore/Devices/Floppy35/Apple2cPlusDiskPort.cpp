#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/Floppy35/Apple2cPlusDiskPort.h"
#include "Machines/Apple2/Apple2cPlus/MigChip.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cPlusDiskPort
//
////////////////////////////////////////////////////////////////////////////////

Apple2cPlusDiskPort::Apple2cPlusDiskPort()
{
    m_port.GetIwm().AttachDrive (0, &m_drives[0]);
    m_port.GetIwm().AttachDrive (1, &m_drives[1]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ~Apple2cPlusDiskPort
//
////////////////////////////////////////////////////////////////////////////////

Apple2cPlusDiskPort::~Apple2cPlusDiskPort() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  AdoptMig
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cPlusDiskPort::AdoptMig (std::unique_ptr<MigChip> mig)
{
    m_mig      = mig.get();
    m_ownedMig = std::move (mig);

    m_mig->SetIwmReset ([this] () { ResetIwm(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple2cPlusDiskPort::Read (Word address)
{
    return m_port.Access (address & kSwitchMask, false, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryPeekIo
//
//  The IWM's byte for the switch, with the drives left where they are.
//
////////////////////////////////////////////////////////////////////////////////

bool Apple2cPlusDiskPort::TryPeekIo (Word address, Byte & value)
{
    return m_port.GetIwm().TryPeekAccess (address & kSwitchMask, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Write
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cPlusDiskPort::Write (Word address, Byte value)
{
    m_port.Access (address & kSwitchMask, true, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AttachFloppies
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cPlusDiskPort::AttachFloppies (IDiskDriveBus & driveOne, IDiskDriveBus & driveTwo)
{
    m_floppies = { &driveOne, &driveTwo };
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsFloppyDriven
//
////////////////////////////////////////////////////////////////////////////////

bool Apple2cPlusDiskPort::IsFloppyDriven()
{
    int  drive = m_port.GetIwm().GetDrive();



    return IsFloppy (drive, GetDriven (drive));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetFloppy35EventSink
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cPlusDiskPort::SetFloppy35EventSink (IFloppy35EventSink * sink, ObserverSlot slot)
{
    m_internal.SetFloppy35EventSink (sink, slot);

    for (Sony35Drive & external : m_externals)
    {
        external.SetFloppy35EventSink (sink, slot);
    }

    m_port.SetFloppy35EventSink (sink, slot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsInternal
//
////////////////////////////////////////////////////////////////////////////////

bool Apple2cPlusDiskPort::IsInternal() const
{
    return m_mig != nullptr && m_mig->IsInternalOn();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDriven
//
//  What IWM drive `drive` (0 or 1) drives: the internal drive, an external
//  Apple 3.5 Drive, a 5.25-inch drive or the SmartPort bus.
//
//  A 5.25-inch drive has no 3.5 select input: that pin is ground on the Disk
//  IIc's connector. At startup, ROM 05 reads drive 1 with 3.5 select off; a
//  5.25-inch drive returns nibbles there, and only then does ROM 05 run the
//  slot 6 firmware. An Apple 3.5 Drive ahead of it on the chain is drive 1
//  while 3.5 select is on.
//
////////////////////////////////////////////////////////////////////////////////

IDiskDriveBus & Apple2cPlusDiskPort::GetDriven (int drive)
{
    IDiskDriveBus  * floppy = m_floppies[(size_t) drive];
    SmartPortBus   & bus    = m_port.GetBus();
    bool             hasBus = m_port.GetDriveCount() > 0 && (bus.IsEnabledAt (0) || bus.IsReset());



    if (drive == kInternalDrive && IsInternal())
    {
        return m_internal;
    }

    if (drive < m_externalCount && m_mig != nullptr && m_mig->IsSel35())
    {
        return m_externals[(size_t) drive];
    }

    if (drive < m_floppyCount && floppy != nullptr && !hasBus)
    {
        return *floppy;
    }

    return bus;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncHeads
//
//  The MIG's head select is each 3.5-inch drive's SEL line.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cPlusDiskPort::SyncHeads()
{
    if (m_mig == nullptr)
    {
        return;
    }

    m_internal.SetSel (m_mig->IsHeadOne());

    for (int i = 0; i < m_externalCount; i++)
    {
        m_externals[(size_t) i].SetSel (m_mig->IsHeadOne());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncEnables
//
//  The internal drive is enabled while the IWM enables drive 2 and the
//  MIG's internal drive is on; an Apple 3.5 Drive on the port while the IWM
//  enables its drive with 3.5 select on; a 5.25-inch drive while the IWM
//  enables its drive and it is connected.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cPlusDiskPort::SyncEnables()
{
    bool  internal = IsInternal();
    bool  sel35    = m_mig != nullptr && m_mig->IsSel35();



    m_internal.SetEnabled (m_iwmEnabled[kInternalDrive] && internal);

    for (int i = 0; i < m_externalCount; i++)
    {
        m_externals[(size_t) i].SetEnabled (m_iwmEnabled[(size_t) i] && sel35 && !(i == kInternalDrive && internal));
    }

    for (int i = 0; i < Iwm::kDrives; i++)
    {
        if (m_floppies[(size_t) i] != nullptr)
        {
            m_floppies[(size_t) i]->SetEnabled (m_iwmEnabled[(size_t) i] && IsFloppy (i, GetDriven (i)));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortDrive::Sync
//
//  A 5.25-inch drive newly driven gets the phases less those already on,
//  since turning a phase on steps its head.
//
////////////////////////////////////////////////////////////////////////////////

IDiskDriveBus & Apple2cPlusDiskPort::PortDrive::Sync()
{
    IDiskDriveBus            & driven = m_diskPort.GetDriven (m_drive);
    FloppyPhaseGate::Phases    phases = m_diskPort.m_phases;



    m_diskPort.SyncHeads();
    m_diskPort.SyncEnables();

    if (&driven != m_driven)
    {
        if (m_diskPort.IsFloppy (m_drive, driven))
        {
            m_diskPort.m_gates[(size_t) m_drive].Connect (phases);
            phases = m_diskPort.m_gates[(size_t) m_drive].Filter (phases);
        }

        driven.SetPhases (phases[0], phases[1], phases[2], phases[3]);
        m_driven = &driven;
    }

    return driven;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortDrive::SetPhases
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cPlusDiskPort::PortDrive::SetPhases (bool ph0, bool ph1, bool ph2, bool ph3)
{
    FloppyPhaseGate::Phases    phases = { ph0, ph1, ph2, ph3 };
    SmartPortBus             & bus    = m_diskPort.m_port.GetBus();
    IDiskDriveBus            * driven = &m_diskPort.GetDriven (m_drive);



    m_diskPort.m_phases = phases;

    //  The bus gets the phases first while it or a 5.25-inch drive has the
    //  port, since they can change which one has it.
    if (driven == &bus || m_diskPort.IsFloppy (m_drive, *driven))
    {
        bus.SetPhases (ph0, ph1, ph2, ph3);
    }

    driven = &Sync();

    if (m_diskPort.IsFloppy (m_drive, *driven))
    {
        phases = m_diskPort.m_gates[(size_t) m_drive].Filter (phases);
        driven->SetPhases (phases[0], phases[1], phases[2], phases[3]);
    }
    else if (driven != &bus)
    {
        driven->SetPhases (ph0, ph1, ph2, ph3);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortDrive::GetSense
//
////////////////////////////////////////////////////////////////////////////////

bool Apple2cPlusDiskPort::PortDrive::GetSense() const
{
    return m_diskPort.GetDriven (m_drive).GetSense();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortDrive::ReadCell
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple2cPlusDiskPort::PortDrive::ReadCell (uint64_t cellEndNs)
{
    return Sync().ReadCell (cellEndNs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortDrive::WriteCell
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cPlusDiskPort::PortDrive::WriteCell (Byte bit, uint64_t cellEndNs)
{
    IDiskDriveBus  & driven = m_diskPort.GetDriven (m_drive);



    driven.WriteCell (bit, cellEndNs);

    if (m_diskPort.IsFloppy (m_drive, driven))
    {
        m_diskPort.m_port.GetBus().WriteCell (bit, cellEndNs);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortDrive::Advance
//
//  Time passes for the 3.5-inch drives at this drive's place, driven or
//  not, so a motor spins down and a step finishes.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cPlusDiskPort::PortDrive::Advance (uint64_t elapsedNs)
{
    if (m_drive == kInternalDrive)
    {
        m_diskPort.m_internal.Advance (elapsedNs);
    }

    if (m_drive < m_diskPort.m_externalCount)
    {
        m_diskPort.m_externals[(size_t) m_drive].Advance (elapsedNs);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortDrive::GetCellNs
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Apple2cPlusDiskPort::PortDrive::GetCellNs() const
{
    return m_diskPort.GetDriven (m_drive).GetCellNs();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortDrive::GetQuietUntil
//
//  The heads are brought to the MIG's head select first, as a read brings
//  them, since a side the disk doesn't have reads 0.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t Apple2cPlusDiskPort::PortDrive::GetQuietUntil() const
{
    m_diskPort.SyncHeads();

    return m_diskPort.GetDriven (m_drive).GetQuietUntil();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PortDrive::SetEnabled
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cPlusDiskPort::PortDrive::SetEnabled (bool isEnabled)
{
    m_diskPort.m_iwmEnabled[(size_t) m_drive] = isEnabled;
    m_diskPort.SyncEnables();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cPlusDiskPort::GetReplayMedia
//
//  The internal drive, the external drives, then the chain.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cPlusDiskPort::GetReplayMedia (std::vector<IReplayMedia *> & outDrives)
{
    int     drive = 0;
    size_t  i     = 0;



    outDrives.push_back (&m_internal);

    for (drive = 0; drive < kMaxExternal; drive++)
    {
        outDrives.push_back (&m_externals[(size_t) drive]);
    }

    for (i = 0; i < m_port.GetDriveCount(); i++)
    {
        outDrives.push_back (&m_port.GetDrive (i).GetMechanism());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cPlusDiskPort::SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple2cPlusDiskPort::SaveState (StateWriter & writer) const
{
    HRESULT  hr = S_OK;



    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteBool (m_mig != nullptr);

    if (m_mig != nullptr)
    {
        m_mig->SaveState (writer);
    }

    hr = m_port.SaveState (writer);
    CHR (hr);

    hr = m_internal.SaveState (writer);
    CHR (hr);

    for (const Sony35Drive & external : m_externals)
    {
        hr = external.SaveState (writer);
        CHR (hr);
    }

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
//  Apple2cPlusDiskPort::LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple2cPlusDiskPort::LoadState (StateReader & reader)
{
    HRESULT                  hr       = S_OK;
    uint16_t                 version  = 0;
    bool                     hasMig   = false;
    Byte                     drivenId = 0;
    FloppyPhaseGate::Phases  ignored  = {};



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    CBREx (version >= kOldestStateVersion, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    reader.ReadBool (hasMig);
    CBREx (hasMig == (m_mig != nullptr), HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (m_mig != nullptr)
    {
        hr = m_mig->LoadState (reader);
        CHR (hr);
    }

    hr = m_port.LoadState (reader);
    CHR (hr);

    hr = m_internal.LoadState (reader);
    CHR (hr);

    for (Sony35Drive & external : m_externals)
    {
        hr = external.LoadState (reader);
        CHR (hr);
    }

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

Byte Apple2cPlusDiskPort::PortDrive::GetDrivenId() const
{
    Byte  id = kDrivenChain;



    if (m_driven == nullptr)
    {
        id = kDrivenNone;
    }
    else if (m_driven == &m_diskPort.m_internal)
    {
        id = kDrivenInternal;
    }
    else if (m_driven == &m_diskPort.m_externals[(size_t) m_drive])
    {
        id = kDrivenExternal;
    }
    else if (m_diskPort.IsFloppy (m_drive, *m_driven))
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

HRESULT Apple2cPlusDiskPort::PortDrive::SetDrivenId (Byte id)
{
    HRESULT          hr     = S_OK;
    IDiskDriveBus  * floppy = m_diskPort.m_floppies[(size_t) m_drive];



    CBREx (id <= kDrivenFloppy,                      HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (id != kDrivenFloppy || floppy != nullptr, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    switch (id)
    {
        case kDrivenNone:     m_driven = nullptr;                                         break;
        case kDrivenInternal: m_driven = &m_diskPort.m_internal;                          break;
        case kDrivenExternal: m_driven = &m_diskPort.m_externals[(size_t) m_drive];       break;
        case kDrivenFloppy:   m_driven = floppy;                                          break;
        default:              m_driven = &m_diskPort.m_port.GetBus();                     break;
    }

Error:
    return hr;
}
