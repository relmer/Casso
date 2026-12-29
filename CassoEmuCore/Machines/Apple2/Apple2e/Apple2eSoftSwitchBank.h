#pragma once

#include "Pch.h"
#include "Core/ObserverSlots.h"
#include "Machines/Apple2/Common/AppleSoftSwitchBank.h"

class Apple2eMmu;
class IMmu;                 // MmuSwitch below names its setters
class Apple2eKeyboard;
class LanguageCard;
class IVideoTiming;
class IInputEventSink;
class IRomBankSwitch;
class SiriusJoyport;
class HeldInputWatch;
class InputJournal;
struct InputRecord;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eSoftSwitchBank
//
//  Extended IIe soft switches including 80-column and double hi-res.
//  $C000-$C00B write-switches are forwarded to the Apple2eMmu (set via
//  SetMmu); the MMU owns the canonical RAMRD/RAMWRT/ALTZP/80STORE/INTCXROM/
//  SLOTC3ROM flag state. Display-only flags (80COL, ALTCHARSET, PAGE2,
//  HIRES, TEXT, MIXED, DHIRES) remain owned here.
//
//  Phase 6 / T061 ownership split:
//    - This bank owns $C011-$C01F status reads. Bit 7 is sourced from
//      the canonical state device (LanguageCard / Apple2eMmu /
//      VideoTiming / this bank itself for the display flags). Bits 0-6
//      are the keyboard latch (floating-bus low 7 bits per the documented
//      Apple //e convention; FR-001, FR-003, audit §1.2). Status reads MUST NOT
//      clear the keyboard strobe — the data is fetched via the
//      keyboard's read-only GetLatchedKeyDataBits() accessor.
//    - The Apple2eKeyboard claims $C000-$C063 on the bus and forwards
//      $C011-$C01F reads here (strobe-clear isolation, audit §1.2, §4).
//
////////////////////////////////////////////////////////////////////////////////

class Apple2eSoftSwitchBank : public AppleSoftSwitchBank
{
public:
    Apple2eSoftSwitchBank (MemoryBus * bus = nullptr);

    // One MMU flag reachable through a $C00x address PAIR: writing the even
    // address clears it, the odd address sets it. Public only because the
    // table lives at file scope in the .cpp (anonymous namespaces are banned).
    struct MmuSwitch
    {
        Word    offAddress;             // the clearing address; +1 sets
        void (IMmu::* Set) (bool v);
    };

    Byte Read      (Word address) override;
    bool TryPeekIo (Word address, Byte & value) override;
    void Write     (Word address, Byte value) override;
    Word GetEnd    () const override { return 0xC07F; }
    void Reset     () override;
    void SoftReset () override;

    bool Is80ColMode    () const { return m_80colMode; }
    bool IsDoubleHiRes  () const { return m_doubleHiRes; }
    bool IsAltCharSet   () const { return m_altCharSet; }
    bool Is80Store      () const;

    Byte GetDisplayState () const override;
    void GetDiagnostics  (DiagnosticsSnapshot & snapshot) const override;

    void SetMmu          (Apple2eMmu * mmu)         { m_mmu          = mmu; }
    void SetKeyboard     (Apple2eKeyboard * kbd)    { m_keyboard     = kbd; }
    void SetLanguageCard (LanguageCard * lc)        { m_lc           = lc; }
    void SetVideoTiming  (IVideoTiming * vt)        { m_videoTiming  = vt; }

    // Apple //c only: the $C028 ROM-bank flip-flop. Null on the //e and
    // earlier, where $C028 has no effect.
    void SetRomBankSwitch (IRomBankSwitch * rb)     { m_romBank      = rb; }

    // Apple //c only: the IOU mouse. When attached this bank serves
    // the mouse's soft-switch surface — $C015/$C017 (X0/Y0 interrupt
    // status), $C019 (VBL interrupt latch, replacing the //e RDVBLBAR),
    // $C066/$C067 (MOUX1/MOUY1 direction lines, replacing PADDL2/3),
    // $C070's VBL-latch clear side effect, $C078/$C079 (IOU access gate),
    // and $C058-$C05F as the IOU programming bank while access is enabled.
    // Null on the //e and earlier, where all legacy behavior stands.
    void SetMouse (class AppleMouse * mouse)        { m_mouse        = mouse; }

    // Wire the CPU bus-cycle accumulator that drives the PREAD paddle timer.
    void SetCpuCycleSource (const uint64_t * src) { m_cpuCycleSource = src; }

    // The game-port adapter, asked first for every paddle read.
    void SetJoyport (const SiriusJoyport * joyport) { m_joyport = joyport; }

    // The cassette port, for the $C068 mirror of its input.
    void SetCassettePort (class CassettePort * port) { m_cassettePort = port; }

    // Attach the input-debug notification sink.
    void SetInputEventSink (IInputEventSink * sink) noexcept                    { m_inputSinks.Set (ObserverSlot::Panel, sink); }
    void SetInputEventSink (ObserverSlot slot, IInputEventSink * sink) noexcept { m_inputSinks.Set (slot, sink); }


    // Stage an analog axis position (0-255, s_knPaddleCenter = neutral).
    void SetPaddle (int axis, Byte position);

    // Reverse execution: while attached, the first paddle read to see a
    // position another thread staged records it (see InputJournal). Null
    // detaches. ApplyInput puts a recorded position back for a replay and
    // returns false for a record this bank does not hold.
    void SetInputJournal (InputJournal * journal);
    bool ApplyInput      (const InputRecord & record);

    // Journal attached, at a slice boundary: records a position another
    // thread staged since it was last seen, as a read would.
    void SampleHostInputs();

    // Reverse execution, behind live: while attached, a paddle read the input
    // held back would change is reported to the watch.
    void SetHeldInputWatch (HeldInputWatch * watch) { m_heldInputWatch = watch; }

    static unique_ptr<MemoryDevice> Create (const DeviceConfig & config, MemoryBus & bus);

    static constexpr Byte s_knPaddleCenter = 127;

    // IMachineState: the base bank's section nested inside this one, then
    // 80COL, DHIRES, ALTCHARSET, the paddle one-shot's trigger cycle and the
    // staged paddle positions. The host-sink dedupe is not machine state. A
    // load re-resolves the MMU's PAGE2 and HIRES routed pages.
    HRESULT SaveState (StateWriter & writer) const override;
    HRESULT LoadState (StateReader & reader) override;

    uint64_t GetPaddleTriggerCycle () const          { return m_paddleTriggerCycle; }
    Byte     GetPaddle             (int axis) const;

    //  Version 2 adds the paddles' read edges (ReadEdges).
    static constexpr uint32_t  kStateTag          = IMachineState::MakeTag ('S', 'S', 'W', 'E');
    static constexpr uint16_t  kStateVersion      = 2;
    static constexpr uint16_t  kReadEdgesVersion  = 2;

protected:
    std::string  GetModeName () const override;

    // With 80STORE on, PAGE2 chooses a bank and page 1 is on the screen.
    bool          IsPage2Shown    ()            const override { return m_page2 && !Is80Store(); }
    const char  * GetDisplayBanks (bool isText) const override;

private:
    static constexpr int      s_knPaddleAxisCount   = 4;
    static constexpr Word     s_kwPaddle0Address    = 0xC064;
    static constexpr Word     s_kwPaddleTimerStrobe = 0xC070;

    // PREAD's poll loop advances its counter once per ~11 CPU cycles, so an
    // axis holds bit 7 for position*11 cycles to yield a returned count equal
    // to the position. The //e game-port resistor-capacitor full-scale read
    // (~2.82 ms) lands at 255*11 cycles.
    static constexpr uint64_t s_knPaddleCyclesPerUnit = 11;

    // Bit 7 of a paddle read whose one-shot is still timing: what an input
    // with no potentiometer connected reads forever.
    static constexpr Byte     s_knPaddleTiming        = 0x80;

    Byte ReadStatusRegister (Word address);
    Byte GetStatusBit       (Word address);
    Byte PeekPaddle         (Word address) const;
    Byte ReadPaddle         (Word address);
    void ObservePaddle      (int axis, Byte position);
    void SyncObservedInputs ();
    void EmitHostPaddle     (int axis, Byte value);
    void EmitPaddleTrigger  ();
    void EmitPaddleRead     (Word address, Byte value);

    MemoryBus                       * m_bus                                        = nullptr;
    Apple2eMmu                      * m_mmu                                        = nullptr;
    IRomBankSwitch                  * m_romBank                                    = nullptr;
    class AppleMouse                * m_mouse                                      = nullptr;
    Apple2eKeyboard                 * m_keyboard                                   = nullptr;
    LanguageCard                    * m_lc                                         = nullptr;
    IVideoTiming                    * m_videoTiming                                = nullptr;
    ObserverSlots<IInputEventSink>    m_inputSinks;
    const uint64_t                  * m_cpuCycleSource                             = nullptr;
    const SiriusJoyport             * m_joyport                                    = nullptr;
    InputJournal                    * m_inputJournal                               = nullptr;
    HeldInputWatch                  * m_heldInputWatch                             = nullptr;
    Byte                              m_observedPaddle[s_knPaddleAxisCount]        = {};
    class CassettePort              * m_cassettePort                               = nullptr;
    uint64_t                          m_paddleTriggerCycle                         = 0;
    bool                              m_80colMode                                  = false;
    bool                              m_doubleHiRes                                = false;
    bool                              m_altCharSet                                 = false;
    atomic<Byte>                      m_paddlePosition[s_knPaddleAxisCount];
    int                               m_lastEmittedPaddle[s_knPaddleAxisCount]     = { -1, -1, -1, -1 };
    int                               m_lastEmittedHostPaddle[s_knPaddleAxisCount] = { -1, -1, -1, -1 };
};
