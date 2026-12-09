#pragma once

#include "Debugger/IDebugTarget.h"
#include "Debugger/IRegisterChangeSink.h"
#include "Debugger/IRunObserver.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MockDebugTarget
//
//  An in-memory 64 KB machine for session tests. $C000-$C0FF is unreadable
//  I/O and $D000-$FFFF is read-only ROM. Every hook, mask, run and pause
//  request is recorded, and Stop delivers a stop to the observer as a real
//  target would.
//
////////////////////////////////////////////////////////////////////////////////

class MockDebugTarget : public IDebugTarget
{
public:
    static constexpr Word  kIoFirst  = 0xC000;
    static constexpr Word  kIoLast   = 0xC0FF;
    static constexpr Word  kRomFirst = 0xD000;

    Cpu6502Registers         registers        = { 0x0300, 0, 0, 0, 0xFF, 0x30 };
    std::vector<Byte>        memory           = std::vector<Byte> (0x10000, 0);
    std::vector<SoftSwitch>  softSwitches;
    int                      expansionRomSlot = -1;
    Word                     auxFirst         = 1;   // the span GetRegion reports as aux RAM; empty by default
    Word                     auxLast          = 0;
    const Microcode        * instructionSet   = nullptr;
    DebugCpuKind             cpuKind          = DebugCpuKind::M65C02;
    DebugMachineInfo         machineInfo      = { "Apple //e Enhanced", "", {} };
    VideoPosition            videoPosition;
    uint64_t                 cycleCount       = 0;
    Byte                     lastPenalties    = 0;
    std::optional<Word>      lastBranch;
    std::optional<Word>      lastBranchTo;
    bool                     keyPending       = false;

    std::vector<Byte>              auxMemory     = std::vector<Byte> (0xC000, 0);   // what an AUX prefix reads
    std::vector<DebugMemorySpace>  spaces;                                      // MAIN and AUX where a test lists them
    bool                           isAuxSelected = false;
    std::vector<std::string>       spaceSelections;
    mutable std::vector<char>      disassemblySeparators;

    std::vector<DebugMachineRegister>  machineRegisters;   // E, B and Z where a test lists them
    Byte                               spaceByte = 0x5A;   // what every byte of a listed space reads
    std::optional<Byte>                mappedBank;         // the bank the switched region resolves to, where a test sets one

    IRunObserver           * observer         = nullptr;
    IRegisterChangeSink    * registerSink     = nullptr;   // the register change listener the session attached
    DebugHook              * stopConditions   = nullptr;
    bool                     hookInstalled    = false;
    const bool             * watchedOpcodes   = nullptr;
    int                      hookChanges      = 0;
    WatchedPages             watchedPages     = {};
    int                      maskChanges      = 0;
    IWatchSink             * watchSink        = nullptr;
    std::vector<RunRequest>  runs;
    HRESULT                  startRunResult   = S_OK;

    //  Called inside StartRun, as a target that runs to the stop before it
    //  returns calls the session.
    std::function<void (const RunRequest &)>  onStartRun;

    int                      pauseRequests    = 0;
    std::vector<Byte>        injectedKeys;
    std::vector<Word>        ioReads;
    std::vector<Word>        ioWrites;
    bool                     traceOn          = false;
    std::vector<TraceRecord> trace;
    int                      traceClears      = 0;

    std::vector<const IDiagnosticsProvider *>  diagnosticsProviders;

    Cpu6502Registers  GetRegisters () const override                         { return registers; }
    void              SetRegisters (const Cpu6502Registers & value) override { registers = value; }

    bool TryPeek (Word address, Byte & value) const override
    {
        if (address >= kIoFirst && address <= kIoLast)
        {
            return false;
        }

        value = IsAux (address) ? auxMemory[address] : memory[address];
        return true;
    }

    bool TryPoke (Word address, Byte value) override
    {
        if (address >= kIoFirst)
        {
            return false;
        }

        (IsAux (address) ? auxMemory[address] : memory[address]) = value;
        return true;
    }

    //  RAM and ROM alike are one array here, so a patch is a store anywhere
    //  outside the I/O page.
    bool TryPatch (Word address, Byte value) override
    {
        if (address >= kIoFirst && address <= kIoLast)
        {
            return false;
        }

        memory[address] = value;
        return true;
    }

    MemoryRegion GetRegion (Word address) const override
    {
        if (address >= kRomFirst)
        {
            return MemoryRegion::Rom;
        }

        if (IsAux (address) || (address >= auxFirst && address <= auxLast))
        {
            return MemoryRegion::AuxRam;
        }

        return (address >= kIoFirst && address <= kIoLast) ? MemoryRegion::Io : MemoryRegion::MainRam;
    }

    bool IsAux (Word address) const { return isAuxSelected && address < kIoFirst; }

    void GetMemorySpaces (std::vector<DebugMemorySpace> & out) const override { out = spaces; }

    DebugAddress ResolveCurrentView (Word address) const override
    {
        bool  isBanked = mappedBank.has_value() && DebugAddress (address).IsInBankedRegion();



        return isBanked ? DebugAddress::MakeBank (*mappedBank, address) : DebugAddress (address);
    }

    void GetMachineRegisters (std::vector<DebugMachineRegister> & out) const override { out = machineRegisters; }

    void SetRegisterChangeSink (IRegisterChangeSink * sink) override { registerSink = sink; }

    bool TryPeek (const DebugAddress & address, Byte & value) const override
    {
        value = spaceByte;
        return address.IsCurrentView() ? TryPeek (address.GetAddress(), value) : !spaces.empty();
    }

    bool TrySetMachineRegister (const std::string & name, Byte value) override
    {
        for (DebugMachineRegister & reg : machineRegisters)
        {
            if (reg.name == name)
            {
                reg.value = value;
                return true;
            }
        }

        return false;
    }

    bool TrySelectMemorySpace (const std::string & word) override
    {
        spaceSelections.push_back (word);
        isAuxSelected = (word == "AUX");
        return word.empty() || std::ranges::any_of (spaces, [&] (const DebugMemorySpace & space) { return space.word == word; });
    }

    const IDisassemblyMachine * GetDisassemblyMachine (bool, char separator) const override { disassemblySeparators.push_back (separator); return nullptr; }

    Byte ReadIo  (Word address) override             { ioReads.push_back (address); return 0; }
    void WriteIo (Word address, Byte) override       { ioWrites.push_back (address); }

    void  GetSoftSwitches        (std::vector<SoftSwitch> & switches) const override { switches = softSwitches; }
    bool  TryGetExpansionRomSlot (int & slot) const override { slot = expansionRomSlot; return expansionRomSlot >= 0; }

    void     SetRunObserver    (IRunObserver * value) override         { observer = value; }
    HRESULT  StartRun          (const RunRequest & request) override   { runs.push_back (request); if (onStartRun) { onStartRun (request); } return startRunResult; }
    void     RequestPause      () override                             { ++pauseRequests; }
    void     SetHookInstalled  (bool installed) override               { hookInstalled = installed; ++hookChanges; }
    void     SetOpcodeWatch    (const bool * opcodes, IOpcodeWatcher *) override { watchedOpcodes = opcodes; }
    void     SetStopConditions (DebugHook * conditions) override      { stopConditions = conditions; }
    void     SetWatchedPages   (const WatchedPages & pages) override   { watchedPages = pages; ++maskChanges; }
    void     SetWatchSink      (IWatchSink * sink) override            { watchSink = sink; }

    VideoPosition       GetVideoPosition       () const override    { return videoPosition; }
    uint64_t            GetCycleCount          () const override    { return cycleCount; }
    Byte                GetLastPenalties       () const override    { return lastPenalties; }
    bool                TryGetLastBranch       (Word & from) const override { from = lastBranch.value_or (0); return lastBranch.has_value(); }
    bool                TryGetLastBranchTarget (Word & to) const override { to = lastBranchTo.value_or (0); return lastBranchTo.has_value(); }
    DebugCpuKind        GetCpuKind             () const override    { return cpuKind; }
    const Microcode   * GetInstructionSet      () const override    { return instructionSet; }
    DebugMachineInfo    GetMachineInfo         () const override    { return machineInfo; }
    void                InjectKey              (Byte key) override  { injectedKeys.push_back (key); keyPending = true; }
    bool                IsKeyPending           () const override    { return keyPending; }

    void              SetTraceOn        (bool on) override   { traceOn = on; }
    bool              IsTraceOn         () const override    { return traceOn; }
    void              ClearTrace        () override          { traceOn = false; trace.clear(); ++traceClears; }
    size_t            GetTraceSize      () const override    { return trace.size(); }

    void GetTraceWindow (size_t first, size_t count, std::vector<TraceRecord> & entries) const override
    {
        entries.clear();

        for (size_t index = first; index < trace.size() && index - first < count; index++)
        {
            entries.push_back (trace[index]);
        }
    }

    std::vector<const IDiagnosticsProvider *>  GetDiagnosticsProviders () const override { return diagnosticsProviders; }

    void Stop (const StopEvent & stop)
    {
        if (observer != nullptr)
        {
            observer->OnStopped (stop);
        }
    }
};
