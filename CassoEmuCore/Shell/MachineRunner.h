#pragma once

#include "Pch.h"

#include "JamLog.h"

class DebugHook;
class EmuCpu;
class FetchBuffer;
struct DebugHookFilter;
class HistoryRecorder;
class HeldInputWatch;
class IOpcodeWatcher;
class IZ80DebugInfo;
class IZ80InstructionWatcher;
class MachineConnectors;
struct MachineParts;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineRunner
//
//  Runs the machine an instruction at a time: the debugger's hook before an
//  instruction, reverse execution's recorder around it, and after it the
//  devices that count cycles. The machine's position, the instructions it
//  has retired with an interrupt dispatch counting as one, is here: only
//  a restored snapshot sets it, not even a power cycle restarts it, so it
//  orders history where the cycle counter cannot.
//
////////////////////////////////////////////////////////////////////////////////

class MachineRunner
{
public:
    MachineRunner (MachineParts & parts, MachineConnectors & connectors);

    MachineRunner (const MachineRunner &)             = delete;
    MachineRunner & operator= (const MachineRunner &) = delete;

    //  Retire one instruction, or the interrupt vector that takes an opcode
    //  fetch's place, and advance every device that counts cycles with it.
    //  Returns what it cost; 0 when the hook stopped it.
    Byte  StepOne();

    //  Retire instructions until at least `cycleBudget` cycles are spent, and
    //  return what was spent. The overshoot is at most the last instruction:
    //  the machine cannot stop mid-opcode, so a caller pacing against a budget
    //  adds the remainder to the next one.
    uint64_t  RunCycles (uint64_t cycleBudget);

    //  The debugger's per-instruction hook, or null. While set, StepOne calls
    //  it before each instruction its filter marks, and RunCycles returns
    //  early on a stop.
    void         SetDebugHook (DebugHook * hook) noexcept { m_debugHook = hook; UpdateInstrumented(); }
    DebugHook  * GetDebugHook () const noexcept           { return m_debugHook; }

    //  A flag another thread raises to stop the machine, or null. RunCycles
    //  tests it before each instruction, so a pause lands on the next
    //  instruction boundary rather than at the end of the slice.
    void  SetStopFlag (const std::atomic<bool> * stopFlag) noexcept { m_stopFlag = stopFlag; }

    //  Reverse execution's recorder, or null. While set, StepOne reports each
    //  instruction to it.
    void               SetHistoryRecorder (HistoryRecorder * recorder) noexcept { m_historyRecorder = recorder; UpdateInstrumented(); }
    HistoryRecorder  * GetHistoryRecorder () const noexcept                    { return m_historyRecorder; }

    //  Reverse execution sets the position when it restores a snapshot.
    uint64_t          GetPosition    () const noexcept   { return m_position; }
    void              SetPosition    (uint64_t position) { m_position = position; }
    const uint64_t  * GetPositionPtr () const noexcept   { return &m_position; }

    //  The positions a jammed CPU counted without running an instruction.
    JamLog        & GetJams ()       { return m_jams; }
    const JamLog  & GetJams () const { return m_jams; }

    //  The opcodes, a 256-entry table read in place, whose fetches the CPU
    //  reports to the watcher; null for none. Applied to each CPU the machine
    //  is rebuilt with (ApplyOpcodeWatch). With a buffer, the fetches go to it
    //  (IOpcodeWatcher).
    void              SetOpcodeWatch   (const bool * opcodes, IOpcodeWatcher * watcher, FetchBuffer * buffer = nullptr);
    IOpcodeWatcher  * GetOpcodeWatcher () const { return m_watcher; }
    void              ApplyOpcodeWatch ();

    //  Gets each instruction a card's Z80 is about to run, or null.
    void                      SetZ80Watcher (IZ80InstructionWatcher * watcher) noexcept { m_z80Watcher = watcher; }
    IZ80InstructionWatcher  * GetZ80Watcher () const noexcept                           { return m_z80Watcher; }

    //  The watch on the input behind live, or null. Set, RunCycles ends after
    //  an instruction that read a line that input would change.
    void  SetHeldInputWatch (const HeldInputWatch * watch) noexcept { m_heldInputWatch = watch; UpdateInstrumented(); }

    //  The slot a power cycle boots, or 0 for the machine's own boot. Set, the
    //  next instruction in slot 6's ROM or at the monitor's keyboard input
    //  routine jumps to the slot instead, as PR#n or Cn00G does.
    void  SetBootSlot (int slot) noexcept { m_bootSlot = slot; UpdateInstrumented(); }

    //  Ends the slice after the instruction in progress.
    void  EndSlice    () noexcept { m_isSliceEnding = true; UpdateInstrumented(); }

    //  Called after the machine's cards change, as well as by the setters.
    void  UpdateInstrumented ();

private:
    //  The cards with separate processors catch up every 16,384 cycles.
    static constexpr int  kCatchUpShift = 14;

    Byte  StepOneInstrumented ();
    Byte  StepOneControlled   ();
    Byte  StepOneWithHook     ();
    Byte  StepOneAsked        (const DebugHookFilter & filter, Word pc);
    Byte  StepOneMoved        ();
    Byte  StepOneCoprocessor  ();
    Byte  StepOneParallel     ();
    bool  IsStopBeforeZ80     (Word pc);
    void  NoteZ80Instruction  (IZ80DebugInfo & z80);
    bool  IsCoprocessorActive () const;
    bool  IsParallelDue       () const;
    Byte  RunInstruction      (EmuCpu & cpu);
    Byte  FinishStep          (Byte cpuCycles);
    Byte  FinishApple3Step    (Byte cycles);
    void  AdvanceClock        (Byte cycles);
    Byte  FinishRecordedStep  (Byte cpuCycles);
    bool  IsSliceOver         ();
    void  CatchUpCards        ();
    void  CountResetHold      ();
    void  StartBootSlot       (EmuCpu & cpu);

    MachineParts               & m_parts;
    MachineConnectors          & m_connectors;

    DebugHook                  * m_debugHook       = nullptr;
    const std::atomic<bool>    * m_stopFlag        = nullptr;
    HistoryRecorder            * m_historyRecorder = nullptr;
    const bool                 * m_watchOpcodes    = nullptr;
    IOpcodeWatcher             * m_watcher         = nullptr;
    FetchBuffer                * m_fetchBuffer     = nullptr;
    IZ80InstructionWatcher     * m_z80Watcher      = nullptr;
    const HeldInputWatch       * m_heldInputWatch  = nullptr;
    uint64_t                     m_position        = 0;
    JamLog                       m_jams;
    int                          m_bootSlot        = 0;

    //  Any of the hook, the recorder, the watch, the boot slot, the end of the
    //  slice and a card with a processor is set: the one test each instruction makes for all. With the recorder alone,
    //  set whenever history is on, one more test skips the others.
    bool                         m_isInstrumented  = false;
    bool                         m_isControlled    = false;    // any but the recorder
    bool                         m_hasZ80          = false;    // a card with a processor
    bool                         m_isSliceEnding   = false;
    bool                         m_isHookStop      = false;    // the hook stopped before the last step's instruction
};
