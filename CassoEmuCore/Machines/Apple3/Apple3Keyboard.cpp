#include "Pch.h"

#include "Apple3Keyboard.h"
#include "Apple3SystemVias.h"
#include "Core/StateReader.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Core/StateWriter.h"
#include "Debugger/Reverse/HeldInputWatch.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Devices/IInputEventSink.h"
#include "Devices/Via6522.h"





static constexpr Byte  s_kStrobe       = 0x80;
static constexpr Byte  s_kCodeMask     = 0x7F;
static constexpr Byte  s_kSpecialBit   = 0x80;
static constexpr Byte  s_kCaseBit      = 0x20;
static constexpr Byte  s_kControlBase  = 0x40;
static constexpr Byte  s_kLastControl  = 0x1A;
static constexpr Byte  s_kReturn       = 0x0D;
static constexpr Byte  s_kSpace        = 0x20;
static constexpr Word  s_kFirstClear   = 0xC010;

//  The keys other than the letters, Return and the special keys, from SVC
//  page 8.6: the code alone, with Shift, with Control, and with both. The
//  page prints Shift-Control-6 as $53; every other key's Shift-Control code
//  is its Shift code's low five bits or its Shift code, so it is $1E here.
static constexpr int  s_kAlone        = 0;
static constexpr int  s_kWithShift    = 1;
static constexpr int  s_kWithControl  = 2;
static constexpr int  s_kWithBoth     = 3;
static constexpr int  s_kCombinations = 4;

static constexpr std::array<std::array<Byte, s_kCombinations>, 21>  s_kSymbolKeys =
{ {
    { 0x31, 0x21, 0x31, 0x31 },     // 1
    { 0x32, 0x40, 0x32, 0x00 },     // 2
    { 0x33, 0x23, 0x33, 0x23 },     // 3
    { 0x34, 0x24, 0x34, 0x24 },     // 4
    { 0x35, 0x25, 0x35, 0x25 },     // 5
    { 0x36, 0x5E, 0x36, 0x1E },     // 6
    { 0x37, 0x26, 0x37, 0x26 },     // 7
    { 0x38, 0x2A, 0x38, 0x2A },     // 8
    { 0x39, 0x28, 0x39, 0x28 },     // 9
    { 0x30, 0x29, 0x30, 0x29 },     // 0
    { 0x2D, 0x5F, 0x2D, 0x1F },     // -
    { 0x3D, 0x2B, 0x3D, 0x2B },     // =
    { 0x5C, 0x7C, 0x7F, 0x1C },     // backslash
    { 0x5B, 0x7B, 0x1B, 0x1B },     // [
    { 0x5D, 0x7D, 0x1D, 0x1D },     // ]
    { 0x60, 0x7E, 0x60, 0x7E },     // `
    { 0x3B, 0x3A, 0x3B, 0x3A },     // ;
    { 0x27, 0x22, 0x27, 0x22 },     // '
    { 0x2C, 0x3C, 0x2C, 0x3C },     // ,
    { 0x2E, 0x3E, 0x2E, 0x3E },     // .
    { 0x2F, 0x3F, 0x2F, 0x3F },     // /
} };





////////////////////////////////////////////////////////////////////////////////
//
//  GetStrokeForChar
//
//  The key, Shift and Control that send a typed character. A lowercase
//  letter is its key alone and an uppercase one its key with Shift, since
//  the encoder sends the uppercase code for both. Control with a letter
//  sends the letter's low five bits. Return, not Control-M, sends $0D, and
//  Space, a special key, sends $A0. The rest come from the table, taking
//  the first combination that sends the character.
//
////////////////////////////////////////////////////////////////////////////////

Apple3Keyboard::Stroke Apple3Keyboard::GetStrokeForChar (Byte asciiChar)
{
    Byte    c      = (Byte) (asciiChar & s_kCodeMask);
    Stroke  stroke;



    if (c >= 'a' && c <= 'z')
    {
        stroke = { (Byte) (c - s_kCaseBit), false, false, true };
    }
    else if (c >= 'A' && c <= 'Z')
    {
        stroke = { c, true, false, true };
    }
    else if (c == s_kReturn)
    {
        stroke = { c, false, false, true };
    }
    else if (c == s_kSpace)
    {
        stroke = { (Byte) (c | s_kSpecialBit), false, false, true };
    }
    else if (c >= 1 && c <= s_kLastControl)
    {
        stroke = { (Byte) (c + s_kControlBase), false, true, true };
    }

    for (int combination = 0; !stroke.isValid && combination < s_kCombinations; combination++)
    {
        for (const auto & key : s_kSymbolKeys)
        {
            if (!stroke.isValid && key[(size_t) combination] == c)
            {
                bool  isShift   = combination == s_kWithShift   || combination == s_kWithBoth;
                bool  isControl = combination == s_kWithControl || combination == s_kWithBoth;



                stroke = { key[s_kAlone], isShift, isControl, true };
            }
        }
    }

    return stroke;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetStrokeForKeypadVk
//
//  A keypad key sends its character's code with bit 7 set, the special keys'
//  bit. Enter has Return's character, and the bit is clear for Return.
//
////////////////////////////////////////////////////////////////////////////////

Apple3Keyboard::Stroke Apple3Keyboard::GetStrokeForKeypadVk (WPARAM vk, bool isExtended)
{
    Byte    c      = 0;
    Stroke  stroke;



    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)
    {
        c = (Byte) ('0' + (vk - VK_NUMPAD0));
    }
    else if (vk == VK_DECIMAL)
    {
        c = '.';
    }
    else if (vk == VK_SUBTRACT)
    {
        c = '-';
    }
    else if (vk == VK_ADD)
    {
        c = ',';
    }
    else if (vk == VK_RETURN && isExtended)
    {
        c = s_kReturn;
    }

    if (c != 0)
    {
        stroke = { (Byte) (c | s_kSpecialBit), false, false, true };
    }

    return stroke;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TranslateTypedChar
//
//  The code the encoder sends for a typed character: the uppercase letter
//  whatever the case, and anything else as typed.
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple3Keyboard::TranslateTypedChar (Byte ch) const
{
    return (ch >= 'a' && ch <= 'z') ? (Byte) (ch - s_kCaseBit) : (Byte) (ch & s_kCodeMask);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnKeyLatched
//
//  With Alpha Lock set, a capital letter is its key without Shift.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Keyboard::OnKeyLatched (Byte asciiChar, bool isSpecialKey)
{
    Stroke  stroke = GetStrokeForChar (asciiChar);



    if (isSpecialKey)
    {
        stroke = { (Byte) (asciiChar | s_kSpecialBit), false, false, true };
    }
    else if (stroke.code >= 'A' && stroke.code <= 'Z' && !stroke.isControl && m_alphaLock.load (memory_order_acquire))
    {
        stroke.isShift = false;
    }

    m_strokeApple2.store  (m_apple2.load (memory_order_acquire), memory_order_release);
    m_strokeShift.store   (stroke.isShift,                       memory_order_release);
    m_strokeControl.store (stroke.isControl,                     memory_order_release);
    m_strokeSpecial.store ((stroke.code & s_kSpecialBit) != 0,   memory_order_release);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PressStroke
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Keyboard::PressStroke (const Stroke & stroke)
{
    m_latchedKey.store ((Byte) ((stroke.code & s_kCodeMask) | s_kStrobe), memory_order_release);

    m_strokeShift.store   (stroke.isShift,                       memory_order_release);
    m_strokeControl.store (stroke.isControl,                     memory_order_release);
    m_strokeSpecial.store ((stroke.code & s_kSpecialBit) != 0,   memory_order_release);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MapSpecialKey
//
//  The arrows, Tab and Escape, and Delete on the Apple /// Plus.
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple3Keyboard::MapSpecialKey (AppleSpecialKey key) const
{
    Byte  code = 0;



    switch (key)
    {
    case AppleSpecialKey::Left:     code = kAppleKeyLeft;   break;
    case AppleSpecialKey::Right:    code = kAppleKeyRight;  break;
    case AppleSpecialKey::Up:       code = kAppleKeyUp;     break;
    case AppleSpecialKey::Down:     code = kAppleKeyDown;   break;
    case AppleSpecialKey::Tab:      code = kAppleKeyTab;    break;
    case AppleSpecialKey::Escape:   code = kAppleKeyEscape; break;
    case AppleSpecialKey::Delete:   code = m_hasDeleteKey ? kAppleKeyDelete : 0; break;
    default:                                                break;
    }

    return code;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetKbPort
//
//  Shift and Control read as down while the host has them down or the last
//  key's stroke used them, so a pasted uppercase letter reads as shifted.
//  Bit 6 reads 1: with it 0 the ROM repeats its diagnostics instead of
//  booting (the branch at $F67B). Shift reads 1 while down, unlike the other
//  modifiers: the console driver inverts bits 2-5 and not bit 1.
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple3Keyboard::GetKbPort() const
{
    bool  isShift   = m_shift.load   (memory_order_acquire) || m_strokeShift.load   (memory_order_acquire);
    bool  isControl = m_control.load (memory_order_acquire) || m_strokeControl.load (memory_order_acquire);
    Byte  value     = 0;



    value |= m_anyKeyDown.load (memory_order_acquire)    ? kKbAnyKey  : 0;
    value |= isShift                                     ? kKbShift : 0;
    value |= isControl                                   ? 0 : kKbControl;
    value |= m_alphaLock.load (memory_order_acquire)     ? 0 : kKbAlphaLock;
    value |= m_apple1.load (memory_order_acquire)        ? 0 : kKbApple1;
    value |= m_strokeApple2.load (memory_order_acquire)  ? 0 : kKbApple2;
    value |= m_strokeSpecial.load (memory_order_acquire) ? kKbSpecial : 0;
    value |= kKbStartup;

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple3Keyboard::Read (Word address)
{
    Byte  value = 0;



    if (address >= kFirstKbPort && address <= kLastKbPort)
    {
        if (m_inputJournal != nullptr)
        {
            ObserveKbPort();
        }

        value = GetKbPort();
        NoteKbPortRead (address, value);

        if (m_heldInputWatch != nullptr)
        {
            m_heldInputWatch->CheckKeyDown ((value & kKbAnyKey) != 0);
        }

        return value;
    }

    value = AppleKeyboard::Read (address);

    if (address >= s_kFirstClear)
    {
        UpdateInterruptLine();
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryPeekIo
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3Keyboard::TryPeekIo (Word address, Byte & value)
{
    if (address >= kFirstKbPort && address <= kLastKbPort)
    {
        value = GetKbPort();
        return true;
    }

    return AppleKeyboard::TryPeekIo (address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
//  Alpha Lock is a latching key, so a reset doesn't change it.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Keyboard::Reset()
{
    AppleKeyboard::Reset();

    m_strokeShift.store   (false, memory_order_release);
    m_strokeControl.store (false, memory_order_release);
    m_strokeSpecial.store (false, memory_order_release);
    m_strokeApple2.store  (false, memory_order_release);

    m_lastKbPort = kNoKbPort;

    UpdateInterruptLine();
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteKbPortRead
//
//  The input log lists a read of the KB port only when its value differs
//  from the last read of it.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Keyboard::NoteKbPortRead (Word address, Byte value)
{
    if (!GetInputSinks().IsAny() || (int) value == m_lastKbPort)
    {
        return;
    }

    m_lastKbPort = value;
    GetInputSinks().ForEach ([&] (IInputEventSink & sink) { sink.OnApple3KbPortRead (address, value); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateInterruptLine
//
//  CA2 is low while the data ready flag is set; the VIA flags the falling
//  edge.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Keyboard::UpdateInterruptLine()
{
    Byte  latch   = m_latchedKey.load (memory_order_acquire);
    bool  isReady = (latch & s_kStrobe) != 0;



    m_lineLatch = latch;

    //  The CPU first reads a new key here, so the journal entry for the key
    //  is made here.
    if (m_inputJournal != nullptr)
    {
        ObserveLatch (latch);
    }

    if (m_vias != nullptr)
    {
        //  A key held behind live is in question here too: with the keyboard
        //  interrupt on, it interrupts the CPU before any port is read.
        if (m_heldInputWatch != nullptr && !isReady && (m_vias->GetE().GetIer() & Via6522::kIrqCa2) != 0)
        {
            m_heldInputWatch->CheckLatch (latch);
        }

        m_vias->GetE().SetCa2 (!isReady);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRepeatIntervalUs
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Apple3Keyboard::GetRepeatIntervalUs() const
{
    uint32_t  rate = m_apple2.load (memory_order_acquire) ? kFastRepeatRateHz : kRepeatRateHz;



    return kMicrosecondsPerSecond / rate;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
//  The base keyboard's section, then the modifier keys and the last
//  stroke's Shift, Control and bit 7.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple3Keyboard::SaveState (StateWriter & writer) const
{
    HRESULT  hr = S_OK;



    writer.BeginSection (kStateTag, kStateVersion);

    hr = AppleKeyboard::SaveState (writer);
    CHR (hr);

    writer.WriteBool (m_shift.load         (memory_order_acquire));
    writer.WriteBool (m_control.load       (memory_order_acquire));
    writer.WriteBool (m_alphaLock.load     (memory_order_acquire));
    writer.WriteBool (m_apple1.load        (memory_order_acquire));
    writer.WriteBool (m_apple2.load        (memory_order_acquire));
    writer.WriteBool (m_strokeShift.load   (memory_order_acquire));
    writer.WriteBool (m_strokeControl.load (memory_order_acquire));
    writer.WriteBool (m_strokeSpecial.load (memory_order_acquire));
    writer.WriteBool (m_strokeApple2.load  (memory_order_acquire));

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

HRESULT Apple3Keyboard::LoadState (StateReader & reader)
{
    HRESULT              hr      = S_OK;
    uint16_t             version = 0;
    std::array<bool, 8>  flags   = {};
    bool                 latched = false;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    hr = AppleKeyboard::LoadState (reader);
    CHR (hr);

    for (bool & flag : flags)
    {
        reader.ReadBool (flag);
    }

    latched = flags[4];

    if (version >= kFirstVersionWithApple2)
    {
        reader.ReadBool (latched);
    }

    hr = reader.EndSection();
    CHR (hr);

    m_shift.store         (flags[0], memory_order_release);
    m_control.store       (flags[1], memory_order_release);
    m_alphaLock.store     (flags[2], memory_order_release);
    m_apple1.store        (flags[3], memory_order_release);
    m_apple2.store        (flags[4], memory_order_release);
    m_strokeShift.store   (flags[5], memory_order_release);
    m_strokeControl.store (flags[6], memory_order_release);
    m_strokeSpecial.store (flags[7], memory_order_release);
    m_strokeApple2.store  (latched,  memory_order_release);

    SyncObservedInputs();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ObserveKbPort
//
//  CPU thread, journal attached: each KB port line another thread changed
//  since the last read of it, and the key-down line.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Keyboard::ObserveKbPort()
{
    ObserveKeyDown (m_anyKeyDown.load (memory_order_acquire));

    for (int index = 0; index < kObservedLineCount; index++)
    {
        ObserveLine (index, GetHostLine (index));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ObserveLine
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Keyboard::ObserveLine (int index, bool isOn)
{
    if (m_observedLine[(size_t) index] != isOn)
    {
        m_inputJournal->RecordObserved (m_inputJournal->GetCycle(), InputKind::Button, isOn ? 1 : 0,
                                        (uint16_t) ((int) InputLine::Apple3Shift + index), 0);
        m_observedLine[(size_t) index] = isOn;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetHostLine
//
//  The lines in InputLine order from Apple3Shift.
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3Keyboard::GetHostLine (int index) const
{
    const atomic<bool>  * lines[kObservedLineCount] = { &m_shift, &m_control, &m_alphaLock, &m_apple1, &m_strokeApple2,
                                                        &m_strokeShift, &m_strokeControl, &m_strokeSpecial };



    return lines[index]->load (memory_order_acquire);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetHostLine
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Keyboard::SetHostLine (int index, bool isOn)
{
    atomic<bool>  * lines[kObservedLineCount] = { &m_shift, &m_control, &m_alphaLock, &m_apple1, &m_strokeApple2,
                                                  &m_strokeShift, &m_strokeControl, &m_strokeSpecial };



    lines[index]->store (isOn, memory_order_release);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SampleHostInputs
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Keyboard::SampleHostInputs()
{
    AppleKeyboard::SampleHostInputs();

    if (m_inputJournal != nullptr)
    {
        for (int index = 0; index < kObservedLineCount; index++)
        {
            ObserveLine (index, GetHostLine (index));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncObservedInputs
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Keyboard::SyncObservedInputs()
{
    AppleKeyboard::SyncObservedInputs();

    for (int index = 0; index < kObservedLineCount; index++)
    {
        m_observedLine[(size_t) index] = GetHostLine (index);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyInput
//
//  Replay: a KB port line is set to the value a journal entry has;
//  anything else is the base keyboard's.
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3Keyboard::ApplyInput (const InputRecord & record)
{
    int   index     = (int) record.detail - (int) InputLine::Apple3Shift;
    bool  isApplied = record.kind == InputKind::Button && index >= 0 && index < kObservedLineCount;



    if (!isApplied)
    {
        return AppleKeyboard::ApplyInput (record);
    }

    SetHostLine (index, record.value != 0);
    m_observedLine[(size_t) index] = record.value != 0;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Keyboard::GetDiagnostics
//
//  The KA port's latch, the KB port's flags, the data ready flag that is the
//  strobe and the keyboard interrupt, and the repeat. Read without touching
//  the strobe, so the panel does not consume the key.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Keyboard::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    using P = IDiagnosticsProvider;

    static constexpr std::array<const char *, 8>  kKaBits = { "Data ready", "", "", "", "", "", "", "" };
    static constexpr std::array<const char *, 8>  kKbBits = { "Special key", "Startup", "Apple 2 up", "Apple 1 up", "Alpha Lock off", "Control up", "Shift down", "Any key down" };
    Byte                                          latch   = m_latchedKey.load (memory_order_acquire);
    bool                                          isReady = !IsStrobeClear();
    DiagnosticsGroup                              group   { "Keyboard", {} };



    group.rows.push_back (P::MakeByteRow ("Data ($C000)",  latch,       kKaBits));
    group.rows.push_back (P::MakeByteRow ("Flags ($C008)", GetKbPort(), kKbBits));
    group.rows.push_back (P::MakeFlagRow ("Strobe",        isReady));
    group.rows.push_back (P::MakeHexRow  ("Repeat key",    m_repeatKey.load (memory_order_acquire), P::kByteDigits));
    group.rows.push_back (P::MakeFlagRow ("Repeating",     m_repeatStarted));
    group.rows.push_back (P::MakeFlagRow ("Interrupt",     isReady));

    snapshot.groups.push_back (std::move (group));
}
