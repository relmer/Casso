#include "Pch.h"

#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple2/Common/ReadEdges.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Debugger/Reverse/HeldInputWatch.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleMouse.h"
#include "Machines/Apple2/Common/AppleSpeaker.h"
#include "Machines/Apple2/Common/CassettePort.h"
#include "Machines/Apple2/Common/SiriusJoyport.h"
#include "Devices/IInputEventSink.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eKeyboard
//
////////////////////////////////////////////////////////////////////////////////

Apple2eKeyboard::Apple2eKeyboard (MemoryBus * bus)
    : AppleKeyboard(),
      m_bus         (bus)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
//  Phase 6 / T060 / T061. The bus range $C000-$C063 covers more than the
//  keyboard logically owns; addresses outside the keyboard's logical
//  scope are forwarded to the canonical sibling device. The bank's
//  read-only status path enforces strobe-clear isolation (audit §1.2):
//  ONLY $C010 clears the strobe.
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple2eKeyboard::Read (Word address)
{
    Byte  value = 0;
    bool  isIn  = false;



    // Everything the soft-switch bank owns on a read, forwarded identically:
    //   $C011-$C01F  status reads (T061 ownership split)
    //   $C028        //c ROM-bank flip-flop (ROMBANK), which toggles the
    //                visible firmware bank on any access; unused on the //e,
    //                where the sibling no-ops with no ROM-bank switch attached
    //   $C050-$C05F  video display switches
    // $C00C-$C00F (80COL / ALTCHARSET) are write-only switches. A read of any
    // address in $C000-$C00F returns the keyboard latch (Sather p. 5-29), so
    // those reads stay with the base keyboard below.
    bool  isSoftSwitch = (address >= 0xC011 && address <= 0xC01F)
                         || (address == 0xC028)
                         || (address >= 0xC050 && address <= 0xC05F);


    // Each arm carries its own sibling test rather than sharing one up front:
    // with the sibling absent the address must keep falling through. The
    // cassette output comes first so $C028 toggles it on the //e; the //c,
    // whose ROM bank flips there, has no cassette port.
    if (address >= CassettePort::kFirstOutputAddress && address <= CassettePort::kLastOutputAddress && m_cassettePort != nullptr)
    {
        m_cassettePort->ToggleOutput();
    }
    else if (isSoftSwitch && m_softSwitchSibling != nullptr)
    {
        value = m_softSwitchSibling->Read (address);
    }
    else if (address >= 0xC030 && address <= 0xC03F && m_speakerSibling != nullptr)
    {
        // Speaker click.
        value = m_speakerSibling->Read (address);
    }
    else if (address == 0xC048 && m_mouse != nullptr)
    {
        // //c RSTXY: any access clears the mouse movement-interrupt latches.
        // No data behind the address — the read still returns 0.
        m_mouse->AccessRstXY();
    }
    else if (address >= kFirstButtonAddress && address < kFirstButtonAddress + kButtonCount)
    {
        value = ReadButton (address);
        EmitButtonRead (address, value);
    }
    else if (address == CassettePort::kInputAddress && m_cassettePort != nullptr)
    {
        // Cassette input, bit 7; the rest of the byte reads 0 as before.
        value = m_cassettePort->ReadInputLevel() ? CassettePort::kInputBit : 0;
    }
    else if (address == kwEightyColumnSwitch && m_apple2cMode.load (memory_order_acquire))
    {
        // $C060 (RD80SW): the //c 80/40 case switch, bit 7. A switch pressed
        // in (down) reads bit 7 set (0x80) = 80 columns; a switch out (up)
        // reads bit 7 clear (0x00) = 40 columns (Apple TIL02094, matching the
        // constants). On the //e there is no device here — $C060 stays the
        // floating-bus 0.
        isIn = m_eightyColSwitchIn.load (memory_order_acquire);

        if (m_inputJournal != nullptr)
        {
            ObserveLine (InputLine::EightyColumnSwitch, isIn);
        }

        value = isIn ? kEightyColSwitchIn : kEightyColSwitchOut;
    }
    else if (address <= 0xC010)
    {
        // $C000-$C00F (keyboard data) and $C010 (strobe-clear) belong to the
        // base AppleKeyboard. Other unowned addresses ($C020-$C02F,
        // $C040-$C04F, $C060) keep the 0 — no device behind them on a //e.
        value = AppleKeyboard::Read (address);
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryPeekIo
//
//  Read's byte for each address, worked out as Read works it out, with
//  nothing toggled, cleared or observed: the soft-switch bank's and the
//  speaker's addresses from them, the buttons, the cassette input and the
//  //c 80/40 switch, the keyboard's own two switches, and 0 where no device
//  drives the bus.
//
////////////////////////////////////////////////////////////////////////////////

bool Apple2eKeyboard::TryPeekIo (Word address, Byte & value)
{
    bool  isSoftSwitch = (address >= 0xC011 && address <= 0xC01F)
                         || (address == 0xC028)
                         || (address >= 0xC050 && address <= 0xC05F);



    value = 0;

    if (address >= CassettePort::kFirstOutputAddress && address <= CassettePort::kLastOutputAddress && m_cassettePort != nullptr)
    {
        return true;
    }

    if (isSoftSwitch && m_softSwitchSibling != nullptr)
    {
        return m_softSwitchSibling->TryPeekIo (address, value);
    }

    if (address >= 0xC030 && address <= 0xC03F && m_speakerSibling != nullptr)
    {
        return m_speakerSibling->TryPeekIo (address, value);
    }

    if (address >= kFirstButtonAddress && address < kFirstButtonAddress + kButtonCount)
    {
        value = PeekButton (address);
        return true;
    }

    if (address == CassettePort::kInputAddress && m_cassettePort != nullptr)
    {
        value = m_cassettePort->PeekInputLevel() ? CassettePort::kInputBit : 0;
        return true;
    }

    if (address == kwEightyColumnSwitch && m_apple2cMode.load (memory_order_acquire))
    {
        value = m_eightyColSwitchIn.load (memory_order_acquire) ? kEightyColSwitchIn : kEightyColSwitchOut;
        return true;
    }

    if (address <= 0xC010)
    {
        return AppleKeyboard::TryPeekIo (address, value);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PeekButton
//
//  ReadButton's byte, with nothing journaled or watched.
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple2eKeyboard::PeekButton (Word address) const
{
    int   index    = static_cast<int> (address - kFirstButtonAddress);
    bool  isDown   = false;
    Byte  joyValue = 0;



    if (m_joyport != nullptr && m_joyport->TryPeekButton (index, joyValue))
    {
        return joyValue;
    }

    if (address == 0xC061)
    {
        isDown = m_openApple.load (memory_order_acquire) || m_holdOpenApple.load (memory_order_acquire);
    }
    else if (address == 0xC062)
    {
        isDown = IsClosedAppleDown();
    }
    else if (m_mouse != nullptr)
    {
        return m_mouse->PeekButton();
    }
    else
    {
        // Active low: bit 7 is 1 with Shift up.
        return m_shift.load (memory_order_acquire) ? 0x00 : 0x80;
    }

    return isDown ? 0x80 : 0x00;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadButton
//
//  $C061-$C063. An attached Joyport answers first, so Open Apple, Closed
//  Apple and Shift change nothing while it is active; when it declines
//  (detached, or in its window after a reset) the lines are the keys:
//
//    $C061  Open Apple (bit 7), or the key held through a reset
//    $C062  Closed Apple (bit 7), or the key held through a reset; up through
//           a reset with Open Apple alone, whatever the host's key does
//    $C063  Shift on the //e, ACTIVE LOW: bit 7 is 1 with Shift up and 0
//           with it down. The mouse button on the //c, also ACTIVE LOW.
//
//  The //e is a board from 820-0087-C on, where the X6 jumper connects PB2
//  to the keyboard's Shift line. A 1k resistor pulls that line to +5V and a
//  Shift key grounds it (Apple IIe Technical Note 9). The Apple keys are
//  wired like paddle buttons, so they read 1 when pressed.
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple2eKeyboard::ReadButton (Word address)
{
    constexpr int  kOpenAppleButton   = 0;
    constexpr int  kClosedAppleButton = 1;
    constexpr int  kShiftButton       = 2;
    int            index              = static_cast<int> (address - kFirstButtonAddress);
    Byte           value              = 0;
    bool           isHost             = false;
    bool           isHeld             = false;
    bool           isDown             = false;
    Byte           joyValue           = 0;



    if (m_joyport != nullptr && m_joyport->TryReadButton (index, joyValue))
    {
        value = joyValue;
    }
    else if (address == 0xC061)
    {
        isHost = m_openApple.load (memory_order_acquire);

        if (m_inputJournal != nullptr)
        {
            ObserveLine (InputLine::OpenApple, isHost);
        }

        isHeld = m_holdOpenApple.load (memory_order_acquire);
        isDown = isHost || isHeld;
        value  = isDown ? 0x80 : 0x00;

        if (m_heldInputWatch != nullptr && !isHeld)
        {
            m_heldInputWatch->CheckButton (kOpenAppleButton, isHost);
        }
    }
    else if (address == 0xC062)
    {
        isHost = m_closedApple.load (memory_order_acquire);

        if (m_inputJournal != nullptr)
        {
            ObserveLine (InputLine::ClosedApple, isHost);
        }

        isHeld = m_holdOpenApple.load (memory_order_acquire) || m_holdClosedApple.load (memory_order_acquire);
        isDown = IsClosedAppleDown();
        value  = isDown ? 0x80 : 0x00;

        if (m_heldInputWatch != nullptr && !isHeld)
        {
            m_heldInputWatch->CheckButton (kClosedAppleButton, isHost);
        }
    }
    else if (m_mouse != nullptr)
    {
        value = m_mouse->ReadButton();
    }
    else
    {
        isHost = m_shift.load (memory_order_acquire);

        if (m_inputJournal != nullptr)
        {
            ObserveLine (InputLine::Shift, isHost);
        }

        if (m_heldInputWatch != nullptr)
        {
            m_heldInputWatch->CheckButton (kShiftButton, isHost);
        }

        value = isHost ? 0x00 : 0x80;
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ObserveLine
//
//  CPU thread, journal attached. Records a switch another thread changed
//  since the last read that saw it.
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) void Apple2eKeyboard::ObserveLine (InputLine line, bool isOn)
{
    int  index = static_cast<int> (line);



    if (m_observedLine[index] != isOn)
    {
        m_inputJournal->RecordObserved (m_inputJournal->GetCycle(), InputKind::Button, isOn ? 1 : 0, static_cast<uint16_t> (line), 0);
        m_observedLine[index] = isOn;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SampleHostInputs
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eKeyboard::SampleHostInputs()
{
    AppleKeyboard::SampleHostInputs();

    ObserveLine (InputLine::OpenApple,          m_openApple.load         (memory_order_acquire));
    ObserveLine (InputLine::ClosedApple,        m_closedApple.load       (memory_order_acquire));
    ObserveLine (InputLine::Shift,              m_shift.load             (memory_order_acquire));
    ObserveLine (InputLine::EightyColumnSwitch, m_eightyColSwitchIn.load (memory_order_acquire));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncObservedInputs
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eKeyboard::SyncObservedInputs()
{
    AppleKeyboard::SyncObservedInputs();

    m_observedLine[static_cast<int> (InputLine::OpenApple)]          = m_openApple.load         (memory_order_acquire);
    m_observedLine[static_cast<int> (InputLine::ClosedApple)]        = m_closedApple.load       (memory_order_acquire);
    m_observedLine[static_cast<int> (InputLine::Shift)]              = m_shift.load             (memory_order_acquire);
    m_observedLine[static_cast<int> (InputLine::EightyColumnSwitch)] = m_eightyColSwitchIn.load (memory_order_acquire);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyInput
//
////////////////////////////////////////////////////////////////////////////////

bool Apple2eKeyboard::ApplyInput (const InputRecord & record)
{
    bool  isOn      = record.value != 0;
    bool  isApplied = record.kind == InputKind::Button && record.detail < kObservedLineCount;



    if (!isApplied)
    {
        isApplied = AppleKeyboard::ApplyInput (record);
    }
    else
    {
        switch (static_cast<InputLine> (record.detail))
        {
            case InputLine::OpenApple:          m_openApple.store         (isOn, memory_order_release); break;
            case InputLine::ClosedApple:        m_closedApple.store       (isOn, memory_order_release); break;
            case InputLine::Shift:              m_shift.store             (isOn, memory_order_release); break;
            default:                            m_eightyColSwitchIn.store (isOn, memory_order_release); break;
        }

        m_observedLine[record.detail] = isOn;
    }

    return isApplied;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmitButtonRead
//
//  CPU thread. Coalesced emit for a guest read of $C061-$C063: fires only
//  when that button's returned byte changed since the last emit, so a tight
//  button-poll loop yields one event per press / release edge.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eKeyboard::EmitButtonRead (Word address, Byte value)
{
    int  idx = static_cast<int> (address - kFirstButtonAddress);



    // The same byte as last reported is no edge, so a tight poll loop is one
    // report. The edge moves whether or not anything listens, since it is
    // part of the saved state.
    if (m_lastEmittedButton[idx] != value)
    {
        m_lastEmittedButton[idx] = value;

        if (GetInputSinks().IsAny())
        {
            GetInputSinks().ForEach ([&] (IInputEventSink & sink) { sink.OnButtonRead (address, value); });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetOpenApple
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eKeyboard::SetOpenApple (bool pressed)
{
    m_openApple.store (pressed, memory_order_release);
    EmitHostButton (0, pressed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetClosedApple
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eKeyboard::SetClosedApple (bool pressed)
{
    m_closedApple.store (pressed, memory_order_release);
    EmitHostButton (1, pressed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmitHostButton
//
//  Host UI thread. Coalesced emit for a host-set joystick button: fires
//  only when the staged button state changed since the last host-input emit.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eKeyboard::EmitHostButton (int index, bool pressed)
{
    IInputEventSink * sink  = GetInputSink();
    int               value = pressed ? 1 : 0;



    // Same coalescing rule as EmitButtonRead, on the host side.
    if (sink != nullptr && m_lastEmittedHostButton[index] != value)
    {
        m_lastEmittedHostButton[index] = value;
        sink->OnHostButton (index, pressed);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDiagnostics
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eKeyboard::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    DiagnosticsGroup  group { "Modifier keys", {} };



    AppleKeyboard::GetDiagnostics (snapshot);

    group.rows.push_back (MakeFlagRow ("Open Apple",   IsOpenAppleDown()));
    group.rows.push_back (MakeFlagRow ("Closed Apple", IsClosedAppleDown()));
    group.rows.push_back (MakeFlagRow ("Shift",        IsShiftPressed()));

    snapshot.groups.push_back (std::move (group));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TranslateTypedChar
//
//  The //e keyboard types lowercase, so a typed character passes through in
//  the case it arrived in. Folding it would make ProDOS and AppleWorks
//  unusable on the machines whose keyboard advance was lowercase.
//
//  The //c keyboard-layout switch is NOT applied here. It remaps the encoder
//  rather than the case, it must not touch injected text, and it needs the
//  host layout for context, so the shell applies MapTypedChar to physical
//  keystrokes before they ever reach the latch.
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple2eKeyboard::TranslateTypedChar (Byte ch) const
{
    return ch;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MapSpecialKey
//
//  The //e keyboard has every key the base class lacks: four-way cursor
//  control, TAB and DELETE, all of which arrived with this model. The //c
//  inherits the same key set.
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple2eKeyboard::MapSpecialKey (AppleSpecialKey key) const
{
    Byte  code = AppleKeyboard::MapSpecialKey (key);



    switch (key)
    {
        case AppleSpecialKey::Up:
            code = kAppleKeyUp;
            break;

        case AppleSpecialKey::Down:
            code = kAppleKeyDown;
            break;

        case AppleSpecialKey::Tab:
            code = kAppleKeyTab;
            break;

        case AppleSpecialKey::Delete:
            code = kAppleKeyDelete;
            break;

        default:
            // Left, Right and Escape are shared with the ][ / ][+, so the
            // base class already resolved them.
            break;
    }

    return code;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MapTypedChar
//
//  Route one physical keystroke through the //c keyboard-layout switch. When
//  the machine is a //c and the keyboard switch is engaged (Dvorak), the
//  character the host produced on a QWERTY key is remapped to the character
//  the Dvorak encoder would have produced for that same physical key. In every
//  other case the character passes through unchanged.
//
//  The remap only makes sense when the HOST layout is QWERTY. If the host is
//  itself Dvorak, the character we received is already the one the user
//  intended, so remapping would double-translate; we therefore leave the
//  stream untouched whenever the host is Dvorak, regardless of the switch.
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple2eKeyboard::MapTypedChar (Byte ascii) const
{
    bool  remaps = m_apple2cMode.load          (memory_order_acquire)
                   && m_keyboardSwitchDvorak.load (memory_order_acquire)
                   && !m_hostKeyboardDvorak.load  (memory_order_acquire);



    return remaps ? QwertyToDvorak (ascii) : ascii;
}





////////////////////////////////////////////////////////////////////////////////
//
//  US-QWERTY to US-Dvorak character map
//
//  One row per physical key, unshifted and shifted forms side by side, laid
//  out in the keyboard's own row order so a line reads as the key it
//  describes. Anything absent -- digits, whitespace, every control code --
//  sits on the same physical key in both layouts and passes through.
//
////////////////////////////////////////////////////////////////////////////////

struct DvorakKey
{
    char  qwerty;
    char  dvorak;
};

static constexpr DvorakKey  s_kDvorakMap[] =
{
    // Top letter row: q w e r t y u i o p [ ]
    { 'q' , '\'' },  { 'Q' , '"'  },
    { 'w' , ','  },  { 'W' , '<'  },
    { 'e' , '.'  },  { 'E' , '>'  },
    { 'r' , 'p'  },  { 'R' , 'P'  },
    { 't' , 'y'  },  { 'T' , 'Y'  },
    { 'y' , 'f'  },  { 'Y' , 'F'  },
    { 'u' , 'g'  },  { 'U' , 'G'  },
    { 'i' , 'c'  },  { 'I' , 'C'  },
    { 'o' , 'r'  },  { 'O' , 'R'  },
    { 'p' , 'l'  },  { 'P' , 'L'  },
    { '[' , '/'  },  { '{' , '?'  },
    { ']' , '='  },  { '}' , '+'  },

    // Home row: a s d f g h j k l ; '
    { 'a' , 'a'  },  { 'A' , 'A'  },
    { 's' , 'o'  },  { 'S' , 'O'  },
    { 'd' , 'e'  },  { 'D' , 'E'  },
    { 'f' , 'u'  },  { 'F' , 'U'  },
    { 'g' , 'i'  },  { 'G' , 'I'  },
    { 'h' , 'd'  },  { 'H' , 'D'  },
    { 'j' , 'h'  },  { 'J' , 'H'  },
    { 'k' , 't'  },  { 'K' , 'T'  },
    { 'l' , 'n'  },  { 'L' , 'N'  },
    { ';' , 's'  },  { ':' , 'S'  },
    { '\'', '-'  },  { '"' , '_'  },

    // Bottom row: z x c v b n m , . /
    { 'z' , ';'  },  { 'Z' , ':'  },
    { 'x' , 'q'  },  { 'X' , 'Q'  },
    { 'c' , 'j'  },  { 'C' , 'J'  },
    { 'v' , 'k'  },  { 'V' , 'K'  },
    { 'b' , 'x'  },  { 'B' , 'X'  },
    { 'n' , 'b'  },  { 'N' , 'B'  },
    { 'm' , 'm'  },  { 'M' , 'M'  },
    { ',' , 'w'  },  { '<' , 'W'  },
    { '.' , 'v'  },  { '>' , 'V'  },
    { '/' , 'z'  },  { '?' , 'Z'  },

    // Number-row tail: the '-' and '=' keys carry the bracket pair.
    { '-' , '['  },  { '_' , '{'  },
    { '=' , ']'  },  { '+' , '}'  },
};





////////////////////////////////////////////////////////////////////////////////
//
//  QwertyToDvorak
//
//  Maps a character produced on a US-QWERTY key to the character the US Dvorak
//  Simplified Keyboard produces on the same physical key — the exact remap the
//  //c keyboard switch performs in its encoder. Digits, whitespace, and every
//  control code pass through untouched (their key positions are identical in
//  both layouts). Both letter cases and the shifted punctuation are covered.
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple2eKeyboard::QwertyToDvorak (Byte ascii)
{
    Byte  mapped = ascii;



    for (const DvorakKey & k : s_kDvorakMap)
    {
        if (k.qwerty == (char) ascii)
        {
            mapped = (Byte) k.dvorak;
            break;
        }
    }

    return mapped;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Write
//
//  Phase 6 / T060 strobe-clear isolation: ONLY $C010 (read OR write)
//  clears the strobe. $C011-$C01F writes are routed to the soft-switch
//  bank (status-read mirrors; the bank's Write is a no-op) and MUST NOT
//  fall through to the base which would clear the strobe.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eKeyboard::Write (Word address, Byte value)
{
    // The soft-switch bank's addresses. $C028 is the //c ROM-bank flip-flop,
    // which toggles on a write too (no-op on the //e). Note $C010 is NOT here:
    // it is tested first below so a strobe-clear write always reaches the base
    // even though $C000-$C00F otherwise belongs to the bank.
    bool  isSoftSwitch = (address >= 0xC000 && address <= 0xC00F)
                         || (address >= 0xC011 && address <= 0xC01F)
                         || (address == 0xC028)
                         || (address >= 0xC050 && address <= 0xC05F);



    if (address == 0xC010)
    {
        AppleKeyboard::Write (address, value);
    }
    else if (address >= CassettePort::kFirstOutputAddress && address <= CassettePort::kLastOutputAddress && m_cassettePort != nullptr)
    {
        m_cassettePort->ToggleOutput();
    }
    else if (isSoftSwitch && m_softSwitchSibling != nullptr)
    {
        m_softSwitchSibling->Write (address, value);
    }
    else if (address >= 0xC030 && address <= 0xC03F && m_speakerSibling != nullptr)
    {
        m_speakerSibling->Write (address, value);
    }
    else if (address == 0xC048 && m_mouse != nullptr)
    {
        // //c RSTXY: any access — the firmware acks with STA $C048.
        m_mouse->AccessRstXY();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eKeyboard::Reset()
{
    AppleKeyboard::Reset();

    m_openApple.store   (false, memory_order_release);
    m_closedApple.store (false, memory_order_release);
    m_shift.store       (false, memory_order_release);

    // A hold belongs to the soft reset it was armed for; a power cycle
    // is a different event and starts with no key down.
    m_holdOpenApple.store   (false, memory_order_release);
    m_holdClosedApple.store (false, memory_order_release);
    m_resetHoldCycles.store (0,     memory_order_release);
    m_holdEscape.store      (false, memory_order_release);

    m_lastEmittedButton[0] = -1;
    m_lastEmittedButton[1] = -1;
    m_lastEmittedButton[2] = -1;

    m_lastEmittedHostButton[0] = -1;
    m_lastEmittedHostButton[1] = -1;

    SyncObservedInputs();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HoldAppleKeysThroughReset
//
//  Armed on the CPU thread just before the reset it belongs to, from the
//  host key state captured on the UI thread when the reset was requested.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eKeyboard::HoldAppleKeysThroughReset (bool openApple, bool closedApple)
{
    m_holdOpenApple.store   (openApple,   memory_order_release);
    m_holdClosedApple.store (closedApple, memory_order_release);
    m_resetHoldCycles.store ((openApple || closedApple) ? kResetHoldCycles : 0, memory_order_release);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TickResetHold
//
//  Counts the hold down in emulated cycles; when it runs out the held keys
//  read as whatever the host says again.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eKeyboard::TickResetHold (uint32_t cycles)
{
    uint32_t  left = m_resetHoldCycles.load (memory_order_acquire);



    if (left == 0)
    {
        return;
    }

    left = (cycles >= left) ? 0 : left - cycles;
    m_resetHoldCycles.store (left, memory_order_release);

    if (left == 0)
    {
        m_holdOpenApple.store   (false, memory_order_release);
        m_holdClosedApple.store (false, memory_order_release);

        if (m_holdEscape.exchange (false, memory_order_acq_rel))
        {
            SetKeyDown (false);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eKeyboard::HoldEscapeThroughReset
//
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eKeyboard::HoldEscapeThroughReset()
{
    PressKey   (kAppleKeyEscape);
    SetKeyDown (true);

    m_holdEscape.store      (true,             memory_order_release);
    m_resetHoldCycles.store (kResetHoldCycles, memory_order_release);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftReset
//
//  Real //e behavior: a CPU /RESET pulse does NOT lift the user's finger
//  off Open Apple, Closed Apple, or Shift. The firmware reads $C061 at
//  reset specifically to decide warm-vs-autoboot, so clearing those
//  modifiers here would break Ctrl+Open-Apple+Reset autoboot. Only the
//  latched-character byte at $C000 needs to clear (handled by the base
//  class) so a stale typeahead doesn't survive the reset.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eKeyboard::SoftReset()
{
    // Bypass the virtual chain: AppleKeyboard::SoftReset -> Reset() would
    // dispatch to Apple2eKeyboard::Reset and clobber the modifiers we
    // need to preserve. Just clear the latched-character byte directly.
    AppleKeyboard::Reset();

    // The first read of each button after a reset is reported, as the
    // keyboard's are.
    std::ranges::fill (m_lastEmittedButton, -1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Create
//
////////////////////////////////////////////////////////////////////////////////

unique_ptr<MemoryDevice> Apple2eKeyboard::Create (const DeviceConfig & config, MemoryBus & bus)
{
    UNREFERENCED_PARAMETER (config);

    return make_unique<Apple2eKeyboard> (&bus);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple2eKeyboard::SaveState (StateWriter & writer) const
{
    HRESULT  hr = S_OK;



    writer.BeginSection (kStateTag, kStateVersion);

    hr = AppleKeyboard::SaveState (writer);
    CHR (hr);

    writer.WriteBool   (m_openApple.load            (memory_order_acquire));
    writer.WriteBool   (m_closedApple.load          (memory_order_acquire));
    writer.WriteBool   (m_holdOpenApple.load        (memory_order_acquire));
    writer.WriteBool   (m_holdClosedApple.load      (memory_order_acquire));
    writer.WriteUInt32 (m_resetHoldCycles.load      (memory_order_acquire));
    writer.WriteBool   (m_shift.load                (memory_order_acquire));
    writer.WriteBool   (m_eightyColSwitchIn.load    (memory_order_acquire));
    writer.WriteBool   (m_keyboardSwitchDvorak.load (memory_order_acquire));

    ReadEdges::Save (writer, m_lastEmittedButton);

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

HRESULT Apple2eKeyboard::LoadState (StateReader & reader)
{
    HRESULT   hr                   = S_OK;
    uint16_t  version              = 0;
    bool      openApple            = false;
    bool      closedApple          = false;
    bool      holdOpenApple        = false;
    bool      holdClosedApple      = false;
    uint32_t  resetHoldCycles      = 0;
    bool      shift                = false;
    bool      eightyColSwitchIn    = false;
    bool      keyboardSwitchDvorak = false;
    bool      isEdgesOk            = true;
    bool      isEscapeDown         = false;
    int       edges[kButtonCount]  = { -1, -1, -1 };
    size_t    i                    = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    hr = AppleKeyboard::LoadState (reader);
    CHR (hr);

    reader.ReadBool   (openApple);
    reader.ReadBool   (closedApple);
    reader.ReadBool   (holdOpenApple);
    reader.ReadBool   (holdClosedApple);
    reader.ReadUInt32 (resetHoldCycles);
    reader.ReadBool   (shift);
    reader.ReadBool   (eightyColSwitchIn);
    reader.ReadBool   (keyboardSwitchDvorak);

    if (version >= kReadEdgesVersion)
    {
        isEdgesOk = ReadEdges::Load (reader, edges);
    }

    hr = reader.EndSection();
    CHR (hr);

    CBREx (resetHoldCycles <= kResetHoldCycles, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (isEdgesOk,                           HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    m_openApple.store            (openApple,            memory_order_release);
    m_closedApple.store          (closedApple,          memory_order_release);
    m_holdOpenApple.store        (holdOpenApple,        memory_order_release);
    m_holdClosedApple.store      (holdClosedApple,      memory_order_release);
    m_resetHoldCycles.store      (resetHoldCycles,      memory_order_release);

    //  Escape isn't in the state. With no Apple key the time counted is for
    //  Escape, and with one, Escape is the key last pressed and is down.
    isEscapeDown = m_anyKeyDown.load (memory_order_acquire) && (m_latchedKey.load (memory_order_acquire) & 0x7F) == kAppleKeyEscape;
    m_holdEscape.store (resetHoldCycles > 0 && (isEscapeDown || (!holdOpenApple && !holdClosedApple)), memory_order_release);

    m_shift.store                (shift,                memory_order_release);
    m_eightyColSwitchIn.store    (eightyColSwitchIn,    memory_order_release);
    m_keyboardSwitchDvorak.store (keyboardSwitchDvorak, memory_order_release);

    for (i = 0; i < kButtonCount; i++)
    {
        m_lastEmittedButton[i] = edges[i];
    }

    for (i = 0; i < kHostButtonCount; i++)
    {
        m_lastEmittedHostButton[i] = -1;
    }

    SyncObservedInputs();

Error:
    return hr;
}
