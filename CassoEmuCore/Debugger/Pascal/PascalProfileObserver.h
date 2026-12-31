#pragma once

#include "Pch.h"
#include "Debugger/Pascal/PascalMachine.h"
#include "Debugger/Pascal/PascalPosition.h"
#include "Debugger/Pascal/PascalTargetMemory.h"

class IDebugTarget;
class RoutineProfile;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalProfileObserver
//
//  Counts the cycles of each Pascal procedure in a RoutineProfile, for the
//  Profiler. Each fetch of a p-code instruction has the running procedure's
//  frame in MP: a lower one than the last is a call, and a higher one is a
//  return, from as many procedures as the frames in between, as EXIT returns.
//  The cycles of the interpreter are those of the procedure it runs. An
//  assembly procedure has no frame, so its cycles are from its first
//  instruction to the next fetch.
//
////////////////////////////////////////////////////////////////////////////////

class PascalProfileObserver
{
public:
    PascalProfileObserver (IDebugTarget & target, RoutineProfile & counts);

    //  The counts were reset, so the procedures that are active are entered in
    //  them again, at the next instruction.
    void  Restart       ();

    //  After the machine was stopped, when its memory can have changed.
    void  Resume        ();

    //  Before the instruction at pc runs; and the cycles it took.
    void  OnInstruction (Word pc);
    void  Record        (const DebugAddress & pc, uint64_t cycles, uint64_t startCycle, uint64_t cyclesPerFrame);

private:
    //  An active procedure.
    struct Active
    {
        Word          mp      = 0;
        PCodeAddress  jtab    = 0;
        int           segment = 0;
        int           node    = 0;     // in the counts
    };

    //  An assembly procedure the last p-code instruction calls.
    struct Entry
    {
        PCodeAddress    enter = 0;
        PascalPosition  procedure;
    };

    bool                 IsFetch     (Word pc);
    static bool          IsAnyFetch  (Word pc);
    void                 UpdateStack (const PascalRegisters & registers);
    void                 Seed        ();
    void                 Push        (const PascalLocation & location, PCodeAddress seg, PCodeAddress jtab, Word mp, bool isCall);
    void                 NoteCall    (const PascalRegisters & registers);
    int                  GetNode     () const { return m_assembly.value_or (m_stack.empty() ? 0 : m_stack.back().node); }
    const std::string  & GetHash     (PCodeAddress last);

    RoutineProfile                       & m_counts;
    PascalTargetMemory                     m_memory;
    PascalMachine                          m_machine     { m_memory };
    std::vector<Active>                    m_stack;   // the outermost first
    std::optional<Entry>                   m_entry;
    std::optional<int>                     m_assembly;   // the node of the assembly procedure that is running
    std::map<PCodeAddress, std::string>    m_hashes;   // the segments', by the address of the last word
    bool                                   m_isRestarted = true;
};
