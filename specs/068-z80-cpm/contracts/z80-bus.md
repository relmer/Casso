# Contract: Z80 interfaces

## `IZ80Bus` (CassoCore)

What a `CpuZ80` calls for everything outside its registers.

| Method | Meaning |
|---|---|
| `Byte ReadMemory (Word address)` | A memory read. An opcode fetch and a data read are the same call |
| `void WriteMemory (Word address, Byte value)` | A memory write |
| `Byte ReadPort (Word port)` | `IN`. The full 16-bit port address is passed |
| `void WritePort (Word port, Byte value)` | `OUT` |
| `Byte AcknowledgeInterrupt()` | The byte on the bus when a maskable interrupt is accepted |

Rules:

- The Z80 calls these in the order a real Z80 accesses the bus within an instruction.
- The Z80 never accesses memory any other way.
- A bus may change what a later read returns during a write. `Z80Card` does this when a write changes a soft switch.

## `ICpu` on `CpuZ80`

| Method | Meaning |
|---|---|
| `Reset` | The reset state in data-model.md |
| `Step (outCycles)` | One instruction, or one interrupt acceptance. `outCycles` is T-states |
| `SetInterruptLine` | `kMaskable` is level-sensitive INT. `kNonMaskable` is edge-triggered NMI |
| `GetCycleCount` | T-states since reset |

## `IZ80DebugInfo` (CassoCore)

`GetRegisters` returns a `Z80Registers` by value. `SetRegisters` replaces them. Tests use both. Nothing in the running emulator calls `SetRegisters`.

## `ICoprocessor` (CassoEmuCore)

What `MachineHost` steps in place of the 6502.

| Method | Meaning |
|---|---|
| `bool IsActive() const` | True while the coprocessor has the bus |
| `uint32_t Step()` | One instruction. Returns machine cycles, which may be 0 when the T-states so far don't fill a cycle |
| `void Reset()` | Stops the coprocessor and resets it |

Rules:

- `MachineHost::StepOne` calls `IsActive` once per step. When it returns false, the 6502 steps exactly as it does without a coprocessor.
- A step that returns 0 cycles is progress. `RunCycles` must not loop forever on it. At a rate of 2, the remainder guarantees a nonzero return within two steps.
- `IsActive` can change during either processor's step. The change takes effect at the next `StepOne`.
