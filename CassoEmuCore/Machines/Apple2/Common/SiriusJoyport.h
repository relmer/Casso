#pragma once

#include "Pch.h"
#include "Debugger/IDiagnosticsProvider.h"
#include "Core/IMachineState.h"
#include "Controllers/ControllerTypes.h"
#include "Debugger/Reverse/InputJournal.h"

class AppleSoftSwitchBank;
class HeldInputWatch;





////////////////////////////////////////////////////////////////////////////////
//
//  SiriusJoyport
//
//  The Sirius Software Joyport in Atari mode, Controller Select at Center:
//  two Atari joysticks multiplexed onto the three pushbutton inputs. AN0
//  picks the jack (off = left, player 1), AN1 picks the pair of directions
//  (off = left/right, on = up/down); PB0 is fire, PB1 left or up, PB2 right
//  or down. The lines are active low, so an open switch reads bit 7 set.
//
//  Not a bus device. The device that answers $C061-$C063 (the ][/][+ game
//  port, or the //e keyboard) asks TryReadButton first and answers as it
//  always has when that declines: while detached, and for kReleaseCycles
//  after every reset, so the //e firmware's reset-time reads of Open Apple and
//  Closed Apple see the keys rather than the Joyport's idle lines, which read
//  as both held down and would send every reset into the self-test.
//
//  Threads: the UI thread attaches it and writes the jacks; the CPU thread
//  reads. Both cross through atomics.
//
////////////////////////////////////////////////////////////////////////////////

class SiriusJoyport : public IDiagnosticsProvider, public IMachineState
{
public:
    static constexpr uint64_t  kReleaseCycles = 500'000;

    void  SetAnnunciatorSource (const AppleSoftSwitchBank * bank) { m_annunciatorSource = bank; }
    void  SetCycleSource       (const uint64_t * totalCycles)     { m_cycleSource       = totalCycles; }

    void  SetAttached          (bool attached);
    bool  IsAttached           () const;
    void  SetPaddlesConnected  (bool isConnected);
    void  SetJackSwitches      (size_t jack, JoystickSwitches switches);

    // The host settings and jacks as last written, without the journal
    // bookkeeping a guest read does: safe from any thread.
    bool              ArePaddlesConnected () const            { return m_arePaddlesConnected.load (memory_order_acquire); }
    JoystickSwitches  GetJackSwitches     (size_t jack) const { return JoystickSwitches (m_jacks[jack].load (memory_order_acquire)); }

    void  OnMachineReset();

    bool  TryReadButton    (int index, Byte & value) const;

    //  The values TryReadButton and IsDrivingPaddles return, with nothing
    //  watched or journaled: the debugger's peek.
    bool  TryPeekButton      (int index, Byte & value) const;
    bool  IsDrivingPaddles   () const;
    bool  PeekDrivingPaddles () const;

    // Reverse execution: while attached, the first read to see a jack, the
    // attached setting or the rear sockets as another thread changed them
    // records it (see InputJournal). Null detaches. ApplyInput puts a
    // recorded value back for a replay and returns false for a record this
    // Joyport does not hold.
    void  SetInputJournal (InputJournal * journal);
    bool  ApplyInput      (const InputRecord & record);

    // Journal attached, at a slice boundary: records what another thread
    // changed since it was last seen, as a read would.
    void  SampleHostInputs();

    // Reverse execution, behind live: while attached, a switch read the input
    // held back would change is reported to the watch.
    void  SetHeldInputWatch (HeldInputWatch * watch) { m_heldInputWatch = watch; }

    // IMachineState: the jack switches, whether the Joyport is attached and
    // the rear sockets are in use, and the reset window. Version 1 held no
    // attached setting or sockets, so loading it leaves both as they are.
    HRESULT  SaveState (StateWriter & writer) const override;
    HRESULT  LoadState (StateReader & reader) override;

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('J', 'O', 'Y', 'P');
    static constexpr uint16_t  kStateVersion = 2;

    //  IDiagnosticsProvider: the annunciators' jack and direction, and the switches pressed on each jack.
    std::string  GetDiagnosticsId    () const override { return "joyport"; }
    std::string  GetDiagnosticsTitle () const override { return "Sirius Joyport"; }
    void         GetDiagnostics      (DiagnosticsSnapshot & snapshot) const override;

protected:
    static constexpr uint16_t  kAttachedVersion = 2;    // first state version holding the host settings

    static constexpr int   kAnnunciatorJack      = 0;
    static constexpr int   kAnnunciatorDirection = 1;
    static constexpr int   kButtonFire           = 0;
    static constexpr int   kButtonLeftOrUp       = 1;
    static constexpr int   kButtonCount          = 3;
    static constexpr Byte  kSwitchOpen           = 0x80;
    static constexpr Byte  kSwitchClosed         = 0x00;

    // Each jack's JoystickSwitches bits, as the UI thread last wrote them.
    using JackStore     = std::array<atomic<unsigned long>, JoyportJacks::kJackCount>;
    using ObservedJacks = std::array<unsigned long,         JoyportJacks::kJackCount>;

    bool            IsInResetWindow   () const;
    bool            IsAnnunciatorOn   (int index) const;
    JoystickSwitch  GetSelectedSwitch (int index) const;

    // The reads are const to the devices that ask them; what they last saw
    // is bookkeeping for the journal, not state a read changes.
    bool            LoadAttached         () const;
    bool            LoadPaddlesConnected () const;
    unsigned long   LoadJack             (size_t jack) const;
    void            ObserveSetting       (InputLine line, bool isOn) const;
    void            ObserveJack          (size_t jack, unsigned long switches) const;
    void            SyncObservedInputs   ();

    const AppleSoftSwitchBank  * m_annunciatorSource   = nullptr;
    const uint64_t             * m_cycleSource         = nullptr;
    atomic<bool>                 m_isAttached          { false };
    atomic<bool>                 m_arePaddlesConnected { false };
    JackStore                    m_jacks               {};
    uint64_t                     m_resetCycle          = 0;
    bool                         m_hasResetStamp       = false;

    InputJournal               * m_inputJournal        = nullptr;
    HeldInputWatch             * m_heldInputWatch      = nullptr;
    mutable bool                 m_observedAttached    = false;
    mutable bool                 m_observedPaddles     = false;
    mutable ObservedJacks        m_observedJacks       = {};
};
