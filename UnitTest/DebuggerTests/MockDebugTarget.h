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
    bool                     isCardRamMapped  = false;   // RAM at $D000-$FFFF, as a language card has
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
    std::optional<DebugDiskState>      diskState;          // the Disk II card, where a test sets one
    std::map<Byte, std::vector<Byte>>  banks;              // an Apple ///'s switched banks, where a test has them; `memory` is then its system bank
    std::optional<Byte>                selectedBank;       // by TrySelectMemorySpace
    std::optional<Byte>                mappedBank;         // the bank the switched region resolves to, where a test sets one

    //  A Z80 card, on a machine that has one. Its 64 KB is an array apart from
    //  memory, as a Premium SoftCard IIe's is.
    bool                           hasZ80         = false;
    bool                           isZ80Exclusive = true;
    bool                           isZ80Selected  = false;
    DebugProcessor                 nextProcessor  = DebugProcessor::M6502;
    Z80Registers                   z80Registers;
    std::vector<Byte>              z80Memory      = std::vector<Byte> (0x10000, 0);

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
    size_t                   traceWindow      = SIZE_MAX;
    uint64_t                 traceOrigin      = 0;      // the entries gone from the front of trace
    size_t                   syntheticTrace   = 0;      // when set, the trace has this many entries, entry i at cycle i, in place of trace
    mutable int              traceNowReads    = 0;      // GetTraceWindowNow's calls

    std::vector<const IDiagnosticsProvider *>  diagnosticsProviders;

    Cpu6502Registers  GetRegisters () const override                         { return registers; }
    void              SetRegisters (const Cpu6502Registers & value) override { registers = value; }

    bool            HasZ80           () const override                       { return hasZ80; }
    bool            IsZ80Exclusive   () const override                       { return isZ80Exclusive; }
    DebugProcessor  GetNextProcessor () const override                      { return nextProcessor; }
    Z80Registers    GetZ80Registers  () const override                       { return z80Registers; }
    void            SetZ80Registers  (const Z80Registers & value) override   { z80Registers = value; }
    bool            TryPeekZ80       (Word address, Byte & value) const override { value = z80Memory[address]; return hasZ80; }

    bool TryPeek (Word address, Byte & value) const override
    {
        if (isZ80Selected)
        {
            return TryPeekZ80 (address, value);
        }

        if (address >= kIoFirst && address <= kIoLast)
        {
            return false;
        }

        if (IsBanked (address))
        {
            return TryPeek (DebugAddress::MakeBank (selectedBank.value_or (*mappedBank), address), value);
        }

        value = IsAux (address) ? auxMemory[address] : memory[address];
        return true;
    }

    bool TryPoke (Word address, Byte value) override
    {
        if (isZ80Selected)
        {
            z80Memory[address] = value;
            return true;
        }

        if (address >= kIoFirst)
        {
            return false;
        }

        if (IsBanked (address))
        {
            return TryPoke (DebugAddress::MakeBank (selectedBank.value_or (*mappedBank), address), value);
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
            return isCardRamMapped ? MemoryRegion::LcBank1 : MemoryRegion::Rom;
        }

        if (IsAux (address) || (address >= auxFirst && address <= auxLast))
        {
            return MemoryRegion::AuxRam;
        }

        return (address >= kIoFirst && address <= kIoLast) ? MemoryRegion::Io : MemoryRegion::MainRam;
    }

    bool IsAux    (Word address) const { return isAuxSelected && address < kIoFirst; }
    bool IsBanked (Word address) const { return !banks.empty() && DebugAddress (address).IsInBankedRegion(); }

    void GetMemorySpaces (std::vector<DebugMemorySpace> & out) const override
    {
        out = spaces;

        if (hasZ80)
        {
            out.push_back ({ DebugMemorySpace::kpszZ80,   0x0000, 0xFFFF });
            out.push_back ({ DebugMemorySpace::kpszM6502, 0x0000, 0xFFFF });
        }
    }

    //  A machine with banks has a copy of each space, which a capture reads
    //  to find out whether to store what each address is mapped to.
    void TakeSpaceImages (std::vector<DebugSpaceImage> & images) const override
    {
        images.clear();

        if (mappedBank.has_value())
        {
            images.emplace_back();
        }
    }

    DebugAddress ResolveCurrentView (Word address) const override
    {
        bool  isBanked = mappedBank.has_value() && DebugAddress (address).IsInBankedRegion();



        if (isBanked)
        {
            return DebugAddress::MakeBank (*mappedBank, address);
        }

        return banks.empty() ? DebugAddress (address) : DebugAddress::MakeSystem (address);
    }

    void GetMachineRegisters (std::vector<DebugMachineRegister> & out) const override { out = machineRegisters; }

    void SetRegisterChangeSink (IRegisterChangeSink * sink) override { registerSink = sink; }

    Byte * GetBankCell (const DebugAddress & address) const
    {
        auto  found = banks.find (address.GetBank());



        if (address.GetSpace() == DebugAddressSpace::System)
        {
            return const_cast<Byte *> (&memory[address.GetAddress()]);
        }

        return (found != banks.end() && address.IsInBankedRegion()) ? const_cast<Byte *> (&found->second[address.GetAddress() - DebugAddress::kFirstBanked]) : nullptr;
    }

    bool TryPoke (const DebugAddress & address, Byte value) override
    {
        Byte  * cell = (banks.empty() || address.IsCurrentView()) ? nullptr : GetBankCell (address);



        if (cell != nullptr)
        {
            *cell = value;
        }

        return cell != nullptr || (address.IsCurrentView() && TryPoke (address.GetAddress(), value));
    }

    bool TryPeek (const DebugAddress & address, Byte & value) const override
    {
        if (!banks.empty() && !address.IsCurrentView())
        {
            const Byte  * cell = GetBankCell (address);



            value = (cell != nullptr) ? *cell : (Byte) 0;
            return cell != nullptr;
        }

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
        std::vector<DebugMemorySpace>  known;



        spaceSelections.push_back (word);
        GetMemorySpaces (known);
        isAuxSelected = (word == "AUX");
        isZ80Selected = hasZ80 && word == DebugMemorySpace::kpszZ80;
        selectedBank.reset();

        for (const auto & [bank, bytes] : banks)
        {
            if (word == DebugAddress::MakeBank (bank, 0).GetWord())
            {
                selectedBank = bank;
                return true;
            }
        }

        return word.empty() || std::ranges::any_of (known, [&] (const DebugMemorySpace & space) { return space.word == word; });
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
    bool                TryGetDiskState        (int, DebugDiskState & state) const override { state = diskState.value_or (state); return diskState.has_value(); }
    void                InjectKey              (Byte key) override  { injectedKeys.push_back (key); keyPending = true; }
    bool                IsKeyPending           () const override    { return keyPending; }

    void              SetTraceOn        (bool on) override   { traceOn = on; }
    bool              IsTraceOn         () const override    { return traceOn; }
    bool              HasTraceHistory   () const override    { return traceHistory; }
    void              ClearTrace        () override          { traceOn = false; trace.clear(); ++traceClears; }
    size_t            GetTraceSize      () const override    { return (syntheticTrace != 0) ? syntheticTrace : trace.size(); }

    size_t            GetTraceWindowLength () const override { return std::min (traceWindow, trace.size()); }
    uint64_t          GetTraceOrigin       () const override { return traceOrigin; }

    void GetTraceWindowNow (size_t first, size_t count, std::vector<TraceRecord> & entries) const override
    {
        traceNowReads++;
        GetTraceWindow (first, count, entries);
    }

    void GetTraceWindow (size_t first, size_t count, std::vector<TraceRecord> & entries) const override
    {
        entries.clear();

        for (size_t index = first; index < syntheticTrace && index - first < count; index++)
        {
            entries.emplace_back();
            entries.back().cycles = index;
        }

        for (size_t index = first; index < trace.size() && index - first < count; index++)
        {
            entries.push_back (trace[index]);
        }
    }

    //  A trace search over trace, done at once unless traceSearchHeld keeps
    //  it running.
    TraceSearchStatus  traceSearch;
    size_t             traceSearchIndex   = 0;
    bool               traceSearchHeld    = false;
    bool               traceSearchIdle    = false;    // with traceSearchHeld, nothing is searched
    bool               traceHistory       = false;
    int                traceSearchCancels = 0;

    //  Called on each poll, as a window's Escape would arrive mid-search.
    std::function<void()>  onTraceSearchPoll;

    void StartTraceSearch (size_t first, bool isForward, const TraceMatchFn & matches) override
    {
        TraceMatchFn  copy = matches;   // as a search thread has
        size_t        step = 0;
        size_t        size = trace.size();

        traceSearch          = TraceSearchStatus();
        traceSearch.outcome  = TraceSearchOutcome::NotFound;
        traceSearch.total    = isForward ? size - std::min (first, size) : std::min (first, size);

        for (step = 0; step < traceSearch.total; step++)
        {
            size_t  index = isForward ? first + step : first - 1 - step;

            if (copy (trace[index]))
            {
                traceSearch.outcome = TraceSearchOutcome::Found;
                traceSearch.cycle   = trace[index].cycles;
                traceSearchIndex    = index;
                break;
            }
        }

        traceSearch.searched = step;

        if (traceSearchHeld)
        {
            traceSearch.outcome  = TraceSearchOutcome::Running;
            traceSearch.searched = traceSearch.total / 2;
            traceSearch.reached  = trace.empty() ? 0 : trace[size / 2].cycles;
        }

        if (traceSearchHeld && traceSearchIdle)
        {
            traceSearch.searched = 0;
            traceSearch.reached  = 0;
        }
    }

    void PollTraceSearch (TraceSearchStatus & outStatus, size_t & outIndex) override
    {
        if (onTraceSearchPoll)
        {
            onTraceSearchPoll();
        }

        outStatus = traceSearch;
        outIndex  = traceSearchIndex;
    }

    void CancelTraceSearch () override                                             { ++traceSearchCancels; traceSearch.outcome = TraceSearchOutcome::Canceled; }

    std::vector<const IDiagnosticsProvider *>  GetDiagnosticsProviders () const override { return diagnosticsProviders; }

    //  The disks in the drives. A change to them needs a new stamp.
    std::vector<DebugMountedDisk>  mountedDisks;
    uint64_t                       mountedDisksStamp = 0;

    uint64_t  GetMountedDisksStamp () const override                                           { return mountedDisksStamp; }
    void      ReadMountedDisks     (std::vector<DebugMountedDisk> & outDisks) const override   { outDisks = mountedDisks; }

    void Stop (const StopEvent & stop)
    {
        if (observer != nullptr)
        {
            observer->OnStopped (stop);
        }
    }
};
