#include "Pch.h"

#include "Debugger/Pascal/PascalProfileObserver.h"
#include "Debugger/IDebugTarget.h"
#include "Debugger/Pascal/PascalFrameWalker.h"
#include "Debugger/Pascal/PascalSegmentTable.h"
#include "Debugger/RoutineProfile.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalProfileObserver::PascalProfileObserver
//
////////////////////////////////////////////////////////////////////////////////

PascalProfileObserver::PascalProfileObserver (IDebugTarget & target, RoutineProfile & counts) :
    m_counts (counts),
    m_memory (target)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalProfileObserver::Restart
//
////////////////////////////////////////////////////////////////////////////////

void PascalProfileObserver::Restart()
{
    m_stack.clear();
    m_entry.reset();
    m_assembly.reset();
    m_hashes.clear();
    m_isRestarted = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalProfileObserver::Resume
//
////////////////////////////////////////////////////////////////////////////////

void PascalProfileObserver::Resume()
{
    m_hashes.clear();
    m_machine.Update (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalProfileObserver::IsAnyFetch
//
//  Whether an address is a fetch of any interpreter in the table.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalProfileObserver::IsAnyFetch (Word pc)
{
    static const std::vector<bool>  kFetches = []
    {
        std::vector<bool>  fetches (0x10000);



        for (const PascalInterpreterTable::Row & row : PascalInterpreterTable::GetRows())
        {
            fetches[row.info.fetch] = true;
        }

        return fetches;
    }();



    return kFetches[pc];
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalProfileObserver::IsFetch
//
//  The fetch of another interpreter is what a boot from another Pascal disk leads
//  to.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalProfileObserver::IsFetch (Word pc)
{
    bool  isKnown = m_machine.HasInterpreter() && m_machine.GetInterpreter().IsFetch (pc);
    Word  before  = m_machine.HasInterpreter() ? m_machine.GetInterpreter().fetch : (Word) 0;



    if (!isKnown && !IsAnyFetch (pc))
    {
        return false;
    }

    if (!isKnown)
    {
        m_machine.Update (false);

        if (!m_machine.HasInterpreter() || m_machine.GetInterpreter().fetch == before)
        {
            return false;
        }

        m_stack.clear();
        m_hashes.clear();
    }

    return m_machine.IsAtFetch (pc);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalProfileObserver::OnInstruction
//
////////////////////////////////////////////////////////////////////////////////

void PascalProfileObserver::OnInstruction (Word pc)
{
    PascalRegisters  registers;



    if (m_isRestarted)
    {
        m_isRestarted = false;
        m_machine.Update (true);
        Seed();
    }

    if (m_entry.has_value() && m_memory.GetMappedPlace (pc) == PascalAddress::GetPlace (m_entry->enter))
    {
        m_assembly = m_counts.Enter (GetNode(), m_entry->procedure, true);
        m_entry.reset();
    }

    if (!IsFetch (pc))
    {
        return;
    }

    m_entry.reset();
    m_assembly.reset();

    if (m_machine.TryGetRegisters (registers))
    {
        UpdateStack (registers);
        NoteCall    (registers);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalProfileObserver::Record
//
////////////////////////////////////////////////////////////////////////////////

void PascalProfileObserver::Record (const DebugAddress & pc, uint64_t cycles, uint64_t startCycle, uint64_t cyclesPerFrame)
{
    m_counts.AddCycles (GetNode(), pc, cycles, startCycle, cyclesPerFrame);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalProfileObserver::UpdateStack
//
//  A frame whose caller is not the procedure that was running is one the calls
//  to were not counted, as after the machine moves through history, so the frames are
//  read again.
//
////////////////////////////////////////////////////////////////////////////////

void PascalProfileObserver::UpdateStack (const PascalRegisters & registers)
{
    PascalLocation  location;
    Word            caller   = 0;



    while (!m_stack.empty() && (m_stack.back().mp < registers.mp || (m_stack.back().mp == registers.mp && m_stack.back().jtab != registers.jtab)))
    {
        m_stack.pop_back();
    }

    if (!m_stack.empty() && m_stack.back().mp == registers.mp)
    {
        return;
    }

    m_memory.TryPeekDataWord ((Word) (registers.mp + PascalMachine::kDynamicLink), caller);

    if (m_stack.empty() || m_stack.back().mp != caller)
    {
        Seed();
    }
    else if (m_machine.TryGetLocation (registers.seg, registers.jtab, registers.ipc, location))
    {
        Push (location, registers.seg, registers.jtab, registers.mp, true);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalProfileObserver::Seed
//
//  A call made before the counts began is not counted as a call.
//
////////////////////////////////////////////////////////////////////////////////

void PascalProfileObserver::Seed()
{
    std::vector<PascalFrame>  frames;



    m_stack.clear();
    PascalFrameWalker::Walk (m_machine, frames);

    for (auto frame = frames.rbegin(); frame != frames.rend(); frame++)
    {
        Push (frame->location, frame->seg, frame->jtab, frame->mp, false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalProfileObserver::Push
//
////////////////////////////////////////////////////////////////////////////////

void PascalProfileObserver::Push (
    const PascalLocation  & location,
    PCodeAddress            seg,
    PCodeAddress            jtab,
    Word                    mp,
    bool                    isCall)
{
    int  caller = m_stack.empty() ? 0 : m_stack.back().node;
    int  node   = m_counts.Enter (caller, { GetHash (seg), location.segment, location.procedure, 0 }, isCall);



    m_stack.push_back ({ mp, jtab, location.segment, node });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalProfileObserver::NoteCall
//
//  A segment that is loaded can go where another one was, so every hash is
//  computed again.
//
////////////////////////////////////////////////////////////////////////////////

void PascalProfileObserver::NoteCall (const PascalRegisters & registers)
{
    PascalCall    call;
    PCodeAddress  enter = 0;



    if (m_machine.IsLoadingSegment (registers.ipc))
    {
        m_hashes.clear();
        return;
    }

    if (m_stack.empty() || !m_machine.TryGetCall (registers.ipc, m_stack.back().segment, registers.seg, call))
    {
        return;
    }

    if ((call.seg != 0 || PascalSegmentTable::TryGetAddress (m_machine, call.segment, call.seg)) && PascalSegmentTable::TryGetAssembly (m_machine, call, enter))
    {
        m_entry = Entry { enter, { GetHash (call.seg), call.segment, call.procedure, 0 } };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalProfileObserver::GetHash
//
////////////////////////////////////////////////////////////////////////////////

const std::string & PascalProfileObserver::GetHash (PCodeAddress last)
{
    auto                 [found, isNew] = m_hashes.try_emplace (last);
    PascalLoadedSegment  segment;



    if (isNew && PascalSegmentTable::TryRead (m_machine, last, segment))
    {
        found->second = segment.code.hash;
    }

    return found->second;
}
