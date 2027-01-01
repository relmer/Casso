#pragma once

#include "Pch.h"
#include "Core/IMachineState.h"
#include "Core/MemoryDevice.h"
#include "Core/ObserverSlots.h"
#include "Debugger/IDiagnosticsProvider.h"

class HeldInputWatch;
class IInputEventSink;
class InputJournal;
struct InputRecord;
struct DeviceConfig;
struct MachineConfig;
class MemoryBus;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple II key codes
//
//  The Apple II keyboard maps special keys to ASCII control characters.
//
////////////////////////////////////////////////////////////////////////////////

static constexpr Byte kAppleKeyLeft    = 0x08;   // Backspace / cursor left
static constexpr Byte kAppleKeyRight   = 0x15;   // NAK / cursor right
static constexpr Byte kAppleKeyUp      = 0x0B;   // VT / cursor up
static constexpr Byte kAppleKeyDown    = 0x0A;   // LF / cursor down
static constexpr Byte kAppleKeyTab     = 0x09;   // HT / tab
static constexpr Byte kAppleKeyEscape  = 0x1B;   // Escape
static constexpr Byte kAppleKeyDelete  = 0x7F;   // Delete





////////////////////////////////////////////////////////////////////////////////
//
//  AppleSpecialKey
//
//  A key on the Apple keyboard identified by the key itself rather than by
//  the character it sends. Which of these a machine physically has differs by
//  model, and that question cannot be asked of the code alone: a ][+ has no
//  TAB key, yet Ctrl+I on that same keyboard still sends $09.
//
////////////////////////////////////////////////////////////////////////////////

enum class AppleSpecialKey
{
    Left,
    Right,
    Up,
    Down,
    Tab,
    Escape,
    Delete,
};





////////////////////////////////////////////////////////////////////////////////
//
//  AppleKeyboard
//
//  Apple II/II+ uppercase-only keyboard mapped at $C000/$C010.
//  $C000: Read returns last key pressed with bit 7 as strobe.
//  $C010: Any read clears the strobe (bit 7 of $C000).
//
////////////////////////////////////////////////////////////////////////////////

class AppleKeyboard : public MemoryDevice, public IDiagnosticsProvider, public IMachineState
{
public:
    AppleKeyboard ();

    Byte  Read      (Word address) override;
    void  Write     (Word address, Byte value) override;
    bool  TryPeekIo (Word address, Byte & value) override;
    Word  GetStart  () const override { return 0xC000; }
    Word  GetEnd    () const override { return 0xC01F; }
    void  Reset     () override;
    void  SoftReset () override;

    // Called from EmulatorShell when a key event arrives (UI thread)
    void PressKey (Byte asciiChar);

    // Which code this machine's keyboard sends for a named key, or 0 when it
    // has no such key. PressSpecialKey latches it and returns the same, so a
    // caller can tell an absent key from a pressed one.
    virtual Byte MapSpecialKey   (AppleSpecialKey key) const;
    Byte         PressSpecialKey (AppleSpecialKey key);

    // Check if the strobe is clear (CPU has consumed the previous key)
    bool IsStrobeClear () const { return (m_latchedKey.load (memory_order_acquire) & 0x80) == 0; }

    // Read-only floating-bus accessor for the //e soft-switch bank
    // ($C011-$C01F status reads): returns the data bits 0-6 of the
    // latched key without clearing the strobe. (Phase 6 / FR-001 /
    // audit §1.2, §4.) Independent of the strobe-bit-7 state.
    Byte GetLatchedKeyDataBits () const
    {
        return static_cast<Byte> (m_latchedKey.load (memory_order_acquire) & 0x7F);
    }

    // The same bits for a guest status read on the CPU thread, which also
    // journals a latch another thread wrote since the last read.
    Byte ReadLatchedKeyDataBits();

    // Reverse execution. While a journal is attached, the first CPU-thread
    // read to see a latch value or key-down state another thread wrote
    // records it there; detached (null), each read pays one null test.
    // Attaching takes the current state as already seen.
    void SetInputJournal (InputJournal * journal);

    // Replay: put back a value a read observed, as a journal record holds
    // it. Returns false for a record this keyboard does not hold.
    virtual bool ApplyInput (const InputRecord & record);

    // Journal attached, at a slice boundary: records what another thread
    // changed since it was last seen, as a read would.
    virtual void SampleHostInputs();

    // Reverse execution, behind live: while attached, a read the input held
    // back would change is reported to the watch. Null detaches.
    void SetHeldInputWatch (HeldInputWatch * watch) { m_heldInputWatch = watch; }

    // The latch a typed character leaves, strobe set, as PressKey sets it.
    Byte GetTypedLatch (Byte asciiChar) const { return static_cast<Byte> (TranslateTypedChar (asciiChar) | 0x80); }

    // Latch a key from the CPU thread when the caller journals the key
    // itself (a paste), so the next read does not record it a second time.
    void PressKeyOnCpuThread (Byte asciiChar);

    // The characters of a paste not typed yet, for the panel (CPU thread).
    void SetPasteRemaining (size_t count) { m_pasteRemaining = count; }

    // Called from EmulatorShell for special keys (UI thread)
    void SetKeyDown (bool down) { m_anyKeyDown.store (down, memory_order_release); }

    // Authentic Apple //e keyboard auto-repeat cadence: a held key arms
    // the $C000 strobe once, waits ~half a second, then re-arms it at
    // ~15 characters per second. Measured in real elapsed microseconds,
    // not emulated cycles: the //e generates its repeat in the keyboard
    // encoder, off an oscillator of its own, so the cadence a typist
    // feels does not follow the CPU clock. Timing it in guest cycles made
    // Double speed repeat twice as fast and Maximum speed -- which runs
    // uncapped, tens of times real -- repeat far faster than anyone can
    // type against.
    static constexpr uint32_t kKeyRepeatDelayMs      = 500;
    static constexpr uint32_t kKeyRepeatRateHz       = 15;
    static constexpr uint32_t kMillisecondsPerSecond = 1000;
    static constexpr uint32_t kMicrosecondsPerSecond = 1000000;
    static constexpr uint32_t kKeyRepeatDelayUs =
        kKeyRepeatDelayMs * (kMicrosecondsPerSecond / kMillisecondsPerSecond);
    static constexpr uint32_t kKeyRepeatIntervalUs =
        kMicrosecondsPerSecond / kKeyRepeatRateHz;

    // Arm the emulated //e keyboard auto-repeat for a freshly-pressed key
    // (UI thread). The host OS auto-repeat is suppressed by the shell; the
    // authentic //e delay-then-repeat cadence is regenerated here instead.
    // Every code arms, $00 (Ctrl+@) included. Also raises the UI-thread
    // host key-down notification on the attached input sink.
    void BeginKeyRepeat (Byte asciiChar);

    // Disarm the auto-repeat on key release (UI thread), raising the
    // matching host key-up notification once.
    void EndKeyRepeat();

    // Attach (or detach with nullptr) the input event sink. Set from
    // the UI thread; read from the CPU thread on the device's null
    // fast-path, matching the Disk2 event-sink convention. The
    // one-argument form sets the Panel slot; the History slot receives
    // guest reads only.
    void SetInputEventSink (IInputEventSink * sink) noexcept                    { m_inputSinks.Set (ObserverSlot::Panel, sink); }
    void SetInputEventSink (ObserverSlot slot, IInputEventSink * sink) noexcept { m_inputSinks.Set (slot, sink); }


    // Advance the auto-repeat timer by the real time that has passed since
    // the previous call (CPU thread). Re-arms the $C000 strobe with the
    // held key after the initial delay and then at the steady repeat rate,
    // but only while the key remains physically down (any-key-down set).
    // Elapsed time beyond the initial delay is clamped, so a pause or a
    // breakpoint cannot bank up a burst of repeats to fire on resume.
    Byte TickAutoRepeat (uint32_t elapsedMicroseconds);

    static unique_ptr<MemoryDevice> Create (const DeviceConfig & config, MemoryBus & bus);

    // The keyboard panel: the latch, its strobe, and the key held down.
    std::string  GetDiagnosticsId    () const override { return "keyboard"; }
    std::string  GetDiagnosticsTitle () const override { return "Keyboard"; }
    void         GetDiagnostics      (DiagnosticsSnapshot & snapshot) const override;

    // IMachineState: the latch and strobe, the key down, the auto-repeat
    // timer, and the read edges (ReadEdges), from version 2; an older state
    // loads with none reported.
    HRESULT  SaveState (StateWriter & writer) const override;
    HRESULT  LoadState (StateReader & reader) override;

    static constexpr uint32_t  kStateTag          = IMachineState::MakeTag ('K', 'B', 'D', ' ');
    static constexpr uint16_t  kStateVersion      = 2;
    static constexpr uint16_t  kReadEdgesVersion  = 2;

protected:
    // Fold one TYPED character to the case this keyboard can send. Never
    // drops: what a key sends is a separate question from which keys exist,
    // and only MapSpecialKey answers the latter.
    virtual Byte TranslateTypedChar (Byte ch) const;

    // Called after a press latches a key: a typed character, or a special
    // key from PressSpecialKey. An auto-repeat of the same key is not a new
    // press. The Apple /// reports a special key differently from the typed
    // control character with the same code.
    virtual void OnKeyLatched (Byte asciiChar, bool isSpecialKey) { UNREFERENCED_PARAMETER (asciiChar); UNREFERENCED_PARAMETER (isSpecialKey); }

    // The steady repeat interval once the delay has passed.
    virtual uint32_t GetRepeatIntervalUs () const { return kKeyRepeatIntervalUs; }

    // The time before the first repeat, and whether a key repeats at all.
    virtual uint32_t GetRepeatDelayUs    () const { return kKeyRepeatDelayUs; }
    virtual bool     CanRepeat           () const { return true; }

protected:
    // Producer-side coalesced emit helpers (CPU thread). Each fires the
    // matching sink callback only when the observed value changed, so a
    // tight poll loop produces one event per transition.
    void EmitKbdDataRead (Word address, Byte value);
    void EmitKbdStrobe   (Word address, Byte value, bool clearedStrobe);

    // CPU thread, journal attached only: record the latch or key-down state
    // a read just saw when another thread changed it since the last read.
    void ObserveLatch   (Byte latch);
    void ObserveKeyDown (bool isDown);

    // Take the current host-written state as seen: on attaching, and after
    // the CPU thread itself rewrites it (reset, load).
    virtual void SyncObservedInputs();

    InputJournal   * m_inputJournal     = nullptr;
    HeldInputWatch * m_heldInputWatch   = nullptr;
    Byte             m_observedLatch    = 0;
    bool             m_observedKeyDown  = false;

    // m_latchedKey bit 7 = strobe (new key available).  Atomic because
    // PressKey is called from the UI thread while Read is called from
    // the CPU thread.
    atomic<Byte>   m_latchedKey{0};
    atomic<bool>   m_anyKeyDown{false};

    // Auto-repeat state. m_repeatKey is written by the UI thread (arm /
    // disarm) and read by the CPU thread (TickAutoRepeat); the cadence
    // accumulator, phase flag, and last-seen key are touched only by
    // TickAutoRepeat. The key fields hold the 7-bit code with kKeyArmedBit
    // set, so 0 means "no key" while Ctrl+@ ($00) is still a key.
    static constexpr Byte kKeyArmedBit  = 0x80;
    static constexpr Byte kKeyCodeMask  = 0x7F;

    atomic<Byte>  m_repeatKey     {0};
    uint32_t      m_repeatAccumUs = 0;
    bool          m_repeatStarted = false;
    Byte          m_lastRepeatKey = 0;

    size_t        m_pasteRemaining = 0;

protected:
    // Input event sink (null when nothing is observing). Plain pointer
    // per the Disk2 event-sink convention; written on the UI thread,
    // read on the CPU thread.
    IInputEventSink                         * GetInputSink  () const noexcept { return m_inputSinks.Get (ObserverSlot::Panel); }
    const ObserverSlots<IInputEventSink>    & GetInputSinks () const noexcept { return m_inputSinks; }

protected:
    ObserverSlots<IInputEventSink>  m_inputSinks;

    // Last-emitted values for guest-read coalescing (CPU thread only).
    // -1 means "nothing emitted yet"; a Byte never matches it.
    int            m_lastEmittedKbdData = -1;
    int            m_lastEmittedStrobe  = -1;

    // Last host key-down ascii for host-down/up coalescing (UI thread
    // only), with kKeyArmedBit set. 0 means no key is currently held.
    Byte           m_lastHostKeyDownAscii = 0;
};
