#include "Pch.h"

#include "Debugger/Events/ProfileEventProbe.h"
#include "Debugger/MachineDebugTarget.h"
#include "Debugger/Pascal/PascalProfileObserver.h"

#include "Machines/Apple3/Apple3System.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileEventProbe::ProfileEventProbe
//
//  Every opcode is watched, so every fetch is billed, and the frames cover
//  the whole stretch.
//
////////////////////////////////////////////////////////////////////////////////

ProfileEventProbe::ProfileEventProbe()
{
    m_opcodes.fill (true);
    m_counts.table.SetOn (true);
    m_counts.routines.SetFramesCoverAll (true);
    m_counts.procedures.SetFramesCoverAll (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileEventProbe::~ProfileEventProbe
//
////////////////////////////////////////////////////////////////////////////////

ProfileEventProbe::~ProfileEventProbe() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileEventProbe::Begin
//
////////////////////////////////////////////////////////////////////////////////

void ProfileEventProbe::Begin (uint64_t fromCycle, uint64_t toCycle)
{
    m_fromCycle = fromCycle;
    m_toCycle   = std::max (toCycle, fromCycle + 1);
    m_counts.routines.SetFrameCycles   (RoutineProfile::GetFrameCyclesFor (m_toCycle - m_fromCycle));
    m_counts.procedures.SetFrameCycles (m_counts.routines.GetFrameCycles());
    m_counts.table.Reset();
    m_counts.routines.Reset();
    m_counts.procedures.Reset();
    m_pending.reset();
    m_progress.store (0.0, std::memory_order_relaxed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileEventProbe::Attach
//
//  A stretch starts at a keyframe, with nothing of the stretch before it
//  pending and none of its counts.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ProfileEventProbe::Attach (MachineHost & machine, std::vector<DebugEventEntry<ProfileBlockPtr>> & entries)
{
    HRESULT    hr  = S_OK;
    EmuCpu   * cpu = machine.GetCpu();



    CBRA (cpu);

    m_machine = &machine;
    m_entries = &entries;
    m_pending.reset();
    m_counts.table.Reset();
    m_counts.routines.Reset();
    m_counts.procedures.Reset();

    m_target   = std::make_unique<MachineDebugTarget>    (machine);
    m_observer = std::make_unique<PascalProfileObserver> (*m_target, m_counts.procedures);

    //  A stretch starting inside calls is billed to them, not to Top level.
    if (m_startCalls.contains (cpu->GetHistoryCycles()))
    {
        m_counts.routines.Seed (m_startCalls.at (cpu->GetHistoryCycles()), cpu->GetSP());
    }

    machine.GetRunner().SetOpcodeWatch (m_opcodes.data(), this);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileEventProbe::Detach
//
//  The stretch's last instruction is billed at the cycle the stretch ends,
//  and the counts so far are its entry.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileEventProbe::Detach (MachineHost & machine)
{
    EmuCpu  * cpu = machine.GetCpu();



    machine.GetRunner().SetOpcodeWatch (nullptr, nullptr);

    if (cpu != nullptr)
    {
        Bill (cpu->GetHistoryCycles(), cpu->GetSP(), cpu->GetCpu6502()->GetLastPenalties());
    }

    if (m_entries != nullptr)
    {
        m_entries->push_back ({ DebugEventEntryKind::Event, machine.GetRunner().GetPosition(), (cpu != nullptr) ? cpu->GetHistoryCycles() : 0,
                                std::make_shared<const ProfileBlock> (ProfileBlock { m_counts.table.Pack(), m_counts.routines.Pack(), m_counts.procedures.Pack() }), nullptr });
    }

    m_pending.reset();
    m_observer.reset();
    m_target.reset();
    m_machine = nullptr;
    m_entries = nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileEventProbe::OnWatchedFetch
//
//  An interrupt reads as opcode $00, as BRK, which the routine profile takes
//  as a call either way. On the Apple ///, the PC is counted in its bank.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileEventProbe::OnWatchedFetch (Word pc, Byte sp, Byte opcode)
{
    EmuCpu        * cpu    = (m_machine != nullptr) ? m_machine->GetCpu() : nullptr;
    Apple3System  * apple3 = (m_machine != nullptr) ? m_machine->GetApple3() : nullptr;
    uint64_t        cycle  = 0;
    DebugAddress    at     = pc;



    if (cpu == nullptr)
    {
        return;
    }

    cycle = cpu->GetHistoryCycles();
    Bill (cycle, sp, cpu->GetCpu6502()->GetLastPenalties());
    m_observer->OnInstruction (pc);

    if (apple3 != nullptr)
    {
        at = apple3->GetMmu().ResolveAddress (pc);
    }

    m_pending = Pending { pc, at, opcode, cycle };

    if (m_untilNote-- == 0)
    {
        m_untilNote = kProgressEvery;
        m_progress.store (std::clamp ((double) (std::max (cycle, m_fromCycle) - m_fromCycle) / (double) (m_toCycle - m_fromCycle), 0.0, 1.0),
                          std::memory_order_relaxed);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileEventProbe::Bill
//
//  A count that went backward, as a power cycle's does, bills nothing.
//
////////////////////////////////////////////////////////////////////////////////

void ProfileEventProbe::Bill (uint64_t cycle, Byte spAfter, Byte penalties)
{
    uint64_t  cycles = 0;



    if (!m_pending.has_value() || cycle < m_pending->startCycle ||
        m_pending->startCycle < m_fromCycle || m_pending->startCycle >= m_toCycle)
    {
        m_pending.reset();
        return;
    }

    cycles = std::min<uint64_t> (cycle - m_pending->startCycle, 0xFF);

    m_counts.table.Record    (m_pending->at, m_pending->opcode, (Byte) cycles, penalties);
    m_counts.routines.Record (m_pending->at, m_pending->opcode, cycles, spAfter, m_pending->startCycle, m_counts.routines.GetFrameCycles());
    m_observer->Record       (m_pending->at, cycles, m_pending->startCycle, m_counts.procedures.GetFrameCycles());
    m_pending.reset();
}
