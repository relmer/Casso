#pragma once

#include "Pch.h"

#include "Debugger/Events/DebugEventHistory.h"
#include "Debugger/Events/ProfileEventProbe.h"
#include "Shell/ScratchEventReplayer.h"

class MachineHost;
class ReverseController;





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileHistory
//
//  A profile built from history: the stretches from the keyframe at or
//  before a period's first cycle to the machine's position are replayed on
//  scratch machines with ProfileEventProbe, in the background, so neither
//  the machine nor the window waits on it.
//
//  The period is cut into blocks at keyframes, on a grid of kBlockPositions
//  instructions, so the same stretch of history is the same block whatever
//  the period. The blocks replay on several scratch machines at once, and
//  their counts are added up in order. A block that ends at a keyframe is
//  cached by the positions and checksums of its keyframes, so a later build
//  over it, of the same period, a longer one or a part of it, replays only
//  the blocks it has not counted, and no further than the keyframes on
//  either side of the period. Within a block, a routine's calls and returns are seen
//  in order; a call open at a block's start is counted at top level until
//  it returns. A newer build replaces one under way.
//
//  Used on the thread that runs the machine.
//
////////////////////////////////////////////////////////////////////////////////

class ProfileHistory
{
public:
    using IsStoppedFn = std::function<bool()>;

    //  Instructions to a block, a few seconds of the machine, so a zoom into
    //  a period already counted replays at most that much at each end.
    static constexpr uint64_t  kBlockPositions = 2'000'000;
    static constexpr size_t    kMaxWorkers     = 8;
    static constexpr size_t    kMaxCachedBytes = 128 * 1024 * 1024;                // of blocks' counts cached for later builds; past it the oldest blocks go
    static constexpr auto      kMergeTime      = std::chrono::milliseconds (4);   // the most a Pump spends adding blocks up

    ProfileHistory (MachineHost & machine, DebugEventHistory & history);
    ~ProfileHistory();

    ProfileHistory             (const ProfileHistory &) = delete;
    ProfileHistory & operator= (const ProfileHistory &) = delete;

    //  History begins again; null while recording is off.
    void  Start (ReverseController * controller);
    void  Stop  ();

    //  Whether the machine is stopped, so the stretch since the newest
    //  keyframe has an end; unset in a test.
    void  SetIsStopped (IsStoppedFn isStopped) { m_isStopped = std::move (isStopped); }

    //  The calls open at a keyframe's position, from the call record copies,
    //  outermost first; false where there is no copy. A block replayed from
    //  that keyframe starts inside them.
    using CallsAtFn = std::function<bool (uint64_t position, std::vector<CallStackFrame> & outFrames)>;

    void  SetCallsAt   (CallsAtFn callsAt) { m_callsAt = std::move (callsAt); }
    void  SetWorkQueue (IWorkQueue * queue);
    void  WaitForWork  ();

    //  The profile from fromCycle, or from history's start when it is
    //  earlier, to toCycle or, with none, the machine's position. An error
    //  when there is no history to replay.
    HRESULT  Build (uint64_t fromCycle, std::string & error, std::optional<uint64_t> toCycle = {});

    //  The finished profile, once the last block is in and added up. A call
    //  adds up blocks for kMergeTime at most, so a long period doesn't pause
    //  the machine.
    bool  Pump (ProfileCountsPtr & outCounts);

    //  The share replayed so far, 0 to 1, while a build is under way.
    std::optional<double>  GetProgress () const;

    //  The stretches a build from fromCycle replays, oldest first, joined
    //  where the state follows from one to the next; for a test.
    void  GetBounds (uint64_t fromCycle, std::vector<DebugEventBounds> & outBounds) const;

    //  Those stretches cut into blocks, oldest first, the ones that start
    //  at or past toCycle left out, and the last cut at the first keyframe at
    //  or past it. A block that runs past toCycle is not cached, since its
    //  counts stop there.
    struct Block
    {
        DebugEventBounds  bounds;
        uint64_t          startChecksum = 0;
        uint64_t          endChecksum   = 0;
        bool              isCacheable   = false;   // ends at a keyframe and lies wholly in the period
    };

    void  GetBlocks (uint64_t fromCycle, std::vector<Block> & outBlocks, std::optional<uint64_t> toCycle = {}) const;

    //  How many blocks the last build used from the cache; for a test.
    size_t  GetReusedCount () const { return m_reused; }

    //  The grid's step in place of kBlockPositions; for a test.
    void    SetBlockPositions (uint64_t positions) { m_blockPositions = std::max<uint64_t> (positions, 1); ClearCache(); }

    //  The length of a frame in place of the period's; for a test.
    void    SetFrameCycles (uint64_t cycles) { m_testFrameCycles = cycles; }

    //  The cache's limit in place of kMaxCachedBytes, and its size; for a test.
    void    SetMaxCachedBytes (size_t bytes) { m_maxCachedBytes = bytes; TrimCache(); }
    size_t  GetCachedBytes    () const       { return m_cachedBytes; }

private:
    struct Worker
    {
        ProfileEventProbe                                         * probe      = nullptr;
        std::unique_ptr<ScratchEventReplayer<ProfileBlockPtr>>      runner;
        uint64_t                                                    generation = 0;
        std::set<size_t>                                            blocks;          // the job's blocks not yet in
    };

    using BlockKey = std::tuple<uint64_t, uint64_t, uint64_t, uint64_t, uint64_t>;

    bool                                             IsStopped      () const;
    bool                                             MergeBlocks    ();
    void                                             AddToCache     (const Block & block, const ProfileBlockPtr & counts);
    void                                             TrimCache      ();
    void                                             DropCached     (std::map<BlockKey, ProfileBlockPtr>::iterator at);
    void                                             ClearCache     () { m_cached.clear(); m_cachedBytes = 0; }
    void                                             CancelAll      ();
    HRESULT                                          SubmitBlocks   (const std::vector<size_t> & pending, uint64_t fromCycle, uint64_t toCycle);
    BlockKey                                         GetKey         (const Block & block) const;
    uint64_t                                         GetFrameCycles () const;
    std::map<uint64_t, std::vector<CallStackFrame>>  GetStartCalls  (const DebugEventJob & job) const;

    MachineHost                           & m_machine;
    DebugEventHistory                     & m_history;
    ReverseController                     * m_controller     = nullptr;
    std::vector<Worker>                     m_workers;
    std::map<BlockKey, ProfileBlockPtr>     m_cached;             // oldest first
    size_t                                  m_cachedBytes    = 0;
    size_t                                  m_maxCachedBytes = kMaxCachedBytes;
    std::vector<Block>                      m_blocks;
    std::vector<ProfileBlockPtr>            m_blockCounts;
    std::map<uint64_t, size_t>              m_blockAt;   // a block's index by its start
    std::vector<bool>                       m_isIn;               // the blocks whose replay is done or failed
    std::shared_ptr<ProfileCounts>          m_sum;                // the first m_merged blocks added up
    size_t                                  m_merged         = 0;
    size_t                                  m_remaining      = 0;
    size_t                                  m_reused         = 0;
    bool                                    m_isBuilding     = false;
    uint64_t                                m_totalSpan      = 0;
    uint64_t                                m_doneSpan       = 0;
    CycleRange                              m_range;                     // the cycles of the build under way
    bool                                    m_isFromStart    = false;     // the build's period begins at the oldest keyframe
    uint64_t                                m_blockPositions = kBlockPositions;
    std::optional<uint64_t>                 m_testFrameCycles;
    IsStoppedFn                             m_isStopped;
    CallsAtFn                               m_callsAt;
};
