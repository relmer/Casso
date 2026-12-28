#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/IoEventLog.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Ui/AppleKeyText.h"
#include "Ui/Debugger/Panes/InputLogPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SetLaneShown
//
////////////////////////////////////////////////////////////////////////////////

void InputLogPane::SetLaneShown (Lane lane, bool isShown)
{
    m_lanes[lane] = isShown;
    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetPairJoystick
//
////////////////////////////////////////////////////////////////////////////////

void InputLogPane::SetPairJoystick (int pair, bool isJoystick)
{
    m_isPairJoystick[(size_t) (pair & 1)] = isJoystick;
    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetMouseButtonAtC063
//
////////////////////////////////////////////////////////////////////////////////

void InputLogPane::SetMouseButtonAtC063 (bool isMouseButton)
{
    if (isMouseButton != m_isMouseButtonAtC063)
    {
        m_isMouseButtonAtC063 = isMouseButton;
        MarkDirty();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetOptionsText
//
//  lanes=11111;pairs=11;headings=1;columnLayout=1111111 0,0,0,0,0,0,0
//
////////////////////////////////////////////////////////////////////////////////

std::string InputLogPane::GetOptionsText() const
{
    std::string  lanes;



    for (bool isShown : m_lanes)
    {
        lanes += isShown ? '1' : '0';
    }

    return std::format ("lanes={};pairs={}{};headings={};columnLayout={}", lanes, m_isPairJoystick[0] ? 1 : 0, m_isPairJoystick[1] ? 1 : 0,
                        kHeadingsVersion, GetColumnsText());
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetOptionsText
//
//  Fields missing or not understood are left as they were. A layout saved
//  while Cycle was hidden by default has it turned on.
//
////////////////////////////////////////////////////////////////////////////////

void InputLogPane::SetOptionsText (const std::string & text)
{
    size_t       start = 0;
    size_t       end   = 0;
    size_t       equal = 0;
    size_t       i     = 0;
    std::string  field;
    std::string  key;
    std::string  value;



    while (start < text.size())
    {
        end   = text.find (';', start);
        end   = (end == std::string::npos) ? text.size() : end;
        field = text.substr (start, end - start);
        equal = field.find ('=');
        key   = field.substr (0, equal);
        value = (equal == std::string::npos) ? std::string() : field.substr (equal + 1);

        if (key == "lanes")
        {
            for (i = 0; i < value.size() && i < kLaneCount; i++)
            {
                m_lanes[i] = value[i] == '1';
            }
        }
        else if (key == "pairs")
        {
            for (i = 0; i < value.size() && i < m_isPairJoystick.size(); i++)
            {
                m_isPairJoystick[i] = value[i] == '1';
            }
        }
        else if (key == "columnLayout")
        {
            SetColumnsText (value);

            if (EventLogText::GetHeadings (text, 0) < kHeadingsVersion)
            {
                SetColumnShown (kCycle, true);
            }
        }

        start = end + 1;
    }

    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetLaneLabel
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * InputLogPane::GetLaneLabel (Lane lane)
{
    static constexpr const wchar_t * kLabels[kLaneCount] = { L"Keyboard", L"Joystick", L"Paddle", L"Keyboard", L"Mouse" };



    return (lane < kLaneCount) ? kLabels[lane] : L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetLaneTip
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * InputLogPane::GetLaneTip (Lane lane)
{
    static constexpr const wchar_t * kTips[kLaneCount] =
    {
        L"List the guest's keyboard soft-switch reads ($C000, $C010)",
        L"List game-port reads for pairs viewed as a joystick",
        L"List game-port reads for pairs viewed as paddles",
        L"List the host's keys, auto-repeat and pastes",
        L"List the host's mouse moves and buttons",
    };



    return (lane < kLaneCount) ? kTips[lane] : L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetGamePort
//
//  The game port has two pairs, and an event's pair is given differently by
//  type: a host axis by its index, a guest read by its soft switch, a host
//  button by its line. The //e's Shift key reads through button 2, so it is
//  pair 1's. The PTRIG strobe arms both pairs at once. Anything else is
//  neither pair.
//
////////////////////////////////////////////////////////////////////////////////

InputLogPane::GamePort InputLogPane::GetGamePort (const InputEvent & event)
{
    Word      address = event.payload.io.address;
    GamePort  port    = GamePort::None;



    switch (event.type)
    {
        case InputEventType::HostPaddle:
            port = (address < kAxesPerPair) ? GamePort::Pair0 : (address < kAxisCount) ? GamePort::Pair1 : GamePort::None;
            break;

        case InputEventType::HostButton:
            switch ((InputLine) address)
            {
                case InputLine::OpenApple:
                case InputLine::ClosedApple:
                case InputLine::GamePortButton0:
                case InputLine::GamePortButton1:  port = GamePort::Pair0; break;
                case InputLine::Shift:
                case InputLine::GamePortButton2:  port = GamePort::Pair1; break;
                default:                                                  break;
            }

            break;

        case InputEventType::ButtonRead:
            port = (address == kOpenApple || address == kClosedApple) ? GamePort::Pair0 : (address == kButton2) ? GamePort::Pair1 : GamePort::None;
            break;

        case InputEventType::PaddleRead:
            port = (address == kPaddle0 || address == kPaddle1) ? GamePort::Pair0 : (address == kPaddle2 || address == kPaddle3) ? GamePort::Pair1 : GamePort::None;
            break;

        case InputEventType::Apple3SwitchRead:
            port = (address == kApple3PortASwitch0 || address == kApple3PortASwitch1) ? GamePort::Pair0 : GamePort::Pair1;
            break;

        case InputEventType::Apple3AnalogRead:
            port = GamePort::Both;
            break;

        case InputEventType::PaddleTrigger:
            port = GamePort::Both;
            break;

        default:
            break;
    }

    return port;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetLineName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InputLogPane::GetLineName (uint16_t line)
{
    std::wstring  name = L"?";



    switch ((InputLine) line)
    {
        case InputLine::OpenApple:                name = AppleKeyText::GetOpen();   break;
        case InputLine::ClosedApple:              name = AppleKeyText::GetClosed(); break;
        case InputLine::Shift:                    name = L"Shift";                  break;
        case InputLine::EightyColumnSwitch:       name = L"80/40 switch";           break;
        case InputLine::GamePortButton0:          name = L"BTN0";                   break;
        case InputLine::GamePortButton1:          name = L"BTN1";                   break;
        case InputLine::GamePortButton2:          name = L"BTN2";                   break;
        case InputLine::JoyportAttached:          name = L"Joyport";                break;
        case InputLine::JoyportPaddlesConnected:  name = L"Joyport paddles";        break;
        case InputLine::Apple3Shift:              name = L"Shift";                  break;
        case InputLine::Apple3Control:            name = L"Control";                break;
        case InputLine::Apple3AlphaLock:          name = L"Alpha Lock";             break;
        case InputLine::Apple3Apple1:             name = AppleKeyText::GetOpen();   break;
        case InputLine::Apple3Apple2:             name = AppleKeyText::GetClosed(); break;
        case InputLine::Apple3StrokeShift:        name = L"Key's Shift";            break;
        case InputLine::Apple3StrokeControl:      name = L"Key's Control";          break;
        case InputLine::Apple3StrokeSpecial:      name = L"Key's bit 7";            break;
        case InputLine::Apple3Switch0:            name = L"SW0";                    break;
        case InputLine::Apple3Switch1:            name = L"SW1";                    break;
        case InputLine::Apple3Switch2:            name = L"SW2";                    break;
        case InputLine::Apple3Switch3:            name = L"SW3";                    break;
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsSwitchLine
//
//  A line that stays where it is set, ON or OFF, rather than a button
//  pressed and let go.
//
////////////////////////////////////////////////////////////////////////////////

bool InputLogPane::IsSwitchLine (uint16_t line)
{
    InputLine  each = (InputLine) line;



    return each == InputLine::EightyColumnSwitch || each == InputLine::JoyportAttached || each == InputLine::JoyportPaddlesConnected ||
           each == InputLine::Apple3AlphaLock;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FormatEvent
//
//  Host axes are labeled by the pair's view: X and Y for a pair viewed as a
//  joystick, a paddle number each for one viewed as paddles; a guest's read
//  of a paddle is labeled the same way, so one Input value matches both. A
//  button reads as pressed when bit 7 is set, but the //c's mouse button at
//  $C063 reads as pressed when it is clear.
//
////////////////////////////////////////////////////////////////////////////////

void InputLogPane::FormatEvent (
    const InputEvent  & event,
    EventText         & out) const
{
    Word      address = event.payload.io.address;
    uint8_t   value   = event.payload.io.value;
    uint8_t   flags   = event.payload.io.flags;
    int       axis    = 0;
    bool      isDown  = false;
    bool      isMouse = false;



    out = EventText();

    switch (event.type)
    {
        case InputEventType::HostKeyDown:
            out.input   = GetKeyName (event.payload.key.ascii);
            out.value   = EventLogText::FormatByteChar (event.payload.key.ascii);
            out.meaning = L"Key down: " + FormatKey (event.payload.key.ascii);
            break;

        case InputEventType::HostKeyUp:
            out.input   = L"Keyboard";
            out.meaning = L"Keys up";
            break;

        case InputEventType::HostAutoRepeat:
            out.input   = GetKeyName (event.payload.key.ascii);
            out.value   = EventLogText::FormatByteChar (event.payload.key.ascii);
            out.meaning = L"Auto-repeat: " + FormatKey (event.payload.key.ascii);
            break;

        case InputEventType::HostPaste:
            out.input   = GetKeyName (event.payload.key.ascii);
            out.value   = EventLogText::FormatByteChar (event.payload.key.ascii);
            out.meaning = L"Paste: " + FormatKey (event.payload.key.ascii);
            break;

        case InputEventType::HostPaddle:
            axis        = address;
            out.input   = GetAxisName (axis);
            out.value   = std::format (L"{}", value);
            out.meaning = std::format (L"HOST {} = {}", out.input, value);
            break;

        case InputEventType::HostButton:
            out.input   = GetLineName (address);
            out.value   = IsSwitchLine (address) ? ((value != 0) ? L"ON" : L"OFF") : ((value != 0) ? L"DOWN" : L"UP");
            out.meaning = std::format (L"HOST {} {}", out.input, out.value);
            break;

        case InputEventType::HostMouseMove:
            out.input   = L"Mouse";
            out.value   = std::format (L"{}, {}", event.payload.motion.dx, event.payload.motion.dy);
            out.meaning = L"HOST mouse moved " + out.value;
            break;

        case InputEventType::HostMouseButton:
            out.input   = L"Mouse button";
            out.value   = (value != 0) ? L"DOWN" : L"UP";
            out.meaning = L"HOST mouse button " + out.value;
            break;

        case InputEventType::HostSerialByte:
            out.input   = TextEncoding::NarrowToWide (IoEventLog::GetSerialPortName ((Byte) address));
            out.value   = EventLogText::FormatByteChar (value);
            out.meaning = L"HOST serial byte " + out.value + TextEncoding::NarrowToWide (IoEventLog::FormatReceiveErrors (flags));
            break;

        case InputEventType::HostSerialLines:
            out.input   = TextEncoding::NarrowToWide (IoEventLog::GetSerialPortName ((Byte) address));
            out.value   = TextEncoding::NarrowToWide (IoEventLog::FormatSerialLines (value));
            out.meaning = L"HOST serial lines " + out.value;
            break;

        case InputEventType::HostSerialLink:
            out.input   = TextEncoding::NarrowToWide (IoEventLog::GetSerialPortName ((Byte) address));
            out.value   = (value != 0) ? L"OPENED" : L"CLOSED";
            out.meaning = (value != 0) ? L"HOST serial connection opened" : L"HOST serial connection closed";
            break;

        case InputEventType::KbdDataRead:
            out.address = std::format (L"${:04X}", address);
            out.input   = L"Keyboard";
            out.value   = std::format (L"${:02X}", value);
            out.meaning = std::format (L"Read {} -> {}  key={} strobe={}", out.address, out.value, FormatKey (value),
                                       ((flags & InputEvent::kFlagStrobe) != 0) ? 1 : 0);
            break;

        case InputEventType::KbdStrobe:
            out.address = std::format (L"${:04X}", address);
            out.input   = L"Keyboard strobe";
            out.value   = std::format (L"${:02X}", value);
            out.meaning = std::format (L"Clear strobe {} -> {}  AKD={} cleared={}", out.address, out.value,
                                       ((flags & InputEvent::kFlagAnyKeyDown) != 0) ? 1 : 0, ((flags & InputEvent::kFlagStrobe) != 0) ? 1 : 0);
            break;

        case InputEventType::ButtonRead:
            isMouse     = address == kButton2 && m_isMouseButtonAtC063;
            isDown      = isMouse ? (value & kHighBit) == 0 : (value & kHighBit) != 0;
            out.address = std::format (L"${:04X}", address);
            out.input   = isMouse                  ? L"Mouse button"
                        : address == kOpenApple   ? AppleKeyText::GetOpen()
                        : address == kClosedApple ? AppleKeyText::GetClosed()
                        : address == kButton2     ? L"Shift"
                                                  : L"Button";
            out.value   = std::format (L"${:02X}", value);
            out.meaning = std::format (L"Button read {} -> {}  pressed={}{}", out.address, out.value, isDown ? 1 : 0,
                                       isMouse                  ? L"  mouse button"
                                       : address == kOpenApple   ? L"  " + AppleKeyText::GetOpen()   + L" / button 0"
                                       : address == kClosedApple ? L"  " + AppleKeyText::GetClosed() + L" / button 1"
                                       : address == kButton2     ? L"  Shift / button 2"
                                                                 : L"");
            break;

        case InputEventType::Apple3KbPortRead:
            out.address = std::format (L"${:04X}", address);
            out.input   = L"KB port";
            out.value   = std::format (L"${:02X}", value);
            out.meaning = std::format (L"Read KB port {} -> {}  any key={} Shift={} Control={} Alpha Lock={} {}={} {}={} special key={}",
                                       out.address, out.value,
                                       ((value & kKbAnyKey)    != 0) ? 1 : 0, ((value & kKbShift)     != 0) ? 1 : 0,
                                       ((value & kKbControl)   == 0) ? 1 : 0, ((value & kKbAlphaLock) == 0) ? 1 : 0,
                                       AppleKeyText::GetOpen(),   ((value & kKbApple1) == 0) ? 1 : 0,
                                       AppleKeyText::GetClosed(), ((value & kKbApple2) == 0) ? 1 : 0,
                                       ((value & kHighBit)     != 0) ? 1 : 0);
            break;

        case InputEventType::Apple3SwitchRead:
            out.address = std::format (L"${:04X}", address);
            out.input   = GetApple3SwitchName (address);
            out.value   = std::format (L"${:02X}", value);
            out.meaning = std::format (L"Switch read {} -> {}  {} pressed={}", out.address, out.value, out.input, ((value & kHighBit) != 0) ? 1 : 0);
            break;

        case InputEventType::Apple3AnalogRead:
            out.address = std::format (L"${:04X}", address);
            out.input   = L"A/D timeout";
            out.value   = std::format (L"${:02X}", value);
            out.meaning = std::format (L"Read A/D timeout {} -> {}  ramp running={}", out.address, out.value, ((value & kHighBit) != 0) ? 1 : 0);
            break;

        case InputEventType::PaddleTrigger:
            out.address = std::format (L"${:04X}", address);
            out.input   = L"PTRIG";
            out.meaning = std::format (L"PTRIG strobe {}  (arm game-port timers)", out.address);
            break;

        case InputEventType::PaddleRead:
            axis        = address - kPaddle0;
            out.address = std::format (L"${:04X}", address);
            out.input   = GetAxisName (axis);
            out.value   = std::format (L"${:02X}", value);
            out.meaning = std::format (L"Read PADDL{} {} -> {}  counting={}", axis, out.address, out.value, ((value & kHighBit) != 0) ? 1 : 0);
            break;

        default:
            break;
    }

}





////////////////////////////////////////////////////////////////////////////////
//
//  GetApple3SwitchName
//
//  The Apple ///'s joystick switches: $C060 is port B's switch 1, $C061
//  port A's switch 0, $C062 port B's switch 0 and $C063 port A's switch 1.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InputLogPane::GetApple3SwitchName (Word address)
{
    switch (address)
    {
        case kApple3PortBSwitch1: return L"Port B switch 1";
        case kApple3PortASwitch0: return L"Port A switch 0";
        case kApple3PortBSwitch0: return L"Port B switch 0";
        case kApple3PortASwitch1: return L"Port A switch 1";
        default:                  return L"Switch";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetAxisName
//
//  A game port axis by its pair's view: JOY0 X for a pair viewed as a
//  joystick, PDL0 for one viewed as paddles.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InputLogPane::GetAxisName (int axis) const
{
    int  pair = axis / kAxesPerPair;



    if (IsPairJoystick (pair))
    {
        return std::format (L"JOY{} {}", pair, (axis % kAxesPerPair == 0) ? L"X" : L"Y");
    }

    return std::format (L"PDL{}", axis);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetKeyName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InputLogPane::GetKeyName (uint8_t ascii)
{
    constexpr uint8_t  kAsciiMask   = 0x7F;
    constexpr uint8_t  kBackspace   = 0x08;
    constexpr uint8_t  kTab         = 0x09;
    constexpr uint8_t  kLineFeed    = 0x0A;
    constexpr uint8_t  kUpArrow     = 0x0B;
    constexpr uint8_t  kReturn      = 0x0D;
    constexpr uint8_t  kRightArrow  = 0x15;
    constexpr uint8_t  kEscape      = 0x1B;
    constexpr uint8_t  kSpace       = 0x20;
    constexpr uint8_t  kDelete      = 0x7F;
    constexpr uint8_t  kControlBase = 0x40;
    uint8_t            key          = ascii & kAsciiMask;



    switch (key)
    {
        case kBackspace:  return L"Left arrow";
        case kTab:        return L"Tab";
        case kLineFeed:   return L"Down arrow";
        case kUpArrow:    return L"Up arrow";
        case kReturn:     return L"Return";
        case kRightArrow: return L"Right arrow";
        case kEscape:     return L"Esc";
        case kSpace:      return L"Space";
        case kDelete:     return L"Delete";
        default:          break;
    }

    if (key < kSpace)
    {
        return std::format (L"Ctrl+{}", (wchar_t) (key + kControlBase));
    }

    return std::wstring (1, (wchar_t) key);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FormatKey
//
////////////////////////////////////////////////////////////////////////////////

std::wstring InputLogPane::FormatKey (uint8_t ascii)
{
    std::wstring  name = GetKeyName (ascii);



    return (name.size() == 1) ? L"'" + name + L"'" : name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetColumnSpecs
//
////////////////////////////////////////////////////////////////////////////////

InputLogPane::ColumnSpecs InputLogPane::GetColumnSpecs() const
{
    return { { L"Time",      DxuiTextHAlign::Left, kFit, true,  L"The host's clock at the entry" },
             { L"Cycle",     DxuiTextHAlign::Right, 110, true,  L"The CPU's cycle count since the last power cycle" },
             { L"Source",    DxuiTextHAlign::Left,   60, true,  L"Host for input from this computer, Guest for the program's reads" },
             { L"Address",   DxuiTextHAlign::Left,   70, true,  L"The soft switch the program read or wrote" },
             { L"Input",     DxuiTextHAlign::Left,   90, true,  L"The key, button, axis or port, for host and guest rows alike" },
             { L"Value",     DxuiTextHAlign::Left,   80, true,  L"The byte read, the axis value, or the button's state" },
             { L"Meaning",   DxuiTextHAlign::Left,    0, true,  L"The entry written out" } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrepareView
//
//  Walks the rows from `from` on newest first, noting whether the next
//  paddle row is a read, so each PTRIG strobe is marked when a reported read
//  follows it.
//
////////////////////////////////////////////////////////////////////////////////

void InputLogPane::PrepareView (
    const std::vector<Row>  & rows,
    size_t                    from)
{
    bool    isReadNext = false;
    size_t  i          = 0;



    m_isTriggerRead.resize (rows.size(), false);
    std::fill (m_isTriggerRead.begin() + (ptrdiff_t) std::min (from, rows.size()), m_isTriggerRead.end(), false);

    for (i = rows.size(); i > from; i--)
    {
        if (rows[i - 1].kind != DebugLogRowKind::Event)
        {
            continue;
        }

        if (rows[i - 1].event.type == InputEventType::PaddleRead)
        {
            isReadNext = true;
        }
        else if (rows[i - 1].event.type == InputEventType::PaddleTrigger)
        {
            m_isTriggerRead[i - 1] = isReadNext;
            isReadNext             = false;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSettledCount
//
//  A PTRIG strobe is listed when a read follows it, so the last paddle row,
//  when it is a strobe, waits on the rows after it.
//
////////////////////////////////////////////////////////////////////////////////

size_t InputLogPane::GetSettledCount (
    const std::vector<Row>  & rows,
    size_t                    count) const
{
    size_t  i = 0;



    for (i = count; i > 0; i--)
    {
        if (rows[i - 1].kind != DebugLogRowKind::Event)
        {
            continue;
        }

        if (rows[i - 1].event.type == InputEventType::PaddleRead)
        {
            return count;
        }

        if (rows[i - 1].event.type == InputEventType::PaddleTrigger)
        {
            return i - 1;
        }
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Matches
//
//  A game-port event is listed by its pair's view's filter; the PTRIG
//  strobe by either filter, when a reported read follows it. Anything else
//  is listed by its source's keyboard filter, or the host's mouse filter.
//
////////////////////////////////////////////////////////////////////////////////

bool InputLogPane::Matches (
    const Row  & row,
    size_t       index) const
{
    const InputEvent  & event   = row.event;
    bool                isHost  = event.category == InputEventCategory::Host;
    bool                isMouse = event.type == InputEventType::HostMouseMove || event.type == InputEventType::HostMouseButton;
    bool                isShown = true;



    switch (GetGamePort (event))
    {
        case GamePort::None:
            isShown = isMouse ? m_lanes[kHostMouse] : m_lanes[isHost ? kHostKeyboard : kGuestKeyboard];
            break;

        case GamePort::Both:
            isShown = (m_lanes[kJoystick] || m_lanes[kPaddle]) && (event.type == InputEventType::Apple3AnalogRead || (index < m_isTriggerRead.size() && m_isTriggerRead[index]));
            break;

        case GamePort::Pair0:
            isShown = m_lanes[IsPairJoystick (0) ? kJoystick : kPaddle];
            break;

        case GamePort::Pair1:
            isShown = m_lanes[IsPairJoystick (1) ? kJoystick : kPaddle];
            break;
    }

    return isShown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeCells
//
////////////////////////////////////////////////////////////////////////////////

void InputLogPane::MakeCells (
    const Row  & row,
    Cells      & out) const
{
    EventText  text;



    out[kSource].text = (row.event.category == InputEventCategory::Host) ? L"Host" : L"Guest";

    FormatEvent (row.event, text);

    out[kAddress].text = std::move (text.address);
    out[kInput].text   = std::move (text.input);
    out[kValue].text   = std::move (text.value);
    out[kMeaning].text = std::move (text.meaning);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetFilterKey
//
//  FormatEvent's text comes from the type and the payload, every form of
//  which fits in 32 bits.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint64_t> InputLogPane::GetFilterKey (const Row & row, size_t column) const
{
    constexpr int  kTypeShift = 32;
    uint32_t       payload    = 0;



    static_assert (sizeof (row.event.payload) == sizeof (payload));

    if (column == kSource)
    {
        return (uint64_t) row.event.category;
    }

    if (column != kInput && column != kValue)
    {
        return std::nullopt;
    }

    std::memcpy (&payload, &row.event.payload, sizeof (payload));

    return ((uint64_t) row.event.type << kTypeShift) | payload;
}
