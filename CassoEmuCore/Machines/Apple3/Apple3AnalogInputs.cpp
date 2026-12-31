#include "Pch.h"

#include "Apple3AnalogInputs.h"
#include "Apple3TimeBase.h"
#include "Core/StateReader.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Core/StateWriter.h"
#include "Debugger/Reverse/HeldInputWatch.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Devices/IInputEventSink.h"





static constexpr Word      s_kSelect0Off   = 0xC058;
static constexpr Word      s_kSelect0On    = 0xC059;
static constexpr Word      s_kSelect2Off   = 0xC05A;
static constexpr Word      s_kSelect2On    = 0xC05B;
static constexpr Word      s_kCharge       = 0xC05C;
static constexpr Word      s_kStart        = 0xC05D;
static constexpr Word      s_kSelect1Off   = 0xC05E;
static constexpr Word      s_kSelect1On    = 0xC05F;
static constexpr Byte      s_kSelect0      = 0x01;
static constexpr Byte      s_kSelect1      = 0x02;
static constexpr Byte      s_kSelect2      = 0x04;
static constexpr uint64_t  s_kMicrosPerSec = 1000000;

static constexpr Byte      s_kBattery      = 200;
static constexpr Byte      s_kFullScale    = 255;
static constexpr Word      s_kAdTimeout    = 0xC066;

//  Each player's lines are two axes and two buttons.
static constexpr int       s_kLinesPerPlayer = 2;

//  The port and the number of each switch from $C060.
static constexpr std::array<std::pair<size_t, int>, Apple3AnalogInputs::kButtonCount>  s_kSwitches = { { { 1, 1 }, { 0, 0 }, { 1, 0 }, { 0, 1 } } };

enum : Byte
{
    s_kGround    = 0,
    s_kPortBX    = 1,
    s_kPortBY    = 2,
    s_kPortAX    = 3,
    s_kPortAY    = 4,
    s_kBatteryIn = 5,
    s_kOpen      = 6,
    s_kReference = 7,
};

static constexpr int  s_kAxisAX = 0;
static constexpr int  s_kAxisBX = 1;
static constexpr int  s_kAxisAY = 2;
static constexpr int  s_kAxisBY = 3;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3AnalogInputs
//
////////////////////////////////////////////////////////////////////////////////

Apple3AnalogInputs::Apple3AnalogInputs (const Apple3TimeBase & timeBase)
    : m_timeBase (timeBase)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleSwitch
//
//  Charging stops a ramp in progress; starting one times it from now.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3AnalogInputs::HandleSwitch (Word address)
{
    uint64_t  now    = m_timeBase.GetMasterClocks();
    uint64_t  length = 0;



    // The ramp's length is the selected axis as of its start.
    if (address == s_kStart && m_inputJournal != nullptr && GetSelectedAxis() >= 0)
    {
        ObserveAxis (GetSelectedAxis());
    }

    length = (uint64_t) GetRampMicros() * Apple3TimeBase::kMasterClockHz / s_kMicrosPerSec;

    switch (address)
    {
    case s_kSelect0Off: m_selection &= (Byte) ~s_kSelect0; break;
    case s_kSelect0On:  m_selection |= s_kSelect0;         break;
    case s_kSelect1Off: m_selection &= (Byte) ~s_kSelect1; break;
    case s_kSelect1On:  m_selection |= s_kSelect1;         break;
    case s_kSelect2Off: m_selection &= (Byte) ~s_kSelect2; break;
    case s_kSelect2On:  m_selection |= s_kSelect2;         break;
    case s_kCharge:     m_rampEnd    = 0;                  break;
    case s_kStart:      m_rampStart  = now; m_rampEnd = now + length; break;
    default:                                               break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRampMicros
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Apple3AnalogInputs::GetRampMicros() const
{
    Byte  value    = 0;
    bool  isGround = m_selection == s_kGround;



    switch (m_selection)
    {
    case s_kPortAX:     value = m_axes[s_kAxisAX]; break;
    case s_kPortBX:     value = m_axes[s_kAxisBX]; break;
    case s_kPortAY:     value = m_axes[s_kAxisAY]; break;
    case s_kPortBY:     value = m_axes[s_kAxisBY]; break;
    case s_kBatteryIn:  value = s_kBattery;        break;
    case s_kOpen:       value = s_kFullScale;      break;
    case s_kReference:  value = s_kFullScale;      break;
    default:                                       break;
    }

    return isGround ? 0 : kOffsetMicros + kMicrosPerStep * value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsTiming
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3AnalogInputs::IsTiming() const
{
    return m_timeBase.GetMasterClocks() < m_rampEnd;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsButtonPressed
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3AnalogInputs::IsButtonPressed (Word address) const
{
    bool  isButton = address >= kFirstButton && address <= kLastButton;



    return isButton && m_buttons[(size_t) (address - kFirstButton)];
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetAxis
//
////////////////////////////////////////////////////////////////////////////////

void Apple3AnalogInputs::SetAxis (int axis, Byte value)
{
    if (axis >= 0 && axis < kAxisCount)
    {
        m_axes[(size_t) axis] = value;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetButton
//
//  `button` is the switch's offset from $C060.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3AnalogInputs::SetButton (int button, bool isPressed)
{
    if (button >= 0 && button < kButtonCount)
    {
        m_buttons[(size_t) button] = isPressed;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple3AnalogInputs::SaveState (StateWriter & writer) const
{
    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteByte   (m_selection);
    writer.WriteUInt64 (m_rampStart);
    writer.WriteUInt64 (m_rampEnd);
    writer.WriteBytes  (m_axes.data(), m_axes.size());

    for (bool button : m_buttons)
    {
        writer.WriteBool (button);
    }

    return writer.EndSection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple3AnalogInputs::LoadState (StateReader & reader)
{
    HRESULT   hr      = S_OK;
    uint16_t  version = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadByte   (m_selection);
    reader.ReadUInt64 (m_rampStart);
    reader.ReadUInt64 (m_rampEnd);
    reader.ReadBytes  (m_axes.data(), m_axes.size());

    for (bool & button : m_buttons)
    {
        reader.ReadBool (button);
    }

    hr = reader.EndSection();
    CHR (hr);

    m_observedAxis   = m_axes;
    m_observedButton = m_buttons;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSelectedAxis
//
//  The axis the select bits choose, or -1 for an input that is not one.
//
////////////////////////////////////////////////////////////////////////////////

int Apple3AnalogInputs::GetSelectedAxis() const
{
    int  axis = -1;



    switch (m_selection)
    {
    case s_kPortAX: axis = s_kAxisAX; break;
    case s_kPortBX: axis = s_kAxisBX; break;
    case s_kPortAY: axis = s_kAxisAY; break;
    case s_kPortBY: axis = s_kAxisBY; break;
    default:                          break;
    }

    return axis;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetInputJournal
//
////////////////////////////////////////////////////////////////////////////////

void Apple3AnalogInputs::SetInputJournal (InputJournal * journal)
{
    m_inputJournal   = journal;
    m_observedAxis   = m_axes;
    m_observedButton = m_buttons;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteSwitchRead
//
//  The A/D timeout is $C066; the joystick switches are $C060-$C063. A read
//  of one is reported when its bit 7, the input, differs from the last read
//  of that address. The slot request lines at $C064 and $C065 are not
//  joystick inputs.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3AnalogInputs::NoteSwitchRead (Word address, Byte value)
{
    constexpr Byte  kBit7      = 0x80;
    size_t          index      = (size_t) (address - kFirstButton);
    bool            isSwitch   = address >= kFirstButton && address <= kLastButton;
    Byte            bit        = ((value & kBit7) != 0) ? (Byte) 2 : (Byte) 1;



    if (!m_inputSinks.IsAny() || (!isSwitch && address != s_kAdTimeout) || m_lastSwitchBit[index] == bit)
    {
        return;
    }

    m_lastSwitchBit[index] = bit;

    m_inputSinks.ForEach ([&] (IInputEventSink & sink)
    {
        if (isSwitch)
        {
            sink.OnApple3SwitchRead (address, value);
        }
        else
        {
            sink.OnApple3AnalogRead (address, value);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetPortPlayer
//
////////////////////////////////////////////////////////////////////////////////

void Apple3AnalogInputs::SetPortPlayer (size_t port, int player)
{
    if (port < kPortCount)
    {
        m_portPlayers[port].store (player, std::memory_order_release);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CheckHeldInput
//
//  The timeout's bit 7 is whether the ramp runs, so it differs between the end
//  of the ramp for the position in the history and the end for the new one. The
//  offset every ramp starts with is the same for both.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3AnalogInputs::CheckHeldInput (Word address) const
{
    bool      isSwitch = address >= kFirstButton && address <= kLastButton;
    int       axis     = GetSelectedAxis();
    int       player   = kNoPlayer;
    uint64_t  micros   = 0;



    if (m_heldInputWatch == nullptr)
    {
        return;
    }

    if (isSwitch)
    {
        const auto  & [port, number] = s_kSwitches[(size_t) (address - kFirstButton)];



        player = m_portPlayers[port].load (std::memory_order_acquire);

        if (player != kNoPlayer)
        {
            m_heldInputWatch->CheckButton ((size_t) (player * s_kLinesPerPlayer + number), IsButtonPressed (address));
        }
    }
    else if (address == s_kAdTimeout && axis >= 0 && m_rampEnd != 0)
    {
        micros = (m_timeBase.GetMasterClocks() - m_rampStart) * s_kMicrosPerSec / Apple3TimeBase::kMasterClockHz;
        player = m_portPlayers[(size_t) axis % kPortCount].load (std::memory_order_acquire);

        if (player != kNoPlayer && micros >= kOffsetMicros)
        {
            m_heldInputWatch->CheckPaddle ((size_t) (player * s_kLinesPerPlayer + axis / (int) kPortCount), m_axes[(size_t) axis],
                                           micros - kOffsetMicros, kMicrosPerStep);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ObserveButton
//
//  A read of a joystick switch, journal attached.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3AnalogInputs::ObserveButton (Word address)
{
    if (m_inputJournal != nullptr && address >= kFirstButton && address <= kLastButton)
    {
        ObserveSwitch (address - kFirstButton);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ObserveAxis
//
//  Adds a journal entry for an axis another thread changed since the last read.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3AnalogInputs::ObserveAxis (int axis)
{
    Byte  value = m_axes[(size_t) axis];



    if (value != m_observedAxis[(size_t) axis])
    {
        m_inputJournal->RecordObserved (m_inputJournal->GetCycle(), InputKind::Paddle, value, (uint16_t) axis, 0);
        m_observedAxis[(size_t) axis] = value;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ObserveSwitch
//
//  Adds a journal entry for a switch another thread changed since the last read.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3AnalogInputs::ObserveSwitch (int button)
{
    bool  isPressed = m_buttons[(size_t) button];



    if (isPressed != m_observedButton[(size_t) button])
    {
        m_inputJournal->RecordObserved (m_inputJournal->GetCycle(), InputKind::Button, isPressed ? 1 : 0,
                                        (uint16_t) ((int) InputLine::Apple3Switch0 + button), 0);
        m_observedButton[(size_t) button] = isPressed;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SampleHostInputs
//
////////////////////////////////////////////////////////////////////////////////

void Apple3AnalogInputs::SampleHostInputs()
{
    if (m_inputJournal == nullptr)
    {
        return;
    }

    for (int axis = 0; axis < kAxisCount; axis++)
    {
        ObserveAxis (axis);
    }

    for (int button = 0; button < kButtonCount; button++)
    {
        ObserveSwitch (button);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyInput
//
//  Replay: an axis or a switch is set to the value a journal entry has.
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3AnalogInputs::ApplyInput (const InputRecord & record)
{
    int   button    = (int) record.detail - (int) InputLine::Apple3Switch0;
    bool  isApplied = false;



    if (record.kind == InputKind::Paddle && record.detail < kAxisCount)
    {
        m_axes[record.detail]         = record.value;
        m_observedAxis[record.detail] = record.value;
        isApplied                     = true;
    }
    else if (record.kind == InputKind::Button && button >= 0 && button < kButtonCount)
    {
        m_buttons[(size_t) button]        = record.value != 0;
        m_observedButton[(size_t) button] = record.value != 0;
        isApplied                         = true;
    }

    return isApplied;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3AnalogInputs::GetDiagnostics
//
//  The input the select bits choose, whether its ramp is running and how
//  long it takes, each axis, and each switch.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3AnalogInputs::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    using P = IDiagnosticsProvider;

    static constexpr std::array<const char *, 8>  kInputNames  = { "Ground", "Port B X", "Port B Y", "Port A X", "Port A Y", "Battery", "Open", "Reference" };
    static constexpr std::array<const char *, 4>  kAxisNames   = { "Port A X", "Port B X", "Port A Y", "Port B Y" };
    static constexpr std::array<const char *, 4>  kButtonNames = { "Port B switch 1 ($C060)", "Port A switch 0 ($C061)", "Port B switch 0 ($C062)", "Port A switch 1 ($C063)" };
    DiagnosticsGroup                              group        { "Joystick ports", {} };



    group.rows.push_back (P::MakeTextRow ("Selected input", kInputNames[(size_t) (m_selection & (kInputNames.size() - 1))]));
    group.rows.push_back (P::MakeFlagRow ("Ramp running",   IsTiming()));
    group.rows.push_back (P::MakeTextRow ("Ramp time",      std::format ("{} us", GetRampMicros())));

    for (int axis = 0; axis < kAxisCount; axis++)
    {
        group.rows.push_back (P::MakeHexRow (kAxisNames[(size_t) axis], m_axes[(size_t) axis], P::kByteDigits));
    }

    for (int button = 0; button < kButtonCount; button++)
    {
        group.rows.push_back (P::MakeFlagRow (kButtonNames[(size_t) button], m_buttons[(size_t) button]));
    }

    snapshot.groups.push_back (std::move (group));
}
