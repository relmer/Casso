#pragma once

#include "Pch.h"
#include "Debugger/IoEventLog.h"
#include "IInterruptController.h"
#include "IMachineState.h"

class ICommEventSink;
class ICpu;





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptController
//
//  Concrete IInterruptController. Aggregates up to 32 per-source IRQ
//  assertions into a single bitmask. Whenever the aggregate transitions
//  between zero and non-zero, the change is forwarded to the wired
//  ICpu via SetInterruptLine(kMaskable, ...). NMI sources, if added
//  later, follow the same pattern with kNonMaskable.
//
//  Source IDs are allocated dynamically via RegisterSource, returning a
//  token (0..31). Up to 32 sources are supported by the bitmask.
//
////////////////////////////////////////////////////////////////////////////////

class InterruptController : public IInterruptController, public IMachineState
{
public:
    static constexpr IrqSourceId    kMaxSources = 32;

    explicit                        InterruptController (ICpu * cpu = nullptr);
                                    ~InterruptController () override = default;

    // IInterruptController
    HRESULT                         RegisterSource (IrqSourceId & outId) override;
    void                            Assert         (IrqSourceId source) override;
    void                            Clear          (IrqSourceId source) override;
    void                            SetCause       (IrqSourceId source, uint8_t cause) override;
    bool                            IsAnyAsserted  () const override { return m_aggregate != 0; }
    void                            AssertAt       (IrqSourceId source, uint64_t cycle) override;
    void                            ClearAt        (IrqSourceId source, uint64_t cycle) override;
    void                            NoteMissed     (IrqSourceId source, uint32_t count) override;

    // Setter for late-binding the CPU after construction.
    void                            SetCpu (ICpu * cpu) { m_cpu = cpu; }

    // Phase 4 split-reset. Both clear the aggregate and de-assert the
    // CPU's IRQ line; PowerCycle additionally accepts the shared Prng for
    // signature symmetry with MemoryDevice::PowerCycle. Sources keep
    // their allocated IrqSourceIds — re-enumerating them would invalidate
    // tokens already held by peripheral devices.
    void                            SoftReset  ();
    void                            PowerCycle ();

    // Reclaim all source-ID allocations and clear the aggregate. Unlike
    // SoftReset / PowerCycle (which preserve tokens so peripherals keep
    // theirs across a reset), this is the machine-teardown path: every
    // device that held a token is being destroyed and rebuilt, so the
    // allocation pool starts over. Without it, each machine switch would
    // leak tokens and eventually exhaust the 32-source pool.
    void                            ResetSources ();

    // IMachineState: which sources hold the line. The source count is wiring,
    // saved only to check that the machine loading the state allocated the
    // same sources. The CPU's own line latch is the CPU's state, so a load
    // does not drive the CPU.
    HRESULT                         SaveState (StateWriter & writer) const override;
    HRESULT                         LoadState (StateReader & reader) override;

    uint32_t                        GetAssertedSources () const { return m_aggregate; }

    // The debugger's interrupt log: each request a source makes and ends goes
    // to `sink`, or nowhere when it is null, with what DescribeSource set
    // for the source: its device, its slot, and its number, a serial port's
    // or a Mockingboard chip's.
    void                            SetCommEventSink (ICommEventSink * sink) { m_commSink = sink; }
    void                            DescribeSource   (IrqSourceId source, IrqDevice device, Byte slot, Byte number);

    // The requests asserted now as the interrupt log's events, for the debugger's
    // panel.
    std::vector<IoEvent>            GetRequests () const;

    // The counts of missed ticks go, since a replay from a keyframe starts
    // without them.
    void                            ForgetMissed () { m_missed = {}; }

    static constexpr uint32_t       kStateTag     = IMachineState::MakeTag ('I', 'R', 'Q', ' ');
    static constexpr uint16_t       kStateVersion = 1;

private:
    struct SourceLabel
    {
        IrqDevice  device = IrqDevice::Unknown;
        Byte       slot   = 0;
        Byte       number = 0;
        Byte       cause  = 0;
    };

    IoEvent                         MakeEvent  (IrqSourceId source, IoEventKind kind) const;
    void                            UpdateLine ();
    void                            SetSources (uint32_t aggregate, uint64_t cycle = 0);

    ICpu      *                     m_cpu        = nullptr;
    uint32_t                        m_aggregate  = 0;
    IrqSourceId                     m_nextSource = 0;

    ICommEventSink                        * m_commSink = nullptr;
    std::array<SourceLabel, kMaxSources>    m_labels   = {};
    std::array<uint16_t, kMaxSources>       m_missed   = {};     // since each request began
};
