#pragma once

#include "Pch.h"

#include "Core/MachineConfig.h"
#include "Core/MemoryDevice.h"
#include "Core/ObserverSlots.h"
#include "Core/ThreadOwnership.h"
#include "Core/IMachineState.h"
#include "Debugger/IDiagnosticsProvider.h"
#include "Machines/Apple2/Common/Disk2CardSequencer.h"
#include "Machines/Apple2/Common/Disk2Clock.h"
#include "Machines/Apple2/Common/Disk2Drive.h"
#include "Machines/Apple2/Common/Disk2IwmPort.h"
#include "Machines/Apple2/Common/Disk2Lines.h"
#include "Machines/Apple2/Common/Disk2Recorder.h"
#include "Machines/Apple2/Common/Disk2Signals.h"

class IDisk2EventSink;
class IDiskPort;
class MemoryBus;





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2Controller
//
//  A Disk II controller in a slot, or the //c's disk port: its 16-byte page
//  of switches at $C0n0 to $C0nF, two drives, and the lines between them.
//  The switches go to the Disk II card's sequencer, or in IWM mode to the
//  //c's IWM; either front end sets the same lines and reports through the
//  same signals and recorder. The slot ROM is the MMU's, not the
//  controller's.
//
////////////////////////////////////////////////////////////////////////////////

class Disk2Controller : public MemoryDevice, public IDiagnosticsProvider, public IMachineState
{
public:
    static constexpr int  kDriveCount = Disk2Drive::kPerController;

    explicit Disk2Controller (int slot);

    Disk2Controller (const Disk2Controller &)             = delete;
    Disk2Controller & operator= (const Disk2Controller &) = delete;

    //  Which thread may use this controller: the disk store's, once the
    //  builder wires it, so the drive and its disks change hands together.
    //  Until then the controller checks a token of its own. The calling
    //  thread must hold both the current token and the new one.
    void  SetThreadOwnership (const ThreadOwnership & ownership);

    Byte  Read       (Word address) override;
    void  Write      (Word address, Byte value) override;
    bool  TryPeekIo  (Word address, Byte & value) override;
    Word  GetStart   () const override { return m_ioStart; }
    Word  GetEnd     () const override { return m_ioEnd; }
    void  Reset      () override;
    void  SoftReset  () override;
    void  PowerCycle (Prng & prng) override;

    // Cycle-driven advance: the CPU pumps the instruction's cycles.
    void  Tick (uint32_t cpuCycles);

    //  The cycles until a tick stops the motor or ends the idle window, with
    //  no access first. 0 for an IWM and during the spin-up, whose ticks
    //  can't be joined.
    uint32_t  GetCyclesToEvent () const;

    //  A disk change in a drive, noted in the recent nibbles and sent to the
    //  sinks. SetExternalDisk attaches a disk another object has, typically
    //  the disk store's, or the drive's empty one with nullptr; it sends
    //  nothing to the sinks, since the shell reports the change
    //  (Disk2Signals::OnDiskInserted).
    HRESULT  MountDisk       (int drive, const string & path);
    void     EjectDisk       (int drive);
    void     SetExternalDisk (int drive, DiskImage * external);

    // Attaches or detaches a drive. A detached drive's port reads as one with
    // no drive on it.
    void     SetDriveAttached (int drive, bool isAttached);

    // Sets a drive's faults for a test.
    void     SetDriveFaults   (int drive, const DriveFaultModel & faults) { GetDrive (drive).SetFaults (faults); }

    //  Sets the slot in the signals and in the address-mark watcher, which
    //  reports its marks through the same sinks. The one-argument form sets
    //  the panel's slot. Caller-owned; nullptr detaches.
    void  SetEventSink (IDisk2EventSink * sink) { SetEventSink (ObserverSlot::Panel, sink); }
    void  SetEventSink (ObserverSlot slot, IDisk2EventSink * sink);

    // Apple //c IWM mode: the switches go to the IWM, whose two drives are
    // this controller's, read and written a cell at a time. Off by default,
    // for a Disk II card.
    void  SetIwmMode (bool isIwm) { ASSERT_THREAD_OWNERSHIP (*m_ownership); m_iwmMode = isIwm; }
    bool  IsIwmMode  () const     { return m_iwmMode; }

    //  A chain on the //c's or //c Plus's disk port. The port has the IWM,
    //  and the controller's drives are the IWM's 5.25-inch drives through
    //  it. Caller-owned.
    void  SetPort (IDiskPort * port) { m_iwmPort.SetPort (port); }

    // The CPU's bus cycle, which each access runs the drives on to, and its
    // clock rate, for the IWM's time. nullptr for a test with no CPU, where
    // Tick runs the drives instead.
    void  SetCpuCycleSource (const uint64_t * cycleSource, uint32_t clockHz = kAppleCpuClock) noexcept;

    // Whether the guest accessed the controller's switches since the last
    // call, with a floppy enabled, its motor on, and the drive not set to
    // load at real speed. Clears the flag. It is polled once per slice, and a
    // load runs at Maximum while it is set.
    bool  ConsumeActivity     ()                       { bool was = m_hasActivity; m_hasActivity = false; return was; }
    void  SetRealSpeed        (int drive, bool isOn)   { ASSERT_THREAD_OWNERSHIP (*m_ownership); m_isRealSpeed[(size_t) std::clamp (drive, 0, kDriveCount - 1)] = isOn; }
    bool  IsRealSpeed         (int drive) const        { return m_isRealSpeed[(size_t) std::clamp (drive, 0, kDriveCount - 1)]; }

    //  Whether the guest is partway through a write to the drive's disk.
    bool  IsWriting           (int drive) const;

    int  GetSlot() const { return m_slot; }

    Disk2Drive                & GetDrive    (int drive)       { return m_drives[(size_t) std::clamp (drive, 0, kDriveCount - 1)]; }
    const Disk2Drive          & GetDrive    (int drive) const { return m_drives[(size_t) std::clamp (drive, 0, kDriveCount - 1)]; }
    Disk2Lines                & GetLines    ()                { return m_lines; }
    const Disk2Lines          & GetLines    () const          { return m_lines; }
    Disk2Signals              & GetSignals  ()                { return m_signals; }
    const Disk2Signals        & GetSignals  () const          { return m_signals; }
    Disk2Recorder             & GetRecorder ()                { return m_recorder; }
    const Disk2Recorder       & GetRecorder () const          { return m_recorder; }
    Disk2Clock                & GetClock    ()                { return m_clock; }
    const Disk2Clock          & GetClock    () const          { return m_clock; }
    Disk2CardSequencer        & GetCard     ()                { return m_card; }
    const Disk2CardSequencer  & GetCard     () const          { return m_card; }
    Disk2IwmPort              & GetIwmPort  ()                { return m_iwmPort; }
    const Disk2IwmPort        & GetIwmPort  () const          { return m_iwmPort; }

    // The Disk II panel: drive, motor, head, phase magnets and the read state.
    // The main card's id and title have no slot; a second card's have its slot.
    std::string  GetDiagnosticsId    () const override { return m_isSecondCard ? std::format ("disk-{}", m_slot) : "disk"; }
    std::string  GetDiagnosticsTitle () const override { return m_isSecondCard ? std::format ("Disk II, slot {}", m_slot) : "Disk II"; }
    void         SetIsSecondCard     (bool isSecond)     { m_isSecondCard = isSecond; }
    void         GetDiagnostics      (DiagnosticsSnapshot & snapshot) const override;

    // Drive lag: both drives read about 0.2% slower than nominal, so the
    // disk drifts against the CPU as a real drive does. On by default; off
    // for tests that count exact cycles at the nominal cell.
    void      SetDriveLag   (bool isOn);
    bool      IsDriveLagOn  () const { return m_isDriveLagOn; }
    uint32_t  GetIwmCellNs  () const;

    static unique_ptr<MemoryDevice> Create (const DeviceConfig & config, MemoryBus & bus);

    // IMachineState: the lines, both heads, the spin-up and spin-down
    // counters, the IWM mode register, the idle callback's window, the last
    // catch-up cycle, both engines, the watcher, the recent nibbles and the
    // IWM. The disks are not in this section: their media is saved through
    // DiskImage or DiskTrackSnapshot and must be loaded first. Sinks,
    // callbacks, the cycle source and the IWM-mode flag are wiring; the flag
    // is saved only to check it matches. A load doesn't fire a sink or a
    // callback.
    HRESULT  SaveState (StateWriter & writer) const override;
    HRESULT  LoadState (StateReader & reader) override;

    static constexpr uint32_t  kStateTag                 = IMachineState::MakeTag ('D', 'S', 'K', '2');
    static constexpr uint16_t  kStateVersion             = 7;
    static constexpr uint16_t  kWatcherStateVersion      = 2;   // the first with the watcher's section
    static constexpr uint16_t  kPerDriveHeadStateVersion = 3;   // the first with a head position per drive
    static constexpr uint16_t  kNibbleRecordStateVersion = 3;   // the first with the recent nibbles
    static constexpr uint16_t  kIwmStateVersion          = 6;   // the first with the //c's IWM
    static constexpr uint16_t  kArmReleaseStateVersion   = 7;   // the first with the head before the last phase went off
    static constexpr uint16_t  kFirstUnreleasedVersion   = 4;   // versions 4 and 5 had other IWM fields and were never released

private:
    static DiagnosticsGroup  MakeDriveGroup (const std::string & title, const Disk2Drive & drive);

    HRESULT  LoadParts      (StateReader & reader, uint16_t version, Byte quarterTrack);
    void     SaveRelease    (StateWriter & writer) const;
    HRESULT  LoadRelease    (StateReader & reader, Disk2Lines::ArmRelease & outRelease);
    void     NoteAccess     ();

    int   m_slot         = 0;
    bool  m_isSecondCard = false;
    Word  m_ioStart      = 0;
    Word  m_ioEnd        = 0;
    bool  m_iwmMode      = false;

    // Set by an access with the motor on; cleared by ConsumeActivity.
    std::array<bool, kDriveCount>  m_isRealSpeed = {};
    bool                           m_hasActivity = false;

    //  The lines, the card and the IWM port have references to the parts
    //  declared above them.
    Disk2Drives          m_drives;
    Disk2Signals         m_signals;
    Disk2Recorder        m_recorder;
    Disk2Clock           m_clock;
    Disk2Lines           m_lines    { m_drives, m_recorder, m_signals, m_clock };
    Disk2CardSequencer   m_card     { m_lines, m_drives, m_signals, m_recorder, m_clock };
    Disk2IwmPort         m_iwmPort  { m_lines, m_drives, m_signals, m_recorder, m_clock };

    //  The token checked at each guarded entry point: the controller's own
    //  until SetThreadOwnership points it at the disk store's.
    ThreadOwnership          m_ownOwnership;
    const ThreadOwnership *  m_ownership = &m_ownOwnership;

    // The drive lag: a Disk II engine adds one sequencer clock every 62
    // cells read. Disk2IwmDriveBus lengthens an IWM read cell to match.
    static constexpr int  kDriveLagCells = 62;

    bool                 m_isDriveLagOn = true;
};
