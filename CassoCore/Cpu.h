#pragma once

#include "CpuFetchObservers.h"
#include "CpuOperandInfo.h"
#include "CpuStatus.h"
#include "CpuTrace.h"
#include "Microcode.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cpu
//
//  The 6502 core: registers, a private 64 KB memory array, and the microcode
//  table that drives execution.
//
//  This class owns its OWN memory rather than reading through a bus, which is
//  what makes it usable standalone -- the CLI runs programs against it with no
//  machine, no devices, and no configuration, and the conformance suites drive
//  it directly. The emulator layers a bus-backed CPU over it rather than the
//  other way around.
//
//  Execution is TABLE-DRIVEN through Microcode: an opcode indexes a row
//  carrying its operation, addressing mode, size, and cycle count, so
//  StepOne is one operand fetch plus one operation dispatch instead of a
//  256-case switch.
//
//  CpuOperations is a friend so the ALU primitives can act on registers and
//  flags directly. They are the CPU's own internals split out for readability,
//  not an external collaborator.
//
//  Peek and Poke are deliberately side-effect free and are what the
//  disassembler and debugger read through; nothing here dispatches to a
//  device, so inspecting memory can never disturb the machine.
//
////////////////////////////////////////////////////////////////////////////////

class Cpu
{
    friend class CpuOperations;

public:
    Cpu ();
    void Reset ();

    // Public accessors for CLI and external use
    Word                GetPC             () const            { return PC; }
    void                SetPC             (Word pc)           { PC = pc; }
    Byte                GetA              () const            { return A; }
    Byte                GetX              () const            { return X; }
    Byte                GetY              () const            { return Y; }
    Byte                GetSP             () const            { return SP; }
    Byte                GetP              () const            { return status.status; }

    // The lowest the stack pointer has been since it was set here.
    Byte                GetLowestSp       () const            { return m_lowestSp; }
    void                SetLowestSp       (Byte sp)           { m_lowestSp = sp; }

    const Microcode &   GetMicrocode      (Byte opcode) const { return instructionSet[opcode]; }
    const Microcode *   GetInstructionSet () const            { return instructionSet.data (); }

    void StepOne                  ();
    bool IsJammed                 () const                   { return m_isJammed; }
    bool IsCmos                   () const                   { return m_isCmos; }
    Byte GetLastInstructionCycles () const                   { return m_lastCycles; }
    Byte GetLastPenalties         () const                   { return m_lastPenalties; }
    bool TryGetLastBranch         (Word & from) const        { from = m_lastBranchFrom; return m_hasLastBranch; }
    bool TryGetLastBranchTarget   (Word & to) const          { to = m_lastBranchTo; return m_hasLastBranchTo; }

    // The address of the instruction StepOne is executing, or last executed,
    // for a device that reports which instruction touched it.
    const Word * GetInstructionStartPtr () const             { return &m_instructionStart; }

    Byte          PeekByte  (Word address) const       { return memory[address]; }
    void          PokeByte  (Word address, Byte value) { memory[address] = value; }
    Word          PeekWord  (Word address) const       { return memory[address] | (memory[(Word) (address + 1)] << 8); }
    const Byte  * GetMemory () const                   { return memory.data (); }

    // Load a raw binary file into memory at the specified address.
    // E_INVALIDARG if the file cannot be opened, or if the image does not fit
    // within the 64 KB address space starting at `address`; E_FAIL if the read
    // itself goes bad. On failure, memory contents are left unchanged.
    HRESULT LoadBinary (const std::string & filename, Word address);

    // Stream-based overload. Reads all remaining bytes from `stream` into
    // memory starting at `address`. Used directly by unit tests to avoid
    // touching the filesystem; the filename overload is a thin wrapper.
    HRESULT LoadBinary (std::istream & stream, Word address);

    // The trace of recent instructions, and what each opcode fetch goes to.
    CpuTrace                  & GetTrace          ()       { return m_trace; }
    const CpuTrace            & GetTrace          () const { return m_trace; }
    CpuFetchObservers         & GetFetchObservers ()       { return m_fetchObservers; }

protected:
    static Microcode::TargetAccess  GetTargetAccess (const Microcode & microcode);
    static bool                     IsAbsoluteData  (const Microcode & microcode);

    static constexpr Word  kLastZeroPageAddress = 0x00FF;

    void         SetTargetAccess               ();
    void         StepOneExtended               ();
    template <bool kIsExtended>
    void         RunStep                       ();
    template <bool kIsExtended>
    void         IndexAddress                  (const Microcode & microcode, CpuOperandInfo & operandInfo, Word base, Byte index);
    Byte         GetIndirectPointerHigh        (const Microcode & microcode, const CpuOperandInfo & operandInfo) const;
    void         ResolveExtension              (const Microcode & microcode, const CpuOperandInfo & operandInfo);
    template <bool kIsExtended>
    void         FetchOperand                  (const Microcode & microcode, CpuOperandInfo & operandInfo);
    template <bool kIsExtended>
    void         FetchOperandAbsoluteX         (const Microcode & microcode, CpuOperandInfo & operandInfo);
    template <bool kIsExtended>
    void         FetchOperandAbsoluteY         (const Microcode & microcode, CpuOperandInfo & operandInfo);
    void         FetchOperandZeroPageX         (CpuOperandInfo & operandInfo);
    void         FetchOperandZeroPageY         (CpuOperandInfo & operandInfo);
    template <bool kIsExtended>
    void         FetchOperandZeroPageIndirectY (const Microcode & microcode, CpuOperandInfo & operandInfo);
    void         FetchOperandAbsolute          (CpuOperandInfo & operandInfo);
    void         FetchOperandImmediate         (CpuOperandInfo & operandInfo);
    void         FetchOperandJumpAbsolute      (const Microcode & microcode, CpuOperandInfo & operandInfo);
    void         FetchOperandJumpIndirect      (CpuOperandInfo & operandInfo);
    void         FetchOperandRelative          (CpuOperandInfo & operandInfo);
    void         FetchOperandZeroPage          (CpuOperandInfo & operandInfo);
    void         FetchOperandZeroPageXIndirect (CpuOperandInfo & operandInfo);

    // 65C02 addressing-mode fetches. Selected purely by the CMOS instruction
    // table; the NMOS table never references them, so NMOS decode is unchanged.
    // FetchOperandJumpIndirectCmos is the page-boundary-correct JMP ($xxFF).
    void FetchOperandZeroPageIndirect  (CpuOperandInfo & operandInfo);
    void FetchOperandAbsoluteXIndirect (CpuOperandInfo & operandInfo);
    void FetchOperandZeroPageRelative  (CpuOperandInfo & operandInfo);
    void FetchOperandJumpIndirectCmos  (CpuOperandInfo & operandInfo);

    void ExecuteInstruction            (const Microcode & microcode, const CpuOperandInfo & operandInfo);

    // Called for an instruction flagged isExtendedIndirect, after the pointer
    // is read and before the data access: the zero page offset of the
    // pointer's high byte and the address the pointer and index produced. A
    // derived core that redirects the access sets m_isExtendedAccess, and
    // StepOne calls EndExtendedAccess once the instruction completes.
    virtual void ResolveExtendedIndirect (Byte pointerHigh, Word effectiveAddress) { (void) pointerHigh; (void) effectiveAddress; }
    virtual void EndExtendedAccess       ()                                        {}

    // Stack operations. `cycle` is the cycle of the first byte.
    void PushByte (Byte value, Byte cycle);
    void PushWord (Word value, Byte cycle);
    Byte PopByte  (Byte cycle);
    Word PopWord  (Byte cycle);

    // Memory operations. ReadByte is a non-virtual inline fast path: any page
    // with a non-null page-table entry (RAM $0000-$BFFF and, once the language
    // card wires them, ROM/LC RAM $D000-$FFFF) hits the table directly with no
    // indirect call -- the overwhelming majority of reads (instruction fetches
    // and most operands). Null pages -- I/O ($C000-$CFFF) and any unmapped
    // region -- fall through the virtual ReadByteSlow hook, which a derived
    // strategy (MemoryBusCpu) overrides to route through the emulator bus.
    // m_readPages is null on the standalone base CPU, so it always takes the
    // slow path into memory[].
    //
    // `cycle` is the access's cycle within the instruction, where the opcode
    // fetch is cycle 0. Only the slow path uses it, so it costs a RAM or ROM
    // read nothing.
    Byte         ReadByte      (Word address, Byte cycle)
    {
        if (m_readPages != nullptr)
        {
            Byte * page = m_readPages[address >> 8];

            if (page != nullptr)
            {
                return page[address & 0xFF];
            }
        }

        m_accessCycle = cycle;

        return ReadByteSlow (address);
    }

    Word         ReadWord      (Word address, Byte cycle)
    {
        Byte  lo = ReadByte (address, cycle);
        Byte  hi = ReadByte (static_cast<Word> (address + 1), static_cast<Byte> (cycle + 1));

        return static_cast<Word> (lo | (hi << 8));
    }

    void         WriteByte     (Word address, Byte value, Byte cycle)
    {
        m_accessCycle = cycle;
        WriteByte (address, value);
    }

    // The 6502 accesses memory on every cycle, and the result of some accesses
    // is not used. Only a device can detect one, so an access to a page of RAM
    // or ROM is skipped. A watched page is null in the read table, so the test
    // uses the table that has the mapped pages, and a watchpoint on RAM doesn't
    // stop for an unused access.
    //
    // The accesses modeled are the ones at an instruction's effective address,
    // or in the same page when its high byte is not corrected yet. The unused
    // reads of the instruction bytes, the stack and page zero are not, since
    // those are RAM or ROM.
    bool         IsDirectPage  (Word address) const
    {
        Byte * const *  pages = (m_tracePeekPages != nullptr) ? m_tracePeekPages : m_readPages;

        return pages != nullptr && pages[address >> 8] != nullptr;
    }

    void         ReadUnused    (Word address, Byte cycle)
    {
        if (!IsDirectPage (address) && !m_isUnusedSkipped)
        {
            m_accessCycle = cycle;
            ReadByteSlow (address);
        }
    }

    void         WriteUnused   (Word address, Byte value, Byte cycle)
    {
        if (!IsDirectPage (address) && !m_isUnusedSkipped)
        {
            WriteByte (address, value, cycle);
        }
    }

    Byte         ReadForModify (Word address);

    // The last cycle of the current instruction, once its cost is known.
    Byte         GetLastCycle  () const { return static_cast<Byte> (m_lastCycles - 1); }

    virtual void WriteByte     (Word address, Byte value);
    virtual void WriteWord     (Word address, Word value);

    // A push's write while the watched fetches go to a buffer, apart from
    // WriteByte so that a derived CPU can store it without reporting it to
    // a watch on the stack page that is for stores.
    virtual void WritePushed   (Word address, Byte value) { WriteByte (address, value); }

    virtual Byte ReadByteSlow  (Word address);

    //  A fetch flag for each byte a page maps, by page; null where none. The
    //  table is set by a CPU on a bus that has the flags, and a flag is set at
    //  each opcode fetch.
    Byte * const *  m_fetchTable = nullptr;
    virtual Word ReadWord      (Word address);

    void InitializeInstructionSet ();
    


protected:
    static constexpr size_t memSize      = 64 * 1024;
    static constexpr size_t stackAddress = 0x0100;
    static constexpr Word   nmiVector    = 0xFFFA;
    static constexpr Word   resVector    = 0xFFFC;
    static constexpr Word   irqVector    = 0xFFFE;

    // The cycle of an access, for the ones that are the same in every
    // instruction of an addressing mode or operation.
    static constexpr Byte   kOpcodeCycle           = 0;
    static constexpr Byte   kOperandCycle          = 1;
    static constexpr Byte   kZpPointerCycle        = 2;     // (zp),Y and (zp)
    static constexpr Byte   kIndexedPointerCycle   = 3;     // (zp,X) and JMP (abs)
    static constexpr Byte   kCmosPointerCycle      = 4;     // the 65C02's JMP (abs,X)
    static constexpr Byte   kBitBranchTestCycle    = 3;     // BBRn and BBSn
    static constexpr Byte   kBitBranchOffsetCycle  = 4;
    static constexpr Byte   kPushCycle             = 2;     // PHA, PHP and an interrupt
    static constexpr Byte   kPullCycle             = 3;     // PLA, PLP, RTS and RTI
    static constexpr Byte   kSubroutinePushCycle   = 3;     // JSR
    static constexpr Byte   kSubroutineHighCycle   = 5;
    static constexpr Byte   kVectorCycle           = 5;

    // Heap-allocated to keep the 64 KB 6502 address space off the stack
    // (otherwise every function that stack-allocates a Cpu blows past C6262's
    // 16 KB frame-size threshold during code analysis).
    std::vector<Byte>       memory {std::vector<Byte> (memSize, 0)};

    // Optional read fast-path page table (null on the standalone base CPU). A
    // derived strategy points this at its own 256-entry read-page map so RAM/
    // ROM reads bypass the virtual ReadByteSlow dispatch. Entries update in
    // place on banking changes; the pointer itself is set once at wire-up.
    Byte * const *          m_readPages = nullptr;

    Byte                    SP = 0;
    Word                    PC = 0;
    Byte                    A  = 0;
    Byte                    X  = 0;
    Byte                    Y  = 0;

    CpuStatus               status = {};

protected:
    // Heap-allocated for the same reason as `memory`: keeps the ~10 KB
    // instruction table off the stack of any function holding a Cpu.
    std::vector<Microcode>  instructionSet  {std::vector<Microcode> (256)};
    Byte                    m_lastCycles    = 0;
    Byte                    m_lastPenalties = 0;

    // The address of the last instruction that sent PC somewhere other than
    // the next instruction: a taken branch, a jump, a call, a return or BRK.
    Word                  m_lastBranchFrom = 0;
    bool                  m_hasLastBranch  = false;

    // The cycle of the slow-path access in progress; see ReadByte.
    Byte                  m_accessCycle = 0;

    // The 65C02 makes different unused accesses from the NMOS 6502, and polls
    // for interrupts normally after a taken branch.
    bool                  m_isCmos     = false;

    // Set by an NMOS JAM opcode, which stops the CPU until a reset.
    bool                  m_isJammed   = false;

    static constexpr Byte  kJammedStepCycles = 1;

    static bool IsJamOpcode (Byte opcode);

    // The CPU samples IRQ before the last cycle of an instruction, so the poll
    // after CLI, SEI or PLP uses the I flag from before that instruction.
    // Each of them calls LatchIrqMask before it changes the flag, and the next
    // poll consumes the latched value.
    void LatchIrqMask()
    {
        m_latchedIrqMask   = status.flags.interruptDisable != 0;
        m_isIrqMaskLatched = true;
    }

    bool                  m_isIrqMaskLatched = false;
    bool                  m_latchedIrqMask   = false;

    // Set when the last instruction was an NMOS branch taken within its page,
    // whose only IRQ sample is on its first cycle.
    bool                  m_isIrqSampledEarly = false;

    // Set on a CPU that predicts an instruction's effect, whose list of reads
    // and writes is only of those the instruction is for.
    bool                  m_isUnusedSkipped   = false;

    //  Where it sent PC; unknown after loading a state from a build without it.
    Word                  m_lastBranchTo    = 0;
    bool                  m_hasLastBranchTo = false;

    Word                  m_instructionStart = 0;

    // Set by a core with the Apple ///'s extended addressing. Its hardware
    // latches the extension byte on any zero page read: an absolute
    // instruction running in zero page reads its operand's high byte there,
    // and its data access is resolved as an indirect one is, with that byte's
    // offset. StepOne selects the step compiled for it.
    bool                  m_hasExtendedAddressing = false;

    // The instruction's data access is redirected; see ResolveExtendedIndirect.
    bool                  m_isExtendedAccess      = false;

public:
    // The penalty kinds the last instruction paid, one bit each, each worth one
    // cycle already counted in m_lastCycles. The profiler subtracts them to find
    // the base cost and bills them to their own buckets.
    static constexpr Byte  kPenaltyPageCross   = 0x01;
    static constexpr Byte  kPenaltyBranchTaken = 0x02;
    static constexpr Byte  kPenaltyBranchCross = 0x04;

protected:
    // The trace reads mnemonics from instructionSet, which is declared
    // above it so it is constructed first.
    CpuFetchObservers        m_fetchObservers;
    CpuTrace                 m_trace;

    // Where TracePush reads the operand bytes: a derived CPU whose read
    // table can be unpublished page by page (a watched bus) points it at a
    // table that always has the mapped pages. Null means the read table.
    Byte * const *           m_tracePeekPages   = nullptr;

    // Last, so the fields every instruction uses stay together.
    Byte                     m_lowestSp         = 0xFF;

    // Forced inline: it runs once per instruction while a fetch is observed.
    __forceinline void ObserveFetch (Byte opcode)
    {
        m_fetchObservers.ObserveWatch (opcode, PC, SP);

        if (m_trace.IsEnabled())
        {
            TracePush (opcode);
        }

        m_fetchObservers.ObserveSink (opcode, PC);
    }

    void TracePush (Byte opcode);

    // An interrupt about to be taken: its trace entry, and the mark for the
    // handler's first instruction.
    __forceinline void ObserveInterrupt (Byte kind)
    {
        if (m_trace.IsEnabled())
        {
            TracePushInterrupt (kind);
        }
    }

    void TracePushInterrupt (Byte kind);

    // Side-effect-free read for the trace, routed through the same read-page
    // table the fetch uses so operands come from the bank that executed.
    Byte  PeekForTrace (Word address) const;
};
