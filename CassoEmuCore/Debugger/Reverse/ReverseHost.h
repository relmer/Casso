#pragma once

#include "Pch.h"

#include "Debugger/Reverse/ReverseCommand.h"
#include "Debugger/Reverse/ReverseController.h"

class IReverseStopTest;
class MachineHost;
struct TraceRecord;
struct HistoryStatus;





////////////////////////////////////////////////////////////////////////////////
//
//  ReverseHost
//
//  Reverse execution as the running emulator holds it: one controller over
//  the machine, recording from when a machine is built until it is torn
//  down, at every speed, and moved through history by commands. Everything
//  here runs on the CPU thread.
//
//  While the machine is behind live, the host input gate is held, so input
//  from the UI and controller threads cannot reach a recorded position or a
//  replay in progress; it is released, and the live callback called, once
//  the machine is live again, by a command, a debugger edit or running on.
//
////////////////////////////////////////////////////////////////////////////////

class ReverseHost
{
public:
    explicit ReverseHost (MachineHost & machine);

    ReverseHost             (const ReverseHost &) = delete;
    ReverseHost & operator= (const ReverseHost &) = delete;

    HRESULT  StartRecording          (const ReverseSettings & settings);
    HRESULT  StartRecordingFromSaved (const ReverseSettings & settings, const SavedKeyframes & saved);
    void     StopRecording           ();
    HRESULT  OnFrame                 ();
    void     SyncInputGate           ();
    HRESULT  Execute                 (ReverseCommand command, uint64_t argument, IReverseStopTest * stopTest, ReverseResult & result);
    HRESULT  Fork                    ();

    //  ReverseSeeker::MoveToLive, for a save of the disks and not for a
    //  command of the user's.
    HRESULT  MoveToLive     ();

    void     SetLiveCallback (std::function<void()> onLive) { m_onLive = std::move (onLive); }

    bool     IsRecording    () const { return m_controller.GetSpan().IsRecording(); }
    bool     IsBehindLive   () const { return m_controller.GetSpan().IsInHistory(); }

    //  How far behind live the machine stands; the outcome is left empty.
    HistoryStatus  GetStatus () const;

    void           GetRecentTrace (size_t count, std::vector<TraceRecord> & outEntries) const;

    ReverseController        & GetController()       { return m_controller; }
    const ReverseController  & GetController() const { return m_controller; }

    static ReverseSettings  MakeSettings (int budgetMb, int intervalFrames);

    //  How full the store's budget is and where its history begins.
    static void             FillBudget   (const KeyframeStore & store, HistoryStatus & status);

    //  The cycle a number of milliseconds of emulated time before liveEnd, or
    //  the first cycle when the time is longer than the machine has run.
    static uint64_t         GetCycleBack (uint64_t liveEnd, uint64_t milliseconds);

private:
    HRESULT  Move        (ReverseCommand command, uint64_t argument, IReverseStopTest * stopTest, ReverseResult & result);
    HRESULT  SkipForward (ReverseResult & result);

    MachineHost            & m_machine;
    ReverseController        m_controller;
    std::function<void()>    m_onLive;
};
