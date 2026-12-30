#pragma once

#include "Pch.h"
#include "Debugger/IDiagnosticsProvider.h"
#include "Core/IMachineState.h"

#include "Core/ICycleSink.h"
#include "Core/IInterruptController.h"

enum class IoEventKind : Byte;

class HeldInputWatch;
class ICommEventSink;
class IVideoTiming;
class MemoryBus;
class InputJournal;
struct InputRecord;





////////////////////////////////////////////////////////////////////////////////
//
//  AppleMouse
//
//  The Apple //c IOU mouse hardware: X0/Y0 movement-interrupt latches with
//  direction lines, the mouse button, the VBL interrupt latch, and the IOU
//  soft-switch programming interface. The //c mouse is built in (no card);
//  the real ROM 4 mouse firmware runs unmodified against this hardware
//  model — the register contract below was derived by disassembling that
//  firmware:
//
//      $C015 R7   X0-interrupt pending (read-only status)
//      $C017 R7   Y0-interrupt pending (read-only status)
//      $C019 R7   VBL-interrupt latch (latched at VBL onset; cleared by $C070)
//      $C048 R/W  RSTXY — clear both X0/Y0 interrupt latches
//      $C058-5F   IOU programming (only while IOU access is enabled):
//                   $C058 DISXY   $C059 ENBXY    (mask/enable X0/Y0 IRQ)
//                   $C05A DISVBL  $C05B ENVBL    (mask/enable VBL IRQ)
//                   $C05C/D X0EDGE, $C05E/F Y0EDGE (edge select; stored)
//      $C063 R7   mouse button, ACTIVE LOW (0 = pressed)
//      $C066 R7   MOUX1 X direction line: 1 = +X (firmware increments X)
//      $C067 R7   MOUY1 Y direction line: 0 = +Y (firmware inverts + tests)
//      $C070 R    PTRIG side effect: clears the VBL interrupt latch
//      $C078 W    IOU access off (default; $C058-5F = annunciator/DHIRES)
//      $C079 W    IOU access on  ($C058-5F = the mouse switches above)
//      $C07E W    SETIOUDIS: IOU access off, as $C078
//      $C07E R7   RdIOUDis: 1 = IOU access off (a read does not switch it)
//      $C07F W    CLRIOUDIS: IOU access on, as $C079
//      $C07F R7   RdDHIRES: 1 = double hi-res OFF (a read does not switch it;
//                 polarity per the //c ROM self-test, see Apple2eSoftSwitchBank)
//
//  Interrupt model: host motion accumulates as signed deltas; one unit per
//  axis latches at a time (direction line + pending flag), the aggregate
//  IRQ line is level-held while `enabled && latched`, and the $C048 ack
//  clears the latches so the next unit can load on a later Tick. This is
//  the "assert once per movement, hold until acknowledge, never re-fire
//  before the next movement" contract the firmware's service loop expects
//  (it steps position exactly ±1 per latched axis per interrupt).
//
//  Not a bus MemoryDevice: its registers interleave the keyboard's
//  $C000-$C063 range and the soft-switch bank's $C064-$C07F page, so those
//  devices forward to it (the $C028 ROM-bank forwarding precedent).
//  Host-side setters are thread-safe (UI thread); everything else runs on
//  the CPU thread.
//
////////////////////////////////////////////////////////////////////////////////

class AppleMouse : public ICycleSink, public IDiagnosticsProvider, public IMachineState
{
public:
    AppleMouse() = default;

    // Wiring

    // Register the two IRQ sources (movement + VBL) with the shared
    // controller. Caller-owned; the controller outlives the device.
    HRESULT AttachInterruptController (IInterruptController * ic);

    // The sources it registered with the controller.
    IrqSourceId  GetMovementSource () const { return m_xySource; }
    IrqSourceId  GetVblSource      () const { return m_vblSource; }

    // The debugger's device log: each unit of movement, and the interrupts
    // the program turns on and off, go to `sink`, or nowhere when it is null.
    void    SetCommEventSink (ICommEventSink * sink) { m_commSink = sink; }

    // VBL-onset source for the VBL interrupt latch. Caller-owned.
    void    SetVideoTiming (IVideoTiming * vt) { m_videoTiming = vt; }

    // Where Tick reads the mouse firmware's screen holes (position + clamp
    // window). The firmware keeps them in main RAM, so SetMainRam gives the
    // main RAM buffer and the reads ignore RAMRD and 80STORE+PAGE2, which
    // bank the CPU's view of $0400-$07FF. Without it, the reads go through
    // the bus. Both are read on the CPU thread, so the reads are race-free
    // with guest execution (the shell's UI thread must NOT read guest memory
    // directly). Caller-owned.
    void    SetBus     (MemoryBus * bus)       { m_bus     = bus;     }
    void    SetMainRam (const Byte * mainRam)  { m_mainRam = mainRam; }

    // Host input (any thread)

    void    MoveBy    (int dx, int dy);
    void    SetButton (bool down) { m_hostButton.store (down, std::memory_order_release); }

    // Absolute host->guest targeting: the host pointer's position
    // over the emulator viewport as 16-bit fractions (0..65535 across each
    // axis). Tick (CPU thread) projects the fraction into the firmware's
    // LIVE clamp window (read from the slot-7 screen holes) and
    // queues the delta from the firmware's current position as movement
    // units — self-correcting: units the firmware clamps away re-derive on
    // the next tick. Inert until the guest initializes the mouse firmware
    // (hole sanity checks) or when neither main RAM nor a bus is wired.
    void    SetHostTargetFraction (uint16_t fx, uint16_t fy);
    void    ClearHostTarget       () { m_hasTarget.store (false, std::memory_order_release); }

    // Reverse execution (CPU thread). While attached, the first CPU-thread
    // look at host state another thread wrote records it (see InputJournal):
    // the button at a $C063 read, the motion Tick drains, and the target
    // the retarget pass reads. A record made in Tick is stamped with the
    // cycle the instruction whose cycles it counts began at, so a replay
    // applying it before that instruction has it in place when Tick runs.
    // Null detaches. ApplyInput puts a recorded value back and returns false
    // for a record the mouse does not hold.
    void    SetInputJournal (InputJournal * journal);
    bool    ApplyInput      (const InputRecord & record);

    // Journal attached, at a slice boundary: records the button, the target
    // and motion not yet taken in, where each changed since last seen.
    void    SampleHostInputs();

    // Reverse execution, behind live: while attached, a button read or a
    // retarget pass the input held back would change is reported to the watch.
    void    SetHeldInputWatch (HeldInputWatch * watch) { m_heldInputWatch = watch; }

    // ICycleSink (CPU thread, from EmuCpu::AddCycles)

    // Cadence for the mouse's per-tick bookkeeping (retarget countdown, VBL
    // onset sample, host-motion drain). Only the movement latch runs every
    // instruction, so the cursor never lags; batching the rest to this interval
    // cuts the per-instruction tick cost ~31% (measured). Public so tests can
    // advance one whole sample step.
    static constexpr uint32_t kSampleQuantum = 128;

    void    Tick (uint32_t cpuCycles) override;

    // Soft-switch surface (CPU thread, forwarded by keyboard/bank)

    // All three are PURE STATUS READS: reporting bit 7 without acknowledging.
    // Their names invite the opposite conclusion, so both traps are recorded
    // here -- each was implemented the "documented" way and each broke:
    //
    //  $C015 RSTXINT / $C017 RSTYINT -- the names say the read resets the
    //      latch, and MAME lowers its mouse IRQ on this read. But the real
    //      ROM 4 firmware polls them as status inside its service loop and
    //      acknowledges with $C048 (RSTXY); clearing on the read cost it
    //      movement units (the firmware oracle tracked 2 of 5).
    //
    //  $C019 -- the //c Technical Reference Manual (2nd ed.) claims the read
    //      resets the VBL flag. Apple //c Technical Note #9 exists to correct
    //      exactly that: "This is not correct... the high bit remains set",
    //      cleared only by a $C070/$C07E access (see AccessPtrig).
    Byte    ReadXInterruptStatus () const { return m_xInt   ? 0x80 : 0x00; }   // $C015 bit 7
    Byte    ReadYInterruptStatus () const { return m_yInt   ? 0x80 : 0x00; }   // $C017 bit 7
    Byte    ReadVblInterrupt     () const { return m_vblInt ? 0x80 : 0x00; }   // $C019 bit 7
    Byte    ReadButton           () const;                                      // $C063 bit 7
    Byte    PeekButton           () const { return m_hostButton.load (std::memory_order_acquire) ? 0x00 : 0x80; }   // the same byte for the debugger: nothing is journaled
    Byte    ReadMouX1            () const { return m_mouX1; }                   // $C066 bit 7
    Byte    ReadMouY1            () const { return m_mouY1; }                   // $C067 bit 7

    void  AccessRstXY        ();                          // $C048 any access
    void  AccessPtrig        ();                          // $C070 read side effect
    void  WriteIouAccess     (bool enabled) { m_iouAccessEnabled = enabled; }   // $C079/$C078
    bool  IsIouAccessEnabled () const   { return m_iouAccessEnabled; }
    void  AccessIouSwitch    (Word address);            // $C058-$C05F while enabled

    // Lifecycle

    void    Reset();

    // Inspectors (tests)

    bool  AreXyInterruptsEnabled  () const { return m_xyEnabled; }
    bool  AreVblInterruptsEnabled () const { return m_vblEnabled; }

    // IMachineState: host motion not yet drained, the host target, the
    // movement queue, latches, direction lines, IOU programming and the
    // sample cadence. A load drives the IRQ lines from the loaded latches.
    HRESULT  SaveState (StateWriter & writer) const override;
    HRESULT  LoadState (StateReader & reader) override;

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('M', 'O', 'U', 'S');
    static constexpr uint16_t  kStateVersion = 1;

    //  IDiagnosticsProvider: the motion not yet latched, the direction lines, and the interrupts.
    std::string  GetDiagnosticsId    () const override { return "mouse"; }
    std::string  GetDiagnosticsTitle () const override { return "Mouse"; }
    void         GetDiagnostics      (DiagnosticsSnapshot & snapshot) const override;

protected:
    void  UpdateIrqLines     ();
    Byte  GetMovementCause   () const;
    void  Emit               (IoEventKind kind, Byte reg, Byte value);
    void  RetargetFromHoles  (uint32_t cpuCycles);
    bool  TryProjectTarget   (uint32_t target, int & outPendingX, int & outPendingY) const;
    void  CheckHeldTarget    ();
    void  ObserveButton      (bool isDown) const;
    void  SyncObservedInputs ();

    static uint64_t  PackMotion (int dx, int dy);

    // Firmware screen holes (slot 7): position, clamp min/max, per axis.
    static constexpr Word     kHoleXPosLo  = 0x047F, kHoleXPosHi  = 0x057F;
    static constexpr Word     kHoleYPosLo  = 0x04FF, kHoleYPosHi  = 0x05FF;
    static constexpr Word     kHoleXMinLo  = 0x047D, kHoleXMinHi  = 0x057D;
    static constexpr Word     kHoleXMaxLo  = 0x067D, kHoleXMaxHi  = 0x077D;
    static constexpr Word     kHoleYMinLo  = 0x04FD, kHoleYMinHi  = 0x05FD;
    static constexpr Word     kHoleYMaxLo  = 0x06FD, kHoleYMaxHi  = 0x07FD;

    // Retarget cadence: re-derive pending motion from the holes at ~500 Hz
    // rather than per instruction (12 hole reads per pass).
    static constexpr uint32_t kRetargetIntervalCycles = 2048;

    // Host-thread accumulator (drained by Tick on the CPU thread).
    std::atomic<int>          m_hostDx      { 0 };
    std::atomic<int>          m_hostDy      { 0 };
    std::atomic<bool>         m_hostButton  { false };

    // Absolute target: packed fx<<16|fy viewport fractions + validity flag.
    std::atomic<uint32_t>    m_hostTarget        { 0 };
    std::atomic<bool>        m_hasTarget         { false };
    uint32_t                 m_retargetCountdown = 0;
    class MemoryBus        * m_bus               = nullptr;
    const Byte             * m_mainRam           = nullptr;

    // The host state the journal last saw (CPU thread, journal attached).
    // The button is read by a const status read, so it is mutable.
    InputJournal     * m_inputJournal      = nullptr;
    HeldInputWatch   * m_heldInputWatch    = nullptr;
    mutable bool       m_observedButton    = false;
    bool               m_observedHasTarget = false;
    uint32_t           m_observedTarget    = 0;
    int                m_observedDx        = 0;
    int                m_observedDy        = 0;

    // CPU-side movement queue: signed units not yet latched.
    int                       m_pendingX    = 0;
    int                       m_pendingY    = 0;

    // Interrupt latches + direction lines.
    bool                      m_xInt        = false;
    bool                      m_yInt        = false;
    bool                      m_vblInt      = false;
    Byte                      m_mouX1       = 0;
    Byte                      m_mouY1       = 0;

    // IOU programming state.
    bool                      m_xyEnabled        = false;
    bool                      m_vblEnabled       = false;
    bool                      m_x0EdgeFalling    = false;
    bool                      m_y0EdgeFalling    = false;
    bool                      m_iouAccessEnabled = false;

    // VBL edge detection.
    IVideoTiming  * m_videoTiming  = nullptr;
    bool            m_lastInVblank = false;
    uint32_t        m_sampleAccum  = 0;

    IInterruptController *    m_ic          = nullptr;
    ICommEventSink          * m_commSink    = nullptr;
    IrqSourceId               m_xySource    = 0;
    IrqSourceId               m_vblSource   = 0;
    bool                      m_irqBound    = false;
};
