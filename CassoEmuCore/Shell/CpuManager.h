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
////////////////////////////////////////////////////////////////////////////////

struct EmulatorCommand
{
    WORD         id = 0;
    std::string  payload;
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
    using ThreadEnterFn = std::function<void()>;
    using ThreadExitFn  = std::function<void()>;
    using CommandFn     = std::function<void(const EmulatorCommand &)>;
    using FrameFn       = std::function<void()>;


    CpuManager  ();
    ~CpuManager ();


    HRESULT Start (ThreadEnterFn  onThreadEnter,
                   CommandFn      onCommand,
                   FrameFn        onFrame,
                   ThreadExitFn   onThreadExit);
    void    Stop  ();

    void    PostCommand    (WORD id, const std::string & payload = {});

    bool    IsRunning      () const noexcept;
    bool    IsPaused       () const noexcept;
    void    SetPaused      (bool paused) noexcept;
    void    TogglePaused   () noexcept;

    SpeedMode  GetSpeedMode  () const noexcept;
    void       SetSpeedMode  (SpeedMode mode) noexcept;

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

    // Shared storage exposed for ClipboardManager wiring. The paste
    // buffer is guarded by the same mutex as the command queue so
    // both UI-thread enqueue paths can take a single lock.
    std::mutex   & GetCommandMutex () noexcept { return m_cmdMutex; }
    std::string  & GetPasteBuffer  () noexcept { return m_pasteBuffer; }

private:
    void  ThreadProc         ();
    void  DrainCommandQueue  ();
    bool  HasPendingCommands ();


    std::thread                   m_thread;

    std::atomic<bool>             m_running    { true };
    std::atomic<bool>             m_paused     { false };
    std::atomic<SpeedMode>        m_speedMode  { SpeedMode::Authentic };

    std::atomic<TurboReason>     m_turboReason      { TurboReason::None };
    std::atomic<TurboReason>     m_shownTurboReason { TurboReason::None };
    std::atomic<SlowdownReason>  m_slowdownReason   { SlowdownReason::None };

    std::mutex                    m_pauseMutex;
    std::condition_variable       m_pauseCV;

    std::mutex                    m_cmdMutex;
    std::vector<EmulatorCommand>  m_commandQueue;
    std::string                   m_pasteBuffer;

    ThreadEnterFn  m_onThreadEnter;
    CommandFn      m_onCommand;
    FrameFn        m_onFrame;
    ThreadExitFn   m_onThreadExit;
};
