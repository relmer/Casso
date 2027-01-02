#include "Pch.h"

#include "Debugger/Reverse/Replayer.h"
#include "Debugger/Reverse/StateDiff.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/DebugHook.h"
#include "Debugger/DebugMemoryView.h"
#include "Debugger/DebugZ80.h"
#include "IZ80DebugInfo.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Debugger/Reverse/IReverseStopTest.h"
#include "Debugger/Reverse/KeyframeStore.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple2/Apple2e/PremiumSoftCard.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/IDisk2EventSink.h"
#include "Shell/CpuCommandDispatcher.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Replayer::Replayer
//
////////////////////////////////////////////////////////////////////////////////

Replayer::Replayer (
    MachineHost    & machine,
    KeyframeStore  & keyframes) :
    m_machine   (machine),
    m_keyframes (keyframes)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  RestoreKeyframe
//
//  Loads keyframe index. The store's keyframes in flight must have been
//  waited for before index was taken.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Replayer::RestoreKeyframe (size_t index)
{
    HRESULT       hr      = S_OK;
    bool          isValid = index < m_keyframes.GetArena().GetCount();
    KeyframeInfo  info;



    CBRAEx (isValid, E_INVALIDARG);

    info = m_keyframes.GetArena().GetInfo (index);

    m_restoreCount++;

    hr = m_keyframes.Restore (index, m_scratch);
    CHR (hr);

    hr = LoadState (m_scratch, info.position, info.journalIndex);
    CHR (hr);

    FindNextKeyframe (info.position);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartAtLive
//
////////////////////////////////////////////////////////////////////////////////

void Replayer::StartAtLive()
{
    ClearQuiet();

    m_journalCursor = m_machine.GetHostInput().GetJournal().GetEndIndex();

    FindNextKeyframe (m_machine.GetRunner().GetPosition());
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadFrom
//
//  Loads a state the store does not hold, as RestoreKeyframe loads one it
//  does; the next keyframe to check is the store's first after position.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Replayer::LoadFrom (
    const std::vector<Byte>  & state,
    uint64_t                   position,
    size_t                     journalIndex)
{
    HRESULT  hr = S_OK;



    hr = LoadState (state, position, journalIndex);
    CHR (hr);

    FindNextKeyframe (position);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunTo
//
//  Runs from where the machine stands to target, never past endPosition, the
//  end of recorded history. With a stop test, every instruction is asked
//  about and the latest position before endPosition that it fired at is
//  reported; the replay itself does not stop there. A divergence ends the
//  replay at once, with the machine at the keyframe that failed.
//
//  The disk store is told a replay is running, so no flush reaches a file
//  and no changed file is taken up; a boundary keyframe the replay reaches
//  is loaded rather than checked.
//
//  With steps, the registers and bytes of every instruction the replay runs
//  are appended to it, one per position; with levels, only what a search for
//  a call needs.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Replayer::RunTo (
    const ReplayTarget       & target,
    uint64_t                   endPosition,
    IReverseStopTest         * stopTest,
    ReplayReport             & report,
    std::vector<ReplayStep>  * steps,
    std::vector<ReplayStackLevel>  * levels)
{
    HRESULT             hr         = S_OK;
    DebugHook         * hook       = m_machine.GetRunner().GetDebugHook();
    IWatchSink        * watchSink  = m_machine.GetMemoryBus().GetWatchSink();
    PremiumSoftCard   * card       = m_machine.GetPremiumSoftCard();
    IWatchSink        * cardSink   = (card != nullptr) ? card->GetWatchSink() : nullptr;
    IWatchSink        * replaySink = (stopTest != nullptr) ? stopTest->GetWatchSink() : nullptr;
    Disk2Controller   * controller = nullptr;
    EmuCpu            * cpu        = m_machine.GetCpu();
    uint64_t            position   = 0;
    uint64_t            cycle      = 0;
    bool                isDone     = false;
    bool                isGateHeld = true;



    CBRA (cpu);

    report = ReplayReport();

    // A watchpoint the restore or an earlier run left pending belongs to no
    // instruction of this replay.
    if (stopTest != nullptr)
    {
        stopTest->TakePendingStop();
    }

    // The debugger's watchpoints would log and count what the replay
    // touches; only the stop test's checker sees it.
    SetWatchSinks (replaySink, (cardSink != nullptr) ? replaySink : nullptr);

    // The same for the disk: the debugger's disk breakpoints would count
    // what the replay reads.
    for (int bay : m_machine.GetStorage().GetDiskBays())
    {
        controller       = m_machine.GetStorage().FindDiskController (bay);
        m_diskSinks[bay] = controller->GetSignals().GetEventSink (ObserverSlot::Breakpoints);
        controller->SetEventSink (ObserverSlot::Breakpoints, (stopTest != nullptr) ? stopTest->GetDiskSink (bay) : nullptr);
    }

    m_machine.GetRunner().SetDebugHook (nullptr);
    m_machine.GetHostInput().SetJournalOn (false);
    m_machine.GetDiskStore().SetReplaying (true);
    SetReplaying (true);

    // Close the host input gate, so no host input lands in the replay, unless
    // a reverse command closed it already on the live machine. A scratch
    // machine's gate is open, and its serial attachment queued its bytes at
    // the build.
    isGateHeld = m_machine.GetHostInput().GetGate().IsHeld();

    if (!isGateHeld)
    {
        m_machine.GetHostInput().GetGate().Hold();
    }

    if (m_outputGate)
    {
        m_outputGate (true);
    }

    while (!isDone)
    {
        position = m_machine.GetRunner().GetPosition();
        cycle    = cpu->GetHistoryCycles();

        hr = ApplyInputs (position, false);
        CHR (hr);

        hr = LoadBoundaryIfDue();
        CHR (hr);

        hr = CheckKeyframe (report);
        CHR (hr);

        isDone = report.isDiverged || position >= target.position || cycle >= target.cycle || position >= endPosition;

        if (!isDone)
        {
            hr = Step (stopTest, endPosition, report, steps, levels);
            CHR (hr);
        }
    }

Error:
    if (!isGateHeld)
    {
        m_machine.GetHostInput().GetGate().Release();
    }

    SetReplaying (false);
    m_machine.GetDiskStore().SetReplaying (false);

    if (m_outputGate)
    {
        m_outputGate (false);
    }

    m_machine.GetRunner().SetDebugHook (hook);
    SetWatchSinks (watchSink, cardSink);

    for (const auto & [bay, sink] : m_diskSinks)
    {
        m_machine.GetStorage().FindDiskController (bay)->SetEventSink (ObserverSlot::Breakpoints, sink);
    }

    m_diskSinks.clear();

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Replayer::SetWatchSinks
//
//  The Z80 of a Premium SoftCard IIe accesses its memory without the bus, so
//  the card has a sink too.
//
////////////////////////////////////////////////////////////////////////////////

void Replayer::SetWatchSinks (IWatchSink * bus, IWatchSink * card)
{
    PremiumSoftCard  * premium = m_machine.GetPremiumSoftCard();



    m_machine.GetMemoryBus().SetWatchSink (bus);

    if (premium != nullptr)
    {
        premium->SetWatchSink (card);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetReplaying
//
////////////////////////////////////////////////////////////////////////////////

void Replayer::SetReplaying (bool isReplaying)
{
    m_isReplaying = isReplaying;
    ClearQuiet();

    if (m_onReplaying)
    {
        m_onReplaying (isReplaying);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrepareStepHere
//
//  Everything a replay does before an instruction, for one the machine is
//  about to run itself: the inputs recorded up to and at its position, a
//  boundary keyframe due there, and the check of a keyframe due there; the
//  records the instruction itself observed only when it is about to run,
//  not when the machine has just arrived there. The machine then runs the instruction as it ordinarily would, with the debug
//  hook and the debugger's watchpoints attached, so running forward from the
//  past replays the recorded future while breakpoints still stop it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Replayer::PrepareStepHere (
    ReplayReport  & report,
    bool            includeObserved)
{
    HRESULT   hr       = S_OK;
    uint64_t  position = m_machine.GetRunner().GetPosition();



    report = ReplayReport();

    hr = ApplyInputs (position, false);
    CHR (hr);

    hr = LoadBoundaryIfDue();
    CHR (hr);

    hr = CheckKeyframe (report);
    CHR (hr);

    BAIL_OUT_IF (report.isDiverged, S_OK);

    hr = ApplyInputs (m_machine.GetRunner().GetPosition(), includeObserved);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MarkQuiet
//
//  Dropping the oldest keyframes doesn't move the later ones, so the next
//  keyframe's position is good until the machine gets there.
//
////////////////////////////////////////////////////////////////////////////////

void Replayer::MarkQuiet (uint64_t end)
{
    const InputJournal   & journal   = m_machine.GetHostInput().GetJournal();
    const KeyframeArena  & keyframes = m_keyframes.GetArena();



    m_quietFrom  = m_machine.GetRunner().GetPosition();
    m_quietUntil = end;

    if (m_journalCursor < journal.GetEndIndex())
    {
        m_quietUntil = std::min (m_quietUntil, journal.GetRecord (m_journalCursor).position);
    }

    SyncNextKeyframe();

    if (m_nextKeyframe < keyframes.GetCount())
    {
        m_quietUntil = std::min (m_quietUntil, keyframes.GetInfo (m_nextKeyframe).position);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Step
//
//  One instruction of a replay: its registers and bytes when they are
//  collected, the stop test's breakpoint before it, the observed inputs it
//  reads, the instruction, and the stop test's watchpoint after it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Replayer::Step (
    IReverseStopTest         * stopTest,
    uint64_t                   endPosition,
    ReplayReport             & report,
    std::vector<ReplayStep>  * steps,
    std::vector<ReplayStackLevel>  * levels)
{
    HRESULT         hr        = S_OK;
    EmuCpu        * cpu       = m_machine.GetCpu();
    uint64_t        position  = m_machine.GetRunner().GetPosition();
    uint64_t        after     = 0;
    DebugZ80        z80       = DebugZ80::Find (m_machine);
    DebugProcessor  processor = z80.isNext ? DebugProcessor::Z80 : DebugProcessor::M6502;
    bool            isHit     = false;



    if (steps != nullptr)
    {
        steps->push_back (MakeStep (*cpu));
    }

    if (levels != nullptr)
    {
        levels->push_back (z80.isNext ? MakeZ80Level (*z80.cpu) : ReplayStackLevel { cpu->GetSP(), cpu->GetPC() });
    }

    if (stopTest != nullptr)
    {
        isHit = z80.isNext ? stopTest->ShouldStopBeforeZ80 (m_machine, z80.cpu->GetRegisters().pc) : stopTest->ShouldStopBefore (m_machine, cpu->GetPC());
    }

    if (isHit)
    {
        report.hasHit       = true;
        report.lastHit      = position;
        report.hitProcessor = processor;
    }

    hr = ApplyInputs (position, true);
    CHR (hr);

    m_machine.GetRunner().StepOne();
    m_replayedCount++;

    after = m_machine.GetRunner().GetPosition();

    if (stopTest != nullptr && stopTest->TakePendingStop() && after < endPosition)
    {
        report.hasHit       = true;
        report.lastHit      = after;
        report.hitProcessor = processor;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeStep
//
//  The instruction the CPU is about to run: its registers and cycle count,
//  and its three bytes as the CPU sees them under the current banking, read
//  through the debugger's side-effect-free view. A byte the view cannot
//  read without touching a device is left zero.
//
////////////////////////////////////////////////////////////////////////////////

ReplayStep Replayer::MakeStep (const EmuCpu & cpu) const
{
    Cpu6502Registers  registers = cpu.GetCpu6502()->GetRegisters();
    DebugMemoryView   memory    (m_machine);
    DebugZ80          z80       = DebugZ80::Find (m_machine);
    ReplayStep        step;
    bool              isRead    = false;



    step.cycles = cpu.GetHistoryCycles();

    if (z80.isNext)
    {
        SetZ80Step (*z80.cpu, step);
        return step;
    }

    step.pc     = registers.pc;
    step.sp     = registers.sp;
    step.a      = registers.a;
    step.x      = registers.x;
    step.y      = registers.y;
    step.p      = registers.p;

    isRead = memory.TryPeek (registers.pc, step.opcode);
    IGNORE_RETURN_VALUE (isRead, false);

    isRead = memory.TryPeek ((Word) (registers.pc + 1), step.op1);
    IGNORE_RETURN_VALUE (isRead, false);

    isRead = memory.TryPeek ((Word) (registers.pc + 2), step.op2);
    IGNORE_RETURN_VALUE (isRead, false);

    return step;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Replayer::SetZ80Step
//
////////////////////////////////////////////////////////////////////////////////

void Replayer::SetZ80Step (IZ80DebugInfo & z80, ReplayStep & step)
{
    Z80Registers  registers = z80.GetRegisters();



    step.processor = DebugProcessor::Z80;
    step.pc        = registers.pc;
    step.opcode    = z80.PeekMemory (registers.pc);
    step.op1       = z80.PeekMemory ((Word) (registers.pc + 1));
    step.op2       = z80.PeekMemory ((Word) (registers.pc + 2));
    step.op3       = z80.PeekMemory ((Word) (registers.pc + 3));
    step.z80       = Z80TraceRegisters::Make (registers);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Replayer::MakeZ80Level
//
////////////////////////////////////////////////////////////////////////////////

ReplayStackLevel Replayer::MakeZ80Level (IZ80DebugInfo & z80)
{
    Z80Registers                                             registers = z80.GetRegisters();
    std::array<Byte, Z80Disassembler::kMaxInstructionBytes>  bytes     = {};



    for (size_t i = 0; i < bytes.size(); i++)
    {
        bytes[i] = z80.PeekMemory ((Word) (registers.pc + i));
    }

    return { registers.sp, registers.pc, DebugProcessor::Z80, Z80Disassembler::GetKind (bytes) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
//  The machine's state, position and journal cursor, then the host's
//  re-derivation (the video mode) through the loaded callback.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Replayer::LoadState (
    const std::vector<Byte>  & state,
    uint64_t                   position,
    size_t                     journalIndex)
{
    HRESULT      hr     = S_OK;
    StateReader  reader (state);



    ClearQuiet();

    hr = m_isOverMounted ? m_machine.GetStateStream().LoadStateOverMountedMedia (reader) : m_machine.GetStateStream().LoadState (reader);

    // A state from before a hard disk image change has the image from then.
    if (SUCCEEDED (hr))
    {
        m_machine.GetStorage().MatchHardDiskImages();
    }

    CHR (hr);

    m_machine.GetRunner().SetPosition (position);
    m_journalCursor = journalIndex;

    if (m_onStateLoaded)
    {
        m_onStateLoaded();
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyInputs
//
//  Applies, in journal order, every record before position, and the records
//  at position: the boundary ones always, and the observed ones too when
//  includeObserved is set, because the instruction at position is next.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Replayer::ApplyInputs (
    uint64_t  position,
    bool      includeObserved)
{
    HRESULT               hr      = S_OK;
    const InputJournal  & journal = m_machine.GetHostInput().GetJournal();
    const InputRecord   * record  = nullptr;
    bool                  isDue   = false;



    while (m_journalCursor < journal.GetEndIndex())
    {
        record = &journal.GetRecord (m_journalCursor);
        isDue  = record->position < position || (record->position == position && (includeObserved || !record->isObserved));

        if (!isDue)
        {
            break;
        }

        hr = ApplyInput (*record);
        CHR (hr);

        m_journalCursor++;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyInput
//
//  A record a device holds goes back to that device. A reset, reboot or power
//  cycle is made again on the machine, with the Apple keys and Escape down that
//  were down for it live, and the reset callback called; a power
//  cycle draws the same memory as it did live, since every keyframe holds
//  the Prng, and the drives are on the disks in their bays after it. The Apple
//  ///'s Reset key alone raises its NMI again, with no reset callback. A drive's
//  write-protect switch is set on its disk. A mount, an eject or a change to
//  an image's write protection is not redone from the file: the boundary
//  keyframe taken just after it has the disks as they were, and
//  LoadBoundaryIfDue loads it. A mount or an eject is reported to the disk
//  breakpoint listener in the controller's slot, the stop test's during a
//  replay and the debugger's when running forward from history, as the
//  controller reports one live.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Replayer::ApplyInput (const InputRecord & record)
{
    HRESULT      hr           = S_OK;
    bool         isApplied    = m_machine.GetHostInput().ApplyDeviceInput (record);
    bool         isReset      = record.kind == InputKind::Reset;
    bool         isResetKey   = record.kind == InputKind::ResetKey;
    bool         isPowerCycle = record.kind == InputKind::PowerCycle;
    bool         isHostState  = record.kind == InputKind::HostState;
    bool         isDriveWp    = record.kind == InputKind::DriveWriteProtect;
    bool         isMedia      = record.kind == InputKind::DiskMount || record.kind == InputKind::DiskEject || record.kind == InputKind::ImageWriteProtect || record.kind == InputKind::HardDiskAttach ||
                         record.kind == InputKind::Floppy35Mount || record.kind == InputKind::Floppy35Eject || record.kind == InputKind::DiskFileChanged ||
                         record.kind == InputKind::DiskLoaded;
    bool         isEscape     = (isReset || isPowerCycle) && (record.detail & CpuCommandDispatcher::kResetHoldsEscape) != 0;



    ReportMedia (record);

    BAIL_OUT_IF (isApplied || isMedia, S_OK);

    CBREx (isReset || isResetKey || isPowerCycle || isHostState || isDriveWp, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));

    if (isEscape)
    {
        m_machine.HoldEscapeThroughReset();
    }

    if (isDriveWp)
    {
        //  The flag alone: a replay never saves.
        m_machine.GetDiskStore().SetUserWriteProtectFlag (record.GetDiskBay(), record.value, record.IsProtected());
    }
    else if (isHostState)
    {
        hr = m_machine.GetHostInput().LoadState (record.payload);
        CHR (hr);
    }
    else if (isReset && (record.detail & CpuCommandDispatcher::kResetReboots) != 0)
    {
        m_machine.Reboot();
    }
    else if (isReset)
    {
        if (m_machine.GetRefs().iieKeyboard != nullptr)
        {
            m_machine.GetRefs().iieKeyboard->HoldAppleKeysThroughReset ((record.detail & CpuCommandDispatcher::kResetHoldsOpenApple)   != 0,
                                                                        (record.detail & CpuCommandDispatcher::kResetHoldsClosedApple) != 0);
        }

        m_machine.SoftReset();
    }
    else if (isResetKey)
    {
        m_machine.PressResetKey();
    }
    else
    {
        m_machine.PowerCycle();
    }

    if ((isReset || isPowerCycle) && m_onReset)
    {
        m_onReset (isPowerCycle);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReportMedia
//
////////////////////////////////////////////////////////////////////////////////

void Replayer::ReportMedia (const InputRecord & record)
{
    Disk2Controller  * controller = m_machine.GetStorage().FindDiskController (record.GetDiskBay());
    IDisk2EventSink  * sink       = (controller != nullptr) ? controller->GetSignals().GetEventSink (ObserverSlot::Breakpoints) : nullptr;



    if (sink != nullptr && record.kind == InputKind::DiskMount)
    {
        sink->OnDiskInserted ((int) record.value);
    }

    if (sink != nullptr && record.kind == InputKind::DiskEject)
    {
        sink->OnDiskEjected ((int) record.value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadBoundaryIfDue
//
//  At the position of a boundary keyframe the machine was changed from
//  outside its recorded inputs (a disk went in or out, or memory was edited),
//  so the replay takes the keyframe's state instead of computing it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Replayer::LoadBoundaryIfDue()
{
    HRESULT       hr       = S_OK;
    uint64_t      position = m_machine.GetRunner().GetPosition();
    bool          isDue    = false;
    KeyframeInfo  info;



    SyncNextKeyframe();

    isDue = m_nextKeyframe < m_keyframes.GetArena().GetCount() && m_keyframes.GetArena().GetInfo (m_nextKeyframe).position == position;
    BAIL_OUT_IF (!isDue, S_OK);

    info = m_keyframes.GetArena().GetInfo (m_nextKeyframe);

    BAIL_OUT_IF (!info.isBoundary, S_OK);

    hr = m_keyframes.Restore (m_nextKeyframe, m_scratch);
    CHR (hr);

    hr = LoadState (m_scratch, info.position, info.journalIndex);
    CHR (hr);

    m_nextKeyframe++;
    m_nextAfter = info.position;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CheckKeyframe
//
//  At the position of the next keyframe, the replayed machine must hash to
//  that keyframe's checksum.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Replayer::CheckKeyframe (ReplayReport & report)
{
    HRESULT              hr         = S_OK;
    uint64_t             position   = m_machine.GetRunner().GetPosition();
    bool                 isDue      = false;
    StateWriter        & writer     = m_checkWriter;
    bool                 isMatch    = false;
    std::vector<Byte>    recorded;
    HRESULT              hrRecorded = S_OK;



    SyncNextKeyframe();

    isDue = m_nextKeyframe < m_keyframes.GetArena().GetCount() && m_keyframes.GetArena().GetInfo (m_nextKeyframe).position == position;
    BAIL_OUT_IF (!isDue, S_OK);

    writer.Reuse       (writer.TakeBytes());
    writer.SetKeyframe (true);

    hr = m_machine.GetStateStream().SaveState (writer);
    CHR (hr);

    isMatch = m_keyframes.DoesStateMatch (m_nextKeyframe, writer.GetBytes());

    if (!isMatch)
    {
        report.isDiverged       = true;
        report.divergedKeyframe = m_nextKeyframe;

        hrRecorded = m_keyframes.Restore (m_nextKeyframe, recorded);

        if (SUCCEEDED (hrRecorded))
        {
            report.divergence = StateDiff::Describe (recorded, writer.GetBytes());
        }
    }

    m_nextKeyframe++;
    m_nextAfter = position;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindNextKeyframe
//
//  The first keyframe after afterPosition, the next one a replay checks.
//
////////////////////////////////////////////////////////////////////////////////

void Replayer::FindNextKeyframe (uint64_t afterPosition)
{
    size_t  count = m_keyframes.GetArena().GetCount();



    m_nextKeyframe = 0;
    m_nextAfter    = afterPosition;

    while (m_nextKeyframe < count && m_keyframes.GetArena().GetInfo (m_nextKeyframe).position <= afterPosition)
    {
        m_nextKeyframe++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncNextKeyframe
//
//  A drop of the oldest keyframes, as a smaller budget makes while the
//  machine is in the past, moves every index down, so m_nextKeyframe is
//  checked against m_nextAfter: the keyframe before that index is at or
//  before that position, and the keyframe at it is past it. When either
//  fails, the index is found again by position.
//
////////////////////////////////////////////////////////////////////////////////

void Replayer::SyncNextKeyframe()
{
    size_t  count    = m_keyframes.GetArena().GetCount();
    bool    isAfter  = m_nextKeyframe == 0 || (m_nextKeyframe <= count && m_keyframes.GetArena().GetInfo (m_nextKeyframe - 1).position <= m_nextAfter);
    bool    isBefore = m_nextKeyframe >= count || m_keyframes.GetArena().GetInfo (m_nextKeyframe).position > m_nextAfter;



    if (!isAfter || !isBefore)
    {
        FindNextKeyframe (m_nextAfter);
    }
}
