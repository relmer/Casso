#include "Pch.h"

#include "Machines/Apple2/Common/SiriusJoyport.h"

#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Common/ReadEdges.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple2/Common/AppleMouse.h"
#include "Machines/Apple2/Common/CassettePort.h"
#include "Devices/IInputEventSink.h"
#include "Devices/IRomBankSwitch.h"
#include "Machines/Apple2/Common/LanguageCard.h"
#include "Machines/Apple2/Common/ScanlineSwitchTable.h"
#include "Machines/Apple2/Common/IVideoTiming.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/Reverse/HeldInputWatch.h"
#include "Debugger/Reverse/InputJournal.h"





//  An auxiliary memory board's bank register. Of $C070-$C07F, the RamWorks
//  decodes a write to an address with A0 set and A3 clear: $C071, $C073, $C075
//  or $C077.
static constexpr Word  s_kwBankRegisterMask = 0xFFF9;
static constexpr Word  s_kwBankRegister     = 0xC071;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eSoftSwitchBank
//
////////////////////////////////////////////////////////////////////////////////

Apple2eSoftSwitchBank::Apple2eSoftSwitchBank (MemoryBus * bus)
    : AppleSoftSwitchBank(),
      m_bus               (bus)
{
    for (atomic<Byte> & axis : m_paddlePosition)
    {
        axis.store (s_knPaddleCenter, memory_order_relaxed);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Is80Store
//
//  Delegates to the MMU which owns the canonical 80STORE flag.
//
////////////////////////////////////////////////////////////////////////////////

bool Apple2eSoftSwitchBank::Is80Store() const
{
    return m_mmu != nullptr && m_mmu->Get80Store();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eSoftSwitchBank::GetDisplayState
//
//  With 80STORE on, PAGE2 selects main or aux memory for the CPU, and the
//  display stays on page 1.
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple2eSoftSwitchBank::GetDisplayState() const
{
    int  state = AppleSoftSwitchBank::GetDisplayState();



    state |= m_80colMode   ? ScanlineSwitchTable::k80Col       : 0;
    state |= m_doubleHiRes ? ScanlineSwitchTable::kDoubleHires : 0;
    state |= m_altCharSet  ? ScanlineSwitchTable::kAltCharSet  : 0;

    if (Is80Store())
    {
        state &= ~ScanlineSwitchTable::kPage2;
    }

    return static_cast<Byte> (state);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eSoftSwitchBank::GetDiagnostics
//
//  The switches every Apple II has, then the //e's own.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eSoftSwitchBank::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    DiagnosticsGroup  iie { "//e", {} };



    AppleSoftSwitchBank::GetDiagnostics (snapshot);

    iie.rows.push_back (MakeFlagRow ("80COL",      m_80colMode));
    iie.rows.push_back (MakeFlagRow ("DHIRES",     m_doubleHiRes));
    iie.rows.push_back (MakeFlagRow ("ALTCHARSET", m_altCharSet));
    iie.rows.push_back (MakeFlagRow ("80STORE",    Is80Store()));

    snapshot.groups.push_back (std::move (iie));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eSoftSwitchBank::GetDisplayBanks
//
//  80-column text and the double graphics modes alternate between the banks.
//
////////////////////////////////////////////////////////////////////////////////

const char * Apple2eSoftSwitchBank::GetDisplayBanks (bool isText) const
{
    return (m_80colMode && (isText || m_doubleHiRes)) ? ", main and aux" : ", main";
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eSoftSwitchBank::GetModeName
//
//  80COL doubles the text and, with DHIRES, the graphics.
//
////////////////////////////////////////////////////////////////////////////////

std::string Apple2eSoftSwitchBank::GetModeName() const
{
    std::string  mode = AppleSoftSwitchBank::GetModeName();



    if (!m_80colMode)
    {
        return mode;
    }

    if (!m_graphicsMode)
    {
        return "80-column text";
    }

    if (m_doubleHiRes)
    {
        mode = m_hiresMode ? "double hi-res" : "double lo-res";
        mode += m_mixedMode ? ", mixed" : "";
    }

    return mode;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadStatusRegister
//
//  Phase 6 / T061 / T064 / FR-001 / FR-003 / audit §1.2.
//  Bit 7 is sourced from the canonical state-owning device:
//    $C011 BSRBANK2     -> LanguageCard
//    $C012 BSRREADRAM   -> LanguageCard
//    $C013 RDRAMRD      -> Apple2eMmu
//    $C014 RDRAMWRT     -> Apple2eMmu
//    $C015 RDINTCXROM   -> Apple2eMmu
//    $C016 RDALTZP      -> Apple2eMmu
//    $C017 RDSLOTC3ROM  -> Apple2eMmu
//    $C018 RD80STORE    -> Apple2eMmu
//    $C019 RDVBLBAR     -> VideoTiming (bit 7 = 1 during display, 0 during vblank)
//    $C01A RDTEXT       -> AppleSoftSwitchBank (text mode)
//    $C01B RDMIXED      -> AppleSoftSwitchBank
//    $C01C RDPAGE2      -> AppleSoftSwitchBank
//    $C01D RDHIRES      -> AppleSoftSwitchBank
//    $C01E RDALTCHAR    -> this (alt char set)
//    $C01F RD80VID      -> this (80-column display)
//
//  Bits 0-6 are the keyboard data latch (floating-bus convention).
//  Reads do not perturb any state, including the keyboard strobe.
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple2eSoftSwitchBank::ReadStatusRegister (Word address)
{
    Byte  kbdBits = 0;



    if (m_keyboard != nullptr)
    {
        kbdBits = m_keyboard->ReadLatchedKeyDataBits();
    }

    return static_cast<Byte> (kbdBits | GetStatusBit (address));
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetStatusBit
//
//  Bit 7 of a status read, from the state it reports; reading it changes
//  nothing.
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple2eSoftSwitchBank::GetStatusBit (Word address)
{
    Byte  topBit   = 0;
    bool  flag     = false;
    bool  isMouseC = false;



    // //c IOU mouse overrides: with no slots, the //c repurposes
    // $C015/$C017 as the mouse X0/Y0 interrupt-status reads (RDINTCXROM /
    // RDSLOTC3ROM are meaningless there -- the //c ROM never reads them for
    // MMU state), and $C019 reads the VBL interrupt LATCH (set at VBL onset,
    // cleared by $C070) instead of the //e's live RDVBLBAR signal. These
    // three addresses therefore never reach the //e table below.
    if (m_mouse != nullptr)
    {
        isMouseC = true;

        switch (address)
        {
            case 0xC015: topBit = m_mouse->ReadXInterruptStatus(); break;
            case 0xC017: topBit = m_mouse->ReadYInterruptStatus(); break;
            case 0xC019: topBit = m_mouse->ReadVblInterrupt(); break;
            default:     isMouseC = false;                         break;
        }
    }

    if (!isMouseC)
    {
        switch (address)
        {
            case 0xC011: flag = m_lc          != nullptr && m_lc->IsBank2          (); break;
            case 0xC012: flag = m_lc          != nullptr && m_lc->IsReadRam        (); break;
            case 0xC013: flag = m_mmu         != nullptr && m_mmu->GetRamRd        (); break;
            case 0xC014: flag = m_mmu         != nullptr && m_mmu->GetRamWrt       (); break;
            case 0xC015: flag = m_mmu         != nullptr && m_mmu->GetIntCxRom     (); break;
            case 0xC016: flag = m_mmu         != nullptr && m_mmu->GetAltZp        (); break;
            case 0xC017: flag = m_mmu         != nullptr && m_mmu->GetSlotC3Rom    (); break;
            case 0xC018: flag = m_mmu         != nullptr && m_mmu->Get80Store      (); break;
            case 0xC019: flag = m_videoTiming != nullptr && !m_videoTiming->IsInVblank(); break;
            case 0xC01A: flag = !IsGraphicsMode(); break;
            case 0xC01B: flag = IsMixedMode    (); break;
            case 0xC01C: flag = IsPage2        (); break;
            case 0xC01D: flag = IsHiresMode    (); break;
            case 0xC01E: flag = m_altCharSet; break;
            case 0xC01F: flag = m_80colMode;  break;
            default:     flag = false;        break;
        }

        topBit = flag ? 0x80 : 0x00;
    }

    return topBit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StrobePaddleTimers
//
//  Starts each axis's timer at its staged position. A timer that is running
//  isn't restarted.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eSoftSwitchBank::StrobePaddleTimers()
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
//  Models the //e 558 one-shot: after a $C070 strobe each axis holds bit 7
//  high for a span proportional to its position, so PREAD's poll loop
//  counts up to the position value. With no cycle source wired (tests) the
//  timer reads as already expired so a poll loop can never hang.
//
//  With a Joyport attached there is no potentiometer on any input, so the
//  one-shot never times out and PDL(n) reads 255.
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple2eSoftSwitchBank::ReadPaddle (Word address)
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
//  PeekPaddle
//
//  ReadPaddle's byte with nothing journaled or watched, and the Joyport's
//  state read the same way.
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple2eSoftSwitchBank::PeekPaddle (Word address) const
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
//  SetPaddle
//
//  Host UI thread. Stages an axis position; the CPU thread observes it on
//  the next $C064-$C067 read. axis 0/1 = joystick X/Y, 2/3 = paddles 2/3;
//  callers always pass an in-range axis, so an out-of-range value asserts.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eSoftSwitchBank::SetPaddle (int axis, Byte position)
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
//  SetInputJournal
//
//  The positions staged at the moment of attaching are what a keyframe
//  taken then holds, so they count as seen.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eSoftSwitchBank::SetInputJournal (InputJournal * journal)
{
    m_inputJournal = journal;
    SyncObservedInputs();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyInput
//
////////////////////////////////////////////////////////////////////////////////

bool Apple2eSoftSwitchBank::ApplyInput (const InputRecord & record)
{
    bool  isApplied = record.kind == InputKind::Paddle && record.detail < s_knPaddleAxisCount;



    if (isApplied)
    {
        m_paddlePosition[record.detail].store (record.value, memory_order_release);
        m_observedPaddle[record.detail] = record.value;
    }

    return isApplied;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ObservePaddle
//
//  Journal attached. Records a position another thread staged since the
//  last read that saw it. Kept out of line so the read pays only the null
//  test while the journal is off.
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) void Apple2eSoftSwitchBank::ObservePaddle (int axis, Byte position)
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

void Apple2eSoftSwitchBank::SampleHostInputs()
{
    int  axis = 0;



    for (axis = 0; axis < s_knPaddleAxisCount; axis++)
    {
        ObservePaddle (axis, m_paddlePosition[axis].load (memory_order_acquire));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncObservedInputs
//
//  The CPU thread changed the staged positions itself (attach, reset, load),
//  so the next read that sees them is not seeing another thread's input.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eSoftSwitchBank::SyncObservedInputs()
{
    int  axis = 0;



    for (axis = 0; axis < s_knPaddleAxisCount; axis++)
    {
        m_observedPaddle[axis] = m_paddlePosition[axis].load (memory_order_acquire);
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

void Apple2eSoftSwitchBank::EmitHostPaddle (int axis, Byte value)
{
    IInputEventSink  * panel = m_inputSinks.Get (ObserverSlot::Panel);



    // No sink, or the same value we last reported: either way there is no
    // change to announce.
    if (panel != nullptr && m_lastEmittedHostPaddle[axis] != value)
    {
        m_lastEmittedHostPaddle[axis] = value;
        panel->OnHostPaddle (axis, value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmitPaddleTrigger
//
//  CPU thread. Fires a PaddleTrigger event on each $C070 PTRIG strobe so the
//  input-debug panel can show the program arming the game-port one-shots.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eSoftSwitchBank::EmitPaddleTrigger()
{
    // Not coalesced, unlike the read emitters: every strobe is a distinct
    // arming event the panel wants to show.
    m_inputSinks.ForEach ([] (IInputEventSink & sink) { sink.OnPaddleTrigger (s_kwPaddleTimerStrobe); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmitPaddleRead
//
//  CPU thread. Coalesced emit for a guest read of $C064-$C067: fires only
//  when that axis's returned byte (bit 7 = timer still counting) changed
//  since the last emit, so PREAD's tight poll loop yields one event per
//  timer transition rather than one per read.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eSoftSwitchBank::EmitPaddleRead (Word address, Byte value)
{
    int  idx = static_cast<int> (address - s_kwPaddle0Address);



    // Same coalescing rule as EmitHostPaddle, on the guest-read side; the
    // edge moves whether or not anything listens, since it is part of the
    // saved state.
    if (m_lastEmittedPaddle[idx] != value)
    {
        m_lastEmittedPaddle[idx] = value;

        if (m_inputSinks.IsAny())
        {
            m_inputSinks.ForEach ([&] (IInputEventSink & sink) { sink.OnPaddleRead (address, value); });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryPeekIo
//
//  Read's byte for each address, worked out as Read works it out, with no
//  switch thrown, no timer armed and nothing observed: the status reads
//  with the keyboard's data bits read without journaling them, PTRIG and
//  the //c status reads behind it, the cassette input, the paddle timers or
//  the //c mouse's direction lines, and the floating bus for the video and
//  annunciator switches.
//
////////////////////////////////////////////////////////////////////////////////

bool Apple2eSoftSwitchBank::TryPeekIo (Word address, Byte & value)
{
    constexpr Byte  kStatusBit = 0x80;



    value = 0;

    if (address >= 0xC011 && address <= 0xC01F)
    {
        value = static_cast<Byte> (((m_keyboard != nullptr) ? m_keyboard->GetLatchedKeyDataBits() : 0) | GetStatusBit (address));
    }
    else if ((address & 0xFFF0) == s_kwPaddleTimerStrobe)
    {
        if (m_mouse != nullptr && address == 0xC07E)
        {
            value = m_mouse->IsIouAccessEnabled() ? 0 : kStatusBit;
        }
        else if (m_mouse != nullptr && address == 0xC07F)
        {
            value = m_doubleHiRes ? 0 : kStatusBit;
        }
    }
    else if (address == CassettePort::kInputMirrorAddress && m_cassettePort != nullptr)
    {
        value = m_cassettePort->PeekInputLevel() ? CassettePort::kInputBit : 0;
    }
    else if (m_mouse != nullptr && (address == 0xC066 || address == 0xC067))
    {
        value = (address == 0xC066) ? m_mouse->ReadMouX1() : m_mouse->ReadMouY1();
    }
    else if (address >= s_kwPaddle0Address && address <= s_kwPaddle0Address + (s_knPaddleAxisCount - 1))
    {
        value = PeekPaddle (address);
    }
    else if (m_mouse != nullptr && m_mouse->IsIouAccessEnabled() && address >= 0xC058 && address <= 0xC05F)
    {
        value = 0;
    }
    else if (address == 0xC05E || address == 0xC05F || (address >= 0xC050 && address <= 0xC05D))
    {
        value = ReadFloatingBus();
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
//  $C00C-$C00F (80COL/ALTCHARSET) are write-only; see Write.
//  $C054-$C057 (PAGE2/HIRES) trigger banking-changed so MMU can re-resolve.
//  $C058-$C05D set and clear annunciators AN0-AN2 in the base bank.
//  $C05E/$C05F toggle DHIRES (display-only).
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple2eSoftSwitchBank::Read (Word address)
{
    constexpr Byte  kStatusBit = 0x80;



    Byte  result        = 0;
    bool  bankingChange = false;



    // Phase 6 / T061: $C011-$C01F status reads owned by this bank.
    // Bit 7 from the canonical state device, bits 0-6 from the
    // keyboard latch via a read-only accessor (no strobe-clear).
    if (address >= 0xC011 && address <= 0xC01F)
    {
        result = ReadStatusRegister (address);
    }
    else if ((address & 0xFFF0) == s_kwPaddleTimerStrobe)
    {
        // $C070-$C07F (PTRIG): the paddle-timer trigger is only partially
        // decoded -- ANY access across the whole $C07x page strobes it. The
        // $C064-$C067 reads that follow measure the resistor-capacitor
        // countdown.
        StrobePaddleTimers();

        if (m_mouse != nullptr)
        {
            // //c: the same partial decode means ANY $C07x access clears the
            // VBL interrupt latch. The mouse firmware's IRQ handler
            // acknowledges VBL as a side effect of its IOU-access toggle
            // (MousePaint does STA $C079 each interrupt); honoring only $C070
            // left the latch stuck asserted, re-firing the IRQ every time
            // interrupts were enabled and starving the guest's main loop.
            m_mouse->AccessPtrig();

            // Two address pairs drive the one IOUDIS latch, and both must
            // work: $C078 / $C079 (named "disable / enable IOU access", the
            // pair the ROM 4 firmware itself brackets its IOU writes with) and
            // $C07E / $C07F (SETIOUDIS / CLRIOUDIS). IOU access OFF leaves
            // $C058-$C05F as annunciator/DHIRES; ON makes them the mouse and
            // VBL interrupt switches. Apple //c Technical Note #9 spells the
            // second pair out -- a program polling VBL "must have turned
            // IOUDis off by writing to $C07F, then accessed ENVBL at $C05B" --
            // so honoring only $C078/$C079 left that documented sequence
            // silently programming annunciators instead of the mouse.
            //
            // $C078 / $C079 switch on any access. $C07E / $C07F switch only
            // when written (see Write); read, they are RdIOUDis and RdDHIRES,
            // and a status read that moved the latch sent the next $C058-$C05F
            // access to the wrong target. RdDHIRES reads 1 when double hi-res
            // is OFF: the //c ROM's self-test switch table expects that, as
            // does the //c Technical Reference, 2nd edition. Its first
            // printing said the opposite.
            if (address == 0xC078)
            {
                m_mouse->WriteIouAccess (false);
            }
            else if (address == 0xC079)
            {
                m_mouse->WriteIouAccess (true);
            }
            else if (address == 0xC07E)
            {
                result = m_mouse->IsIouAccessEnabled() ? 0 : kStatusBit;
            }
            else if (address == 0xC07F)
            {
                result = m_doubleHiRes ? 0 : kStatusBit;
            }
        }

        EmitPaddleTrigger();
    }
    else if (address == CassettePort::kInputMirrorAddress && m_cassettePort != nullptr)
    {
        // $C068 mirrors the cassette input at $C060.
        result = m_cassettePort->ReadInputLevel() ? CassettePort::kInputBit : 0;
    }
    else if (m_mouse != nullptr && (address == 0xC066 || address == 0xC067))
    {
        // //c: $C066/$C067 are the mouse direction lines MOUX1/MOUY1 (the
        // //c has no paddles 2/3; the IRQ prologue reads these at entry).
        result = (address == 0xC066) ? m_mouse->ReadMouX1()
                                     : m_mouse->ReadMouY1();
    }
    else if (address >= s_kwPaddle0Address && address <= s_kwPaddle0Address + (s_knPaddleAxisCount - 1))
    {
        // $C064-$C067 (PADDL0-3): bit 7 = 1 while the axis's timer is still
        // counting down, proportional to position. PREAD polls this in a loop.
        result = ReadPaddle (address);

        EmitPaddleRead (address, result);
    }
    else if (m_mouse != nullptr && m_mouse->IsIouAccessEnabled()
             && address >= 0xC058 && address <= 0xC05F)
    {
        // //c with IOU access enabled ($C079): $C058-$C05F program the mouse
        // and VBL interrupt switches instead of the annunciator/DHIRES bank.
        // Any access programs (the firmware uses STA via the Write->Read
        // fall-through).
        m_mouse->AccessIouSwitch (address);
    }
    else
    {
        switch (address)
        {
            case 0xC028:
                // Apple //c ROM-bank flip-flop: any access flips the visible
                // 16K firmware bank across $C100-$FFFF. No effect on the //e
                // (m_romBank is null there). Reached on writes too -- Write()
                // forwards non-MMU addresses here.
                if (m_romBank != nullptr)
                {
                    m_romBank->ToggleRomBank();
                }

                break;
            case 0xC05E:
                // AN3 drives no data either: the floating bus, as the
                // base bank's switches return.
                result        = ReadFloatingBus();
                m_doubleHiRes = true;
                bankingChange = true;
                break;
            case 0xC05F:
                result        = ReadFloatingBus();
                m_doubleHiRes = false;
                bankingChange = true;
                break;
            // $C078/$C079 (//c IOU access toggle) are handled in the
            // $C070-$C07F PTRIG branch above, since any $C07x access must
            // also strobe the paddle timer / clear the VBL interrupt latch.
            default:
                break;
        }

        if (address >= 0xC054 && address <= 0xC057)
        {
            bankingChange = true;
        }

        // $C050-$C057 display switches and $C058-$C05D annunciators AN0-AN2.
        // The //c with IOU access on never reaches here for $C058-$C05F.
        if (address >= 0xC050 && address <= 0xC05D)
        {
            result = AppleSoftSwitchBank::Read (address);
        }

        if (bankingChange)
        {
            if (m_mmu != nullptr)
            {
                m_mmu->OnSoftSwitchChanged();
            }

            if (m_bus != nullptr)
            {
                m_bus->NotifyBankingChanged();
            }

            ReportDisplayState();
        }
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MMU write-switch pairs
//
//  Per Apple //e Tech Ref, $C000-$C00B is twelve addresses but only six
//  switches -- the EVEN address of each pair clears the flag, the ODD one
//  sets it:
//    $C000 write -> 80STORE OFF      $C001 write -> 80STORE ON
//    $C002 write -> RAMRD   OFF      $C003 write -> RAMRD   ON
//    $C004 write -> RAMWRT  OFF      $C005 write -> RAMWRT  ON
//    $C006 write -> INTCXROM OFF     $C007 write -> INTCXROM ON
//    $C008 write -> ALTZP   OFF      $C009 write -> ALTZP   ON
//    $C00A write -> SLOTC3ROM OFF    $C00B write -> SLOTC3ROM ON
//
//  Listing the pairs makes that regularity checkable at a glance, which
//  twelve separate switch cases did not.
//
////////////////////////////////////////////////////////////////////////////////

static const Apple2eSoftSwitchBank::MmuSwitch  s_kMmuSwitches[6] =
{
    { 0xC000, &IMmu::Set80Store   },
    { 0xC002, &IMmu::SetRamRd     },
    { 0xC004, &IMmu::SetRamWrt    },
    { 0xC006, &IMmu::SetIntCxRom  },
    { 0xC008, &IMmu::SetAltZp     },
    { 0xC00A, &IMmu::SetSlotC3Rom },
};





////////////////////////////////////////////////////////////////////////////////
//
//  Write
//
//  MMU-owned switches ($C000-$C00B, table above) forward to the MMU, which
//  owns the flag and rebinds the page table. $C00C-$C00F (80COL, ALTCHARSET)
//  are write-only (Sather Table 7.1, p. 7-5) and handled here; reading them
//  returns keyboard data (p. 5-29), which the keyboard serves. Everything
//  else behaves as the matching read, and on the //c a write of $C07E or
//  $C07F also sets or clears IOUDIS, which a read does not.
//
//  Audit §1.1 fix-by-relocation: this is the correct addressing surface;
//  the legacy AuxRamCard's $C003-$C006 was wrong and is deleted.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eSoftSwitchBank::Write (Word address, Byte value)
{
    bool  handled = false;



    if ((address & s_kwBankRegisterMask) == s_kwBankRegister && m_mmu != nullptr)
    {
        m_mmu->WriteAuxBankRegister (value);
    }

    if (address >= 0xC000 && address <= 0xC00B && m_mmu != nullptr)
    {
        for (const MmuSwitch & sw : s_kMmuSwitches)
        {
            if (!handled && (address == sw.offAddress || address == sw.offAddress + 1))
            {
                (m_mmu->*sw.Set) (address != sw.offAddress);
                handled = true;
            }
        }
    }

    // 80COL and ALTCHARSET: the even address of each pair clears the flag,
    // the odd one sets it, as with the MMU pairs above.
    if (address >= 0xC00C && address <= 0xC00F)
    {
        if (address <= 0xC00D)
        {
            m_80colMode = (address == 0xC00D);
        }
        else
        {
            m_altCharSet = (address == 0xC00F);
        }

        handled = true;
    }

    // Everything else goes through the read path, which reports the display
    // state itself.
    if (handled)
    {
        ReportDisplayState();
    }
    else
    {
        Read (address);
    }

    // //c: SETIOUDIS / CLRIOUDIS take effect on a write only. Read leaves them
    // alone, since reading the same addresses is a status read.
    if (!handled && m_mouse != nullptr)
    {
        if (address == 0xC07E)
        {
            m_mouse->WriteIouAccess (false);
        }
        else if (address == 0xC07F)
        {
            m_mouse->WriteIouAccess (true);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
//  Returns the //e switches to their power-on state, on top of the base bank's
//  reset.
//
//  The //c ROM-BANK flip-flop is cleared here because /RESET clears it in
//  hardware. Without that, a Ctrl-Reset while the alternate bank is selected
//  would read the reset vector from the wrong bank and jump somewhere
//  meaningless -- both power-on and Ctrl-Reset must land in the main monitor.
//
//  Paddle axes reset to CENTER rather than zero. Zero is a rail, so a program
//  reading the game port before anything moves would see a controller held
//  hard over.
//
//  The last-emitted paddle values reset to -1, a sentinel no real position can
//  take, so the first event after a reset is emitted rather than suppressed as
//  a duplicate of whatever was current before it.
//
//  The paddle timers stop, so a PREAD started before the reset cannot complete
//  against a stale timestamp and report an arbitrary position.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eSoftSwitchBank::Reset()
{
    AppleSoftSwitchBank::Reset();
    m_80colMode   = false;
    m_doubleHiRes = false;
    m_altCharSet  = false;

    // //c: /RESET clears the ROM-bank flip-flop to bank 0 so both power-on
    // and Ctrl-Reset read the reset vector from the main monitor bank.
    if (m_romBank != nullptr)
    {
        m_romBank->ResetRomBank();
    }

    m_paddleTimers.Reset();

    for (int & last : m_lastEmittedPaddle)
    {
        last = -1;
    }

    for (int & last : m_lastEmittedHostPaddle)
    {
        last = -1;
    }

    for (atomic<Byte> & axis : m_paddlePosition)
    {
        axis.store (s_knPaddleCenter, memory_order_release);
    }

    SyncObservedInputs();
    ReportDisplayState();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftReset
//
//  Phase 4 / FR-034 / audit §10 [CRITICAL]: a //e soft reset clears 80COL
//  and ALTCHARSET — the bug fix that prevents the originally-reported
//  80-col-mode-survives-reset behavior.
//
////////////////////////////////////////////////////////////////////////////////

void Apple2eSoftSwitchBank::SoftReset()
{
    Reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Create
//
////////////////////////////////////////////////////////////////////////////////

unique_ptr<MemoryDevice> Apple2eSoftSwitchBank::Create (const DeviceConfig & config, MemoryBus & bus)
{
    UNREFERENCED_PARAMETER (config);

    return make_unique<Apple2eSoftSwitchBank> (&bus);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPaddle
//
//  The staged position of one axis, or zero for an axis past the fourth.
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple2eSoftSwitchBank::GetPaddle (int axis) const
{
    Byte  position = 0;



    if (axis >= 0 && axis < s_knPaddleAxisCount)
    {
        position = m_paddlePosition[axis].load (memory_order_acquire);
    }

    return position;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple2eSoftSwitchBank::SaveState (StateWriter & writer) const
{
    HRESULT  hr = S_OK;



    writer.BeginSection (kStateTag, kStateVersion);

    hr = AppleSoftSwitchBank::SaveState (writer);
    CHR (hr);

    writer.WriteBool   (m_80colMode);
    writer.WriteBool   (m_doubleHiRes);
    writer.WriteBool   (m_altCharSet);

    m_paddleTimers.Save (writer);

    for (const atomic<Byte> & axis : m_paddlePosition)
    {
        writer.WriteByte (axis.load (memory_order_acquire));
    }

    ReadEdges::Save (writer, m_lastEmittedPaddle);

    hr = writer.EndSection();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
//  PAGE2 and HIRES pick the aux or main page under 80STORE, so a load hands
//  the MMU the restored switches. The MMU's own load re-resolves them too, so
//  the order of the two loads does not matter.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple2eSoftSwitchBank::LoadState (StateReader & reader)
{
    HRESULT   hr                              = S_OK;
    uint16_t  version                         = 0;
    uint64_t  oldTrigger                      = 0;
    Byte      position                        = 0;
    bool      isEdgesOk                       = true;
    int       edges[s_knPaddleAxisCount]      = { -1, -1, -1, -1 };



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    hr = AppleSoftSwitchBank::LoadState (reader);
    CHR (hr);

    reader.ReadBool   (m_80colMode);
    reader.ReadBool   (m_doubleHiRes);
    reader.ReadBool   (m_altCharSet);

    if (version >= kPaddleTimersVersion)
    {
        m_paddleTimers.Load (reader);
    }
    else
    {
        reader.ReadUInt64 (oldTrigger);
    }

    for (atomic<Byte> & axis : m_paddlePosition)
    {
        reader.ReadByte (position);
        axis.store (position, memory_order_release);
    }

    if (version >= kReadEdgesVersion)
    {
        isEdgesOk = ReadEdges::Load (reader, edges);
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
            m_paddleTimers.Strobe (axis, m_paddlePosition[axis].load (memory_order_acquire), oldTrigger);
        }
    }

    std::ranges::copy (edges, m_lastEmittedPaddle);

    SyncObservedInputs();

    if (m_mmu != nullptr)
    {
        m_mmu->OnSoftSwitchChanged();
    }

    //  The base bank's reset ran before the switches above were loaded.
    if (!m_isTableLoaded)
    {
        ResetScanlineTable();
    }

Error:
    return hr;
}
