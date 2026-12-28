#pragma once

#include "Pch.h"
#include "Core/IMachineState.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"

class AppleSpeaker;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eKeyboard
//
//  Apple //e keyboard: full lowercase, modifier keys (Open Apple, Closed
//  Apple, Shift). Phase 6 / T060 / T061 — bus range extended from
//  $C000-$C01F to $C000-$C063 so reads of $C061/$C062/$C063 land here.
//
//  Logical ownership (Phase 6 / T061):
//    - Keyboard owns:  $C000-$C00F reads (keyboard data), $C010
//                      (strobe-clear), $C061-$C063 (modifier reads).
//    - Soft-switch bank owns: $C000-$C00F writes (MMU switches, 80COL,
//                      ALTCHARSET), $C011-$C01F (status reads — bit 7 from
//                      MMU/LC/VideoTiming/SoftSwitchBank, bits 0-6 from
//                      the keyboard latch via GetLatchedKeyDataBits()),
//                      $C050-$C05F (display switches).
//    - Speaker owns:   $C030-$C03F (toggle).
//
//  The bus first-match-wins ordering means this device wins for every
//  address in $C000-$C063; we forward to the canonical sibling device
//  for ranges we don't logically own.
//
//  Strobe-clear isolation (audit §1.2, §4): ONLY $C010 (read or write)
//  clears the strobe. $C011-$C01F MUST NOT clear it. Forwarding the
//  status reads to the bank's read-only path enforces this.
//
////////////////////////////////////////////////////////////////////////////////

class Apple2eKeyboard : public AppleKeyboard
{
public:
    Apple2eKeyboard (MemoryBus * bus = nullptr);

    Byte  Read      (Word address) override;
    void  Write     (Word address, Byte value) override;
    bool  TryPeekIo (Word address, Byte & value) override;
    Word  GetEnd    () const override { return 0xC063; }
    void  Reset     () override;
    void  SoftReset () override;

    // Modifier-key state (set from UI thread via HostShell key events).
    // Open Apple <-> left Alt, Closed Apple <-> right Alt, Shift <-> Shift
    // (Phase 6 / T063 / FR-013).
    void SetOpenApple   (bool pressed);
    void SetClosedApple (bool pressed);
    void SetShift       (bool pressed) { m_shift.store       (pressed, memory_order_release); }

    // Ctrl-Open-Apple-Reset. The firmware reads $C061 after /RESET to choose
    // a cold start over a warm one: the //e at cycle 577, the //c only after
    // its drive check, some 200,000 cycles in. The host's key state can
    // change hands around a click on a
    // reset button, so the keys as they were when the reset was asked for
    // are read as down until this many emulated cycles have run, whatever
    // the host's state does meanwhile. Counted in cycles by the CPU thread,
    // so the window is the firmware's whatever the host's speed setting.
    static constexpr uint32_t kResetHoldCycles = 2'500'000;

    // With Open Apple alone, Closed Apple reads as up for the same time, so
    // a reboot by Ctrl+Alt+R with the right Alt key down isn't a self-test.
    void HoldAppleKeysThroughReset (bool openApple, bool closedApple);
    void TickResetHold             (uint32_t cycles);

    // Presses Esc and keeps it down for the same window. Called after the
    // reset, which clears the latch. The //c Plus firmware turns its
    // accelerator off when it finds Esc down.
    void HoldEscapeThroughReset    ();

    // Soft-switch sibling — owns $C00C-$C00F, $C011-$C01F status reads,
    // and $C050-$C05F display switches (T061 ownership split).
    void SetSoftSwitchSibling (class Apple2eSoftSwitchBank * sibling) { m_softSwitchSibling = sibling; }

    // Speaker sibling — owns $C030-$C03F. The keyboard's bus range now
    // covers this so we forward through.
    void SetSpeakerSibling (AppleSpeaker * spk) { m_speakerSibling = spk; }

    // MMU sibling — used by the soft-switch bank for $C013-$C018 status
    // reads; cached here for legacy callers (Phase 2 wiring).
    void SetMmu (class Apple2eMmu * mmu) { m_mmu = mmu; }

    // LanguageCard sibling — used by the soft-switch bank for
    // $C011/$C012 status reads (Phase 3 wiring).
    void SetLanguageCard (class LanguageCard * lc) { m_lc = lc; }

    // VideoTiming sibling — used by the soft-switch bank for $C019
    // (RDVBLBAR) (Phase 5 wiring).
    void SetVideoTiming (class IVideoTiming * vt) { m_videoTiming = vt; }

    // Apple //c only: the IOU mouse. When attached, $C063 reads the
    // mouse button (ACTIVE LOW — the //c wires the button where the //e had
    // its shift-key mod) and $C048 (RSTXY, any access) clears the movement
    // interrupt latches. Null on the //e and earlier, where the legacy
    // shift-read / no-op behavior stands.
    void SetMouse (class AppleMouse * mouse) { m_mouse = mouse; }

    // Whether $C063 reads the //c mouse button rather than Shift, so a host
    // input that means PB2 has no line to drive.
    bool HasMouseOnShiftLine () const { return m_mouse != nullptr; }

    // The game-port adapter, asked first for every $C061-$C063 read. Null on
    // the //c, which has no annunciators to drive one.
    void  SetJoyport      (const class SiriusJoyport * joyport) { m_joyport = joyport; }
    void  SetCassettePort (class CassettePort * port) { m_cassettePort = port; }

    // Apple //c case switches (two latching pushbuttons on the top of the
    // case). SetApple2cMode enables the //c-only behaviors below; on the //e
    // and earlier they stay dormant (the //e leaves $C060 floating and never
    // remaps the keyboard). Set from the UI thread, read from the CPU thread.
    //
    //   80/40 switch  — reflected in $C060 bit 7 (RD80SW). The //c firmware
    //     samples it at reset to choose the 40- or 80-column boot width.
    //     "Pressed in" (down) selects 80 columns; "out" (up) selects 40.
    //   keyboard switch — swaps the built-in keyboard layout. On US machines
    //     "pressed in" (down) selects the Dvorak layout; "out" is the standard
    //     Sholes/QWERTY layout. There is no CPU-readable soft switch for it:
    //     the real keyboard encoder remaps the keycodes, so we remap the typed
    //     character stream via MapTypedChar.
    void SetApple2cMode          (bool on)   { m_apple2cMode.store          (on, memory_order_release); }
    void SetEightyColumnSwitchIn (bool in)   { m_eightyColSwitchIn.store    (in, memory_order_release); }
    void SetKeyboardSwitchDvorak (bool on)   { m_keyboardSwitchDvorak.store (on, memory_order_release); }

    // Whether the HOST OS keyboard layout is itself a Dvorak variant. The
    // shell probes this from the live layout and feeds it here. When the host
    // is already Dvorak, MapTypedChar leaves the stream untouched even with the
    // case switch engaged: the character the host delivered is the one the user
    // intended, so remapping would double-translate. (A Dvorak-host user just
    // types normally and Casso receives the key they actually hit.)
    void SetHostKeyboardDvorak   (bool on)   { m_hostKeyboardDvorak.store   (on, memory_order_release); }

    bool IsEightyColumnSwitchIn  () const    { return m_eightyColSwitchIn.load    (memory_order_acquire); }
    bool IsKeyboardSwitchDvorak  () const    { return m_keyboardSwitchDvorak.load (memory_order_acquire); }

    // Apply the //c keyboard-layout switch to one typed character. Returns the
    // Dvorak equivalent of `ascii` when the keyboard switch is engaged and the
    // machine is a //c; otherwise returns `ascii` unchanged. Physical
    // keystrokes route through here; injected characters (clipboard paste) do
    // not, matching hardware where the switch only remaps the encoder.
    Byte MapTypedChar (Byte ascii) const;

    // Pure QWERTY-position → Dvorak-character map (US Dvorak Simplified
    // Keyboard). Exposed static for direct unit testing. Non-remapped
    // characters (digits, whitespace, control codes) pass through unchanged.
    static Byte QwertyToDvorak (Byte ascii);

    // Phase 6 / FR-013 read-only modifier accessors used by the soft-switch
    // bank when sourcing bit 7 of $C061/$C062/$C063 status reads.
    bool IsOpenApplePressed   () const { return m_openApple.load   (memory_order_acquire); }

    // Whether $C061 reads Open Apple as down: the key is pressed, or
    // HoldAppleKeysThroughReset set it for a reset.
    bool IsOpenAppleDown      () const { return m_openApple.load (memory_order_acquire) || m_holdOpenApple.load (memory_order_acquire); }
    bool IsClosedApplePressed () const { return m_closedApple.load (memory_order_acquire); }
    bool IsClosedAppleDown    () const { return m_holdClosedApple.load (memory_order_acquire) || (m_closedApple.load (memory_order_acquire) && !m_holdOpenApple.load (memory_order_acquire)); }
    bool IsShiftPressed       () const { return m_shift.load       (memory_order_acquire); }

    static unique_ptr<MemoryDevice> Create (const DeviceConfig & config, MemoryBus & bus);

    Byte MapSpecialKey (AppleSpecialKey key) const override;

    // The base keyboard's rows, then the Apple keys and Shift as $C061 to
    // $C063 read them.
    void GetDiagnostics (DiagnosticsSnapshot & snapshot) const override;

    // Replay: the base keyboard's records plus Open Apple, Closed Apple,
    // Shift and the //c 80/40 switch.
    bool ApplyInput       (const InputRecord & record) override;
    void SampleHostInputs () override;

    // IMachineState: the base keyboard's section, the modifier keys, the
    // reset hold, and the //c case switches. Whether the machine is a //c and
    // the host layout are wiring and host settings, not saved.
    HRESULT  SaveState (StateWriter & writer) const override;
    HRESULT  LoadState (StateReader & reader) override;

    //  Version 2 adds the buttons' read edges (ReadEdges).
    static constexpr uint32_t  kStateTag          = IMachineState::MakeTag ('K', 'B', 'D', 'E');
    static constexpr uint16_t  kStateVersion      = 2;
    static constexpr uint16_t  kReadEdgesVersion  = 2;

protected:
    Byte TranslateTypedChar (Byte ch) const override;

protected:
    static constexpr Word kFirstButtonAddress = 0xC061;
    static constexpr int  kButtonCount        = 3;     // $C061-$C063
    static constexpr int  kHostButtonCount    = 2;     // Open / Closed Apple

    // //c 80/40 case switch, read at $C060 (RD80SW), bit 7. Per Apple's Tech
    // Info Library (TIL02094): PEEK(49248) >= 128 (bit 7 set) = switch DOWN
    // (pressed in) = 80 columns; < 128 (bit 7 clear) = switch UP (out) = 40
    // columns. The switch only sets this bit — software (a booting disk's
    // PR#3, AppleWorks, etc.) reads it and picks the width; the bare no-disk
    // ROM screen never consults it.
    static constexpr Word kwEightyColumnSwitch = 0xC060;
    static constexpr Byte kEightyColSwitchIn   = 0x80;   // switch in  (down) -> 80 cols
    static constexpr Byte kEightyColSwitchOut  = 0x00;   // switch out (up)   -> 40 cols

    // CPU thread. Coalesced emit for a guest read of a $C061-$C063
    // button: fires only when that button's returned byte changed.
    void EmitButtonRead (Word address, Byte value);
    void EmitHostButton (int index, bool pressed);
    Byte ReadButton     (Word address);
    Byte PeekButton     (Word address) const;

    // The host-written switches a read can see, in InputLine order up to the
    // 80/40 switch. ObserveLine runs with a journal attached only.
    static constexpr int  kObservedLineCount = static_cast<int> (InputLine::EightyColumnSwitch) + 1;

    void ObserveLine        (InputLine line, bool isOn);
    void SyncObservedInputs () override;

    bool  m_observedLine[kObservedLineCount] = {};

    MemoryBus                    * m_bus               = nullptr;
    const class SiriusJoyport    * m_joyport           = nullptr;
    class Apple2eSoftSwitchBank  * m_softSwitchSibling = nullptr;
    AppleSpeaker                 * m_speakerSibling    = nullptr;
    class Apple2eMmu             * m_mmu               = nullptr;
    class LanguageCard           * m_lc                = nullptr;
    class IVideoTiming           * m_videoTiming       = nullptr;
    class AppleMouse             * m_mouse             = nullptr;
    class CassettePort           * m_cassettePort      = nullptr;
    atomic<bool>                   m_openApple         {false};
    atomic<bool>                   m_closedApple       {false};

    // The keys captured for a reset, read as down while the hold has cycles left.
    atomic<bool>      m_holdOpenApple   {false};
    atomic<bool>      m_holdClosedApple {false};
    atomic<uint32_t>  m_resetHoldCycles {0};
    atomic<bool>      m_holdEscape      {false};
    atomic<bool>      m_shift           {false};

    // Apple //c case-switch state. m_apple2cMode gates the //c-only behaviors
    // (the //e leaves these dormant). See the setters above.
    atomic<bool>                   m_apple2cMode          {false};
    atomic<bool>                   m_eightyColSwitchIn    {false};
    atomic<bool>                   m_keyboardSwitchDvorak {false};
    atomic<bool>                   m_hostKeyboardDvorak   {false};

    // Last-emitted byte per button for coalescing (CPU thread only).
    // -1 means "nothing emitted yet"; a Byte never matches it.
    int  m_lastEmittedButton[kButtonCount]         = { -1, -1, -1 };
    int  m_lastEmittedHostButton[kHostButtonCount] = { -1, -1 };
};
