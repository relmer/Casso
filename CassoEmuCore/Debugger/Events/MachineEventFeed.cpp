#include "Pch.h"

#include "Debugger/Events/MachineEventFeed.h"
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
    m_diskCache   = caches.disk;
    m_inputCache  = caches.input;
    m_videoCache   = caches.video;
    m_soundCache   = caches.sound;
    m_serialCache  = caches.serial;
    m_networkCache = caches.network;
    m_diskOut      = nullptr;
    m_inputOut     = nullptr;
    m_videoOut     = nullptr;
    m_soundOut     = nullptr;
    m_serialOut    = nullptr;
    m_networkOut   = nullptr;
    m_isRecording  = (isRecording != nullptr) ? isRecording : &s_kAlways;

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
    m_diskCache   = nullptr;
    m_inputCache  = nullptr;
    m_videoCache   = nullptr;
    m_soundCache   = nullptr;
    m_serialCache  = nullptr;
    m_networkCache = nullptr;
    m_diskOut      = entries.disk;
    m_inputOut     = entries.input;
    m_videoOut     = entries.video;
    m_soundOut     = entries.sound;
    m_serialOut    = entries.serial;
    m_networkOut   = entries.network;
    m_isRecording  = &s_kAlways;

    Attach (machine);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Attach
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::Attach (MachineHost & machine)
{
    bool  isIo   = m_videoCache != nullptr || m_soundCache != nullptr || m_videoOut != nullptr || m_soundOut != nullptr;
    bool  isComm = m_serialCache != nullptr || m_networkCache != nullptr || m_serialOut != nullptr || m_networkOut != nullptr;



    m_machine  = &machine;
    m_position = machine.GetRunner().GetPositionPtr();

    m_decoder.Seed (machine);
    m_decoder.GetFilter (m_ioFilter);

    machine.GetObserverWiring().AttachObservers ({ nullptr, this, isIo ? this : nullptr, isIo ? &m_ioFilter : nullptr, isComm ? this : nullptr }, ObserverSlot::History);

    AttachDiskCards();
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

    m_machine     = nullptr;
    m_position    = nullptr;
    m_diskCache   = nullptr;
    m_inputCache  = nullptr;
    m_videoCache   = nullptr;
    m_soundCache   = nullptr;
    m_serialCache  = nullptr;
    m_networkCache = nullptr;
    m_diskOut      = nullptr;
    m_inputOut     = nullptr;
    m_videoOut     = nullptr;
    m_soundOut     = nullptr;
    m_serialOut    = nullptr;
    m_networkOut   = nullptr;
    m_isRecording  = &s_kAlways;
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
    Disk2Event                                event    = {};
    std::shared_ptr<const std::vector<Byte>>  data;



    if (m_machine == nullptr || (m_diskCache == nullptr && m_diskOut == nullptr))
    {
        return;
    }

    position = m_machine->GetRunner().GetPosition();
    cycle    = m_machine->GetCpu()->GetTotalCycles();

    event.category = EventCategory::Controller;
    event.type     = type;
    event.drive    = static_cast<int8_t> (drive);
    event.slot     = static_cast<uint8_t> (slot);
    event.cycle    = cycle;
    event.payload  = payload;

    if (m_diskOut == nullptr && !IsRecording())
    {
        return;
    }

    if (!bytes.empty())
    {
        data = std::make_shared<const std::vector<Byte>> (bytes.begin(), bytes.end());
    }

    if (m_diskOut != nullptr)
    {
        m_diskOut->push_back (DiskEntry { DebugEventEntryKind::Event, position, cycle, event, std::move (data) });
    }
    else
    {
        m_diskCache->Append (position, cycle, event, std::move (data));
    }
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
    uint64_t    position = 0;
    uint64_t    cycle    = 0;
    InputEvent  event    = {};



    if (m_machine == nullptr || (m_inputCache == nullptr && m_inputOut == nullptr))
    {
        return;
    }

    position = m_machine->GetRunner().GetPosition();
    cycle    = m_machine->GetCpu()->GetTotalCycles();

    event.category           = InputEventCategory::Guest;
    event.type               = type;
    event.cycle              = cycle;
    event.payload.io.address = address;
    event.payload.io.value   = value;
    event.payload.io.flags   = flags;

    if (m_inputOut != nullptr)
    {
        m_inputOut->push_back (InputEntry { DebugEventEntryKind::Event, position, cycle, event });
    }
    else if (IsRecording())
    {
        m_inputCache->Append (position, cycle, event);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmitIo
//
//  A video entry goes to the video log and the rest to the sound log.
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::EmitIo (const IoEvent & event)
{
    bool                        isVideo  = event.kind == IoEventKind::VideoMode;
    DebugEventCache<IoEvent>  * cache    = isVideo ? m_videoCache : m_soundCache;
    std::vector<IoEntry>      * out      = isVideo ? m_videoOut   : m_soundOut;
    uint64_t                    position = *m_position;



    if (out != nullptr)
    {
        out->push_back (IoEntry { DebugEventEntryKind::Event, position, event.cycle, event });
    }
    else if (cache != nullptr && IsRecording())
    {
        cache->Append (position, event.cycle, event);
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
    IoEvent  event;



    if (m_soundOut != nullptr)
    {
        m_decoder.FillSpeaker (address, event);
        EmitIo (event);
    }
    else if (m_soundCache != nullptr && IsRecording())
    {
        m_decoder.FillSpeaker (address, m_soundCache->AppendInPlace (*m_position, m_decoder.GetCycle()));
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
    size_t  count = 0;
    size_t  i     = 0;



    if (m_machine == nullptr)
    {
        return;
    }

    if (IoEventLog::IsSpeaker (address))
    {
        EmitSpeaker (address);
        return;
    }

    count = m_decoder.Decode (*m_machine, address, value, isWrite, m_ioEvents);

    for (i = 0; i < count; i++)
    {
        EmitIo (m_ioEvents[i]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineEventFeed::OnCommEvent
//
//  Stamped with the machine's position and cycle; a socket's data is
//  copied once, into a block the entry shares.
//
////////////////////////////////////////////////////////////////////////////////

void MachineEventFeed::OnCommEvent (
    const IoEvent          & event,
    std::span<const Byte>    bytes)
{
    bool                                      isSerial = event.kind < IoEventKind::SocketState;
    DebugEventCache<IoEvent>                * cache    = isSerial ? m_serialCache : m_networkCache;
    std::vector<IoEntry>                    * out      = isSerial ? m_serialOut   : m_networkOut;
    IoEvent                                   stamped  = event;
    uint64_t                                  position = 0;
    std::shared_ptr<const std::vector<Byte>>  data;



    if (m_machine == nullptr || (cache == nullptr && out == nullptr) || (out == nullptr && !IsRecording()))
    {
        return;
    }

    position      = *m_position;
    stamped.cycle = m_machine->GetCpu()->GetTotalCycles();

    if (!bytes.empty())
    {
        data = std::make_shared<const std::vector<Byte>> (bytes.begin(), bytes.end());
    }

    if (out != nullptr)
    {
        out->push_back (IoEntry { DebugEventEntryKind::Event, position, stamped.cycle, stamped, std::move (data) });
    }
    else
    {
        cache->Append (position, stamped.cycle, stamped, std::move (data));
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



    switch (m_kind)
    {
    case IoLogKind::Video:   outputs.video   = &entries; break;
    case IoLogKind::Sound:   outputs.sound   = &entries; break;
    case IoLogKind::Serial:  outputs.serial  = &entries; break;
    case IoLogKind::Network: outputs.network = &entries; break;
    }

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
