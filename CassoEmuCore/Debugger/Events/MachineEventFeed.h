#pragma once

#include "Pch.h"

#include "CpuFetchObservers.h"
#include "Core/IIoAccessSink.h"
#include "Debugger/Events/DebugEventCache.h"
#include "Debugger/Events/DebugEventJob.h"
#include "Debugger/Events/DiskCardEvents.h"
#include "Debugger/Events/DosCallDecoder.h"
#include "Debugger/Events/ICommEventSink.h"
#include "Debugger/Events/IIoEventSource.h"
#include "Debugger/Events/InterruptFeed.h"
#include "Debugger/Events/IoEventDecoder.h"
#include "Debugger/IoEventLog.h"
#include "Devices/BlockDevice/IBlockDeviceEventSink.h"
#include "Devices/Floppy35/IFloppy35EventSink.h"
#include "Devices/IInputEventSink.h"
#include "Devices/InputEvent.h"
#include "Machines/Apple2/Common/Disk2Event.h"

class MachineHost;
class ProgramStartMonitor;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineEventFeed
//
//  A machine's disk, input and I/O feeds as debug events, from the
//  History slot: each call becomes a Disk2Event, an InputEvent, or an
//  IoEvent of the log for its kind (IoEventLog::GetLog), stamped with the
//  machine's position and cycle. IoEventDecoder makes the events of I/O
//  accesses, DosCallDecoder those of DOS calls, and the devices the rest.
//  The bus reports I/O to the feed, and the CPU its calls and interrupts,
//  only while it has somewhere for their events to go.
//
//  On the running machine the events go to the event caches, but only while
//  the recording test returns true, which the debugger makes true while the
//  machine is live and recording history: what the machine does in a replay
//  of history is not cached. On a machine replaying history the events go to
//  the entries of the stretch.
//
//  Each Disk II card has a DiskCardEvents, which adds the card's slot and
//  active drive to its events. The History slot reports the guest's reads
//  alone, so the input events are the guest's; the host's input comes from
//  the input journal.
//
////////////////////////////////////////////////////////////////////////////////

class MachineEventFeed : public IInputEventSink, public IIoAccessSink, public ICommEventSink,
                         public IBlockDeviceEventSink, public IFloppy35EventSink, public ICpuCallSink, public IIoEventWriter
{
public:
    using DiskEntry     = DebugEventEntry<Disk2Event>;
    using InputEntry    = DebugEventEntry<InputEvent>;
    using IoEntry       = DebugEventEntry<IoEvent>;

    //  Where each kind of event goes; a kind with none is dropped.
    struct Caches
    {
        DebugEventCache<Disk2Event>                          * disk  = nullptr;
        DebugEventCache<InputEvent>                          * input = nullptr;
        std::array<DebugEventCache<IoEvent> *, kIoLogCount>    io    = {};   // by IoLogKind
    };

    struct Entries
    {
        std::vector<DiskEntry>                           * disk  = nullptr;
        std::vector<InputEntry>                          * input = nullptr;
        std::array<std::vector<IoEntry> *, kIoLogCount>    io    = {};   // by IoLogKind
    };

    //  Every event reads isRecording, so it has to exist until Detach. With no
    //  flag, every event goes to its cache.
    void  AttachToCaches  (MachineHost & machine, const Caches & caches, const bool * isRecording);
    void  AttachToEntries (MachineHost & machine, const Entries & entries);
    void  Detach          (MachineHost & machine);

    //  The video mode, the memory map, the Mockingboard's ports and the DOS
    //  calls in progress are taken from the machine again, after its state was
    //  replaced without the accesses that made it.
    void  Reseed          ();

    //  The machine is at a keyframe: the DOS calls in progress are found as a
    //  replay from it finds them, so both make the same entries.
    void  OnKeyframe      ();

    //  An event of the Disk II card in a slot, from its DiskCardEvents, or of
    //  another drive.
    void  EmitDisk        (Disk2EventType type, int slot, int drive, const Disk2Event::Payload & payload, std::span<const Byte> bytes = {});

    // IInputEventSink: the History slot reports the guest's reads alone.
    void  OnKbdDataRead      (Word address, Byte value, bool strobeSet) override;
    void  OnKbdStrobe        (Word address, Byte value, bool clearedStrobe) override;
    void  OnButtonRead       (Word address, Byte value) override;
    void  OnPaddleTrigger    (Word address) override;
    void  OnPaddleRead       (Word address, Byte value) override;
    void  OnHostAutoRepeat   (Byte asciiChar) override;
    void  OnApple3KbPortRead (Word address, Byte value) override;
    void  OnApple3SwitchRead (Word address, Byte value) override;
    void  OnApple3AnalogRead (Word address, Byte value) override;
    void  OnHostKeyDown      (Byte asciiChar) override;
    void  OnHostKeyUp        (Byte asciiChar) override;

    // IIoAccessSink
    void  OnIoAccess       (Word address, Byte value, bool isWrite) override;

    // IIoEventWriter
    IoEvent *  AddEvent    (IoEventKind kind, uint64_t cycle) override;

    // ICommEventSink
    void  OnCommEvent      (const IoEvent & event, std::span<const Byte> bytes) override;

    // IBlockDeviceEventSink, IFloppy35EventSink: in the disk log with the
    // Disk II's. A 3.5-inch disk's address fields are left out; one passes the head for
    // each sector, whichever the program is looking for.
    void  OnBlockDeviceEvent (const BlockDeviceEvent & event) override;
    void  OnFloppy35Event    (const Floppy35Event & event)    override;

    // ICpuCallSink
    void  OnCall            (Word target) override;
    void  OnReturn          (Word pc) override;
    void  OnInterrupt       (Word pc, bool isNmi) override;
    void  OnJump            (Word from, Word target) override;
    void  OnIrqMask         (bool isDisabled) override;
    void  OnBreak           (bool wasDisabled) override;
    void  OnInterruptReturn (bool wasDisabled, bool isDisabled) override;

private:
    void                 Attach            (MachineHost & machine);
    void                 AttachDiskCards   ();
    void                 AttachCpu         ();
    void                 ClearOutputs      ();
    void                 UpdateReturnWatch ();
    bool                 HasOutput         (IoLogKind kind) const;
    bool                 HasDiskOutput     () const       { return m_diskCache != nullptr || m_diskOut != nullptr; }
    CpuFetchObservers  * GetCpuObservers   () const;
    bool                 IsRecording       () const { return *m_isRecording; }
    void                 EmitInput         (InputEventType type, Word address, Byte value, uint8_t flags);
    void                 EmitIo            (const IoEvent & event, std::span<const Byte> bytes = {});
    void                 EmitSpeaker       (Word address);

    static constexpr bool  s_kAlways = true;

    MachineHost                  * m_machine      = nullptr;
    const uint64_t               * m_position     = nullptr;
    DebugEventCache<Disk2Event>  * m_diskCache    = nullptr;
    DebugEventCache<InputEvent>  * m_inputCache   = nullptr;
    std::vector<DiskEntry>       * m_diskOut      = nullptr;
    std::vector<InputEntry>      * m_inputOut     = nullptr;
    const bool                   * m_isRecording  = &s_kAlways;
    ProgramStartMonitor          * m_starts       = nullptr;     // the running machine's
    IoEventDecoder                 m_decoder;
    IoAccessFilter                 m_ioFilter;
    DosCallDecoder                 m_dosDecoder;
    DosCallDecoder::Decoded        m_dosCall;

    InterruptFeed                  m_interrupts;

    std::array<DebugEventCache<IoEvent> *, kIoLogCount>  m_ioCaches = {};
    std::array<std::vector<IoEntry> *, kIoLogCount>      m_ioOuts   = {};

    std::vector<std::unique_ptr<DiskCardEvents>>  m_diskCards;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskEventProbe, InputEventProbe, IoEventProbe
//
//  The feed as a rebuild's probe, for one kind of event each, one of the I/O
//  logs for IoEventProbe. The read edges are part of the
//  keyframe a replay loads, so a replay reports the reads the running
//  machine reported after it; the I/O decode is seeded from the keyframe.
//
////////////////////////////////////////////////////////////////////////////////

class DiskEventProbe : public IDebugEventProbe<Disk2Event>
{
public:
    HRESULT  Attach (MachineHost & machine, std::vector<DebugEventEntry<Disk2Event>> & entries) override;
    void     Detach (MachineHost & machine) override;

private:
    MachineEventFeed  m_feed;
};


class InputEventProbe : public IDebugEventProbe<InputEvent>
{
public:
    HRESULT  Attach (MachineHost & machine, std::vector<DebugEventEntry<InputEvent>> & entries) override;
    void     Detach (MachineHost & machine) override;

private:
    MachineEventFeed  m_feed;
};


class IoEventProbe : public IDebugEventProbe<IoEvent>
{
public:
    explicit IoEventProbe (IoLogKind kind) : m_kind (kind) {}

    HRESULT  Attach (MachineHost & machine, std::vector<DebugEventEntry<IoEvent>> & entries) override;
    void     Detach (MachineHost & machine) override;

private:
    MachineEventFeed  m_feed;
    IoLogKind         m_kind = IoLogKind::Video;
};
