#pragma once

#include "CpuStatus.h"
#include "Microcode.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CpuTraceStep
//
//  One traced instruction: its address, its opcode and the stack pointer
//  before it ran.
//
////////////////////////////////////////////////////////////////////////////////

struct CpuTraceStep
{
    Word  pc     = 0;
    Byte  opcode = 0;
    Byte  sp     = 0;
};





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
    const Microcode &   GetMicrocode      (Byte opcode) const { return instructionSet[opcode]; }
    const Microcode *   GetInstructionSet () const            { return instructionSet.data (); }

    void          StepOne                  ();
    bool          IsJammed                 () const                   { return m_isJammed; }
    Byte          GetLastInstructionCycles () const                   { return m_lastCycles; }
    Byte          PeekByte                 (Word address) const       { return memory[address]; }
    void          PokeByte                 (Word address, Byte value) { memory[address] = value; }
    Word          PeekWord                 (Word address) const       { return memory[address] | (memory[(Word) (address + 1)] << 8); }
    const Byte  * GetMemory                () const                   { return memory.data (); }

    // Load a raw binary file into memory at the specified address.
    // E_INVALIDARG if the file cannot be opened, or if the image does not fit
    // within the 64 KB address space starting at `address`; E_FAIL if the read
    // itself goes bad. On failure, memory contents are left unchanged.
    HRESULT LoadBinary (const std::string & filename, Word address);

    // Stream-based overload. Reads all remaining bytes from `stream` into
    // memory starting at `address`. Used directly by unit tests to avoid
    // touching the filesystem; the filename overload is a thin wrapper.
    HRESULT LoadBinary (std::istream & stream, Word address);

protected:
    struct OperandInfo
    {
        Word location;
        Word effectiveAddress;
        Word operand;
    };

    void PrintSingleStepInfo           (Word initialPC, Byte opcode, const OperandInfo & operandInfo);
    void PrintOperandAndComment        (Byte opcode, const OperandInfo & operandInfo);
    void PrintOperandBytes             (Word initialPC, Byte opcode);
    static bool ReadsTarget            (const Microcode & microcode);
    void FetchOperand                  (const Microcode & microcode, OperandInfo & operandInfo);
    void FetchOperandAbsoluteX       (Cpu::OperandInfo & operandInfo);
    void FetchOperandAbsoluteY         (Cpu::OperandInfo & operandInfo);
    void FetchOperandZeroPageX         (Cpu::OperandInfo & operandInfo);
    void FetchOperandZeroPageY         (Cpu::OperandInfo & operandInfo);
    void FetchOperandZeroPageIndirectY (Cpu::OperandInfo & operandInfo);
    void FetchOperandAbsolute          (Cpu::OperandInfo & operandInfo);
    void FetchOperandImmediate         (Cpu::OperandInfo & operandInfo);
    void FetchOperandJumpAbsolute      (Cpu::OperandInfo & operandInfo);
    void FetchOperandJumpIndirect      (Cpu::OperandInfo & operandInfo);
    void FetchOperandRelative          (Cpu::OperandInfo & operandInfo);
    void FetchOperandZeroPage          (Cpu::OperandInfo & operandInfo);
    void FetchOperandZeroPageXIndirect (Cpu::OperandInfo & operandInfo);

    // 65C02 addressing-mode fetches. Selected purely by the CMOS instruction
    // table; the NMOS table never references them, so NMOS decode is unchanged.
    // FetchOperandJumpIndirectCmos is the page-boundary-correct JMP ($xxFF).
    void FetchOperandZeroPageIndirect  (Cpu::OperandInfo & operandInfo);
    void FetchOperandAbsoluteXIndirect (Cpu::OperandInfo & operandInfo);
    void FetchOperandZeroPageRelative  (Cpu::OperandInfo & operandInfo);
    void FetchOperandJumpIndirectCmos  (Cpu::OperandInfo & operandInfo);

    void ExecuteInstruction            (const Microcode & microcode, const OperandInfo & operandInfo);

    // Stack operations
    void PushByte (Byte value);
    void PushWord (Word value);
    Byte PopByte  ();
    Word PopWord  ();

    // Memory operations. ReadByte is a non-virtual inline fast path: any page
    // with a non-null page-table entry (RAM $0000-$BFFF and, once the language
    // card wires them, ROM/LC RAM $D000-$FFFF) hits the table directly with no
    // indirect call -- the overwhelming majority of reads (instruction fetches
    // and most operands). Null pages -- I/O ($C000-$CFFF) and any unmapped
    // region -- fall through the virtual ReadByteSlow hook, which a derived
    // strategy (MemoryBusCpu) overrides to route through the emulator bus.
    // m_readPages is null on the standalone base CPU, so it always takes the
    // slow path into memory[].
    virtual void WriteByte     (Word address, Byte value);
    virtual void WriteWord     (Word address, Word value);
    Byte         ReadByte      (Word address)
    {
        if (m_readPages != nullptr)
        {
            Byte * page = m_readPages[address >> 8];

            if (page != nullptr)
            {
                return page[address & 0xFF];
            }
        }

        return ReadByteSlow (address);
    }

    virtual Byte ReadByteSlow  (Word address);
    virtual Word ReadWord      (Word address);

    void InitializeInstructionSet ();

    void InitializeGroup00 ();
    void InitializeGroup01 ();
    void InitializeGroup10 ();
    void InitializeMisc ();
    void InitializeUndocumented ();

    void CreateInstruction (uint32_t                        addressingModeMax, 
                            const char              * const instructionName[], 
                            Byte                            opcode, 
                            Byte                            addressingModeFlags, 
                            Byte                            group, 
                            Microcode::Operation            operation, 
                            Byte                    *       pSourceRegister,
                            Byte                    *       pDestinationRegister);
    


protected:
    static constexpr size_t memSize      = 64 * 1024;
    static constexpr size_t stackAddress = 0x0100;
    static constexpr Word   nmiVector    = 0xFFFA;
    static constexpr Word   resVector    = 0xFFFC;
    static constexpr Word   irqVector    = 0xFFFE;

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
    std::vector<Microcode> instructionSet {std::vector<Microcode> (256)};
    Byte                  m_lastCycles = 0;

    // Set by an NMOS JAM opcode, which stops the CPU until a reset.
    bool                  m_isJammed   = false;

    static constexpr Byte  kJammedStepCycles = 1;

    static bool IsJamOpcode (Byte opcode);

    // Circular trace of recent instructions for post-mortem debugging.
    // Runtime-gated by m_traceEnabled and allocated only when tracing is
    // on, so it costs one predicted branch per step when disabled and is
    // available in every build config (driven by the --trace switch). In
    // Debug a small look-back ring is auto-enabled at construction so the
    // illegal-opcode stderr dump keeps working without --trace.
    struct TraceEntry
    {
        Word    pc;
        Byte    opcode;
        Byte    op1;    // operand byte at PC+1 (raw RAM backing; exact for
        Byte    op2;    // $0000-$BFFF, approximate for ROM/banked regions)
        Byte    a;
        Byte    x;
        Byte    y;
        Byte    sp;
        Byte    p;
        Byte    intr;   // kTraceIntr*: this instruction is a handler entry
    };

    static constexpr size_t  kTraceDefaultLookback = 256;

    // Interrupt-dispatch tags for the trace. The dispatch path stamps the
    // pending kind before the vector is taken; the next TracePush moves it
    // onto that entry (the handler's first instruction). This lets the dump
    // flag interrupt entries and summarize the rate -- an interrupt storm
    // (stuck IRQ line, unacknowledged source, ISR that never returns) is
    // otherwise invisible in a flat instruction trace.
    static constexpr Byte    kTraceIntrNone = 0;
    static constexpr Byte    kTraceIntrIrq  = 1;
    static constexpr Byte    kTraceIntrNmi  = 2;

    std::vector<TraceEntry>  m_trace;   // sized by EnableTrace
    size_t                   m_traceCapacity    = 0;
    size_t                   m_traceHead        = 0;   // next slot to write
    uint64_t                 m_traceCount       = 0;   // total entries pushed
    bool                     m_traceEnabled     = false;
    Byte                     m_pendingTraceIntr = kTraceIntrNone;

    // Called from the interrupt-dispatch path just before the vector is taken.
    // Cheap no-op while tracing is off (the common case).
    void MarkTraceInterrupt (Byte kind) { if (m_traceEnabled) m_pendingTraceIntr = kind; }

public:
    // Enable execution tracing with the given ring capacity (in entries).
    // Allocates the buffer and resets head/count. A capacity of 0 disables
    // tracing and frees the buffer.
    void     EnableTrace    (size_t capacity);
    bool     IsTraceEnabled () const { return m_traceEnabled; }
    void     GetTracePcs    (std::vector<Word> & outPcs) const;
    void     GetTraceSteps  (std::vector<CpuTraceStep> & outSteps) const;
    uint64_t GetTraceCount  () const { return m_traceCount; }

    // Write the recorded ring to a text file, oldest-first. `onProgress`
    // (may be empty) is invoked periodically with (entriesWritten,
    // totalEntries) so a UI can show progress. Returns true on success.
    // CassoCore stays UI-free; the caller owns any progress dialog.
    // `preamble` is written under the title line as given.
    HRESULT  DumpTraceToFile (const std::wstring & path,
                              const std::string  & preamble,
                              const std::function<void (uint64_t, uint64_t)> & onProgress) const;

protected:
    void TracePush    (Byte opcode);

    // Side-effect-free read for the trace, routed through the same read-page
    // table the fetch uses so operands come from the bank that executed.
    Byte PeekForTrace (Word address) const;
    void DumpInstructionTrace (Byte faultOpcode, Word faultPC) const;
};
