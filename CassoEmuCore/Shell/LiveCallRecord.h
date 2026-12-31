#pragma once

#include "Pch.h"

#include "Core/IWatchSink.h"
#include "Cpu.h"
#include "Debugger/CallRecordCopies.h"
#include "Debugger/CallStack.h"
#include "Debugger/DebugMemoryView.h"
#include "Debugger/Reverse/KeyframeStore.h"
#include "FetchBuffer.h"
#include "Shell/MachineZ80Calls.h"

class MachineHost;
class ReverseController;





////////////////////////////////////////////////////////////////////////////////
//
//  LiveCallRecord
//
//  The running machine's call record while history is on and no debugger
//  exists, with a copy of it at each keyframe. When the debugger opens, its
//  call record adopts this record and its copies, so the call stack starts
//  complete, and a rebuild of it starts at the nearest keyframe rather than
//  at the start of history.
//
//  The record is whole, the same as a rebuild from the start of history,
//  only from power-on or a power cycle on, and only until a keyframe is
//  loaded under the machine. Copies are made only while it is whole.
//
//  The CPU appends the calls, returns, jumps, pushes, pulls and stack pointer
//  loads to a FetchBuffer, and the buffer becomes call frames at each
//  keyframe, when it fills, and before anything whose record depends on what
//  is in memory right then: the fetch after an interrupt, and a store into the
//  stack page by an instruction other than a push.
//
//  Everything here runs on the thread that runs the machine.
//
////////////////////////////////////////////////////////////////////////////////

class LiveCallRecord : public IOpcodeWatcher,
                       public IWatchSink
{
public:
    static constexpr size_t  kCopyBudgetParts = 8;

    explicit LiveCallRecord (MachineHost & machine);
    ~LiveCallRecord() override;

    LiveCallRecord             (const LiveCallRecord &) = delete;
    LiveCallRecord & operator= (const LiveCallRecord &) = delete;

    //  Start begins a record at the machine's current PC, on the history
    //  given; the record is whole when the machine is at power-on. Stop
    //  detaches the record from the machine and history, and TryTake then
    //  returns it and its copies.
    void      Start    (ReverseController & history);
    void      Stop     ();
    bool      IsOn     () const { return m_history != nullptr; }
    bool      IsWhole  () const;

    void      OnReset  (bool isPowerCycle);

    //  After Stop: the record and its copies when the record is whole, and
    //  false otherwise. Either way both are cleared.
    bool      TryTake  (CallRecord & outRecord, CallRecordCopies & outCopies);

    //  Stops, and clears the record and its copies.
    void      Drop     ();

    const CallRecordCopies & GetCopies () const { return m_copies; }

    // IOpcodeWatcher
    void      OnWatchedFetch    (Word pc, Byte sp, Byte opcode) override;
    void      OnFetchBufferFull ()                              override { ProcessFetches(); }
    uint16_t  GetFetchSource    (Word pc)                       override { return m_view.GetSourceKey (pc); }

    // IWatchSink: the stack page's stores.
    void      OnWatchedAccess (Word address, Byte value, BusAccess access, std::optional<Byte> previous) override;

private:
    static constexpr Word  kStackPage = 0x01;
    static constexpr int   kPageShift = 8;

    void        Arm             ();
    void        Disarm          ();
    void        Settle          ();
    void        ProcessFetches  ();
    CallRecord  GetRecord       () const;
    void        OnKeyframeTaken (uint64_t position);
    void        OnKeyframeDrop  (KeyframeDrop drop);
    size_t      GetRestoreCount () const;
    Byte        PeekByte        (Word address) const;

    MachineHost              & m_machine;
    DebugMemoryView            m_view;
    CallStackRecorder          m_recorder;
    MachineZ80Calls            m_z80Calls;
    std::array<bool, 0x100>    m_opcodes      = {};
    FetchBuffer                m_fetches;
    ReverseController        * m_history      = nullptr;
    CallRecordCopies           m_copies;
    std::vector<Byte>          m_packed;
    bool                       m_isBuffered   = true;
    bool                       m_isWhole      = false;
    size_t                     m_restoresSeen = 0;      // the history replayer's keyframe loads when the record began
};
