#pragma once

#include "Pch.h"

#include "Cpu.h"
#include "Debugger/Events/DebugEventJob.h"
#include "Debugger/ProfileTable.h"
#include "Debugger/Reply.h"
#include "Debugger/RoutineProfile.h"

class MachineDebugTarget;
class MachineHost;
class PascalProfileObserver;





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileCounts
//
//  What the profiler counts: the opcode, penalty and address counts, and the
//  routines with their call tree and frames, by 6502 routine and by Pascal
//  procedure.
//
////////////////////////////////////////////////////////////////////////////////

struct ProfileCounts
{
    ProfileTable               table;
    RoutineProfile             routines;
    RoutineProfile             procedures;
    std::optional<CycleRange>  historyRange;   // the cycles requested of a build from history
    bool                       isFromHistoryStart = false;   // the period begins where history does
};

using ProfileCountsPtr = std::shared_ptr<const ProfileCounts>;





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileBlock
//
//  One stretch's counts, packed, since many are stored at once.
//
////////////////////////////////////////////////////////////////////////////////

struct ProfileBlock
{
    ProfileTable::Packed    table;
    RoutineProfile::Packed  routines;
    RoutineProfile::Packed  procedures;

    size_t  GetSize () const { return table.GetSize() + routines.GetSize() + procedures.GetSize(); }
};

using ProfileBlockPtr = std::shared_ptr<const ProfileBlock>;





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileEventProbe
//
//  The profiler as a rebuild's probe. While a stretch replays, each fetch
//  bills the instruction before it, as the live profiler does: its cycles
//  are the count at this fetch less the count at its own, and the stack
//  pointer after it is this fetch's. Only an instruction that starts within
//  the period counts. Each stretch's result is one entry with that
//  stretch's counts.
//
//  The share of the period replayed so far can be read from any thread.
//
////////////////////////////////////////////////////////////////////////////////

class ProfileEventProbe : public IDebugEventProbe<ProfileBlockPtr>, public IOpcodeWatcher
{
public:
    ProfileEventProbe();
    ~ProfileEventProbe() override;

    //  The period, in CPU cycles, and the counts started again. Only while
    //  no job runs.
    void     Begin       (uint64_t fromCycle, uint64_t toCycle);

    //  The calls open at the start of each stretch to replay, outermost first,
    //  by the history cycle the stretch starts at; a stretch without any
    //  starts at Top level.
    void    SetStartCalls (std::map<uint64_t, std::vector<CallStackFrame>> calls) { m_startCalls = std::move (calls); }
    double  GetProgress   () const { return m_progress.load (std::memory_order_relaxed); }

    HRESULT  Attach (MachineHost & machine, std::vector<DebugEventEntry<ProfileBlockPtr>> & entries) override;
    void     Detach (MachineHost & machine) override;

    // IOpcodeWatcher
    void     OnWatchedFetch (Word pc, Byte sp, Byte opcode) override;

private:
    struct Pending
    {
        Word          pc         = 0;
        DebugAddress  at;                    // the PC in its bank
        Byte          opcode     = 0;
        uint64_t      startCycle = 0;
    };

    static constexpr uint32_t  kProgressEvery = 4096;    // instructions between progress updates

    void  Bill (uint64_t cycle, Byte spAfter, Byte penalties);

    std::array<bool, 256>                               m_opcodes;
    ProfileCounts                                       m_counts;
    std::optional<Pending>                              m_pending;
    std::unique_ptr<MachineDebugTarget>                 m_target;                 // the stretch's machine, for m_observer
    std::unique_ptr<PascalProfileObserver>              m_observer;
    MachineHost                                       * m_machine   = nullptr;
    std::vector<DebugEventEntry<ProfileBlockPtr>>     * m_entries   = nullptr;
    uint64_t                                            m_fromCycle = 0;
    uint64_t                                            m_toCycle   = 0;
    uint32_t                                            m_untilNote = 0;
    std::map<uint64_t, std::vector<CallStackFrame>>     m_startCalls;
    std::atomic<double>                                 m_progress  { 0.0 };
};
