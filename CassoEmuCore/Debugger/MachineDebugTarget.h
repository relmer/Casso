#pragma once

#include "Debugger/AccessHeatMap.h"
#include "Debugger/DebugMemoryView.h"
#include "Debugger/HeatHistory.h"
#include "Debugger/IDebugTarget.h"
#include "Debugger/RunStopHook.h"
#include "Debugger/TraceController.h"

class Apple3DisassemblyMachine;
class IRunDriver;
class MachineHost;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineDebugTarget
//
//  IDebugTarget over a real machine. Runs execute through the injected
//  IRunDriver, which shares this target's RunStopHook: a synchronous driver
//  for batch mode, the CPU manager's for the emulator.
//
////////////////////////////////////////////////////////////////////////////////

class MachineDebugTarget : public IDebugTarget
{
public:
    explicit MachineDebugTarget (MachineHost & host);
    ~MachineDebugTarget() override;

    void                SetRunDriver      (IRunDriver * driver);
    RunStopHook       & GetRunHook        () { return m_runHook; }

    Cpu6502Registers    GetRegisters      () const override;
    void                SetRegisters      (const Cpu6502Registers & registers) override;

    void                GetMachineRegisters   (std::vector<DebugMachineRegister> & registers) const override;
    bool                TrySetMachineRegister (const std::string & name, Byte value) override;

    bool                HasZ80            () const override;
    bool                IsZ80Exclusive    () const override;
    DebugProcessor      GetNextProcessor  () const override;
    DebugProcessor      GetActiveProcessor() const override;
    Z80Registers        GetZ80Registers   () const override;
    void                SetZ80Registers   (const Z80Registers & registers) override;
    bool                TryPeekZ80        (Word address, Byte & value) const override { return m_view.TryPeekZ80 (address, value); }
    bool                TryGetZ80Address  (Word address, BusAccess access, Word & z80Address) const override;
    bool                TryGet6502Address (Word z80Address, Word & address) const override;

    bool          TryPeek                (Word address, Byte & value) const override;
    bool          TryPeekIo              (Word address, Byte & value) const override;
    bool          TryPeekRom             (Word address, Byte & value) const override;
    bool          TryPoke                (Word address, Byte value) override;
    bool          TryPatch               (Word address, Byte value) override;
    void          NoteHostFile           (const std::wstring & path) override;
    MemoryRegion  GetRegion              (Word address) const override;
    bool          TryPeek                (const DebugAddress & address, Byte & value) const override;
    bool          TryPoke                (const DebugAddress & address, Byte value) override;
    bool          TryPatch               (const DebugAddress & address, Byte value) override;
    bool          TryGetRegion           (const DebugAddress & address, MemoryRegion & region) const override;
    DebugAddress  ResolveCurrentView     (Word address) const override;
    DebugAddress  ResolveSelectedView    (Word address) const override;
    bool          IsApple2Emulation      () const override;
    bool          TryGetPageMap          (DiagnosticsMemoryMap & map) const override;
    void          GetMemorySpaces        (std::vector<DebugMemorySpace> & spaces) const override { m_view.GetSpaces (spaces); }
    bool          TrySelectMemorySpace   (const std::string & word) override                   { return m_view.TrySelectSpace (word); }
    void          TakeMemoryImage        (DebugMemoryImage & image) const override;
    void          TakeSpaceImages        (std::vector<DebugSpaceImage> & images) const override { m_view.CopySpaces (images); }
    Byte          ReadIo                 (Word address) override;
    void          WriteIo                (Word address, Byte value) override;
    void          GetSoftSwitches        (std::vector<SoftSwitch> & switches) const override;
    bool          TryGetExpansionRomSlot (int & slot) const override;

    void     SetRunObserver     (IRunObserver * observer) override;
    HRESULT  StartRun           (const RunRequest & request) override;
    void     RequestPause       () override;
    bool     IsPausePending     () const override;
    void     SetHookInstalled   (bool installed) override;
    void     SetOpcodeWatch     (const bool * opcodes, IOpcodeWatcher * watcher) override;
    void     SetZ80Watcher      (IZ80InstructionWatcher * watcher) override;
    void     SetStopConditions  (DebugHook * conditions) override;
    void     SetWatchedPages    (const WatchedPages & pages) override;
    void     SetWatchedZ80Pages (const WatchedPages & z80Pages, WatchedPages & pages) override;
    void     SetWatchSink       (IWatchSink * sink) override;

    VideoPosition       GetVideoPosition       () const override;
    uint64_t            GetCycleCount          () const override;
    uint64_t            GetHistoryCycleCount   () const override;
    Byte                GetLastPenalties       () const override;
    bool                TryGetLastBranch       (Word & from) const override;
    bool                TryGetLastBranchTarget (Word & to) const override;
    DebugCpuKind        GetCpuKind             () const override;
    const Microcode   * GetInstructionSet      () const override;
    DebugMachineInfo    GetMachineInfo         () const override;
    void                InjectKey              (Byte key) override;
    bool                IsKeyPending           () const override;
    void                SetTraceOn             (bool on) override;
    void                RestartTrace           () override       { m_trace.Restart(); }
    bool                HasTraceHistory        () const override { return m_trace.HasHistory(); }
    bool                IsTraceOn              () const override { return m_trace.IsOn(); }
    void                ClearTrace             () override       { m_trace.Clear(); }
    TapeDeck          * GetTapeDeck            () override;

    std::vector<int>           GetDiskBays           () const override;
    void                       SetDiskEventSink      (int bay, IDisk2EventSink * sink) override;
    void                       SetRegisterChangeSink (IRegisterChangeSink * sink) override;
    bool                       TryGetDiskState       (int bay, DebugDiskState & state) const override;
    const Disk2NibbleRecord  * GetDiskRecord         (int bay) const override;
    uint64_t                   GetMountedDisksStamp  () const override;
    void                       ReadMountedDisks      (std::vector<DebugMountedDisk> & outDisks) const override;
    bool                       PeekDiskNibbles       (int bay, int drive, int count, std::vector<Byte> & nibbles, bool & isRandom) const override;
    Word                       GetInstructionAddress () const override;
    uint64_t                   GetBusCycle           () const override;
    size_t                     GetTraceSize          () const override { return m_trace.GetSize(); }
    bool                       TryFindTraceCycle     (uint64_t cycle, size_t & outIndex) const override { return m_trace.TryFindCycle (cycle, outIndex); }
    void                       GetTraceWindow        (size_t first, size_t count, std::vector<TraceRecord> & entries) const override;
    void                       GetTraceWindowNow     (size_t first, size_t count, std::vector<TraceRecord> & entries) const override { m_trace.GetWindow (first, count, entries, true); }
    size_t                     GetTraceWindowLength  () const override { return m_trace.GetWindowLength(); }
    uint64_t                   GetTraceOrigin        () const override { return m_trace.GetOrigin(); }
    void                       StartTraceSearch      (size_t first, bool isForward, const TraceMatchFn & matches) override;
    void                       PollTraceSearch       (TraceSearchStatus & outStatus, size_t & outIndex) override { m_trace.PollSearch (outStatus, outIndex); }
    void                       CancelTraceSearch     () override { m_trace.CancelSearch(); }

    TraceController   & GetTrace          () { return m_trace; }

    void                    SetHeatMapOn   (bool on) override;
    void                    ClearHeatMap   () override;
    void                    ResetHeatMap   () override                { m_heatHistory.Reset(); }
    void                    SetHeatMapFade (double seconds) override  { m_heat.SetFadeSeconds (seconds); }
    const AccessHeatMap   * FoldHeatMap    () override;

    void                    AttachHistory         (KeyframeStore * keyframes, IHeatRebuilder * rebuilder) override;
    IHistoryObserver      * GetHistoryObserver    () override                   { return &m_heatHistory; }
    void                    NoteHistoryMoved      (bool isInterim) override     { m_heatHistory.OnMoved (isInterim); m_trace.OnHistoryMoved(); }
    void                    SetHeatMapCumulative  (bool isCumulative) override  { m_heatHistory.SetCumulative (isCumulative); }
    bool                    IsHeatMapRebuilding   () const override             { return m_heat.IsOn() && m_heatHistory.IsRebuilding(); }
    void                    SetHeatAccessFinder   (IHeatAccessFinder * finder) override { m_heatHistory.SetAccessFinder (finder); }

    HeatAccessState         LookUpHeatMapAccess   (HeatSpace space, bool isWrite, Word address, HeatLastAccess & outAccess) override;

    void                    SetUnwrittenBreak     (bool isArmed) override;
    bool                    TryGetUnwrittenStop   (HeatUnwrittenRead & outRead) const override  { return m_heat.TryGetUnwrittenStop (outRead); }
    void                    ClearUnwrittenStop    () override                                   { m_heat.ClearUnwrittenStop(); }
    void                    SetUnwrittenIgnore    (const std::vector<std::pair<Word, Word>> & spans) override { m_heat.SetUnwrittenIgnore (spans); }
    HeatUnwrittenStatus     GetUnwrittenStatus    () const override                             { return m_heat.GetUnwrittenStatus(); }

    HeatHistory           & GetHeatHistory        () { return m_heatHistory; }

    static bool             TryConnectHeatMap     (MachineHost & host, AccessHeatMap * map);

    std::vector<const IDiagnosticsProvider *>  GetDiagnosticsProviders () const override;
    std::vector<Word>                          GetMockingboardBases    () const override;
    const IDisassemblyMachine                * GetDisassemblyMachine   (bool isAtStop, char separator) const override;
    bool                                       TryGetStopAccess        (DebugAddress & outAccess) const override;

private:
    static void         ConfigureBankMap  (MachineHost & host, HeatBankMap & bankMap);
    static void         AddNumberedBanks  (MachineHost & host, HeatBankMap & bankMap);
    void                NoteDebuggerWrite (const DebugAddress & address);
    static Byte         PeekView          (const DebugMemoryView & view, Word address);

    MachineHost       & m_host;
    DebugMemoryView     m_view;
    RunStopHook         m_runHook;
    TraceController     m_trace;
    AccessHeatMap       m_heat;
    HeatHistory         m_heatHistory   { m_host, m_heat };
    IRunDriver        * m_driver        = nullptr;
    IRunObserver      * m_observer      = nullptr;

    std::unique_ptr<Apple3DisassemblyMachine>  m_disassemblyMachine;
};
