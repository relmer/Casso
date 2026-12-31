#pragma once

#include "Debugger/CallStack.h"
#include "Debugger/DebugMemoryImage.h"
#include "Debugger/HeatTypes.h"
#include "Debugger/IDebugTarget.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebugViewCapture
//
//  What the debugger's panes read from the machine, copied at one moment on
//  the machine's thread so the panes can be built on any other: the
//  registers, the clocks and beam, the 64K the CPU sees, the memory spaces,
//  the soft switches, the window of the instruction trace a pane shows, and
//  the call record.
//  Take does only copying, so the machine's thread spends microseconds on it.
//
////////////////////////////////////////////////////////////////////////////////

struct DebugViewCapture
{
    //  The Z80 of a machine that has one. An exclusive one's memory is
    //  `memory` at other addresses, so only a Premium SoftCard IIe's is copied.
    struct Z80State
    {
        Z80Registers       registers;
        DebugProcessor     next        = DebugProcessor::M6502;
        bool               isExclusive = false;
        std::vector<Byte>  memory;
    };

    Cpu6502Registers                                 registers        = {};
    std::vector<DebugMachineRegister>                machineRegisters;
    uint64_t                                         cycleCount       = 0;
    VideoPosition                                    video;
    Byte                                             lastPenalties    = 0;
    std::optional<Word>                              lastBranch;
    std::optional<Word>                              lastBranchTo;
    DebugCpuKind                                     cpuKind          = DebugCpuKind::M6502;
    const Microcode                                * instructionSet   = nullptr;   // into instructionTable
    std::shared_ptr<const std::vector<Microcode>>    instructionTable;   // a copy, so a build outlives the CPU
    DebugMachineInfo                                 machineInfo;
    bool                                             isKeyPending     = false;
    std::vector<SoftSwitch>                          softSwitches;
    HeatUnwrittenStatus                              unwrittenStatus;
    DebugMemoryImage                                 memory;
    std::vector<DebugSpaceImage>                     spaces;             // none on a machine without them
    std::vector<DebugAddress>                        currentView;        // the resolved address of each kViewBlockBytes, on a machine with spaces

    //  Whether the machine has inline calls to disassemble, as the Apple ///'s
    //  SOS calls are, and the bank and address of the access at the PC.
    bool                                             hasInlineCalls   = false;
    std::optional<DebugAddress>                      stopAccess;
    std::optional<Z80State>                          z80;

    std::vector<std::pair<int, DebugDiskState>>  diskStates;   // each Disk II card's bay and state, the main card's first

    bool                      isTraceOn      = false;
    size_t                    traceSize      = 0;
    size_t                    traceFirst     = 0;
    std::vector<TraceRecord>  trace;

    CallRecord                callRecord;

    static constexpr size_t  kViewBlockBytes = 0x10;   // one block is in one space on every machine

    //  Copies everything above from target, and count trace entries from
    //  traceFirst, cut at the end of the trace.
    static void  Take (const IDebugTarget  & target,
                       const CallRecord    & callRecord,
                       size_t                traceFirst,
                       size_t                traceCount,
                       DebugViewCapture    & out);

    static std::optional<Z80State>  TakeZ80 (const IDebugTarget & target);

    //  A copy of the live CPU's instruction set, shared with the last copy
    //  while the set is the same.
    static std::shared_ptr<const std::vector<Microcode>>  ShareInstructionSet (const Microcode * live);
};
