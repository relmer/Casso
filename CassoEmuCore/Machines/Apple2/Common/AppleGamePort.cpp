#include "Pch.h"

#include "Machines/Apple2/Common/AppleGamePort.h"
#include "Machines/Apple2/Common/ReadEdges.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/Reverse/HeldInputWatch.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Machines/Apple2/Common/CassettePort.h"
#include "Machines/Apple2/Common/SiriusJoyport.h"
#include "Devices/IInputEventSink.h"
#include "Debugger/DiagnosticsSnapshot.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
//  Dispatches the game-I/O strip: the cassette input ($C060, $C068),
//  PB0-PB2 status ($C061-$C063), PDL0-PDL3
//  analog timer reads ($C064-$C067) and the PTRIG strobe ($C070). Any other
//  address inside the claimed range reads as floating-bus zero.
//
////////////////////////////////////////////////////////////////////////////////

Byte AppleGamePort::Read (Word address)
{
    Byte result = 0;



    if ((address == s_kwCassetteInputAddress || address == s_kwCassetteMirrorAddress) && m_cassettePort != nullptr)
    {
        result = m_cassettePort->ReadInputOverFloatingBus();
    }
    else if (address >= s_kwFirstButtonAddress &&
             address <  s_kwFirstButtonAddress + s_knButtonCount)
    {
        result = ReadButton (address);

        EmitButtonRead (address, result);
    }
    else if (address >= s_kwPaddle0Address &&
             address <  s_kwPaddle0Address + s_knPaddleAxisCount)
    {
        result = ReadPaddle (address);

        EmitPaddleRead (address, result);
    }
    else if (address == s_kwPaddleTimerStrobe)
    {
        StrobePaddleTimers();

        EmitPaddleTrigger();
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryPeekIo
//
//  Read's byte for each address with nothing armed or observed: the
//  cassette input over the floating bus, the buttons, the paddle timers,
//  and 0 for PTRIG and the rest of the strip.
//
////////////////////////////////////////////////////////////////////////////////

bool AppleGamePort::TryPeekIo (Word address, Byte & value)
{
    value = 0;

    if ((address == s_kwCassetteInputAddress || address == s_kwCassetteMirrorAddress) && m_cassettePort != nullptr)
    {
        value = m_cassettePort->PeekInputOverFloatingBus();
    }
    else if (address >= s_kwFirstButtonAddress && address < s_kwFirstButtonAddress + s_knButtonCount)
    {
        value = PeekButton (address);
    }
    else if (address >= s_kwPaddle0Address && address < s_kwPaddle0Address + s_knPaddleAxisCount)
    {
        value = PeekPaddle (address);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PeekButton
//
//  ReadButton's byte with nothing journaled or watched.
//
////////////////////////////////////////////////////////////////////////////////

Byte AppleGamePort::PeekButton (Word address) const
{
    int   idx      = static_cast<int> (address - s_kwFirstButtonAddress);
    Byte  joyValue = 0;



    if (m_joyport != nullptr && m_joyport->TryPeekButton (idx, joyValue))
    {
        return joyValue;
    }

    return m_buttonState[idx].load (memory_order_acquire) ? 0x80 : 0x00;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PeekPaddle
//
//  ReadPaddle's byte with nothing journaled or watched.
//
////////////////////////////////////////////////////////////////////////////////

Byte AppleGamePort::PeekPaddle (Word address) const
{
    int   axis      = static_cast<int> (address - s_kwPaddle0Address);
    bool  isRunning = m_cpuCycleSource != nullptr && m_paddleTimers.IsRunning (axis, *m_cpuCycleSource);



    if (m_joyport != nullptr && m_joyport->PeekDrivingPaddles())
    {
        return s_knPaddleTiming;
    }

    return isRunning ? s_knPaddleTiming : 0x00;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Write
//
//  A write to PTRIG ($C070) arms the paddle one-shots exactly like a read;
//  the analog/button addresses ignore writes.
//
////////////////////////////////////////////////////////////////////////////////

void AppleGamePort::Write (Word address, Byte value)
{
    UNREFERENCED_PARAMETER (value);

    if (address == s_kwPaddleTimerStrobe)
    {
        StrobePaddleTimers();

        EmitPaddleTrigger();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadButton
//
//  Pushbutton status read: bit 7 is the pressed state; the low seven bits
//  are the floating bus (modeled as zero here). An attached Joyport answers
//  first; when it declines, the staged button does.
//
////////////////////////////////////////////////////////////////////////////////

Byte AppleGamePort::ReadButton (Word address)
{
    int   idx      = static_cast<int> (address - s_kwFirstButtonAddress);
    bool  pressed  = false;
    Byte  value    = 0;
    Byte  joyValue = 0;



    if (m_joyport != nullptr && m_joyport->TryReadButton (idx, joyValue))
    {
        value = joyValue;
    }
    else
    {
        pressed = m_buttonState[idx].load (memory_order_acquire);
        value   = pressed ? 0x80 : 0x00;

        if (m_inputJournal != nullptr)
        {
            ObserveButton (idx, pressed);
        }

        if (m_heldInputWatch != nullptr)
        {
            m_heldInputWatch->CheckButton (static_cast<size_t> (idx), pressed);
        }
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StrobePaddleTimers
//
//  Starts each axis's timer at its staged position. A timer that is running
//  isn't restarted.
//
////////////////////////////////////////////////////////////////////////////////

void AppleGamePort::StrobePaddleTimers()
{
    if (m_cpuCycleSource != nullptr)
    {
        for (int axis = 0; axis < s_knPaddleAxisCount; axis++)
        {
            Byte  position = m_paddlePosition[axis].load (memory_order_acquire);


            if (m_inputJournal != nullptr)
            {
                ObservePaddle (axis, position);
            }

            m_paddleTimers.Strobe (axis, position, *m_cpuCycleSource);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadPaddle
//
//  Models the 558 one-shot: after a $C070 strobe each axis holds bit 7
//  high for a span proportional to its position, so PREAD's poll loop
//  counts up to the position value. With no cycle source wired (tests) the
//  timer reads as already expired so a poll loop can never hang.
//
//  With a Joyport attached and nothing in its rear sockets there is no
//  potentiometer on any input, so the one-shot never times out and PDL(n)
//  reads 255.
//
////////////////////////////////////////////////////////////////////////////////

Byte AppleGamePort::ReadPaddle (Word address)
{
    int       axis      = static_cast<int> (address - s_kwPaddle0Address);
    bool      isRunning = m_cpuCycleSource != nullptr && m_paddleTimers.IsRunning (axis, *m_cpuCycleSource);
    uint64_t  elapsed   = m_cpuCycleSource != nullptr ? m_paddleTimers.GetElapsed (axis, *m_cpuCycleSource) : UINT64_MAX;
    Byte      value     = isRunning ? s_knPaddleTiming : 0x00;



    if (m_inputJournal != nullptr)
    {
        ObservePaddle (axis, m_paddlePosition[axis].load (memory_order_acquire));
    }

    if (m_joyport != nullptr && m_joyport->IsDrivingPaddles())
    {
        value = s_knPaddleTiming;
    }
    else if (m_heldInputWatch != nullptr)
    {
        m_heldInputWatch->CheckPaddle (static_cast<size_t> (axis), m_paddleTimers.GetPosition (axis), elapsed, PaddleTimers::s_knCyclesPerUnit);
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetPaddle
//
//  Host UI thread. Stages an axis position; the CPU thread observes it on
//  the next $C064-$C067 read. axis 0/1 = joystick X/Y, 2/3 = paddles 2/3;
//  callers always pass an in-range axis, so an out-of-range value asserts.
//
////////////////////////////////////////////////////////////////////////////////

void AppleGamePort::SetPaddle (int axis, Byte position)
{
    HRESULT  hr = S_OK;



    CBRA (axis >= 0 && axis < s_knPaddleAxisCount);

    m_paddlePosition[axis].store (position, memory_order_release);
    EmitHostPaddle (axis, position);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetButton
//
//  Host UI thread. Stages a pushbutton state; the CPU thread observes it on
//  the next $C061-$C063 read. Callers always pass an in-range index, so an
//  out-of-range value asserts.
//
////////////////////////////////////////////////////////////////////////////////

void AppleGamePort::SetButton (int index, bool pressed)
{
    HRESULT  hr = S_OK;



    CBRA (index >= 0 && index < s_knButtonCount);

    m_buttonState[index].store (pressed, memory_order_release);
    if (index < s_knHostButtonCount)
    {
        EmitHostButton (index, pressed);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetInputJournal
//
//  What is staged at the moment of attaching is what a keyframe taken then
//  holds, so it counts as seen.
//
////////////////////////////////////////////////////////////////////////////////

void AppleGamePort::SetInputJournal (InputJournal * journal)
{
    m_inputJournal = journal;
    SyncObservedInputs();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyInput
//
////////////////////////////////////////////////////////////////////////////////

bool AppleGamePort::ApplyInput (const InputRecord & record)
{
    constexpr int  kFirstLine = static_cast<int> (InputLine::GamePortButton0);
    int            button     = static_cast<int> (record.detail) - kFirstLine;
    bool           isApplied  = false;



    if (record.kind == InputKind::Paddle && record.detail < s_knPaddleAxisCount)
    {
        m_paddlePosition[record.detail].store (record.value, memory_order_release);
        m_observedPaddle[record.detail] = record.value;
        isApplied = true;
    }
    else if (record.kind == InputKind::Button && button >= 0 && button < s_knButtonCount)
    {
        m_buttonState[button].store (record.value != 0, memory_order_release);
        m_observedButton[button] = record.value != 0;
        isApplied = true;
    }

    return isApplied;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ObserveButton
//
//  Journal attached. Records a button another thread changed since the last
//  read that saw it. Kept out of line so the read pays only the null test
//  while the journal is off.
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) void AppleGamePort::ObserveButton (int index, bool pressed)
{
    constexpr int  kFirstLine = static_cast<int> (InputLine::GamePortButton0);



    if (pressed != m_observedButton[index])
    {
        m_inputJournal->RecordObserved (m_inputJournal->GetCycle(), InputKind::Button, pressed ? 1 : 0, static_cast<uint16_t> (kFirstLine + index), 0);
        m_observedButton[index] = pressed;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ObservePaddle
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) void AppleGamePort::ObservePaddle (int axis, Byte position)
{
    if (position != m_observedPaddle[axis])
    {
        m_inputJournal->RecordObserved (m_inputJournal->GetCycle(), InputKind::Paddle, position, static_cast<uint16_t> (axis), 0);
        m_observedPaddle[axis] = position;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SampleHostInputs
//
////////////////////////////////////////////////////////////////////////////////

void AppleGamePort::SampleHostInputs()
{
    int  i = 0;



    for (i = 0; i < s_knButtonCount; i++)
    {
        ObserveButton (i, m_buttonState[i].load (memory_order_acquire));
    }

    for (i = 0; i < s_knPaddleAxisCount; i++)
    {
        ObservePaddle (i, m_paddlePosition[i].load (memory_order_acquire));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncObservedInputs
//
//  The CPU thread changed the staged state itself (attach, reset, load), so
//  the next read that sees it is not seeing another thread's input.
//
////////////////////////////////////////////////////////////////////////////////

void AppleGamePort::SyncObservedInputs()
{
    int  i = 0;



    for (i = 0; i < s_knButtonCount; i++)
    {
        m_observedButton[i] = m_buttonState[i].load (memory_order_acquire);
    }

    for (i = 0; i < s_knPaddleAxisCount; i++)
    {
        m_observedPaddle[i] = m_paddlePosition[i].load (memory_order_acquire);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmitHostPaddle
//
//  Host UI thread. Coalesced emit for a host-set analog axis: fires only
//  when the staged axis value changed since the last host-input emit.
//
////////////////////////////////////////////////////////////////////////////////

void AppleGamePort::EmitHostPaddle (int axis, Byte value)
{
    HRESULT            hr    = S_OK;
    IInputEventSink  * panel = m_inputSinks.Get (ObserverSlot::Panel);



    BAIL_OUT_IF (panel == nullptr,                          S_OK);
    BAIL_OUT_IF (m_lastEmittedHostPaddle[axis] == value,    S_OK);

    m_lastEmittedHostPaddle[axis] = value;
    panel->OnHostPaddle (axis, value);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmitHostButton
//
//  Host UI thread. Coalesced emit for a host-set joystick button: fires
//  only when the staged button state changed since the last host-input emit.
//
////////////////////////////////////////////////////////////////////////////////

void AppleGamePort::EmitHostButton (int index, bool pressed)
{
    HRESULT            hr    = S_OK;
    int                value = pressed ? 1 : 0;
    IInputEventSink  * panel = m_inputSinks.Get (ObserverSlot::Panel);



    BAIL_OUT_IF (panel == nullptr,                            S_OK);
    BAIL_OUT_IF (m_lastEmittedHostButton[index] == value,     S_OK);

    m_lastEmittedHostButton[index] = value;
    panel->OnHostButton (index, pressed);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmitButtonRead
//
//  CPU thread. Coalesced emit for a guest read of $C061-$C063: fires only
//  when that button's returned byte (bit 7 = pressed) changed since the
//  last emit, so a tight button-poll loop yields one event per edge. The
//  edge moves whether or not anything listens, since it is part of the
//  saved state.
//
////////////////////////////////////////////////////////////////////////////////

void AppleGamePort::EmitButtonRead (Word address, Byte value)
{
    HRESULT  hr        = S_OK;
    int      idx       = static_cast<int> (address - s_kwFirstButtonAddress);
    bool     isWatched = m_inputSinks.IsAny();



    BAIL_OUT_IF (m_lastEmittedButton[idx] == value, S_OK);

    m_lastEmittedButton[idx] = value;

    BAIL_OUT_IF (!isWatched, S_OK);

    m_inputSinks.ForEach ([&] (IInputEventSink & sink) { sink.OnButtonRead (address, value); });

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmitPaddleTrigger
//
//  CPU thread. Fires a PaddleTrigger event on each $C070 PTRIG strobe so the
//  input-debug panel can show the program arming the game-port one-shots.
//
////////////////////////////////////////////////////////////////////////////////

void AppleGamePort::EmitPaddleTrigger()
{
    HRESULT  hr        = S_OK;
    bool     isWatched = m_inputSinks.IsAny();



    BAIL_OUT_IF (!isWatched, S_OK);

    m_inputSinks.ForEach ([] (IInputEventSink & sink) { sink.OnPaddleTrigger (s_kwPaddleTimerStrobe); });

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmitPaddleRead
//
//  CPU thread. Coalesced emit for a guest read of $C064-$C067: fires only
//  when that axis's returned byte (bit 7 = timer still counting) changed
//  since the last emit, so PREAD's tight poll loop yields one event per
//  timer transition rather than one per read. The edge moves whether or not
//  anything listens, as a button's does.
//
////////////////////////////////////////////////////////////////////////////////

void AppleGamePort::EmitPaddleRead (Word address, Byte value)
{
    HRESULT  hr        = S_OK;
    int      idx       = static_cast<int> (address - s_kwPaddle0Address);
    bool     isWatched = m_inputSinks.IsAny();



    BAIL_OUT_IF (m_lastEmittedPaddle[idx] == value, S_OK);

    m_lastEmittedPaddle[idx] = value;

    BAIL_OUT_IF (!isWatched, S_OK);

    m_inputSinks.ForEach ([&] (IInputEventSink & sink) { sink.OnPaddleRead (address, value); });

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
//  Power-on / hard reset recenters the paddles, releases the buttons and
//  stops the one-shots.
//
////////////////////////////////////////////////////////////////////////////////

void AppleGamePort::Reset()
{
    m_paddleTimers.Reset();

    for (atomic<Byte> & axis : m_paddlePosition)
    {
        axis.store (s_knPaddleCenter, memory_order_release);
    }

    for (atomic<bool> & button : m_buttonState)
    {
        button.store (false, memory_order_release);
    }

    for (int & last : m_lastEmittedButton)
    {
        last = -1;
    }

    for (int & last : m_lastEmittedPaddle)
    {
        last = -1;
    }

    for (int & last : m_lastEmittedHostButton)
    {
        last = -1;
    }

    for (int & last : m_lastEmittedHostPaddle)
    {
        last = -1;
    }

    SyncObservedInputs();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftReset
//
//  A ][/][+ /RESET does not disturb the staged analog/button input, so the
//  soft reset only stops the one-shot timers.
//
////////////////////////////////////////////////////////////////////////////////

void AppleGamePort::SoftReset()
{
    m_paddleTimers.Reset();

    // The first read of each button and paddle after a reset is reported.
    std::ranges::fill (m_lastEmittedButton, -1);
    std::ranges::fill (m_lastEmittedPaddle, -1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Create
//
////////////////////////////////////////////////////////////////////////////////

unique_ptr<MemoryDevice> AppleGamePort::Create (const DeviceConfig & config, MemoryBus & bus)
{
    unique_ptr<AppleGamePort>  device = make_unique<AppleGamePort>();



    UNREFERENCED_PARAMETER (config);
    UNREFERENCED_PARAMETER (bus);



    device->Reset();

    return device;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AppleGamePort::SaveState (StateWriter & writer) const
{
    int  i = 0;



    writer.BeginSection (kStateTag, kStateVersion);
    m_paddleTimers.Save (writer);

    for (i = 0; i < s_knButtonCount; i++)
    {
        writer.WriteBool (m_buttonState[i].load (memory_order_acquire));
    }

    for (i = 0; i < s_knPaddleAxisCount; i++)
    {
        writer.WriteByte (m_paddlePosition[i].load (memory_order_acquire));
    }

    ReadEdges::Save (writer, m_lastEmittedButton);
    ReadEdges::Save (writer, m_lastEmittedPaddle);

    return writer.EndSection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AppleGamePort::LoadState (StateReader & reader)
{
    HRESULT   hr                                = S_OK;
    uint16_t  version                           = 0;
    uint64_t  oldTrigger                        = 0;
    bool      buttons[s_knButtonCount]          = {};
    Byte      paddles[s_knPaddleAxisCount]      = {};
    int       buttonEdges[s_knButtonCount]      = { -1, -1, -1 };
    int       paddleEdges[s_knPaddleAxisCount]  = { -1, -1, -1, -1 };
    bool      isEdgesOk                         = true;
    int       i                                 = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    if (version >= kPaddleTimersVersion)
    {
        m_paddleTimers.Load (reader);
    }
    else
    {
        reader.ReadUInt64 (oldTrigger);
    }

    for (i = 0; i < s_knButtonCount; i++)
    {
        reader.ReadBool (buttons[i]);
    }

    for (i = 0; i < s_knPaddleAxisCount; i++)
    {
        reader.ReadByte (paddles[i]);
    }

    if (version >= kReadEdgesVersion)
    {
        isEdgesOk = ReadEdges::Load (reader, buttonEdges) && ReadEdges::Load (reader, paddleEdges);
    }

    hr = reader.EndSection();
    CHR (hr);

    CBREx (isEdgesOk, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    //  An older state has one trigger cycle for every paddle.
    if (version < kPaddleTimersVersion)
    {
        m_paddleTimers.Reset();

        for (int axis = 0; axis < s_knPaddleAxisCount; axis++)
        {
            m_paddleTimers.Strobe (axis, paddles[axis], oldTrigger);
        }
    }

    for (i = 0; i < s_knButtonCount; i++)
    {
        m_buttonState[i].store (buttons[i], memory_order_release);
        m_lastEmittedButton[i] = buttonEdges[i];
    }

    for (i = 0; i < s_knPaddleAxisCount; i++)
    {
        m_paddlePosition[i].store (paddles[i], memory_order_release);
        m_lastEmittedPaddle[i] = paddleEdges[i];
    }

    SyncObservedInputs();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleGamePort::GetDiagnostics
//
////////////////////////////////////////////////////////////////////////////////

void AppleGamePort::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    DiagnosticsGroup  paddles { "Paddles", {} };
    DiagnosticsGroup  buttons { "Buttons", {} };



    for (int axis = 0; axis < s_knPaddleAxisCount; axis++)
    {
        paddles.rows.push_back (MakeTextRow (std::format ("Paddle {}", axis), std::format ("{}", GetPaddle (axis))));
    }

    for (int button = 0; button < s_knButtonCount; button++)
    {
        buttons.rows.push_back (MakeFlagRow (std::format ("Button {}", button), IsButtonPressed (button)));
    }

    snapshot.groups.push_back (std::move (paddles));
    snapshot.groups.push_back (std::move (buttons));
}
