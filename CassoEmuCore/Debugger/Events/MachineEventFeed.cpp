#include "Pch.h"

#include "Debugger/Events/MachineEventFeed.h"
#include "Debugger/DeviceEventText.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AttachToCaches
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::AttachToCaches (
    MachineHost    & machine,
    const Caches   & caches,
    const bool     * isRecording)
{
    ClearOutputs();

    m_diskCache   = caches.disk;
    m_inputCache  = caches.input;
    m_ioCaches    = caches.io;
    m_isRecording = (isRecording != nullptr) ? isRecording : &s_kAlways;
    m_starts      = &machine.GetStartMonitor();

    m_starts->Follow (m_isRecording);

    Attach (machine);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AttachToEntries
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::AttachToEntries (
    MachineHost    & machine,
    const Entries  & entries)
{
    ClearOutputs();

    m_diskOut  = entries.disk;
    m_inputOut = entries.input;
    m_ioOuts   = entries.io;

    Attach (machine);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Attach
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::Attach (MachineHost & machine)
{
    bool  isIo    = HasOutput (IoLogKind::Video) || HasOutput (IoLogKind::Sound) || HasOutput (IoLogKind::Memory);
    bool  isDrive = HasDiskOutput();
    bool  isComm  = false;



    //  The Apple ///'s memory registers, DAC and beeper report their events
    //  this way.
    for (IoLogKind kind : { IoLogKind::Serial, IoLogKind::Network, IoLogKind::Interrupt, IoLogKind::Device, IoLogKind::Memory, IoLogKind::Sound })
    {
        isComm = isComm || HasOutput (kind);
    }

    m_machine  = &machine;
    m_position = machine.GetRunner().GetPositionPtr();

    m_decoder.Seed (machine);
    m_decoder.GetFilter (m_ioFilter);

    machine.GetObserverWiring().AttachObservers ({ nullptr, this, isIo ? this : nullptr, isIo ? &m_ioFilter : nullptr, isComm ? this : nullptr,
                                                    isDrive ? this : nullptr, isDrive ? this : nullptr }, ObserverSlot::History);

    AttachDiskCards();
    AttachCpu();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearOutputs
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::ClearOutputs()
{
    m_diskCache   = nullptr;
    m_inputCache  = nullptr;
    m_diskOut     = nullptr;
    m_inputOut    = nullptr;
    m_ioCaches    = {};
    m_ioOuts      = {};
    m_isRecording = &s_kAlways;
    m_starts      = nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasOutput
//
////////////////////////////////////////////////////////////////////////////////

bool MachineEventFeed::HasOutput (IoLogKind kind) const
{
    size_t  index = static_cast<size_t> (kind);



    return m_ioCaches[index] != nullptr || m_ioOuts[index] != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCpuObservers
//
////////////////////////////////////////////////////////////////////////////////

CpuFetchObservers * MachineEventFeed::GetCpuObservers() const
{
    EmuCpu  * cpu = (m_machine != nullptr) ? m_machine->GetCpu() : nullptr;



    return (cpu != nullptr && cpu->GetCpu6502() != nullptr) ? &cpu->GetCpu6502()->GetFetchObservers() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AttachCpu
//
//  The CPU's calls to the pages with a DOS entry point, for the DOS log, and its
//  interrupts, for the interrupt log.
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::AttachCpu()
{
    static constexpr size_t                        kPageCount  = 0x100;
    static constexpr std::array<bool, kPageCount>  s_kNoPages  = {};
    static constexpr std::array<bool, kPageCount>  s_kDosPages = []
    {
        std::array<bool, kPageCount>  pages {};



        for (Byte page : DosCallDecoder::kPages)
        {
            pages[page] = true;
        }

        return pages;
    }();
    CpuFetchObservers                            * observers   = GetCpuObservers();
    bool                                           isDos       = HasOutput (IoLogKind::Dos);



    if (observers == nullptr || (!isDos && !HasOutput (IoLogKind::Interrupt)))
    {
        return;
    }

    observers->SetCallSink  (this, isDos ? s_kDosPages.data() : s_kNoPages.data());
    m_interrupts.Attach     (*m_machine, (m_starts != nullptr) ? m_starts->GetJumpPages() : nullptr);
    observers->SetJumpPages (m_interrupts.GetJumpPages());

    OnKeyframe();
}





////////////////////////////////////////////////////////////////////////////////
//
//  AttachDiskCards
//
//  The controllers are read from the machine each time, since a machine
//  switch replaces them.
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::AttachDiskCards()
{
    m_diskCards.clear();

    for (Disk2Controller * controller : m_machine->GetRefs().diskControllers)
    {
        m_diskCards.push_back (std::make_unique<DiskCardEvents> (*this, *controller));
        controller->SetEventSink (ObserverSlot::History, m_diskCards.back().get());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Detach
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::Detach (MachineHost & machine)
{
    machine.GetObserverWiring().AttachObservers ({}, ObserverSlot::History);
    m_diskCards.clear();

    if (GetCpuObservers() != nullptr)
    {
        GetCpuObservers()->SetCallSink (nullptr, nullptr);
    }

    if (m_starts != nullptr)
    {
        m_starts->Follow (nullptr);
    }

    m_machine  = nullptr;
    m_position = nullptr;
    ClearOutputs();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reseed
//
//  After the machine's state is replaced: a state loaded from a keyframe
//  selects each card's drive with no OnDriveSelect, so the drives are read
//  again.
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::Reseed()
{
    if (m_machine == nullptr)
    {
        return;
    }

    AttachDiskCards();

    m_decoder.Seed (*m_machine);

    OnKeyframe();
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnKeyframe
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnKeyframe()
{
    CpuFetchObservers  * observers = GetCpuObservers();



    m_decoder.ForgetReads();

    if (observers != nullptr && HasOutput (IoLogKind::Interrupt))
    {
        m_interrupts.Seed();
    }

    if (observers == nullptr || !HasOutput (IoLogKind::Dos))
    {
        return;
    }

    m_dosDecoder.Seed (*m_machine);
    UpdateReturnWatch();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmitDisk
//
//  A sector's bytes are copied once, into a block the entry shares.
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::EmitDisk (
    Disk2EventType                type,
    int                           slot,
    int                           drive,
    const Disk2Event::Payload   & payload,
    std::span<const Byte>         bytes)
{
    uint64_t                                  position = 0;
    uint64_t                                  cycle    = 0;
    Disk2Event                              * event    = nullptr;
    std::shared_ptr<const std::vector<Byte>>  data;



    if (m_starts != nullptr && type == Disk2EventType::DataRead)
    {
        m_starts->OnDiskRead (slot, drive);
    }

    if (m_machine == nullptr || !HasDiskOutput() || (m_diskOut == nullptr && !IsRecording()))
    {
        return;
    }

    position = m_machine->GetRunner().GetPosition();
    cycle    = m_machine->GetCpu()->GetTotalCycles();

    if (!bytes.empty())
    {
        data = std::make_shared<const std::vector<Byte>> (bytes.begin(), bytes.end());
    }

    if (m_diskOut != nullptr)
    {
        event = &m_diskOut->emplace_back (DebugEventEntryKind::Event, position, cycle, Disk2Event {}, std::move (data)).event;
    }
    else
    {
        event = &m_diskCache->AppendInPlace (position, cycle, std::move (data));
    }

    std::construct_at (event);

    event->category = EventCategory::Controller;
    event->type     = type;
    event->drive    = static_cast<int8_t> (drive);
    event->slot     = static_cast<uint8_t> (slot);
    event->cycle    = cycle;
    event->payload  = payload;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmitInput
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::EmitInput (
    InputEventType  type,
    Word            address,
    Byte            value,
    uint8_t         flags)
{
    uint64_t      position = 0;
    uint64_t      cycle    = 0;
    InputEvent  * event    = nullptr;



    if (m_machine == nullptr || (m_inputOut == nullptr && (m_inputCache == nullptr || !IsRecording())))
    {
        return;
    }

    position = m_machine->GetRunner().GetPosition();
    cycle    = m_machine->GetCpu()->GetTotalCycles();

    if (m_inputOut != nullptr)
    {
        event = &m_inputOut->emplace_back (DebugEventEntryKind::Event, position, cycle).event;
    }
    else
    {
        event = &m_inputCache->AppendInPlace (position, cycle);
    }

    std::construct_at (event);

    event->category           = InputEventCategory::Guest;
    event->type               = type;
    event->instruction        = *m_machine->GetCpu()->GetInstructionStartPtr();
    event->code               = IoEventDecoder::ReadCode (*m_machine, event->instruction);
    event->cycle              = cycle;
    event->payload.io.address = address;
    event->payload.io.value   = value;
    event->payload.io.flags   = flags;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmitIo
//
//  An entry goes to the log for its kind. What comes with it is copied once,
//  into a block the entry shares.
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::EmitIo (const IoEvent & event, std::span<const Byte> bytes)
{
    size_t                                    index    = static_cast<size_t> (IoEventLog::GetLog (event.kind));
    DebugEventCache<IoEvent>                * cache    = m_ioCaches[index];
    std::vector<IoEntry>                    * out      = m_ioOuts[index];
    uint64_t                                  position = *m_position;
    std::shared_ptr<const std::vector<Byte>>  data;



    if (out == nullptr && (cache == nullptr || !IsRecording()))
    {
        return;
    }

    if (!bytes.empty())
    {
        data = std::make_shared<const std::vector<Byte>> (bytes.begin(), bytes.end());
    }

    if (out != nullptr)
    {
        out->push_back (IoEntry { DebugEventEntryKind::Event, position, event.cycle, event, std::move (data) });
    }
    else
    {
        cache->Append (position, event.cycle, event, std::move (data));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmitSpeaker
//
//  A program can toggle the speaker every few cycles, so the entry is filled
//  in where the sound log stores it, with no copy.
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::EmitSpeaker (Word address)
{
    constexpr size_t            kSound = static_cast<size_t> (IoLogKind::Sound);
    DebugEventCache<IoEvent>  * cache  = m_ioCaches[kSound];



    if (m_ioOuts[kSound] != nullptr)
    {
        IoEvent  event;



        m_decoder.FillSpeaker (address, event);
        EmitIo (event);
    }
    else if (cache != nullptr && IsRecording())
    {
        m_decoder.FillSpeaker (address, cache->AppendInPlace (*m_position, m_decoder.GetCycle()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnKbdDataRead
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnKbdDataRead (Word address, Byte value, bool strobeSet)
{
    EmitInput (InputEventType::KbdDataRead, address, value, strobeSet ? InputEvent::kFlagStrobe : 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnKbdStrobe
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnKbdStrobe (Word address, Byte value, bool clearedStrobe)
{
    uint8_t  flags = clearedStrobe ? InputEvent::kFlagStrobe : 0;



    if ((value & 0x80) != 0)
    {
        flags |= InputEvent::kFlagAnyKeyDown;
    }

    EmitInput (InputEventType::KbdStrobe, address, value, flags);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnButtonRead
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnButtonRead (Word address, Byte value)
{
    EmitInput (InputEventType::ButtonRead, address, value, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnPaddleTrigger
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnPaddleTrigger (Word address)
{
    EmitInput (InputEventType::PaddleTrigger, address, 0, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnPaddleRead
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnPaddleRead (Word address, Byte value)
{
    EmitInput (InputEventType::PaddleRead, address, value, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnApple3KbPortRead
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnApple3KbPortRead (Word address, Byte value)
{
    EmitInput (InputEventType::Apple3KbPortRead, address, value, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnApple3SwitchRead
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnApple3SwitchRead (Word address, Byte value)
{
    EmitInput (InputEventType::Apple3SwitchRead, address, value, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnApple3AnalogRead
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnApple3AnalogRead (Word address, Byte value)
{
    EmitInput (InputEventType::Apple3AnalogRead, address, value, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnHostAutoRepeat
//
//  The History slot gets no host calls; these are empty.
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnHostAutoRepeat (Byte asciiChar)
{
    UNREFERENCED_PARAMETER (asciiChar);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnHostKeyDown
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnHostKeyDown (Byte asciiChar)
{
    UNREFERENCED_PARAMETER (asciiChar);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnHostKeyUp
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnHostKeyUp (Byte asciiChar)
{
    UNREFERENCED_PARAMETER (asciiChar);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnIoAccess
//
//  The decode follows every access, recording or not, so the video mode
//  and the card's ports are current when recording resumes.
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnIoAccess (Word address, Byte value, bool isWrite)
{
    if (m_machine == nullptr)
    {
        return;
    }

    if (IoEventLog::IsSpeaker (address))
    {
        EmitSpeaker (address);
        return;
    }

    m_decoder.Decode (*m_machine, address, value, isWrite, *this);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineEventFeed::AddEvent
//
////////////////////////////////////////////////////////////////////////////////

IoEvent * MachineEventFeed::AddEvent (IoEventKind kind, uint64_t cycle)
{
    size_t                      index = static_cast<size_t> (IoEventLog::GetLog (kind));
    DebugEventCache<IoEvent>  * cache = m_ioCaches[index];
    std::vector<IoEntry>      * out   = m_ioOuts[index];



    if (out != nullptr)
    {
        return &out->emplace_back (DebugEventEntryKind::Event, *m_position, cycle).event;
    }

    if (cache == nullptr || !IsRecording())
    {
        return nullptr;
    }

    return std::construct_at (&cache->AppendInPlace (*m_position, cycle));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineEventFeed::OnCommEvent
//
//  Stamped with the machine's cycle, which is the start of the instruction in
//  progress. An access inside the instruction ends an interrupt request, so
//  that is at the access's cycle. After the instruction the last access is
//  earlier than the machine's cycle.
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnCommEvent (
    const IoEvent          & event,
    std::span<const Byte>    bytes)
{
    IoEvent  stamped = event;



    if (m_machine == nullptr)
    {
        return;
    }

    if (event.kind != IoEventKind::InterruptOn || event.cycle == 0)
    {
        stamped.cycle = m_machine->GetCpu()->GetTotalCycles();
    }

    if (event.kind == IoEventKind::InterruptOff)
    {
        stamped.cycle = std::max (stamped.cycle, *m_machine->GetCpu()->GetBusCyclePtr());
    }

    if (DeviceEventText::HasInstruction (event))
    {
        stamped.block = *m_machine->GetCpu()->GetInstructionStartPtr();
        stamped.code  = IoEventDecoder::ReadCode (*m_machine, (Word) stamped.block);
    }

    EmitIo (stamped, bytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineEventFeed::OnBlockDeviceEvent
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnBlockDeviceEvent (const BlockDeviceEvent & event)
{
    constexpr uint32_t   kMaxCount = 0xFFFF;
    constexpr int        kNoDrive  = -1;
    Disk2Event::Payload  payload   = {};



    payload.block.block  = event.firstBlock;
    payload.block.count  = static_cast<uint16_t> (std::min (event.blockCount, kMaxCount));
    payload.block.unit   = event.unit;
    payload.block.kind   = event.kind;
    payload.block.op     = event.op;
    payload.block.result = event.result;

    if (m_starts != nullptr && event.op == BlockDeviceOp::Read)
    {
        m_starts->OnDiskRead (event.slot, event.unit);
    }

    EmitDisk (Disk2EventType::BlockDrive, event.slot, kNoDrive, payload, event.data);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineEventFeed::OnFloppy35Event
//
//  The disk log's rows for an insert and an eject are from the input journal,
//  which has the image's path.
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnFloppy35Event (const Floppy35Event & event)
{
    constexpr int        kNoSlot = 0;
    Disk2Event::Payload  payload = {};



    if (event.op == Floppy35Op::AddressMark || event.op == Floppy35Op::Insert || event.op == Floppy35Op::Eject)
    {
        return;
    }

    payload.floppy35.op     = event.op;
    payload.floppy35.track  = event.track;
    payload.floppy35.side   = event.side;
    payload.floppy35.sector = event.sector;

    EmitDisk (Disk2EventType::Floppy35, kNoSlot, event.drive, payload, event.data);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineEventFeed::OnCall
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnCall (Word target)
{
    if (m_starts != nullptr)
    {
        m_starts->OnCall (target);
        UpdateReturnWatch();
    }

    if (!m_dosDecoder.OnCall (*m_machine, target, m_dosCall))
    {
        return;
    }

    GetCpuObservers()->SetReturnWatch (true);

    OnCommEvent (m_dosCall.event, std::span<const Byte> (reinterpret_cast<const Byte *> (m_dosCall.text.data()), m_dosCall.text.size()));

    //  What a write is to write is in memory at the call.
    if (!m_dosCall.data.empty())
    {
        m_dosCall.event.control = static_cast<Byte> (m_dosCall.event.kind);
        m_dosCall.event.kind    = IoEventKind::DosData;

        OnCommEvent (m_dosCall.event, m_dosCall.data);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineEventFeed::OnReturn
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnReturn (Word pc)
{
    bool  isListed = m_dosDecoder.OnReturn (*m_machine, pc, m_dosCall);



    if (m_starts != nullptr)
    {
        m_starts->OnReturn (pc);
    }

    UpdateReturnWatch();

    if (isListed)
    {
        OnCommEvent (m_dosCall.event, m_dosCall.data);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineEventFeed::OnJump
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnJump (Word from, Word target)
{
    IoEvent  entry;



    if (HasOutput (IoLogKind::Interrupt) && m_interrupts.TryTakeJump (from, target, entry))
    {
        OnCommEvent (entry, {});
    }

    if (m_starts != nullptr && m_interrupts.IsStartJump (from, target))
    {
        m_starts->OnJump (from, target);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineEventFeed::UpdateReturnWatch
//
//  Returns matter only while a call one of the two decodes is in progress.
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::UpdateReturnWatch()
{
    GetCpuObservers()->SetReturnWatch (m_dosDecoder.IsPending() || (m_starts != nullptr && m_starts->IsPending()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineEventFeed::OnInterrupt
//
//  With only a DOS log, the feed has the CPU's calls and no use for its
//  interrupts.
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnInterrupt (Word pc, bool isNmi)
{
    if (HasOutput (IoLogKind::Interrupt))
    {
        OnCommEvent (m_interrupts.Take (pc, isNmi), {});
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineEventFeed::OnBreak
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnBreak (bool wasDisabled)
{
    if (HasOutput (IoLogKind::Interrupt))
    {
        OnCommEvent (m_interrupts.Break (wasDisabled), {});
    }

    if (m_starts != nullptr)
    {
        m_starts->OnBreak (*m_machine->GetCpu()->GetInstructionStartPtr());
        UpdateReturnWatch();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineEventFeed::OnInterruptReturn
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnInterruptReturn (bool wasDisabled, bool isDisabled)
{
    if (HasOutput (IoLogKind::Interrupt))
    {
        OnCommEvent (m_interrupts.Return (wasDisabled, isDisabled), {});
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineEventFeed::OnIrqMask
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnIrqMask (bool isDisabled)
{
    if (HasOutput (IoLogKind::Interrupt))
    {
        OnCommEvent (InterruptFeed::MakeMask (isDisabled), {});
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskEventProbe::Attach
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskEventProbe::Attach (
    MachineHost                               & machine,
    std::vector<DebugEventEntry<Disk2Event>>  & entries)
{
    m_feed.AttachToEntries (machine, { .disk = &entries });

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskEventProbe::Detach
//
////////////////////////////////////////////////////////////////////////////////

void DiskEventProbe::Detach (MachineHost & machine)
{
    m_feed.Detach (machine);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InputEventProbe::Attach
//
////////////////////////////////////////////////////////////////////////////////

HRESULT InputEventProbe::Attach (
    MachineHost                               & machine,
    std::vector<DebugEventEntry<InputEvent>>  & entries)
{
    m_feed.AttachToEntries (machine, { .input = &entries });

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InputEventProbe::Detach
//
////////////////////////////////////////////////////////////////////////////////

void InputEventProbe::Detach (MachineHost & machine)
{
    m_feed.Detach (machine);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventProbe::Attach
//
////////////////////////////////////////////////////////////////////////////////

HRESULT IoEventProbe::Attach (
    MachineHost                            & machine,
    std::vector<DebugEventEntry<IoEvent>>  & entries)
{
    MachineEventFeed::Entries  outputs;



    outputs.io[static_cast<size_t> (m_kind)] = &entries;

    m_feed.AttachToEntries (machine, outputs);

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventProbe::Detach
//
////////////////////////////////////////////////////////////////////////////////

void IoEventProbe::Detach (MachineHost & machine)
{
    m_feed.Detach (machine);
}
