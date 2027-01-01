#pragma once

#include "Debugger/IDebugCommandHandler.h"
#include "Debugger/CycleStopwatch.h"
#include "Debugger/DebugAddress.h"
#include "Debugger/Events/ProfileEventProbe.h"
#include "Debugger/IInstructionObserver.h"
#include "Debugger/ProfileTable.h"
#include "Debugger/Reverse/ReverseCommand.h"
#include "Debugger/RoutineProfile.h"

class IDebugTarget;
class IFileSystem;
class PascalProfileObserver;





////////////////////////////////////////////////////////////////////////////////
//
//  ExecutionHandlers
//
//  =, JSR, NOP and ZAP, KEY, BPV, BPBEAM, FRAME and VIDEOINFO, LBR, TF,
//  PROFILE, STOPWATCH, CYCLES and RCC, and the reverse commands T-, P-, GU-,
//  G- and LIVE. The run commands themselves (G, GG, T, TL, P, RTS) are the
//  session's own.
//
//  The family is also the session's instruction observer: the profile
//  counters (while PROFILE ON), the stopwatch (while armed) and the trace file are fed from each
//  instruction a debugger-driven run executes, and never from a machine
//  running freely. The key queue is fed during a run and after each slice of
//  a free run. The branch record is the CPU's own, kept on every path.
//
////////////////////////////////////////////////////////////////////////////////

class ExecutionHandlers : public IDebugCommandHandler,
                          public IInstructionObserver
{
public:
    ExecutionHandlers();
    ~ExecutionHandlers() override;

    //  The commands that set the trace file, the profiler and the stopwatch
    //  as they are now, for a debug project to run again.
    std::vector<std::string>  MakeScript () const;

    //  The profile as PROFILE LIST has it, with the list given.
    void  BuildProfile (DebugSession & session, ProfileList list, ProfileData & data) const;

    //  PROFILE HISTORY's build, from a cycle to another or, with none, to the
    //  machine's position, which the shell's history replays; and its
    //  finished counts, which take the place of the profile's, whether
    //  profiling is on or not.
    using HistoryProfiler = std::function<HRESULT (uint64_t fromCycle, std::optional<uint64_t> toCycle, std::string & error)>;

    void  SetHistoryProfiler (HistoryProfiler profiler) { m_historyProfiler = std::move (profiler); }
    void  InstallProfile     (const ProfileCounts & counts);

    //  For the snapshots of a running machine, the last profile installed
    //  since the machine was paused, built once; null for none, and while the
    //  machine is paused, when its snapshots have the whole profile.
    std::shared_ptr<const BuiltProfile>  GetBuiltProfile (DebugSession & session, bool isPaused);

    //  Whether PROFILE ON is in force.
    bool  IsProfiling () const override { return m_profile.IsOn(); }

    //  Whether anything here counts, traces or types at every instruction of a
    //  run.
    bool  IsInstructionNeeded () const override { return m_profile.IsOn() || m_trace.isOn || m_stopwatch.IsArmed() || !m_keys.empty(); }

    //  The trace lines not yet written to the file; for a test.
    size_t  GetPendingTraceBytes () const { return m_trace.lines.size(); }

    //  How long the trace's lines get before they are written, and how many
    //  times they have been; for a test.
    void      SetTraceFlushBytes (size_t bytes) { m_trace.flushBytes = bytes; }
    uint64_t  GetTraceFlushCount () const       { return m_trace.flushes; }

    bool  TryExecute       (DebugSession & session, const DebugCommand & command, Reply & reply) override;
    void  OnInstruction    (DebugSession & session, Word pc) override;
    void  OnInterrupt      (DebugSession & session, Word pc) override;
    void  OnFreeRunSlice   (DebugSession & session) override;
    void  OnRunStopped     (DebugSession & session, const StopEvent & stop) override;
    void  OnMachineChanged (DebugSession & session) override;

private:
    static constexpr Byte    kNop                 = 0xEA;
    static constexpr size_t  kMaxInstructionBytes = 3;
    static constexpr Word    kStackPage           = 0x0100;
    static constexpr const char  * kDefaultTrace   = "Trace.txt";
    static constexpr const char  * kDefaultProfile = "Profile.txt";
    static constexpr size_t    kHotAddresses    = 20;
    static constexpr uint64_t  kMaxBilledCycles = 0xFF;
    static constexpr size_t    kTraceFlushBytes = 1024 * 1024;

    struct TraceState
    {
        bool          isOn       = false;
        bool          withVideo  = false;
        bool          hasFailed  = false;
        bool          isStarted  = false;   // the file was written this trace, so a flush appends
        std::wstring  path;
        std::string   name;
        std::string   lines;
        size_t        flushBytes = kTraceFlushBytes;   // the lines are written once they are this long
        uint64_t      flushes    = 0;
    };

    // The instruction the hook last let through. Its cost is known only once
    // it has run, at the next instruction or at the stop.
    struct PendingInstruction
    {
        Word          pc          = 0;
        DebugAddress  at;                     // the PC in its bank
        Byte          opcode      = 0;
        uint64_t      startCycles = 0;
    };

    static void  SetProgramCounter       (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  CallSubroutine          (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  WriteNop                (DebugSession & session, Reply & reply);
    void         QueueKeys               (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  BreakOnVideoLine        (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  BreakOnBeam             (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  RunFrame                (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  ShowVideoInfo           (DebugSession & session, Reply & reply);
    static void  ShowBranchRecord        (DebugSession & session, Reply & reply);
    void         ToggleTrace             (DebugSession & session, const DebugCommand & command, Reply & reply);
    void         Profile                 (DebugSession & session, const DebugCommand & command, Reply & reply);
    void         BuildProfileFromHistory (DebugSession & session, const std::string & arguments, Reply & reply);
    void         Stopwatch               (DebugSession & session, const DebugCommand & command, Reply & reply);
    void         ShowStopwatch           (Reply & reply) const;
    void         ShowCycles              (DebugSession & session, const DebugCommand & command, Reply & reply);
    void         ResetCycles             (DebugSession & session, Reply & reply);
    static void  RunReverse              (DebugSession & session, const DebugCommand & command, Reply & reply);

    //  The reverse command a reverse verb stands for.
    static ReverseCommand  GetReverseCommand     (DebugVerb verb);
    static bool            TryMakePascalBackStep (DebugSession & session, DebugVerb verb);

    //  SEEK's text: -5s or -250ms back from live, CYCLE n, or POS n, each
    //  number in decimal.
    static bool            TryParseSeek      (const std::string & text, ReverseCommand & command, uint64_t & argument, std::string & error);
    static bool            TryParseCount     (const std::string & text, uint64_t & outValue);

    void                RecordProfile     (DebugSession & session, Word pc);
    void                BillProfile       (DebugSession & session);
    static void         BuildRoutines     (const RoutineProfile & counts, ProfileData & data);
    void                ResetProcedures   ();
    void                BuildAddresses    (ProfileData & data) const;
    static void         BuildTopAddresses (const RoutineProfile & counts, ProfileData & data);
    void                SaveProfile       (DebugSession & session, const std::string & name, Reply & reply) const;
    void                RecordTrace       (DebugSession & session, Word pc);
    HRESULT             FlushTrace        (DebugSession & session);
    static HRESULT      ProbeWritable     (IFileSystem & files, const std::wstring & path);
    void                FeedKeys          (DebugSession & session);
    static Byte         Peek              (IDebugTarget & target, Word address);
    static std::string  TrimSpaces        (const std::string & text);

    //  The list for PROFILE LIST's word: none, ADDR, ROUTINES or TREE.
    static bool  TryGetProfileList (const std::string & word, ProfileList & list);

    TraceState                              m_trace;
    ProfileTable                            m_profile;
    RoutineProfile                          m_routines;
    RoutineProfile                          m_procedures;   // the same cycles by Pascal procedure
    std::unique_ptr<PascalProfileObserver>  m_observer;   // while profiling is on
    HistoryProfiler                         m_historyProfiler;
    CycleStopwatch                          m_stopwatch;
    std::optional<PendingInstruction>       m_profilePending;
    std::optional<CycleRange>               m_historyRange;   // the installed profile's, from history
    bool                                    m_isFromHistoryStart = false;   // and whether its period begins where history does
    uint64_t                                m_historyBuilds      = 0;   // the builds from history installed
    uint64_t                                m_builtProfileCount  = 0;   // m_historyBuilds when m_builtProfile was built, or at the last pause
    std::shared_ptr<const BuiltProfile>     m_builtProfile;
    std::deque<Byte>                        m_keys;
    uint64_t                                m_lastRunCycles      = 0;
};
