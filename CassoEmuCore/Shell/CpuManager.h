#pragma once

#include "Pch.h"

#include "Ui/UiCommandTypes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommand
//
//  Single unit of work queued from the UI thread for the CPU thread to
//  execute. Carries the menu/command id plus an opaque payload string
//  (typically a file path) the dispatcher unpacks per id.
//
//  A debugger request has a call in place of a payload: the function the
//  CPU thread runs on the debugger, with its arguments bound as values, so
//  no text is built on one thread and parsed on the other.
//
////////////////////////////////////////////////////////////////////////////////

class IDebugCommandTarget;

using DebugCall = std::function<void (IDebugCommandTarget &)>;

struct EmulatorCommand
{
    WORD                                   id             = 0;
    std::string                            payload;
    std::chrono::steady_clock::time_point  postedAt       = {};    // when the UI asked, for a pause's landing point
    DebugCall                              call;
    bool                                   isUnattended   = false;    // for a debug channel client, so no dialog opens
};





////////////////////////////////////////////////////////////////////////////////
//
//  CpuManager
//
//  Owner of the dedicated CPU-execution thread, the run/pause/step
//  transition state, and the UI -> CPU command queue. Also hosts the
//  paste-buffer storage that ClipboardManager reads/writes (it shares
//  the command-queue mutex because both surfaces are populated by the
//  UI thread and drained by the CPU thread).
//
//  The thread body delegates the per-frame work and per-command
//  dispatch back to EmulatorShell through std::function callbacks so
//  no shell internals leak across the manager boundary.
//
////////////////////////////////////////////////////////////////////////////////

class CpuManager
{
public:
    using ThreadEnterFn  = std::function<void()>;
    using ThreadExitFn   = std::function<void()>;
    using CommandFn      = std::function<void(const EmulatorCommand &)>;
    using FrameFn        = std::function<void()>;
    using ServiceFn      = std::function<void()>;
    using TimePoint      = std::chrono::steady_clock::time_point;
    using Now            = std::function<TimePoint ()>;
    using GateFn         = std::function<bool (WORD, const std::string &)>;
    using DeployHoldFn   = std::function<void()>;


    CpuManager  ();
    ~CpuManager ();


    HRESULT Start (ThreadEnterFn  onThreadEnter,
                   CommandFn      onCommand,
                   FrameFn        onFrame,
                   ThreadExitFn   onThreadExit);
    void    Stop  ();

    //  Called first in Stop, on its caller's thread, to end work the CPU
    //  thread is in the middle of and would otherwise finish before it
    //  exits: a search through history.
    void    SetStoppingHook (std::function<void()> hook) { m_stoppingHook = std::move (hook); }

    //  False when the gate dropped the command.
    bool    PostCommand    (WORD id, const std::string & payload = {}, bool isUnattended = false);
    bool    PostCommand    (WORD id, DebugCall call, bool isUnattended = false);

    //  For a command that discards the history with no question: a machine
    //  switch, a power cycle or a state load. The gate isn't called.
    void    PostUngatedCommand (WORD id, const std::string & payload = {});

    //  Called for every command posted with PostCommand before it is queued, on
    //  the posting thread; false drops it. Set before Start.
    void    SetCommandGate (GateFn gate) { m_gate = std::move (gate); }

    //  Whether a command that is in the queue as the thread stops runs before
    //  the thread ends. With no function, every one of them is dropped. Set
    //  before Start.
    using StopFilterFn = std::function<bool (WORD)>;

    void    SetStopFilter  (StopFilterFn filter) { m_stopFilter = std::move (filter); }

    //  Whether a posted command is still waiting for the CPU thread.
    bool    HasPendingCommands ();

    //  Work the CPU thread does whether or not the machine is paused, on every
    //  pass through its loop: the debug channel, which has to answer a client
    //  that asks about a paused machine. Set before Start. While one is set, a
    //  paused machine wakes every kServiceIntervalMs to run it.
    static constexpr DWORD  kServiceIntervalMs = 20;

    void    SetServiceFunction (ServiceFn service) { m_onService = std::move (service); }

    bool    IsRunning      () const noexcept;
    bool    IsPaused       () const noexcept;
    void    SetPaused      (bool paused) noexcept;
    void    TogglePaused   () noexcept;

    //  Whether the CPU thread has acted on a pause: the machine stopped on an
    //  instruction boundary, the thread left its frame, and it runs no frame
    //  and no pacing wait until it is resumed. IsPaused gives what was asked
    //  for; this gives where the CPU thread is. True while no CPU thread runs.
    //
    //  A parked thread is not idle. It still drains posted commands, which
    //  can run instructions and change the machine (a debugger step or run,
    //  a memory or register edit, a reverse command), and it still calls the
    //  service function every kServiceIntervalMs when one is set (the
    //  debugger's snapshot and call history service). The machine and its
    //  disks stay owned by the CPU thread throughout.
    bool    IsParked           () const noexcept;

    //  Waits up to timeout for the CPU thread to park after a pause; true once
    //  it has, false when the wait ran out first.
    bool    TryWaitUntilParked (std::chrono::milliseconds timeout);

    //  The flag a pause raises, for the machine to test between instructions
    //  (MachineHost::SetStopFlag).
    const std::atomic<bool>  & GetPauseFlag() const noexcept { return m_paused; }

    SpeedMode  GetSpeedMode       () const noexcept;
    SpeedMode  GetUserSpeedMode   () const noexcept;
    bool       IsUserMaximumSpeed () const noexcept { return GetUserSpeedMode() == SpeedMode::Maximum; }
    void       SetSpeedMode       (SpeedMode mode, SpeedChooser chooser) noexcept;

    //  The speed the emulator actually runs at: Maximum while a fast tape or
    //  floppy load has a turbo reason set, the user's choice otherwise. The
    //  user's choice is never overwritten, so it applies again when the load
    //  ends.
    SpeedMode    GetEffectiveSpeedMode () const noexcept;
    void         SetTurboReason        (TurboReason reason) noexcept { m_turboReason.store (reason, std::memory_order_release); }
    TurboReason  GetTurboReason        () const noexcept             { return m_turboReason.load (std::memory_order_acquire); }

    //  The turbo reason for the status bar. It remains set through the pauses
    //  between a load's reads.
    void         SetShownTurboReason   (TurboReason reason) noexcept { m_shownTurboReason.store (reason, std::memory_order_release); }
    TurboReason  GetShownTurboReason   () const noexcept             { return m_shownTurboReason.load (std::memory_order_acquire); }

    //  Why the //c Plus's accelerator is running at the machine's clock, for the
    //  status bar.
    void            SetSlowdownReason (SlowdownReason reason) noexcept { m_slowdownReason.store (reason, std::memory_order_release); }
    SlowdownReason  GetSlowdownReason () const noexcept                { return m_slowdownReason.load (std::memory_order_acquire); }

    //  Frames paced at the video rate whatever the speed, as a rewind draws
    //  them.
    void       SetPaceForced         (bool isOn) noexcept { m_isPaceForced.store (isOn, std::memory_order_release); }
    bool       IsPaceForced          () const noexcept   { return m_isPaceForced.load (std::memory_order_acquire); }

    // Shared storage exposed for ClipboardManager wiring. The paste
    // buffer is guarded by the same mutex as the command queue so
    // both UI-thread enqueue paths can take a single lock.
    std::mutex   & GetCommandMutex () noexcept { return m_cmdMutex; }
    std::string  & GetPasteBuffer  () noexcept { return m_pasteBuffer; }

    //  The host frame tick, for a pause that lands as far into the frame as
    //  the request came into the tick. The clock is replaceable so a test can
    //  fix the fraction; set it before Start.
    void    SetClock               (Now now) { m_now = std::move (now); }
    void    MarkTickStart          ();
    double  GetRequestTickFraction () const;

    static double  ComputeTickFraction (TimePoint tickStart, TimePoint requestedAt);

    //  The update installer's hold, which is stronger than a park: a held
    //  CPU thread runs no frame, no command and no service pass, and has
    //  released the disk store through the hold hook. The hold takes
    //  effect between passes, after WaitWhilePaused and before the command
    //  drain, so a command posted before it stays queued. HoldForDeploy
    //  returns ERROR_TIMEOUT, and withdraws the request, when the hold does
    //  not take effect within timeoutMs. The window thread calls Claim on the
    //  store's token after HoldForDeploy returns and Release before
    //  ReleaseDeployHold, and the CPU thread gets the token back in the release
    //  hook.
    //
    //  The window can be closed while a dialog of the save is open, so Stop can
    //  run inside the save, with the token on the window thread. onStop runs
    //  first in Stop, on its caller's thread, and calls Release. The caller gets
    //  the token back after Stop, as at any exit, and the save goes on with it.
    HRESULT  HoldForDeploy         (DWORD timeoutMs, DeployHoldFn onStop = nullptr);
    void     ReleaseDeployHold     ();
    bool     IsHeldForDeploy       () const noexcept;
    bool     IsDeployHoldRequested () const noexcept;

    //  Run on the CPU thread: onHold before it is marked held, onRelease once
    //  the hold ends. Set before Start.
    void     SetDeployHoldHooks    (DeployHoldFn onHold, DeployHoldFn onRelease) { m_onDeployHold = std::move (onHold); m_onDeployRelease = std::move (onRelease); }

private:
    bool            Enqueue           (EmulatorCommand command);
    void            AddToQueue        (EmulatorCommand command);

    void            ThreadProc        ();
    HRESULT         SetUpThread       (bool & outComInitialized, HANDLE & outTimer, LARGE_INTEGER & outQpcFreq);
    void            TearDownThread    (HANDLE hTimer, bool isComInitialized);
    static HRESULT  ArmFrameTimer     (HANDLE hTimer, const LARGE_INTEGER & qpcFreq, LONGLONG & inOutDeadline);
    void            WaitWhilePaused   ();
    bool            ServeDeployHold   ();
    void            RunStoppingHooks  ();
    void            DrainCommandQueue ();
    void            DropAtStop        ();
    bool            TryPark           ();
    void            ParkForExit       ();


    std::thread                   m_thread;

    std::function<void()>        m_onStopping       = [this] { RunStoppingHooks(); };
    std::function<void()>        m_stoppingHook;
    std::atomic<bool>            m_running          { true };
    std::atomic<bool>            m_paused           { false };
    std::atomic<bool>            m_isParked         { true };   // written under m_pauseMutex
    std::atomic<SpeedMode>       m_speedMode        { SpeedMode::Authentic };
    std::atomic<SpeedMode>       m_userSpeed        { SpeedMode::Authentic };   // the last speed the user chose
    std::atomic<TurboReason>     m_turboReason      { TurboReason::None };
    std::atomic<TurboReason>     m_shownTurboReason { TurboReason::None };
    std::atomic<SlowdownReason>  m_slowdownReason   { SlowdownReason::None };
    std::atomic<bool>            m_isPaceForced     { false };

    std::mutex               m_pauseMutex;
    std::condition_variable  m_pauseCV;
    std::condition_variable  m_parkedCV;
    std::condition_variable  m_deployHeldCV;
    std::atomic<bool>        m_isDeployHoldRequested { false };   // written under m_pauseMutex
    std::atomic<bool>        m_isHeldForDeploy       { false };   // written under m_pauseMutex

    std::mutex                    m_cmdMutex;
    std::vector<EmulatorCommand>  m_commandQueue;
    std::string                   m_pasteBuffer;

    //  CPU thread only, except m_now, which PostCommand also reads.
    Now                           m_now          = [] { return std::chrono::steady_clock::now(); };
    GateFn                        m_gate;
    StopFilterFn                  m_stopFilter;
    TimePoint                     m_tickStart    = {};
    std::optional<TimePoint>      m_dispatchedAt;

    ThreadEnterFn   m_onThreadEnter;
    CommandFn       m_onCommand;
    FrameFn         m_onFrame;
    ServiceFn       m_onService;
    bool            m_isServiceDue = false;   // CPU thread: a frame stopped, so the next wait is skipped
    ThreadExitFn    m_onThreadExit;
    DeployHoldFn    m_onDeployHold;
    DeployHoldFn    m_onDeployRelease;
    DeployHoldFn    m_onDeployStop;           // window thread: set while the CPU thread is stopped for an install
};
