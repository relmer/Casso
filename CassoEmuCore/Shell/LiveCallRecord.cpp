#include "Pch.h"

#include "Shell/LiveCallRecord.h"

#include "Debugger/Reverse/ReverseController.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LiveCallRecord::LiveCallRecord
//
////////////////////////////////////////////////////////////////////////////////

LiveCallRecord::LiveCallRecord (MachineHost & machine) :
    m_machine (machine),
    m_view    (machine)
{
    m_recorder.SetPeek  ([this] (Word address) { return PeekByte (address); });
    m_recorder.SetClock ([this] { return m_machine.GetCpu()->GetHistoryCycles(); });
    m_recorder.SetSourceLocator ([this] (Word address) { return m_view.GetSourceKey (address); });
    m_recorder.SetSpaceLocator  ([this] (Word address) { return m_view.ResolveCurrentView (address); });
    m_recorder.SetRegisterReader ([this] { return m_machine.GetCpu()->GetCpu6502()->GetRegisters(); });
    m_recorder.SetStackLocator ([this] { return m_view.ResolveCurrentView (CallStackFrame::kStackPage); });

    m_recorder.SetWriterLocator ([this]
    {
        const EmuCpu  * cpu = m_machine.GetCpu();



        return CallStackRecorder::FindStoreInProgress (cpu->GetCpu6502()->GetInstructionSet(), cpu->GetPC(),
                                                       [this] (Word address) { return PeekByte (address); });
    });

    CallStackRecorder::MarkOpcodes (m_opcodes.data());
}





////////////////////////////////////////////////////////////////////////////////
//
//  LiveCallRecord::~LiveCallRecord
//
////////////////////////////////////////////////////////////////////////////////

LiveCallRecord::~LiveCallRecord()
{
    Stop();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LiveCallRecord::Start
//
//  A record begun again: the copies of the one before go with it.
//
////////////////////////////////////////////////////////////////////////////////

void LiveCallRecord::Start (ReverseController & history)
{
    Word  pc = m_machine.GetCpu()->GetPC();



    Stop();

    m_copies.Clear();
    m_fetches.Clear();

    m_history      = &history;
    m_restoresSeen = GetRestoreCount();
    m_isWhole      = m_machine.GetCpu()->GetTotalCycles() == 0;

    m_recorder.Begin (pc, PeekByte (pc), m_isWhole);
    m_z80Calls.Begin (m_machine, m_isWhole ? CallBreakKind::PowerOn : CallBreakKind::TrackingBegan);

    m_history->GetCapturer().SetKeyframeListener (this, [this] (uint64_t position) { OnKeyframeTaken (position); });
    m_history->GetKeyframes().SetDropListener (this, [this] (KeyframeDrop drop) { OnKeyframeDrop (drop); });

    //  A record begun partway through a run is never taken, so the machine
    //  runs unwatched until a power cycle makes the record whole.
    if (m_isWhole)
    {
        Arm();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LiveCallRecord::Stop
//
////////////////////////////////////////////////////////////////////////////////

void LiveCallRecord::Stop()
{
    if (m_history == nullptr)
    {
        return;
    }

    Settle();
    Disarm();

    m_history->GetCapturer().SetKeyframeListener (this, nullptr);
    m_history->GetKeyframes().SetDropListener (this, nullptr);

    if (GetRestoreCount() != m_restoresSeen)
    {
        m_isWhole = false;
    }

    m_history = nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LiveCallRecord::IsWhole
//
//  A keyframe loaded under the machine since the record began fed the
//  record across the load.
//
////////////////////////////////////////////////////////////////////////////////

bool LiveCallRecord::IsWhole() const
{
    return m_isWhole && m_recorder.IsActive() && (m_history == nullptr || GetRestoreCount() == m_restoresSeen);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LiveCallRecord::OnReset
//
//  A power cycle makes the record whole: no call is open at power-on. After
//  a reset, the record is whole only if it was before.
//
////////////////////////////////////////////////////////////////////////////////

void LiveCallRecord::OnReset (bool isPowerCycle)
{
    Word  pc = 0;



    if (m_history == nullptr)
    {
        return;
    }

    //  The reset ends every call the fetches not processed yet made.
    m_fetches.Clear();

    pc = m_machine.GetCpu()->GetPC();

    m_recorder.OnReset (pc, PeekByte (pc), isPowerCycle);
    m_z80Calls.OnReset (m_machine, isPowerCycle);

    if (isPowerCycle)
    {
        m_isWhole      = true;
        m_restoresSeen = GetRestoreCount();

        Arm();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LiveCallRecord::TryTake
//
////////////////////////////////////////////////////////////////////////////////

bool LiveCallRecord::TryTake (
    CallRecord        & outRecord,
    CallRecordCopies  & outCopies)
{
    bool  isTaken = m_history == nullptr && IsWhole();



    if (isTaken)
    {
        outRecord = GetRecord();
        outCopies = std::move (m_copies);
    }

    Drop();

    return isTaken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LiveCallRecord::Drop
//
////////////////////////////////////////////////////////////////////////////////

void LiveCallRecord::Drop()
{
    Stop();

    m_recorder.End();
    m_z80Calls.End();
    m_copies.Clear();
    m_isWhole = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LiveCallRecord::OnWatchedFetch
//
//  A fetch the CPU doesn't buffer: the one after an interrupt or BRK, whose
//  pushes the recorder reads from the stack page now. On an Apple ///, every
//  watched fetch.
//
////////////////////////////////////////////////////////////////////////////////

void LiveCallRecord::OnWatchedFetch (
    Word  pc,
    Byte  sp,
    Byte  opcode)
{
    WatchedFetch  fetch;



    if (!m_isBuffered)
    {
        m_recorder.OnInstruction (pc, sp, opcode);
        return;
    }

    ProcessFetches();

    fetch.cycle  = m_fetches.GetCycle();
    fetch.pc     = pc;
    fetch.sp     = sp;
    fetch.opcode = opcode;
    fetch.source = GetFetchSource (pc);
    m_recorder.OnFetches ({ &fetch, 1 });
}





////////////////////////////////////////////////////////////////////////////////
//
//  LiveCallRecord::ProcessFetches
//
////////////////////////////////////////////////////////////////////////////////

void LiveCallRecord::ProcessFetches()
{
    m_recorder.OnFetches (m_fetches.Get());
    m_fetches.Clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LiveCallRecord::OnWatchedAccess
//
//  Only the stack page is watched, and only its stores go to the record. The
//  calls up to this instruction are made into frames first, so the frame whose
//  return address the store changes is there. A store of the byte already
//  there changes nothing.
//
////////////////////////////////////////////////////////////////////////////////

void LiveCallRecord::OnWatchedAccess (
    Word                  address,
    Byte                  value,
    BusAccess             access,
    std::optional<Byte>   previous)
{
    bool  isStore = access == BusAccess::Write && (address >> kPageShift) == kStackPage;



    if (isStore && previous != value)
    {
        ProcessFetches();
        m_recorder.OnStackWrite (address, value, previous);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LiveCallRecord::Arm
//
//  The CPU buffers the record's opcodes, and the bus reports the stack page's
//  stores. No debugger exists, so both are free.
//
//  An Apple ///'s stack page can move between instructions, and a buffered
//  fetch has only a stack pointer. Its fetches aren't buffered, so each one
//  is recorded with the page in use at the time.
//
////////////////////////////////////////////////////////////////////////////////

void LiveCallRecord::Arm()
{
    m_isBuffered = m_machine.GetApple3() == nullptr;

    m_machine.GetRunner().SetOpcodeWatch (m_opcodes.data(), this, m_isBuffered ? &m_fetches : nullptr);
    m_machine.GetMemoryBus().SetWatchSink (this);
    m_machine.GetMemoryBus().SetStoreWatchedPage (kStackPage, true);
    m_z80Calls.Attach (m_machine);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LiveCallRecord::Disarm
//
//  A debugger built since Arm has the opcode watch or the watch sink now,
//  and they are not cleared.
//
////////////////////////////////////////////////////////////////////////////////

void LiveCallRecord::Disarm()
{
    MemoryBus  & bus = m_machine.GetMemoryBus();



    if (m_machine.GetRunner().GetOpcodeWatcher() == this)
    {
        m_machine.GetRunner().SetOpcodeWatch (nullptr, nullptr);
    }

    if (bus.GetWatchSink() == this)
    {
        bus.SetWatchSink (nullptr);
    }

    //  The debugger watches the stack page's reads as well, so this mark is
    //  only ever this record's.
    bus.SetStoreWatchedPage (kStackPage, false);

    m_z80Calls.Detach();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LiveCallRecord::Settle
//
////////////////////////////////////////////////////////////////////////////////

void LiveCallRecord::Settle()
{
    Cpu6502Registers  registers = m_machine.GetCpu()->GetCpu6502()->GetRegisters();



    ProcessFetches();
    m_recorder.Settle (registers.pc, registers.sp);
    m_z80Calls.Settle (m_machine);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LiveCallRecord::GetRecord
//
////////////////////////////////////////////////////////////////////////////////

CallRecord LiveCallRecord::GetRecord() const
{
    CallRecord  record = m_recorder.GetRecord();



    record.z80 = m_z80Calls.GetRecord();
    return record;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LiveCallRecord::OnKeyframeTaken
//
//  Live, just after a keyframe is taken: while the record is whole, a copy
//  of it is stored there.
//
////////////////////////////////////////////////////////////////////////////////

void LiveCallRecord::OnKeyframeTaken (uint64_t position)
{
    if (!IsWhole())
    {
        return;
    }

    Settle();
    CallRecordCopies::Pack (GetRecord(), m_packed);

    m_copies.SetBudget (m_history->GetKeyframes().GetSettings().budgetBytes / kCopyBudgetParts);
    m_copies.Set (position, m_packed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LiveCallRecord::OnKeyframeDrop
//
//  A copy goes with its keyframe.
//
////////////////////////////////////////////////////////////////////////////////

void LiveCallRecord::OnKeyframeDrop (KeyframeDrop drop)
{
    const KeyframeStore  & keyframes = m_history->GetKeyframes();



    switch (drop)
    {
    case KeyframeDrop::Oldest:
        m_copies.Drop (keyframes.GetArena().GetInfo (0).position);
        break;

    case KeyframeDrop::Newest:
        m_copies.Drop (keyframes.GetArena().GetInfo (keyframes.GetArena().GetCount() - 1).position);
        break;

    default:
        m_copies.Clear();
        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LiveCallRecord::GetRestoreCount
//
////////////////////////////////////////////////////////////////////////////////

size_t LiveCallRecord::GetRestoreCount() const
{
    return (m_history != nullptr) ? m_history->GetReplayer().GetRestoreCount() : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LiveCallRecord::PeekByte
//
//  The byte the CPU would read, or zero where reading it would disturb the
//  machine.
//
////////////////////////////////////////////////////////////////////////////////

Byte LiveCallRecord::PeekByte (Word address) const
{
    Byte  value  = 0;
    bool  isRead = m_view.TryPeek (address, value);



    IGNORE_RETURN_VALUE (isRead, false);

    return value;
}
