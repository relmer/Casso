#pragma once

#include "Debugger/DebugViewCapture.h"
#include "Debugger/IDebugTarget.h"
#include "Machines/Apple3/Apple3DisassemblyMachine.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget
//
//  A debug target that answers from a capture rather than a machine, so the
//  debugger's panes can be built on any thread while the machine runs on.
//  Every read answers as the machine did when the capture was taken. Nothing
//  can be changed through it: a write, a run or a trace switch does nothing,
//  and a poke or patch reports that it did not land.
//
////////////////////////////////////////////////////////////////////////////////

class CapturedDebugTarget : public IDebugTarget
{
public:
             CapturedDebugTarget ();
    explicit CapturedDebugTarget (std::shared_ptr<const DebugViewCapture> capture);

    const DebugViewCapture & GetCapture  () const { return *m_capture; }
    void                     SetCapture  (std::shared_ptr<const DebugViewCapture> capture);

    Cpu6502Registers    GetRegisters      () const override { return m_capture->registers; }
    void                SetRegisters      (const Cpu6502Registers &) override {}

    void                GetMachineRegisters   (std::vector<DebugMachineRegister> & registers) const override { registers = m_capture->machineRegisters; }

    bool                HasZ80            () const override { return m_capture->z80.has_value(); }
    bool                IsZ80Exclusive    () const override { return HasZ80() && m_capture->z80->isExclusive; }
    DebugProcessor      GetNextProcessor  () const override { return HasZ80() ? m_capture->z80->next : DebugProcessor::M6502; }
    Z80Registers        GetZ80Registers   () const override { return HasZ80() ? m_capture->z80->registers : Z80Registers(); }
    bool                TryPeekZ80        (Word address, Byte & value) const override;
    bool                TryGet6502Address (Word z80Address, Word & address) const override;

    bool                TryPeek           (Word address, Byte & value) const override;
    bool                TryPeekIo         (Word address, Byte & value) const override;
    bool                TryPoke           (Word, Byte) override { return false; }
    bool                TryPatch          (Word, Byte) override { return false; }
    void                TakeMemoryImage   (DebugMemoryImage & image) const override { image = m_capture->memory; }
    void                TakeSpaceImages   (std::vector<DebugSpaceImage> & images) const override { images = m_capture->spaces; }
    MemoryRegion        GetRegion         (Word address) const override;

    //  A fixed space is read from the capture's copy of it.
    void                GetMemorySpaces      (std::vector<DebugMemorySpace> & spaces) const override;
    bool                TrySelectMemorySpace (const std::string & word) override;
    bool                TryPeek              (const DebugAddress & address, Byte & value) const override;
    bool                TryPoke              (const DebugAddress &, Byte) override { return false; }
    bool                TryPatch             (const DebugAddress &, Byte) override { return false; }
    bool                TryGetRegion         (const DebugAddress & address, MemoryRegion & region) const override;
    DebugAddress        ResolveCurrentView   (Word address) const override;
    DebugAddress        ResolveSelectedView  (Word address) const override;

    Byte                ReadIo            (Word) override { return 0; }
    void                WriteIo           (Word, Byte) override {}
    void                GetSoftSwitches   (std::vector<SoftSwitch> & switches) const override { switches = m_capture->softSwitches; }

    void                SetRunObserver    (IRunObserver *) override {}
    HRESULT             StartRun          (const RunRequest &) override { return HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED); }
    void                RequestPause      () override {}
    void                SetHookInstalled  (bool) override {}
    void                SetStopConditions (DebugHook *) override {}
    void                SetWatchedPages   (const WatchedPages &) override {}
    void                SetWatchSink      (IWatchSink *) override {}

    HeatUnwrittenStatus  GetUnwrittenStatus () const override { return m_capture->unwrittenStatus; }

    VideoPosition      GetVideoPosition       () const override { return m_capture->video; }
    uint64_t           GetCycleCount          () const override { return m_capture->cycleCount; }
    Byte               GetLastPenalties       () const override { return m_capture->lastPenalties; }
    bool               TryGetLastBranch       (Word & from) const override;
    bool               TryGetLastBranchTarget (Word & to) const override;
    DebugCpuKind       GetCpuKind             () const override { return m_capture->cpuKind; }
    const Microcode  * GetInstructionSet      () const override { return m_capture->instructionSet; }

    std::shared_ptr<const std::vector<Microcode>>  GetInstructionTable () const override { return m_capture->instructionTable; }
    DebugMachineInfo                               GetMachineInfo      () const override { return m_capture->machineInfo; }

    void                InjectKey         (Byte) override {}
    bool                IsKeyPending      () const override { return m_capture->isKeyPending; }
    std::vector<int>    GetDiskBays       () const override;
    bool                TryGetDiskState   (int bay, DebugDiskState & state) const override;

    const IDisassemblyMachine  * GetDisassemblyMachine (bool isAtStop, char separator) const override;
    bool                         TryGetStopAccess      (DebugAddress & outAccess) const override;

    void                SetTraceOn        (bool) override {}
    bool                IsTraceOn         () const override { return m_capture->isTraceOn; }
    void                ClearTrace        () override {}
    size_t              GetTraceSize      () const override { return m_capture->traceSize; }
    void                GetTraceWindow    (size_t first, size_t count, std::vector<TraceRecord> & entries) const override;

private:
    const DebugSpaceImage * FindSpace     (const std::string & word, Word address) const;

    std::shared_ptr<const DebugViewCapture>  m_capture;
    std::string                              m_space;     // the selected space's word, or empty for the current view
    mutable Apple3DisassemblyMachine         m_disassemblyMachine;
};
