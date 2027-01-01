#pragma once

#include "Debugger/DebugAddress.h"
#include "Debugger/Reply.h"

class JsonValue;
struct RegisterChangeSpec;





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson
//
//  Replies and notifications as debug channel records: one JSON object per
//  line, with no raw newline. Addresses and bytes are integers, never hex
//  strings, and an unreadable byte is null. Batch mode's --json prints the
//  same records.
//
////////////////////////////////////////////////////////////////////////////////

class ReplyJson
{
public:
    //  The value of the cpu key in a reply or a saved item for the Z80. One for
    //  the 6502 doesn't have the key.
    static constexpr const char  * kpszZ80Cpu = "z80";

    static std::string  WriteReply          (const Reply & reply, std::optional<int64_t> id);

    //  The same, marked `"running":true` when the command left a run going, so
    //  a client knows a `stopped` naming this command is still to come.
    static std::string  WriteReply          (const Reply & reply, std::optional<int64_t> id, bool isRunning);
    static std::string  WriteStopped        (const StopEvent & stop, std::optional<int64_t> causeId);
    static std::string  WriteResumed        ();
    static std::string  WriteReset          (bool isPowerCycle);
    static std::string  WriteMachineChanged (const std::string & machineName);
    static std::string  WriteModeChanged    (CommandMode mode);

    //  A logging breakpoint's message at a hit: {"type":"log","text":...}.
    static std::string  WriteHitLog         (const std::string & text);
    static std::string  WriteClosing        ();

    static const char  * GetStatusName         (CommandStatus status);
    static const char  * GetRegionName         (MemoryRegion region);
    static const char  * GetBreakpointKindName (BreakpointKind kind);
    static const char  * GetAccessName         (WatchAccess access);
    static const char  * GetStopReasonName     (StopReason reason);
    static const char  * GetSymbolTableName    (SymbolTableId table);
    static const char  * GetModeName           (CommandMode mode);
    static const char  * GetWatchModeName      (WatchMode mode);
    static const char  * GetDataBlockKindName  (DataBlockKind kind);
    static const char  * GetDiskEventName      (DiskEvent event);

private:
    using Members = std::vector<std::pair<std::string, JsonValue>>;

    static std::string  WriteLine           (Members && members);
    static JsonValue    MakeNumber          (int64_t value);
    static JsonValue    MakeString          (const std::string & value);
    static JsonValue    MakeRegisters       (const Cpu6502Registers & registers);
    static JsonValue    MakeZ80Registers    (const Z80Registers & registers);
    static JsonValue    AddProcessor        (JsonValue data, DebugProcessor processor);
    static void         AddSoftRegisters    (const CSoftRegisters::Bytes & bytes, Members & members);
    static JsonValue    MakeStopFrames      (const std::vector<StopFrame> & frames);
    static JsonValue    MakeData            (const ReplyData & data);
    static JsonValue    MakeMemory          (const MemoryData & data);
    static JsonValue    MakeRegionSpans     (const std::vector<RegionSpan> & spans);
    static JsonValue    MakeDisassembly     (const DisassemblyData & data);
    static JsonValue    MakeBreakpoint      (const BreakpointInfo & breakpoint);
    static JsonValue    MakeBeamStop        (const BeamStop & beam);
    static JsonValue    MakeWatchList       (const WatchListData & data);
    static JsonValue    MakeStack           (const StackData & data);
    static JsonValue    MakeSoftSwitches    (const SoftSwitchData & data);
    static JsonValue    MakeSymbols         (const SymbolData & data);
    static void         AddSpace            (const DebugAddress & space, Word address, Members & members);
    static JsonValue    MakeCompare         (const CompareData & data);
    static JsonValue    MakeDataBlocks      (const DataBlockListData & data);
    static JsonValue    MakeStepFilter      (const StepFilterData & data);
    static JsonValue    MakePanel           (const PanelData & data);
    static JsonValue    MakeCallStack       (const CallStackData & data);
    static JsonValue    MakeCallFrame       (const CallStackFrame & frame);
    static JsonValue    MakeProfile         (const ProfileData & data);
    static JsonValue    MakeTrace           (const TraceData & data);
    static JsonValue    MakeTraceRecord     (const TraceRecord & record);
    static JsonValue    MakeTextArray       (const std::vector<std::string> & lines);
    static JsonValue    MakeDiskSpec        (const DiskBreakSpec & spec, const std::optional<Word> & resolved);
    static JsonValue    MakeMarks           (const DiskMarkPattern & marks);
    static JsonValue    MakeRegisterChange  (const RegisterChangeSpec & spec);
    static JsonValue    MakeDiskReport      (const DiskReport & report);
    static JsonValue    MakeDiskField       (const DiskFieldEvent & field);
    static JsonValue    MakeDiskRequest     (const DiskCallRequest & request);
    static JsonValue    MakeBasicReport     (const BasicStopReport & report);
    static JsonValue    MakeBasicVariables  (const BasicVariablesData & data);
    static JsonValue    MakeBasicStack      (const BasicStackData & data);
    static JsonValue    MakePascalPosition  (const PascalPosition & position);
    static JsonValue    MakePascalFrame     (const PascalFrameView & frame);
    static JsonValue    MakePascalReport    (const PascalStopReport & report);
    static JsonValue    MakePascalSpec      (const PascalBreakSpec & spec);
    static JsonValue    MakePascal          (const PascalData & data);
};
