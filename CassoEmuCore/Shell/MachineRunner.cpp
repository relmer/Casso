#include "Pch.h"

#include "Shell/MachineRunner.h"
#include "Core/ICoprocessor.h"
#include "Core/IParallelProcessor.h"
#include "Core/IZ80InstructionWatcher.h"
#include "Debugger/DebugHook.h"
#include "Debugger/Reverse/HeldInputWatch.h"
#include "Debugger/Reverse/HistoryRecorder.h"
#include "Devices/ISerialChannel.h"
#include "Devices/Floppy35/DeviceCpu.h"
#include "Devices/Floppy35/ICatchUpDevice.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/MockingboardCard.h"
#include "Machines/Apple2/Common/UthernetCard.h"
#include "Machines/Apple3/Apple3System.h"
#include "Shell/MachineConnectors.h"
#include "Shell/MachineParts.h"
#include "IZ80DebugInfo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::MachineRunner
//
////////////////////////////////////////////////////////////////////////////////

MachineRunner::MachineRunner (MachineParts & parts, MachineConnectors & connectors) :
    m_parts      (parts),
    m_connectors (connectors),
    m_jams       (&m_position)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::StepOne
//
//  One instruction, and the devices that measure time in instructions.
//
//  The Disk II nibble engine is pumped per instruction rather than per slice
//  because the boot ROM sits in a tight LDA $C0EC / BPL loop reading the data
//  latch: advance the engine only at slice boundaries and the CPU reads one
//  valid nibble per ~1000 cycles instead of ~32, and never accumulates enough
//  sync bytes to find a sector header.
//
//  The CPU's StepOne polls the interrupt lines and dispatches a pending NMI
//  or IRQ vector in place of the opcode fetch, reporting the cost through
//  GetLastInstructionCycles either way, so it is the whole step.
//
////////////////////////////////////////////////////////////////////////////////

Byte MachineRunner::StepOne()
{
    EmuCpu  * cpu = m_parts.cpu.get();



    if (cpu == nullptr)
    {
        return 0;
    }

    if (m_isInstrumented)
    {
        return StepOneInstrumented();
    }

    cpu->StepOne();

    return FinishStep (cpu->GetLastInstructionCycles());
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::StepOneInstrumented
//
//  StepOne while a debug hook, the history recorder, the watch on the input
//  behind live or a boot slot is set. With history on and no debugger every
//  instruction comes here, so the whole step is inline.
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) Byte MachineRunner::StepOneInstrumented()
{
    EmuCpu  & cpu    = *m_parts.cpu;
    Byte      cycles = 0;



    if (m_isControlled)
    {
        return StepOneControlled();
    }

    m_historyRecorder->OnInstructionStart (*cpu.GetCpu6502());
    cpu.StepOne();
    cycles = FinishStep (cpu.GetLastInstructionCycles());

    if (m_historyRecorder != nullptr)
    {
        m_historyRecorder->OnInstructionEnd();
    }

    return cycles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::StepOneControlled
//
//  StepOne while a debug hook, the watch on the input behind live or a boot
//  slot is set, with or without the history recorder.
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) Byte MachineRunner::StepOneControlled()
{
    EmuCpu  & cpu = *m_parts.cpu;



    if (m_bootSlot != 0)
    {
        StartBootSlot (cpu);
    }

    if (m_hasZ80)
    {
        if (IsParallelDue())
        {
            return StepOneParallel();
        }

        if (IsCoprocessorActive())
        {
            return StepOneCoprocessor();
        }
    }

    if (m_debugHook != nullptr)
    {
        return StepOneWithHook();
    }

    if (m_historyRecorder != nullptr)
    {
        m_historyRecorder->OnInstructionStart (*cpu.GetCpu6502());
    }

    return FinishRecordedStep (RunInstruction (cpu));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::IsCoprocessorActive
//
////////////////////////////////////////////////////////////////////////////////

bool MachineRunner::IsCoprocessorActive() const
{
    return m_parts.refs.coprocessor != nullptr && m_parts.refs.coprocessor->IsActive();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::StepOneCoprocessor
//
//  An instruction of the processor on a card, with the 6502 stopped. The
//  recorder can load another point in history before the instruction, where the
//  6502 might have control, or the Z80 might be at another instruction. The
//  hook is then called again.
//
////////////////////////////////////////////////////////////////////////////////

Byte MachineRunner::StepOneCoprocessor()
{
    EmuCpu         & cpu = *m_parts.cpu;
    IZ80DebugInfo  & z80 = m_parts.refs.coprocessor->GetZ80();
    Word             pc  = z80.GetRegisters().pc;



    if (m_debugHook != nullptr && IsStopBeforeZ80 (pc))
    {
        return 0;
    }

    if (m_historyRecorder != nullptr)
    {
        m_historyRecorder->OnInstructionStart (*cpu.GetCpu6502(), pc);

        if (m_debugHook != nullptr && !IsCoprocessorActive())
        {
            return StepOneMoved();
        }

        if (m_debugHook != nullptr && z80.GetRegisters().pc != pc && IsStopBeforeZ80 (z80.GetRegisters().pc))
        {
            return 0;
        }
    }

    //  The recorder can add an input that ends the Z80's turn.
    if (IsCoprocessorActive())
    {
        NoteZ80Instruction (z80);
    }

    return FinishRecordedStep (RunInstruction (cpu));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::NoteZ80Instruction
//
//  The Z80's instructions go into the 6502's trace, so the two processors' are in
//  one list in the order they ran, and to the watcher.
//
////////////////////////////////////////////////////////////////////////////////

void MachineRunner::NoteZ80Instruction (IZ80DebugInfo & z80)
{
    CpuTrace  & trace = m_parts.cpu->GetCpu6502()->GetTrace();



    if (trace.IsEnabled())
    {
        trace.PushZ80 (z80);
    }

    if (m_z80Watcher != nullptr)
    {
        m_z80Watcher->OnZ80Instruction (z80, m_position);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::IsStopBeforeZ80
//
//  Calls the hook before the Z80 instruction at pc, when its page is marked in
//  the hook's filter.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineRunner::IsStopBeforeZ80 (Word pc)
{
    if (!m_debugHook->GetFilter().z80Pages[pc >> 8] || !m_debugHook->ShouldStopBeforeZ80 (pc))
    {
        return false;
    }

    m_isHookStop = true;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::IsParallelDue
//
////////////////////////////////////////////////////////////////////////////////

bool MachineRunner::IsParallelDue() const
{
    return m_parts.refs.parallelProcessor != nullptr && m_parts.refs.parallelProcessor->IsDue();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::StepOneParallel
//
//  An instruction of the processor on a card that runs at the same time as the
//  6502. Its time is part of the step before, which FinishStep has added to the
//  clock and the devices, so it returns 0 cycles. The recorder can load
//  another point in history before the instruction, where the processor might
//  not be due.
//
////////////////////////////////////////////////////////////////////////////////

Byte MachineRunner::StepOneParallel()
{
    EmuCpu         & cpu = *m_parts.cpu;
    IZ80DebugInfo  & z80 = m_parts.refs.parallelProcessor->GetZ80();
    Word             pc  = z80.GetRegisters().pc;



    if (m_debugHook != nullptr && IsStopBeforeZ80 (pc))
    {
        return 0;
    }

    if (m_historyRecorder != nullptr)
    {
        m_historyRecorder->OnInstructionStart (*cpu.GetCpu6502(), pc);

        if (!IsParallelDue())
        {
            return m_debugHook != nullptr ? StepOneMoved() : FinishRecordedStep (RunInstruction (cpu));
        }

        if (m_debugHook != nullptr && z80.GetRegisters().pc != pc && IsStopBeforeZ80 (z80.GetRegisters().pc))
        {
            return 0;
        }
    }

    NoteZ80Instruction (z80);

    m_parts.refs.parallelProcessor->Step();
    m_position++;

    if (m_historyRecorder != nullptr)
    {
        m_historyRecorder->OnInstructionEnd();
    }

    return 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::RunInstruction
//
//  An instruction of the processor that has the bus, and its cycles. Devices
//  time their accesses by the 6502's bus cycle, which only a 6502 instruction
//  updates, so it is synced before the other processor's. An interrupt is
//  pending until the 6502 runs again.
//
////////////////////////////////////////////////////////////////////////////////

__forceinline Byte MachineRunner::RunInstruction (EmuCpu & cpu)
{
    if (m_hasZ80 && IsCoprocessorActive())
    {
        cpu.SyncBusCycle();
        return (Byte) m_parts.refs.coprocessor->Step();
    }

    cpu.StepOne();

    return cpu.GetLastInstructionCycles();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::StepOneWithHook
//
//  StepOne while a debug hook is installed. The hook is called before the
//  instructions on the pages its filter marks (StepOneAsked); the rest run
//  without it. This runs once per instruction, so the test is one load.
//
////////////////////////////////////////////////////////////////////////////////

Byte MachineRunner::StepOneWithHook()
{
    EmuCpu                 & cpu    = *m_parts.cpu;
    const DebugHookFilter  & filter = m_debugHook->GetFilter();
    Word                     pc     = cpu.GetPC();



    if (filter.pages[pc >> 8])
    {
        return StepOneAsked (filter, pc);
    }

    if (m_historyRecorder != nullptr)
    {
        m_historyRecorder->OnInstructionStart (*cpu.GetCpu6502());

        if (cpu.GetPC() != pc)
        {
            return StepOneMoved();
        }
    }

    return FinishRecordedStep (RunInstruction (cpu));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::StepOneAsked
//
//  An instruction on a page the filter marks, which the hook may stop before.
//  While only an opcode can stop the machine, only an instruction with that
//  opcode, or with one that cannot be read without side effects, goes to
//  the hook. The opcode is read from the shadow read page, which is what the CPU
//  is about to fetch; I/O and a device's ROM have none there.
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) Byte MachineRunner::StepOneAsked (const DebugHookFilter & filter, Word pc)
{
    static constexpr Word  kPageMask = 0xFF;
    EmuCpu               & cpu       = *m_parts.cpu;
    const Byte           * page      = m_parts.memoryBus->GetShadowReadPage (pc);
    bool                   isAsked   = !filter.opcodesStop || filter.everyInstruction || page == nullptr || filter.opcodes[page[pc & kPageMask]];



    if (isAsked && m_debugHook->ShouldStopBefore (pc))
    {
        m_isHookStop = true;
        return 0;
    }

    if (m_historyRecorder != nullptr)
    {
        m_historyRecorder->OnInstructionStart (*cpu.GetCpu6502());

        if (cpu.GetPC() != pc)
        {
            return StepOneMoved();
        }
    }

    return FinishRecordedStep (RunInstruction (cpu));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::StepOneMoved
//
//  History behind live loads the next point in history where there is a
//  gap, from inside OnInstructionStart, and the program counter is
//  then another instruction's. The hook is called for that one, wherever
//  it is, before it runs.
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) Byte MachineRunner::StepOneMoved()
{
    EmuCpu  & cpu = *m_parts.cpu;



    if (m_debugHook->ShouldStopBefore (cpu.GetPC()))
    {
        m_isHookStop = true;
        return 0;
    }

    return FinishRecordedStep (RunInstruction (cpu));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::AdvanceClock
//
//  Adds an instruction's cost to the clock, and runs the cards with separate
//  processors up to it each 2^kCatchUpShift cycles.
//
////////////////////////////////////////////////////////////////////////////////

__forceinline void MachineRunner::AdvanceClock (Byte cycles)
{
    EmuCpu    & cpu           = *m_parts.cpu;
    uint64_t    historyCycles = 0;



    cpu.AddCycles (cycles);

    historyCycles = cpu.GetHistoryCycles();

    if ((historyCycles >> kCatchUpShift) != ((historyCycles - cycles) >> kCatchUpShift))
    {
        cpu.SyncBusCycle();
        CatchUpCards();
        CountResetHold();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::FinishApple3Step
//
//  FinishStep for an Apple ///. The machine counts time in ticks of its 2 MHz
//  clock, and a cycle at 1 MHz is two of them. Its floppy controller runs from
//  master clocks and its 6551 with its VIAs, so neither is ticked here. Never
//  inlined, so an Apple II's step has one test for this and no more.
//
////////////////////////////////////////////////////////////////////////////////

__declspec (noinline) Byte MachineRunner::FinishApple3Step (Byte cycles)
{
    Apple3System          & apple3 = *m_parts.apple3;
    const Apple3TimeBase  & time   = apple3.GetTimeBase();
    Byte                    ticks  = (Byte) apple3.OnInstruction (cycles, *m_parts.cpu->GetInstructionStartPtr());



    if (m_parts.videoTiming != nullptr)
    {
        m_parts.videoTiming->SetPosition (time.GetLine(), time.GetStateInLine());
    }

    AdvanceClock (ticks);
    m_connectors.Tick (ticks);

    m_position++;

    return ticks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::FinishStep
//
//  What the instruction or interrupt just executed cost, added to the clock
//  and to the devices that count cycles. The clock moves the //e video
//  timing and the //c mouse with it. Forced inline: with several callers it
//  was a call after every instruction.
//
////////////////////////////////////////////////////////////////////////////////

__forceinline Byte MachineRunner::FinishStep (Byte cpuCycles)
{
    MachineRefs  & refs   = m_parts.refs;
    Byte           cycles = cpuCycles;



    //  The //c Plus's or the IIgs's CPU runs faster than the machine's
    //  clock, so the instruction takes fewer of the machine's cycles.
    if (m_parts.accelerator != nullptr)
    {
        cycles = m_parts.accelerator->Scale (cycles);
    }

    if (m_parts.apple3 != nullptr)
    {
        return FinishApple3Step (cycles);
    }

    AdvanceClock (cycles);

    for (Disk2Controller * controller : refs.diskControllers)
    {
        controller->Tick (cycles);
    }

    for (MockingboardCard * mockingboard : refs.mockingboards)
    {
        mockingboard->Tick (cycles);
    }

    for (ISerialChannel * port : refs.serialChips)
    {
        port->Tick (cycles);
    }

    m_connectors.Tick (cycles);

    if (refs.uthernet != nullptr)
    {
        refs.uthernet->Tick (cycles);
    }

    m_position++;

    return cycles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::FinishRecordedStep
//
//  FinishStep, and the end of the instruction for the history recorder.
//
////////////////////////////////////////////////////////////////////////////////

Byte MachineRunner::FinishRecordedStep (Byte cpuCycles)
{
    Byte  cycles = FinishStep (cpuCycles);



    if (m_hasZ80 && m_parts.refs.parallelProcessor != nullptr)
    {
        m_parts.refs.parallelProcessor->Advance (cycles);
    }

    if (m_historyRecorder != nullptr)
    {
        m_historyRecorder->OnInstructionEnd();
    }

    return cycles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::CatchUpCards
//
//  Cards with separate processors run up to the Apple's time, so their
//  firmware's timers run while the guest doesn't access them. AdvanceClock
//  calls it each time the history's cycle count crosses a multiple of
//  2^kCatchUpShift, after the bus cycle is synced, so the state at a
//  position is the same however the run is cut into slices.
//
////////////////////////////////////////////////////////////////////////////////

void MachineRunner::CatchUpCards()
{
    for (ICatchUpDevice * device : m_parts.refs.catchUpDevices)
    {
        device->CatchUp (CatchUpKind::BetweenFrames);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::CountResetHold
//
//  The Apple keys and Escape are down through a reset for a count of the
//  machine's cycles. AdvanceClock calls it with CatchUpCards, so a replay has
//  them come up at the instruction where they did live.
//
////////////////////////////////////////////////////////////////////////////////

void MachineRunner::CountResetHold()
{
    if (m_parts.refs.iieKeyboard != nullptr)
    {
        m_parts.refs.iieKeyboard->TickResetHold (1u << kCatchUpShift);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::RunCycles
//
//  A pause raised on another thread ends the slice between two
//  instructions. The flag is read relaxed, since the stop only has to be
//  seen: the CPU thread takes the pause mutex before it parks. A hook stop
//  returns a short slice: StepOne declined to execute, or the instruction it
//  just ran raised a stop for the next boundary. An instruction that read a
//  line the input behind live would change ends it too: the caller puts the
//  machine back before it. An Apple /// joins the syncs of its devices during
//  the slice, except while a hook, the watch, or a boot slot is set.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t MachineRunner::RunCycles (uint64_t cycleBudget)
{
    Apple3System  * apple3 = m_parts.apple3.get();
    uint64_t        spent  = 0;
    Byte            cycles = 0;



    if (m_parts.cpu == nullptr)
    {
        return 0;
    }

    if (apple3 != nullptr)
    {
        apple3->SetSyncDeferred (!m_isControlled);
    }

    m_isHookStop = false;

    while (spent < cycleBudget)
    {
        if (m_stopFlag != nullptr && m_stopFlag->load (std::memory_order_relaxed))
        {
            break;
        }

        cycles  = m_isInstrumented ? StepOneInstrumented() : StepOne();
        spent  += cycles;

        if (m_isControlled && IsSliceOver())
        {
            break;
        }
    }

    if (apple3 != nullptr)
    {
        apple3->SetSyncDeferred (false);
    }

    return spent;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::IsSliceOver
//
//  An EndSlice, a hook stop, or a read of a line the input behind live would
//  change, in the last step. A step with no cycles isn't always a stop: a
//  parallel processor's instructions have none.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineRunner::IsSliceOver()
{
    if (m_isSliceEnding)
    {
        m_isSliceEnding = false;
        UpdateInstrumented();
        return true;
    }

    if (m_debugHook != nullptr && (m_isHookStop || (m_debugHook->GetFilter().everyInstruction && m_debugHook->HasPendingStop())))
    {
        return true;
    }

    return m_heldInputWatch != nullptr && m_heldInputWatch->HasHit();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::UpdateInstrumented
//
//  Called wherever the hook, the recorder, the watch, the boot slot or the
//  machine's cards change.
//
////////////////////////////////////////////////////////////////////////////////

void MachineRunner::UpdateInstrumented()
{
    m_hasZ80         = m_parts.refs.coprocessor != nullptr || m_parts.refs.parallelProcessor != nullptr;
    m_isControlled   = m_hasZ80 || m_debugHook != nullptr || m_heldInputWatch != nullptr || m_bootSlot != 0 || m_isSliceEnding;
    m_isInstrumented = m_isControlled || m_historyRecorder != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::SetOpcodeWatch
//
////////////////////////////////////////////////////////////////////////////////

void MachineRunner::SetOpcodeWatch (
    const bool      * opcodes,
    IOpcodeWatcher  * watcher,
    FetchBuffer     * buffer)
{
    m_watchOpcodes = opcodes;
    m_watcher      = watcher;
    m_fetchBuffer  = buffer;

    ApplyOpcodeWatch();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::ApplyOpcodeWatch
//
//  The watch is stored here as well as in the CPU, so a CPU the machine is
//  rebuilt with watches the same opcodes and adds to the same log of jams.
//
////////////////////////////////////////////////////////////////////////////////

void MachineRunner::ApplyOpcodeWatch()
{
    Cpu6502  * cpu = (m_parts.cpu != nullptr) ? m_parts.cpu->GetCpu6502() : nullptr;



    if (cpu == nullptr)
    {
        return;
    }

    if (m_fetchBuffer != nullptr)
    {
        m_fetchBuffer->SetClock (cpu->GetCycleCounterPtr(), cpu->GetCycleBasePtr());
    }

    cpu->GetFetchObservers().SetOpcodeWatch (m_watchOpcodes, m_watcher, m_fetchBuffer);
    cpu->GetTrace().SetJamLog (&m_jams);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner::StartBootSlot
//
//  After the monitor's setup, a ][+'s ROM jumps to slot 6, and a ]['s
//  monitor reads the keyboard at the * prompt. Either point is where a user
//  types PR#7 or C700G. Slot 6's ROM hasn't run yet, so its drive is off.
//
////////////////////////////////////////////////////////////////////////////////

void MachineRunner::StartBootSlot (EmuCpu & cpu)
{
    constexpr Word  kSlot6Page = 0xC600;
    constexpr Word  kKeyIn     = 0xFD1B;
    Word            pc         = cpu.GetPC();
    bool            isAtBoot   = (pc & 0xFF00) == kSlot6Page || pc == kKeyIn;



    if (isAtBoot)
    {
        cpu.SetPC ((Word) (0xC000 | (m_bootSlot << 8)));
        SetBootSlot (0);
    }
}
