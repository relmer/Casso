#include "Pch.h"

#include "Apple3DiskController.h"
#include "Core/StateReader.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Core/StateWriter.h"
#include "Machines/Apple3/Apple3TimeBase.h"





static constexpr Word  s_kExternal2Off = 0xC0D0;
static constexpr Word  s_kExternal2On  = 0xC0D1;
static constexpr Word  s_kExternal1Off = 0xC0D2;
static constexpr Word  s_kExternal1On  = 0xC0D3;
static constexpr Word  s_kInternalOn   = 0xC0D4;
static constexpr Word  s_kInternalOff  = 0xC0D5;

static constexpr int   s_kDriveD2      = 2;
static constexpr int   s_kDriveD3      = 3;
static constexpr int   s_kDriveD4      = 4;
static constexpr int   s_kInternal     = 0;
static constexpr int   s_kExternalLine = 1;
static constexpr int   s_kNoDrive      = -1;
static constexpr Byte  s_kPhase1       = 0x02;

static constexpr uint16_t  s_kFirstWithExternals = 2;
static constexpr uint16_t  s_kFirstWithTicks     = 3;
static constexpr uint16_t  s_kFirstWithSyncPoint = 4;
static constexpr uint16_t  s_kFirstWithSwitches  = 5;
static constexpr uint32_t  s_kMaxEngineBytes      = 0x10000;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DiskController
//
//  The Disk II logic catches up to the disk cycle count at each access.
//
////////////////////////////////////////////////////////////////////////////////

Apple3DiskController::Apple3DiskController()
    : m_diskII (std::make_unique<Disk2Controller> (kDiskIiSlot))
{
    m_diskII->GetClock().SetSource (&m_diskCycles);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PowerOn
//
//  The Disk II logic's power cycle points both drives at their empty disks;
//  the caller binds the mounted disks again afterward. The external drives'
//  heads and rotation are cleared.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3DiskController::PowerOn (Prng & prng)
{
    m_diskII->PowerCycle (prng);

    for (External & external : m_externals)
    {
        external.quarterTrack = 0;
        external.engineState.clear();
    }

    m_connected          = 0;
    m_isInternalSelected = false;
    m_isExternal1        = false;
    m_isExternal2        = false;
    m_switches           = {};
    m_enabledDrive       = s_kNoDrive;
    m_hasRun             = false;

    ApplyDiskSwitches();

    m_diskII->GetSignals().SetReportedDrive (s_kExternalLine, 1 + m_connected);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
////////////////////////////////////////////////////////////////////////////////

void Apple3DiskController::Reset()
{
    m_diskII->SoftReset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsControllerAddress
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3DiskController::IsControllerAddress (Word address) const
{
    bool  isSelect   = address >= kFirstSelect   && address <= kLastSelect;
    bool  isRegister = address >= kFirstRegister && address <= kLastRegister;



    return isSelect || isRegister;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
//  A motor select latch changes on any access and reads the floating bus,
//  which the caller supplies; it reads 0 here.
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple3DiskController::Read (Word address)
{
    Byte  value  = 0;
    Byte  phases = m_diskII->GetLines().GetPhases();



    if (address >= kFirstSelect && address <= kLastSelect)
    {
        HandleSelect (address);
    }
    else if (address >= kFirstRegister && address <= kLastRegister)
    {
        CatchUpToAccess();
        value = m_diskII->Read (address);
        UpdateDiskSwitches ((~phases & m_diskII->GetLines().GetPhases() & s_kPhase1) != 0);
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Write
//
////////////////////////////////////////////////////////////////////////////////

void Apple3DiskController::Write (Word address, Byte value)
{
    Byte  phases = m_diskII->GetLines().GetPhases();



    if (address >= kFirstSelect && address <= kLastSelect)
    {
        HandleSelect (address);
    }
    else if (address >= kFirstRegister && address <= kLastRegister)
    {
        CatchUpToAccess();
        m_diskII->Write (address, value);
        UpdateDiskSwitches ((~phases & m_diskII->GetLines().GetPhases() & s_kPhase1) != 0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleSelect
//
////////////////////////////////////////////////////////////////////////////////

void Apple3DiskController::HandleSelect (Word address)
{
    switch (address)
    {
    case s_kExternal2Off: m_isExternal2        = false; break;
    case s_kExternal2On:  m_isExternal2        = true;  break;
    case s_kExternal1Off: m_isExternal1        = false; break;
    case s_kExternal1On:  m_isExternal1        = true;  break;
    case s_kInternalOn:   m_isInternalSelected = true;  break;
    case s_kInternalOff:  m_isInternalSelected = false; break;
    default:                                            break;
    }

    if (GetSelectedExternal() >= s_kDriveD2)
    {
        ConnectExternal (GetSelectedExternal() - s_kDriveD2);
    }

    UpdateDiskSwitches (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetApple2Mode
//
////////////////////////////////////////////////////////////////////////////////

void Apple3DiskController::SetApple2Mode (bool isApple2)
{
    if (isApple2 != m_isApple2)
    {
        m_isApple2 = isApple2;
        UpdateDiskSwitches (false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetEnabledDrive
//
//  Drive 0 to 3, or -1 for none. The motor timer, the I/O select and the
//  drive's motor select latch each have to select the drive. The Apple II
//  mode has no motor select latches.
//
////////////////////////////////////////////////////////////////////////////////

int Apple3DiskController::GetEnabledDrive() const
{
    const Disk2Lines  & lines = m_diskII->GetLines();
    int                 drive = s_kNoDrive;



    if (lines.IsMotorOn())
    {
        if (lines.GetActiveDrive() == s_kExternalLine)
        {
            drive = m_isApple2 ? 1 + m_connected : std::max (GetSelectedExternal() - 1, s_kNoDrive);
        }
        else if (m_isApple2 || m_isInternalSelected)
        {
            drive = s_kInternal;
        }
    }

    return drive;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteDiskChange
//
//  A disk that was in the drive when the power went on is not a change. The
//  real sensor doesn't move when a write protected disk comes out, but the
//  drive is empty then, and the next disk going in moves it.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3DiskController::NoteDiskChange (int drive)
{
    m_diskII->GetRecorder().NoteDiskChange (drive);

    if (m_hasRun)
    {
        m_switches[(size_t) drive].isSwitched   = true;
        m_switches[(size_t) drive].coveredUntil = m_diskCycles + kSensorCoveredCycles;
        ApplyDiskSwitches();
        UpdateDiskSwitches (false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateDiskSwitches
//
////////////////////////////////////////////////////////////////////////////////

void Apple3DiskController::UpdateDiskSwitches (bool hasPhase1Risen)
{
    int  drive = GetEnabledDrive();



    for (DiskSwitch & disk : m_switches)
    {
        if (disk.coveredUntil != 0 && m_diskCycles >= disk.coveredUntil)
        {
            disk.coveredUntil = 0;
            ApplyDiskSwitches();
        }
    }

    if (drive != m_enabledDrive)
    {
        if (m_enabledDrive != s_kNoDrive)
        {
            m_switches[(size_t) m_enabledDrive].isStepped = false;
        }

        m_enabledDrive = drive;
    }

    if (drive != s_kNoDrive)
    {
        DiskSwitch  & disk = m_switches[(size_t) drive];



        disk.isStepped = disk.isStepped || hasPhase1Risen;

        if (disk.isSwitched && (disk.isStepped || m_isApple2))
        {
            disk.isSwitched = false;
            ApplyDiskSwitches();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyDiskSwitches
//
//  Sets the read data gate and the sensor of the two drives on the Disk II
//  logic.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3DiskController::ApplyDiskSwitches()
{
    const DiskSwitch  & internal = m_switches[s_kInternal];
    const DiskSwitch  & external = m_switches[(size_t) (1 + m_connected)];



    m_diskII->GetDrive (s_kInternal).GetEngine().SetReadBlocked       (internal.isSwitched);
    m_diskII->GetDrive (s_kInternal).GetEngine().SetSensorCovered     (internal.coveredUntil != 0);
    m_diskII->GetDrive (s_kExternalLine).GetEngine().SetReadBlocked   (external.isSwitched);
    m_diskII->GetDrive (s_kExternalLine).GetEngine().SetSensorCovered (external.coveredUntil != 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetExternalDriveCount
//
////////////////////////////////////////////////////////////////////////////////

void Apple3DiskController::SetExternalDriveCount (int count)
{
    m_externalCount = std::clamp (count, 0, kMaxExternal);

    m_diskII->GetDrive (s_kExternalLine).SetExternalDisk ((m_connected < m_externalCount) ? m_externals[(size_t) m_connected].disk : nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDisk
//
//  An external drive's disk goes to the Disk II logic only while that drive
//  is connected.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3DiskController::SetDisk (int drive, DiskImage * disk)
{
    int  index = drive - 1;



    if (drive == s_kInternal)
    {
        m_diskII->GetDrive (s_kInternal).SetExternalDisk (disk);
        NoteDiskChange (drive);
    }
    else if (index >= 0 && index < kMaxExternal)
    {
        m_externals[(size_t) index].disk = disk;

        if (index == m_connected && index < m_externalCount)
        {
            m_diskII->GetDrive (s_kExternalLine).SetExternalDisk (disk);
        }

        NoteDiskChange (drive);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetRealSpeed
//
////////////////////////////////////////////////////////////////////////////////

void Apple3DiskController::SetRealSpeed (int drive, bool isOn)
{
    if (drive >= 0 && drive < kDriveCount)
    {
        m_isRealSpeed[(size_t) drive] = isOn;
    }

    if (drive == s_kInternal)
    {
        m_diskII->SetRealSpeed (s_kInternal, isOn);
    }
    else if (drive - 1 == m_connected)
    {
        m_diskII->SetRealSpeed (s_kExternalLine, isOn);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsRealSpeed
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3DiskController::IsRealSpeed (int drive) const
{
    return drive >= 0 && drive < kDriveCount && m_isRealSpeed[(size_t) drive];
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConnectExternal
//
//  Stores the connected drive's head and rotation, and puts the chosen
//  drive's back. A drive never connected starts at track 0 with the
//  rotation reset. The motor stays as the lines have it.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3DiskController::ConnectExternal (int index)
{
    Disk2Drive   & drive  = m_diskII->GetDrive (s_kExternalLine);
    External     & before = m_externals[(size_t) m_connected];
    External     & after  = m_externals[(size_t) index];
    StateWriter    writer;



    if (index == m_connected)
    {
        return;
    }

    before.quarterTrack = drive.GetQuarterTrack();
    before.readNibbles  = drive.GetEngine().GetReadNibbles();
    before.writeNibbles = drive.GetEngine().GetWriteNibbles();
    drive.GetEngine().SaveState (writer);
    before.engineState = writer.GetBytes();

    drive.SetExternalDisk (index < m_externalCount ? after.disk : nullptr);
    drive.SetQuarterTrack (after.quarterTrack);

    // The recent nibbles of the drive now connected follow a disk change, so a
    // field is not decoded across the swap.
    m_diskII->GetRecorder().NoteDiskChange (1 + index);

    if (after.engineState.empty())
    {
        drive.GetEngine().Reset();
        drive.GetEngine().SetDiskImage (drive.GetDisk());
    }
    else
    {
        StateReader  reader (after.engineState);
        HRESULT      hr = drive.GetEngine().LoadState (reader);



        IGNORE_RETURN_VALUE (hr, S_OK);
        drive.GetEngine().SetDiskImage (drive.GetDisk());
    }

    drive.GetEngine().SetMotorOn (m_diskII->GetLines().IsMotorOn());

    m_connected = index;
    ApplyDiskSwitches();
    m_diskII->SetRealSpeed (s_kExternalLine, m_isRealSpeed[(size_t) (1 + index)]);

    // The debugger's drive is the Apple /// drive: .D2 to .D4 are drives 1 to 3.
    m_diskII->GetSignals().SetReportedDrive (s_kExternalLine, 1 + index);

    if (m_diskII->GetLines().GetActiveDrive() == s_kExternalLine)
    {
        m_diskII->GetSignals().OnDriveSelect (s_kExternalLine);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSelectedExternal
//
////////////////////////////////////////////////////////////////////////////////

int Apple3DiskController::GetSelectedExternal() const
{
    int  drive = 0;



    if (m_isExternal1 && m_isExternal2)
    {
        drive = s_kDriveD4;
    }
    else if (m_isExternal1)
    {
        drive = s_kDriveD3;
    }
    else if (m_isExternal2)
    {
        drive = s_kDriveD2;
    }

    return drive;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDisk
//
////////////////////////////////////////////////////////////////////////////////

DiskImage * Apple3DiskController::GetDisk (int drive) const
{
    DiskImage  * disk = nullptr;



    if (drive == 0)
    {
        disk = m_diskII->GetDrive (0).GetDisk();
    }
    else if (drive > 0 && drive <= m_externalCount)
    {
        disk = m_externals[(size_t) (drive - 1)].disk;
    }

    return disk;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDriveActivity
//
////////////////////////////////////////////////////////////////////////////////

Apple3DiskController::DriveActivity Apple3DiskController::GetDriveActivity (int drive) const
{
    DriveActivity  activity;
    int            external = drive - 1;



    if (drive == 0 || external == m_connected)
    {
        const Disk2NibbleEngine  & engine = m_diskII->GetDrive ((drive == 0) ? 0 : s_kExternalLine).GetEngine();

        activity.isMotorOn    = engine.IsMotorOn();
        activity.quarterTrack = engine.GetCurrentTrack();
        activity.readNibbles  = engine.GetReadNibbles();
        activity.writeNibbles = engine.GetWriteNibbles();
    }
    else if (external >= 0 && external < kMaxExternal)
    {
        activity.quarterTrack = m_externals[(size_t) external].quarterTrack;
        activity.readNibbles  = m_externals[(size_t) external].readNibbles;
        activity.writeNibbles = m_externals[(size_t) external].writeNibbles;
    }

    return activity;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsWriting
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3DiskController::IsWriting (int drive) const
{
    bool  isConnected = drive == s_kInternal || (drive - 1 == m_connected && drive <= m_externalCount);



    return isConnected && m_diskII->IsWriting ((drive == s_kInternal) ? s_kInternal : s_kExternalLine);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncToTicks
//
//  Converts the ticks since the last call to disk cycles, keeping
//  the remainder, and runs the motor timers by them.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3DiskController::SyncToTicks (uint64_t ticks)
{
    uint64_t  before = m_diskCycles;



    if (ticks < m_lastTicks)
    {
        m_lastTicks = ticks;
        return;
    }

    m_syncedDiskCycles += (ticks - m_lastTicks) / kTicksPerCycle;
    m_lastTicks         = ticks - (ticks - m_lastTicks) % kTicksPerCycle;

    if (m_syncedDiskCycles > m_diskCycles)
    {
        m_diskCycles = m_syncedDiskCycles;
        m_hasRun     = true;
        m_diskII->Tick ((uint32_t) (m_diskCycles - before));
        UpdateDiskSwitches (false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CatchUpToAccess
//
//  Runs the Disk II logic on by the CPU cycles of the instruction so far,
//  from the last sync, which was at the instruction's start. The sync after
//  the instruction runs it the rest of the way.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3DiskController::CatchUpToAccess()
{
    uint64_t  elapsed = 0;
    uint64_t  target  = 0;



    if (m_busCycle == nullptr || m_instructionStart == nullptr || *m_busCycle < *m_instructionStart)
    {
        return;
    }

    elapsed = *m_busCycle - *m_instructionStart;
    target  = m_syncedDiskCycles + (m_isOneMhz ? elapsed : elapsed / 2);

    if (target > m_diskCycles)
    {
        m_diskII->Tick ((uint32_t) (target - m_diskCycles));
        m_diskCycles = target;
        UpdateDiskSwitches (false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
//  The latches and the clock counts, then the Disk II logic's section.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple3DiskController::SaveState (StateWriter & writer) const
{
    HRESULT  hr = S_OK;



    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteBool   (m_isInternalSelected);
    writer.WriteBool   (m_isExternal1);
    writer.WriteBool   (m_isExternal2);
    writer.WriteUInt64 (m_diskCycles);
    writer.WriteUInt64 (m_lastTicks);
    writer.WriteByte   ((Byte) m_connected);
    writer.WriteUInt64 (m_syncedDiskCycles);
    writer.WriteBool   (m_isOneMhz);

    for (const External & external : m_externals)
    {
        writer.WriteUInt32 ((uint32_t) external.quarterTrack);
        writer.WriteUInt32 ((uint32_t) external.engineState.size());
        writer.WriteBytes  (external.engineState.data(), external.engineState.size());
    }

    for (const DiskSwitch & disk : m_switches)
    {
        writer.WriteBool   (disk.isSwitched);
        writer.WriteBool   (disk.isStepped);
        writer.WriteUInt64 (disk.coveredUntil);
    }

    hr = m_diskII->SaveState (writer);
    CHR (hr);

    hr = writer.EndSection();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple3DiskController::LoadState (StateReader & reader)
{
    HRESULT   hr           = S_OK;
    uint16_t  version      = 0;
    Byte      connected    = 0;
    uint32_t  quarterTrack = 0;
    uint32_t  engineBytes  = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadBool   (m_isInternalSelected);
    reader.ReadBool   (m_isExternal1);
    reader.ReadBool   (m_isExternal2);
    reader.ReadUInt64 (m_diskCycles);
    reader.ReadUInt64 (m_lastTicks);

    // Before version 3, the count was master clock periods.
    if (version < s_kFirstWithTicks)
    {
        m_lastTicks = m_lastTicks * Apple3TimeBase::kTicksPerLine / Apple3TimeBase::kMasterPerLine;
    }

    m_syncedDiskCycles = m_diskCycles;

    if (version >= s_kFirstWithExternals)
    {
        reader.ReadByte (connected);
        CBREx (connected < kMaxExternal, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
        m_connected = connected;
        m_diskII->GetSignals().SetReportedDrive (s_kExternalLine, 1 + m_connected);

        // From version 4, the disk cycle count as of the last sync, which a
        // catch-up within an instruction can exceed, and the CPU's speed.
        if (version >= s_kFirstWithSyncPoint)
        {
            reader.ReadUInt64 (m_syncedDiskCycles);
            reader.ReadBool   (m_isOneMhz);
        }

        for (External & external : m_externals)
        {
            reader.ReadUInt32 (quarterTrack);
            reader.ReadUInt32 (engineBytes);
            CBREx (engineBytes <= s_kMaxEngineBytes, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

            external.quarterTrack = (int) quarterTrack;
            external.engineState.resize (engineBytes);
            reader.ReadBytes (external.engineState.data(), engineBytes);
        }
    }

    m_switches = {};

    if (version >= s_kFirstWithSwitches)
    {
        for (DiskSwitch & disk : m_switches)
        {
            reader.ReadBool   (disk.isSwitched);
            reader.ReadBool   (disk.isStepped);
            reader.ReadUInt64 (disk.coveredUntil);
        }
    }

    // Point the external line at the connected drive's disk, as ConnectExternal
    // does, before the Disk II logic's state restores the head and rotation.
    // Loaded over a running machine, the line can be on another drive's disk.
    m_diskII->GetDrive (s_kExternalLine).SetExternalDisk ((m_connected < m_externalCount) ? m_externals[(size_t) m_connected].disk : nullptr);

    hr = m_diskII->LoadState (reader);
    CHR (hr);

    // The mounted disks are bound again after a load, which is not a change.
    m_enabledDrive = GetEnabledDrive();
    m_hasRun       = false;
    ApplyDiskSwitches();

    hr = reader.EndSection();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DiskController::GetDiskHead
//
//  The panel's disk head graphic: the drive the select lines choose with the
//  head's phases and the motor, and each of the four drives' heads. A drive
//  with no head position yet is at track 0.
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticsDiskHead Apple3DiskController::GetDiskHead() const
{
    const Disk2Lines    & lines  = m_diskII->GetLines();
    int                   active = m_diskII->GetSignals().GetReportedDrive (lines.GetActiveDrive());
    DiagnosticsDiskHead   head;



    active = std::clamp (active, 0, kDriveCount - 1);

    for (int drive = 0; drive < kDriveCount; drive++)
    {
        head.quarterTracks[(size_t) drive] = std::max (0, GetDriveActivity (drive).quarterTrack);
    }

    head.quarterTrack    = head.quarterTracks[(size_t) active];
    head.maxQuarterTrack = Disk2Drive::kMaxQuarterTrack;
    head.phases          = lines.GetPhases();
    head.motorOn         = lines.IsMotorOn();
    head.drive           = active;
    head.driveCount      = kDriveCount;

    return head;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DiskController::GetDiagnostics
//
//  One group for each of the four drives, the select lines and the drive
//  they choose, then the Disk II logic's rows for the drive it has connected.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3DiskController::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    using P = IDiagnosticsProvider;

    DiagnosticsSnapshot  logic;
    DiagnosticsGroup     select { "Select lines", {} };
    int                  chosen = m_isInternalSelected ? 1 : GetSelectedExternal();



    select.rows.push_back (P::MakeTextRow ("Selected drive",    (chosen > 0) ? std::format ("Drive {}", chosen) : std::string ("none")));
    select.rows.push_back (P::MakeFlagRow ("Internal select",   m_isInternalSelected));
    select.rows.push_back (P::MakeFlagRow ("External select 1", m_isExternal1));
    select.rows.push_back (P::MakeFlagRow ("External select 2", m_isExternal2));
    snapshot.groups.push_back (std::move (select));

    for (int drive = 0; drive < kDriveCount; drive++)
    {
        DriveActivity     activity = GetDriveActivity (drive);
        const DiskImage * disk     = GetDisk (drive);
        bool              hasDisk  = disk != nullptr && disk->IsLoaded();
        DiagnosticsGroup  group    { std::format ("Drive {}", drive + 1), {} };



        group.rows.push_back (P::MakeFlagRow ("Present",        drive <= m_externalCount));
        group.rows.push_back (P::MakeTextRow ("Quarter track",  (activity.quarterTrack < 0) ? std::string ("?") : std::format ("{}", activity.quarterTrack)));
        group.rows.push_back (P::MakeFlagRow ("Motor",          activity.isMotorOn));
        group.rows.push_back (P::MakeFlagRow ("Disk in drive",  hasDisk));
        group.rows.push_back (P::MakeFlagRow ("Write protect",  hasDisk && disk->IsWriteProtected()));
        group.rows.push_back (P::MakeTextRow ("Nibbles read",    std::format ("{}", activity.readNibbles)));
        group.rows.push_back (P::MakeTextRow ("Nibbles written", std::format ("{}", activity.writeNibbles)));

        snapshot.groups.push_back (std::move (group));
    }

    m_diskII->GetDiagnostics (logic);

    for (DiagnosticsGroup & group : logic.groups)
    {
        if (group.title == "Drive")
        {
            group.title = "Connected drive";
        }

        snapshot.groups.push_back (std::move (group));
    }

    snapshot.visual = GetDiskHead();
}
