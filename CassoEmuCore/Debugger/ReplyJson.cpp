#include "Pch.h"

#include "Debugger/ReplyJson.h"

#include "Core/JsonWriter.h"
#include "Debugger/CallStack.h"
#include "Debugger/CommandModeNames.h"
#include "Debugger/RegisterChangeSpecText.h"
#include "Core/JsonValue.h"
#include "Z80/Z80RegisterNames.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::WriteReply
//
//  data is omitted on error and unknown, error on ok.
//
////////////////////////////////////////////////////////////////////////////////

std::string ReplyJson::WriteReply (const Reply & reply, std::optional<int64_t> id)
{
    return WriteReply (reply, id, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::WriteReply
//
//  `running` is written only when true. Absent is the ordinary case -- the
//  command is finished -- and a client reading an older record treats a
//  missing field the same way.
//
////////////////////////////////////////////////////////////////////////////////

std::string ReplyJson::WriteReply (const Reply & reply, std::optional<int64_t> id, bool isRunning)
{
    Members  members;



    members.emplace_back ("type", MakeString ("reply"));

    if (id.has_value())
    {
        members.emplace_back ("id", MakeNumber (*id));
    }

    members.emplace_back ("status",  MakeString (GetStatusName (reply.status)));
    members.emplace_back ("command", MakeString (reply.command));

    if (reply.status == CommandStatus::Ok)
    {
        members.emplace_back ("data", MakeData (reply.data));
    }

    members.emplace_back ("text", MakeTextArray (reply.text));

    if (isRunning)
    {
        members.emplace_back ("running", JsonValue (true));
    }

    if (reply.status != CommandStatus::Ok)
    {
        members.emplace_back ("error", JsonValue (Members { { "label",  MakeString (reply.error.label)  },
                                                            { "detail", MakeString (reply.error.detail) } }));
    }

    //  A wrong-arguments reply carries the command's syntax line, and an
    //  unknown word the line to offer instead, so a client can show either.
    if (!reply.error.usage.empty())
    {
        members.emplace_back ("usage", MakeString (reply.error.usage));
    }

    if (!reply.suggestion.empty())
    {
        members.emplace_back ("suggestion", MakeString (reply.suggestion));
    }

    return WriteLine (std::move (members));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::WriteStopped
//
////////////////////////////////////////////////////////////////////////////////

std::string ReplyJson::WriteStopped (const StopEvent & stop, std::optional<int64_t> causeId)
{
    Members  members;



    members.emplace_back ("type",   MakeString ("stopped"));
    members.emplace_back ("reason", MakeString (GetStopReasonName (stop.reason)));
    members.emplace_back ("pc",     MakeNumber (stop.pc));

    if (stop.processor == DebugProcessor::Z80)
    {
        members.emplace_back ("cpu", MakeString (kpszZ80Cpu));
    }

    if (causeId.has_value())
    {
        members.emplace_back ("causeId", MakeNumber (*causeId));
    }

    if (stop.breakpointId.has_value())
    {
        members.emplace_back ("breakpointId", MakeNumber (*stop.breakpointId));
    }

    if (stop.breakpoint.has_value())
    {
        members.emplace_back ("breakpoint", MakeBreakpoint (*stop.breakpoint));
    }

    if (stop.beam.has_value())
    {
        members.emplace_back ("beam", MakeBeamStop (*stop.beam));
    }

    if (!stop.mnemonic.empty())
    {
        members.emplace_back ("mnemonic", MakeString (stop.mnemonic));
    }

    if (stop.watch.has_value())
    {
        Members  watch;



        watch.emplace_back ("id",      MakeNumber (stop.watch->id));
        watch.emplace_back ("address", MakeNumber (stop.watch->address));
        watch.emplace_back ("value",   MakeNumber (stop.watch->value));

        if (stop.watch->previous.has_value())
        {
            watch.emplace_back ("previous", MakeNumber (*stop.watch->previous));
        }

        watch.emplace_back ("access",   MakeString (GetAccessName (stop.watch->access)));
        watch.emplace_back ("accessPc", MakeNumber (stop.watch->accessPc));
        watch.emplace_back ("mode",     MakeString (GetWatchModeName (stop.watch->mode)));

        if (stop.watch->processor == DebugProcessor::Z80)
        {
            watch.emplace_back ("cpu", MakeString (kpszZ80Cpu));
        }

        if (stop.watch->isUnwritten)
        {
            watch.emplace_back ("unwritten", JsonValue (true));
        }

        members.emplace_back ("watch", JsonValue (std::move (watch)));
    }

    if (stop.disk.has_value())
    {
        members.emplace_back ("disk", MakeDiskReport (*stop.disk));
    }

    if (stop.basic.has_value())
    {
        members.emplace_back ("basic", MakeBasicReport (*stop.basic));
    }

    if (stop.pascalReport.has_value())
    {
        members.emplace_back ("pascal", MakePascalReport (*stop.pascalReport));
    }

    if (!stop.condition.empty())
    {
        members.emplace_back ("condition", MakeString (stop.condition));
    }

    if (stop.conditionValue.has_value())
    {
        members.emplace_back ("conditionValue", MakeNumber (*stop.conditionValue));
    }

    if (!stop.conditionError.empty())
    {
        members.emplace_back ("conditionError", MakeString (stop.conditionError));
    }

    if (stop.sourceLine > 0)
    {
        Members  source;



        source.emplace_back ("file", MakeString (stop.sourceFile));
        source.emplace_back ("line", MakeNumber (stop.sourceLine));
        members.emplace_back ("source", JsonValue (std::move (source)));
    }

    if (!stop.notes.empty())
    {
        std::vector<JsonValue>  notes;



        for (const std::string & note : stop.notes)
        {
            notes.push_back (MakeString (note));
        }

        members.emplace_back ("notes", JsonValue (std::move (notes)));
    }

    if (!stop.frames.empty())
    {
        members.emplace_back ("frames", MakeStopFrames (stop.frames));
    }

    members.emplace_back ("cycles",    MakeNumber ((int64_t) stop.cycles));
    members.emplace_back ("registers", MakeRegisters (stop.registers));
    return WriteLine (std::move (members));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson notifications
//
////////////////////////////////////////////////////////////////////////////////

std::string ReplyJson::WriteResumed()
{
    return WriteLine (Members { { "type", MakeString ("resumed") } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::WriteReset
//
////////////////////////////////////////////////////////////////////////////////

std::string ReplyJson::WriteReset (bool isPowerCycle)
{
    return WriteLine (Members { { "type", MakeString ("reset") },
                                { "kind", MakeString (isPowerCycle ? "power" : "soft") } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::WriteMachineChanged
//
////////////////////////////////////////////////////////////////////////////////

std::string ReplyJson::WriteMachineChanged (const std::string & machineName)
{
    return WriteLine (Members { { "type",    MakeString ("machineChanged") },
                                { "machine", MakeString (machineName) } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::WriteHitLog
//
////////////////////////////////////////////////////////////////////////////////

std::string ReplyJson::WriteHitLog (const std::string & text)
{
    return WriteLine (Members { { "type", MakeString ("log") },
                                { "text", MakeString (text) } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::WriteModeChanged
//
////////////////////////////////////////////////////////////////////////////////

std::string ReplyJson::WriteModeChanged (CommandMode mode)
{
    return WriteLine (Members { { "type", MakeString ("modeChanged") },
                                { "mode", MakeString (GetModeName (mode)) } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::WriteClosing
//
////////////////////////////////////////////////////////////////////////////////

std::string ReplyJson::WriteClosing()
{
    return WriteLine (Members { { "type", MakeString ("closing") } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::GetStatusName
//
////////////////////////////////////////////////////////////////////////////////

const char * ReplyJson::GetStatusName (CommandStatus status)
{
    static constexpr const char * kNames[] = { "ok", "error", "notAvailable", "unknown" };



    return kNames[(int) status];
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::GetRegionName
//
//  The Apple ///'s system bank and banks 0 to E are listed after the
//  Apple II's regions, in MemoryRegion's order.
//
////////////////////////////////////////////////////////////////////////////////

const char * ReplyJson::GetRegionName (MemoryRegion region)
{
    static constexpr const char * kNames[] = { "mainRam", "auxRam", "lcBank1", "lcBank2", "rom", "slotRom", "io", "systemBank",
                                               "bank0", "bank1", "bank2", "bank3", "bank4", "bank5", "bank6", "bank7",
                                               "bank8", "bank9", "bankA", "bankB", "bankC", "bankD", "bankE" };



    static_assert (std::size (kNames) == (size_t) MemoryRegion::BankLast + 1);

    return kNames[(int) region];
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::GetBreakpointKindName
//
////////////////////////////////////////////////////////////////////////////////

const char * ReplyJson::GetBreakpointKindName (BreakpointKind kind)
{
    static constexpr const char * kNames[] = { "address", "opcode", "register", "memory", "brk", "interrupt", "memoryValue", "disk",
                                               "basicLine", "basicVariable", "basicError",
                                               "pascalCode", "pascalLine", "pascalChange", "pascalError", "registerChange" };



    return kNames[(int) kind];
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::GetAccessName
//
////////////////////////////////////////////////////////////////////////////////

const char * ReplyJson::GetAccessName (WatchAccess access)
{
    static constexpr const char * kNames[] = { "read", "write", "readWrite" };



    return kNames[(int) access];
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::GetStopReasonName
//
////////////////////////////////////////////////////////////////////////////////

const char * ReplyJson::GetStopReasonName (StopReason reason)
{
    static constexpr const char * kNames[] = { "breakpoint", "watchpoint", "step", "runTo", "budget", "pause", "brk", "invalidOpcode", "reset", "disk",
                                               "basicStep", "basicError", "unstableOpcode", "pascalStep", "pascalError" };



    return kNames[(int) reason];
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::GetSymbolTableName
//
////////////////////////////////////////////////////////////////////////////////

const char * ReplyJson::GetSymbolTableName (SymbolTableId table)
{
    static constexpr const char * kNames[] = { "main", "basic", "asm", "user", "user2", "src", "src2", "dos33", "prodos" };



    return kNames[(int) table];
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::GetModeName
//
////////////////////////////////////////////////////////////////////////////////

const char * ReplyJson::GetModeName (CommandMode mode)
{
    return CommandModeNames::GetName (mode);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::GetWatchModeName
//
////////////////////////////////////////////////////////////////////////////////

const char * ReplyJson::GetWatchModeName (WatchMode mode)
{
    return mode == WatchMode::Before ? "before" : "after";
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::GetDataBlockKindName
//
////////////////////////////////////////////////////////////////////////////////

const char * ReplyJson::GetDataBlockKindName (DataBlockKind kind)
{
    static constexpr const char * kNames[] = { "bytes", "words", "address", "text", "float" };



    return kNames[(int) kind];
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::WriteLine
//
//  Compact JSON escapes every control character inside strings, so the record
//  holds no raw newline.
//
////////////////////////////////////////////////////////////////////////////////

std::string ReplyJson::WriteLine (Members && members)
{
    JsonWriter::Options  options;
    std::string          text;
    HRESULT              hr = S_OK;



    options.fPretty = false;
    hr = JsonWriter::Write (JsonValue (std::move (members)), options, text);
    IGNORE_RETURN_VALUE (hr, S_OK);

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeNumber / MakeString
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeNumber (int64_t value)
{
    return JsonValue ((double) value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeString
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeString (const std::string & value)
{
    return JsonValue (value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeRegisters
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeRegisters (const Cpu6502Registers & r)
{
    return JsonValue (Members { { "a",  MakeNumber (r.a)  },
                                { "x",  MakeNumber (r.x)  },
                                { "y",  MakeNumber (r.y)  },
                                { "p",  MakeNumber (r.p)  },
                                { "s",  MakeNumber (r.sp) },
                                { "pc", MakeNumber (r.pc) } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::AddProcessor
//
//  A reply's data with cpu after its kind, for the Z80. A reply for the 6502 has
//  no such key.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::AddProcessor (JsonValue data, DebugProcessor processor)
{
    Members  members;



    if (processor == DebugProcessor::M6502)
    {
        return data;
    }

    members = data.GetObjectEntries();
    members.insert (members.begin() + 1, { "cpu", MakeString (kpszZ80Cpu) });
    return JsonValue (std::move (members));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeZ80Registers
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeZ80Registers (const Z80Registers & r)
{
    return JsonValue (Members { { "kind",  MakeString ("registers") },
                                { "cpu",   MakeString (kpszZ80Cpu) },
                                { "af",    MakeNumber (r.af) },
                                { "bc",    MakeNumber (r.bc) },
                                { "de",    MakeNumber (r.de) },
                                { "hl",    MakeNumber (r.hl) },
                                { "af'",   MakeNumber (r.afAlt) },
                                { "bc'",   MakeNumber (r.bcAlt) },
                                { "de'",   MakeNumber (r.deAlt) },
                                { "hl'",   MakeNumber (r.hlAlt) },
                                { "ix",    MakeNumber (r.ix) },
                                { "iy",    MakeNumber (r.iy) },
                                { "sp",    MakeNumber (r.sp) },
                                { "pc",    MakeNumber (r.pc) },
                                { "i",     MakeNumber (r.i) },
                                { "r",     MakeNumber (r.r) },
                                { "im",    MakeNumber (r.interruptMode) },
                                { "iff1",  JsonValue (r.iff1) },
                                { "iff2",  JsonValue (r.iff2) },
                                { "flags", MakeString (Z80RegisterNames::FormatFlags ((Byte) r.af)) } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::AddSoftRegisters
//
//  rc has each RC register by its name, and rs each RS register, the word
//  over a pair of RC bytes.
//
////////////////////////////////////////////////////////////////////////////////

void ReplyJson::AddSoftRegisters (const CSoftRegisters::Bytes & bytes, Members & members)
{
    Members  rc;
    Members  rs;



    for (size_t i = 0; i < CSoftRegisters::kRcCount; i++)
    {
        rc.emplace_back (std::format ("RC{}", i), MakeNumber (bytes[i]));
    }

    for (size_t i = 0; i < CSoftRegisters::kRsCount; i++)
    {
        rs.emplace_back (std::format ("RS{}", i), MakeNumber (CSoftRegisters::GetPair (bytes, i)));
    }

    members.emplace_back ("rc", JsonValue (std::move (rc)));
    members.emplace_back ("rs", JsonValue (std::move (rs)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeStopFrames
//
//  The C frames of a stop, innermost first.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeStopFrames (const std::vector<StopFrame> & frames)
{
    std::vector<JsonValue>  array;



    for (const StopFrame & frame : frames)
    {
        array.push_back (JsonValue (Members { { "function", MakeString (frame.function) },
                                              { "file",     MakeString (frame.file) },
                                              { "line",     MakeNumber (frame.line) },
                                              { "inlined",  JsonValue (frame.isInlined) } }));
    }

    return JsonValue (std::move (array));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeData
//
//  One object per data kind, identified by "kind".
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeData (const ReplyData & data)
{
    static constexpr const char * kFlagNames[] = { "n", "v", "r", "b", "d", "i", "z", "c" };
    Members  members;



    if (auto * v = std::get_if<RegistersData> (&data))
    {
        Members  flags;



        if (v->z80.has_value())
        {
            return MakeZ80Registers (*v->z80);
        }

        members = MakeRegisters (v->registers).GetObjectEntries();

        for (int i = 0; i < 8; ++i)
        {
            flags.emplace_back (kFlagNames[i], JsonValue ((v->registers.p & (0x80 >> i)) != 0));
        }

        members.insert (members.begin(), { "kind", MakeString ("registers") });
        members.emplace_back ("flags", JsonValue (std::move (flags)));

        //  The machine's registers outside the CPU, as the Apple ///'s E, B
        //  and Z, by name; absent on a machine without them.
        if (!v->machine.empty())
        {
            Members  machine;



            for (const DebugMachineRegister & reg : v->machine)
            {
                machine.emplace_back (reg.name, JsonValue ((double) reg.value));
            }

            members.emplace_back ("machine", JsonValue (std::move (machine)));
        }

        if (v->softRegisters.has_value())
        {
            AddSoftRegisters (*v->softRegisters, members);
        }

        return JsonValue (std::move (members));
    }

    if (auto * v = std::get_if<MemoryData>         (&data)) { return AddProcessor (MakeMemory      (*v), v->processor); }
    if (auto * v = std::get_if<DisassemblyData>    (&data)) { return AddProcessor (MakeDisassembly (*v), v->processor); }
    if (auto * v = std::get_if<WatchListData>      (&data)) { return MakeWatchList   (*v); }
    if (auto * v = std::get_if<StackData>          (&data)) { return AddProcessor (MakeStack       (*v), v->processor); }
    if (auto * v = std::get_if<SoftSwitchData>     (&data)) { return MakeSoftSwitches(*v); }
    if (auto * v = std::get_if<SymbolData>         (&data)) { return MakeSymbols     (*v); }

    if (auto * v = std::get_if<BreakpointSetData> (&data))
    {
        return JsonValue (Members { { "kind", MakeString ("breakpointSet") }, { "breakpoint", MakeBreakpoint (v->breakpoint) } });
    }

    if (auto * v = std::get_if<BreakpointListData> (&data))
    {
        std::vector<JsonValue>  list;



        Members                 members;



        for (const BreakpointInfo & breakpoint : v->breakpoints)
        {
            list.push_back (MakeBreakpoint (breakpoint));
        }

        members = { { "kind", MakeString ("breakpointList") }, { "breakpoints", JsonValue (std::move (list)) } };

        //  The BPV and BPBEAM breaks have no id, so they are beside the list,
        //  not in it.
        if (v->videoBreak.has_value())
        {
            members.emplace_back ("videoBreak", JsonValue (Members { { "first", MakeNumber ((int64_t) v->videoBreak->first) },
                                                                     { "last",  MakeNumber ((int64_t) v->videoBreak->second) } }));
        }

        if (v->beamBreak.has_value())
        {
            members.emplace_back ("beamBreak", JsonValue (Members { { "scanline", MakeNumber ((int64_t) v->beamBreak->first) },
                                                                    { "cycle",    MakeNumber ((int64_t) v->beamBreak->second) } }));
        }

        return JsonValue (std::move (members));
    }

    if (auto * v = std::get_if<SearchHitsData> (&data))
    {
        std::vector<JsonValue>  addresses;
        std::vector<JsonValue>  regions;



        for (Word address : v->addresses)
        {
            addresses.push_back (MakeNumber (address));
        }

        for (MemoryRegion region : v->regions)
        {
            regions.push_back (MakeString (GetRegionName (region)));
        }

        return AddProcessor (JsonValue (Members { { "kind",      MakeString ("searchHits") },
                                                  { "addresses", JsonValue (std::move (addresses)) },
                                                  { "regions",   JsonValue (std::move (regions)) } }), v->processor);
    }

    if (auto * v = std::get_if<CyclesData> (&data))
    {
        return JsonValue (Members { { "kind", MakeString ("cycles") }, { "count", MakeNumber ((int64_t) v->count) } });
    }

    if (auto * v = std::get_if<ModeData> (&data))
    {
        return JsonValue (Members { { "kind", MakeString ("mode") }, { "mode", MakeString (GetModeName (v->mode)) } });
    }

    if (auto * v = std::get_if<ProcessorData> (&data))
    {
        return JsonValue (Members { { "kind", MakeString ("cpu") }, { "cpu", MakeString (v->name) } });
    }

    if (auto * v = std::get_if<FileIoData> (&data))
    {
        Members  members = { { "kind",        MakeString ("fileIo") },
                             { "path",        MakeString (v->path) },
                             { "requested",   MakeNumber (v->requested) },
                             { "transferred", MakeNumber (v->transferred) },
                             { "address",     MakeNumber (v->address) },
                             { "isLoad",      JsonValue (v->isLoad) },
                             { "mismatch",    JsonValue (v->mismatch) } };



        if (!v->companion.empty())
        {
            members.emplace_back ("companion", MakeString (v->companion));
        }

        if (v->entry.has_value())
        {
            members.emplace_back ("entry", MakeNumber (*v->entry));
        }

        if (!v->regions.empty())
        {
            members.emplace_back ("regions", MakeRegionSpans (v->regions));
        }

        return JsonValue (std::move (members));
    }

    if (auto * v = std::get_if<CompareData>       (&data)) { return AddProcessor (MakeCompare (*v), v->processor); }
    if (auto * v = std::get_if<DataBlockListData> (&data)) { return MakeDataBlocks (*v); }
    if (auto * v = std::get_if<StepFilterData>    (&data)) { return MakeStepFilter (*v); }
    if (auto * v = std::get_if<CallStackData>     (&data)) { return MakeCallStack  (*v); }

    if (auto * v = std::get_if<CallStackModeData> (&data))
    {
        return JsonValue (Members { { "kind", MakeString ("callStackMode") }, { "mechanism", MakeString (CallStack::GetMechanismName (v->mechanism)) } });
    }

    if (auto * v = std::get_if<ProfileData>       (&data)) { return MakeProfile    (*v); }
    if (auto * v = std::get_if<TraceData>         (&data)) { return MakeTrace      (*v); }
    if (auto * v = std::get_if<BasicVariablesData> (&data)) { return MakeBasicVariables (*v); }
    if (auto * v = std::get_if<BasicStackData>    (&data)) { return MakeBasicStack (*v); }
    if (auto * v = std::get_if<PascalData>        (&data)) { return MakePascal (*v); }

    if (auto * v = std::get_if<ProjectData> (&data))
    {
        std::vector<JsonValue>  levels;



        for (const ProjectData::Entry & entry : v->levels)
        {
            levels.push_back (JsonValue (Members { { "level",       MakeString (ProjectLevelNames::GetName (entry.level)) },
                                                   { "scope",       MakeString (entry.scope) },
                                                   { "key",         MakeString (entry.key) },
                                                   { "label",       MakeString (entry.label) },
                                                   { "file",        MakeString (entry.file) },
                                                   { "isAutomatic", JsonValue (entry.isAutomatic) },
                                                   { "items",       JsonValue ((double) entry.items) } }));
        }

        return JsonValue (Members { { "kind",     MakeString ("project") },
                                    { "levels",   JsonValue (std::move (levels)) },
                                    { "newItems", MakeString (ProjectLevelNames::GetName (v->newItems)) } });
    }

    if (auto * v = std::get_if<TextScreenData> (&data))
    {
        std::vector<JsonValue>  rows;



        for (const std::string & row : v->rows)
        {
            rows.push_back (MakeString (row));
        }

        return JsonValue (Members { { "kind",    MakeString ("textScreen") },
                                    { "columns", MakeNumber (v->columns) },
                                    { "rows",    JsonValue (std::move (rows)) } });
    }

    if (auto * v = std::get_if<PanelData> (&data))
    {
        return MakePanel (*v);
    }

    if (auto * v = std::get_if<ScreenshotData> (&data))
    {
        return JsonValue (Members { { "kind",   MakeString ("screenshot") },
                                    { "path",   MakeString (v->path) },
                                    { "width",  MakeNumber (v->width) },
                                    { "height", MakeNumber (v->height) } });
    }

    if (auto * v = std::get_if<VideoInfoData> (&data))
    {
        return JsonValue (Members { { "kind",        MakeString ("videoInfo") },
                                    { "scanline",    MakeNumber (v->scanline) },
                                    { "cycleInLine", MakeNumber (v->cycleInLine) } });
    }

    if (auto * v = std::get_if<BranchRecordData> (&data))
    {
        return JsonValue (Members { { "kind",    MakeString ("branchRecord") },
                                    { "address", v->address.has_value() ? MakeNumber (*v->address) : JsonValue (nullptr) } });
    }

    if (auto * v = std::get_if<CalcData> (&data))
    {
        return JsonValue (Members { { "kind", MakeString ("calc") }, { "value", MakeNumber (v->value) } });
    }

    if (auto * v = std::get_if<BreakpointMessagesData> (&data))
    {
        std::vector<JsonValue>  messages;

        for (const std::string & message : v->messages)
        {
            messages.push_back (MakeString (message));
        }

        return JsonValue (Members { { "kind", MakeString ("breakpointMessages") }, { "messages", JsonValue (std::move (messages)) } });
    }

    members.emplace_back ("kind", MakeString ("message"));

    if (auto * v = std::get_if<MessageData> (&data); v != nullptr && v->isHistoryDiscarded)
    {
        members.emplace_back ("historyDiscarded", JsonValue (true));
    }

    return JsonValue (std::move (members));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeCompare
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeCompare (const CompareData & data)
{
    std::vector<JsonValue>  differences;



    for (const CompareDifference & difference : data.differences)
    {
        differences.push_back (JsonValue (Members { { "address",    MakeNumber (difference.address) },
                                                    { "value",      MakeNumber (difference.value) },
                                                    { "other",      MakeNumber (difference.other) },
                                                    { "otherValue", MakeNumber (difference.otherValue) } }));
    }

    return JsonValue (Members { { "kind",        MakeString ("compare") },
                                { "compared",    MakeNumber (data.compared) },
                                { "differences", JsonValue (std::move (differences)) } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeDataBlocks
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeDataBlocks (const DataBlockListData & data)
{
    std::vector<JsonValue>  blocks;



    for (const DataBlock & block : data.blocks)
    {
        Members  members = { { "name",  MakeString (block.name) },
                             { "first", MakeNumber (block.first) },
                             { "last",  MakeNumber (block.last) },
                             { "kind",  MakeString (GetDataBlockKindName (block.kind)) } };



        AddSpace (block.space, block.first, members);
        blocks.push_back (JsonValue (std::move (members)));
    }

    return JsonValue (Members { { "kind", MakeString ("dataBlocks") }, { "blocks", JsonValue (std::move (blocks)) } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeStepFilter
//
//  An entry given as an address or a range has an empty name.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeStepFilter (const StepFilterData & data)
{
    std::vector<JsonValue>  entries;



    for (const StepFilterEntry & entry : data.entries)
    {
        entries.push_back (JsonValue (Members { { "name",  MakeString (entry.name) },
                                                { "first", MakeNumber (entry.first) },
                                                { "last",  MakeNumber (entry.last) } }));
    }

    return JsonValue (Members { { "kind", MakeString ("stepFilter") }, { "entries", JsonValue (std::move (entries)) } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakePanel
//
//  A tip that is absent is an empty string.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakePanel (const PanelData & data)
{
    std::vector<JsonValue>  groups;



    for (const PanelGroup & group : data.groups)
    {
        std::vector<JsonValue>  rows;



        for (const PanelRow & row : group.rows)
        {
            rows.push_back (JsonValue (Members { { "label", MakeString (row.label) },
                                                 { "value", MakeString (row.value) },
                                                 { "tip",   MakeString (row.tip) } }));
        }

        groups.push_back (JsonValue (Members { { "title", MakeString (group.title) }, { "rows", JsonValue (std::move (rows)) } }));
    }

    return JsonValue (Members { { "kind",   MakeString ("panel") },
                                { "id",     MakeString (data.id) },
                                { "title",  MakeString (data.title) },
                                { "groups", JsonValue (std::move (groups)) } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeCallStack
//
//  Rows innermost first, each a frame or a break; a symbol or a note that is
//  absent is null.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeCallStack (const CallStackData & data)
{
    std::vector<JsonValue>  rows;
    std::vector<JsonValue>  pascalFrames;
    Members                 members;



    for (const CallStackRow & row : data.rows)
    {
        if (row.chainBreak.has_value())
        {
            Members  members = { { "break",  MakeString (CallStack::GetBreakKindName (row.chainBreak->kind)) },
                                 { "pc",     MakeNumber (row.chainBreak->pc) },
                                 { "opcode", MakeNumber (row.chainBreak->opcode) },
                                 { "text",   MakeString (CallStack::DescribeBreak (*row.chainBreak)) } };



            if (row.chainBreak->processor == DebugProcessor::Z80)
            {
                members.emplace_back ("cpu", MakeString (kpszZ80Cpu));
            }

            rows.push_back (JsonValue (std::move (members)));
        }
        else if (row.frame.has_value())
        {
            rows.push_back (MakeCallFrame (*row.frame));
        }
    }

    if (data.pascalView != nullptr)
    {
        for (const PascalFrameView & frame : data.pascalView->frames)
        {
            pascalFrames.push_back (MakePascalFrame (frame));
        }
    }

    members = { { "kind",       MakeString ("callStack") },
                { "mechanism",  MakeString (CallStack::GetMechanismName (data.mechanism)) },
                { "rows",       JsonValue (std::move (rows)) },
                { "pascal",     JsonValue (std::move (pascalFrames)) },
                { "lastReturn", data.lastReturn.has_value() ? MakeCallFrame (*data.lastReturn) : JsonValue (nullptr) } };

    if (data.processor == DebugProcessor::Z80)
    {
        members.emplace_back ("cpu", MakeString (kpszZ80Cpu));
    }

    return JsonValue (std::move (members));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeCallFrame
//
//  The type "switch" is one processor passing control to the other: the call site
//  is the first one's, and the target the other's.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeCallFrame (const CallStackFrame & frame)
{
    bool     isSwitch = frame.kind == CallFrameKind::Switch;
    Members  members  = { { "callSite",   MakeNumber (frame.callSite) },
                          { "target",     MakeNumber (frame.target) },
                          { "type",       MakeString (CallStack::GetKindName (frame)) },
                          { "provenance", MakeString (frame.provenance == CallProvenance::Recorded ? "recorded" : "guessed") },
                          { "stackLevel", isSwitch ? JsonValue (nullptr) : MakeNumber (frame.stackLevel) },
                          { "verified",   JsonValue (frame.isVerified) },
                          { "symbol",     frame.symbol.empty() ? JsonValue (nullptr) : MakeString (frame.symbol) },
                          { "note",       frame.note.empty() ? JsonValue (nullptr) : MakeString (frame.note) } };



    if (frame.processor == DebugProcessor::Z80)
    {
        members.emplace_back ("cpu", MakeString (kpszZ80Cpu));
    }

    return JsonValue (std::move (members));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeProfile//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeProfile (const ProfileData & data)
{
    std::vector<JsonValue>  opcodes;
    std::vector<JsonValue>  addresses;
    std::vector<JsonValue>  routines;
    std::vector<JsonValue>  tree;
    std::vector<JsonValue>  frames;
    Members                 result;
    auto                    kindName = [] (RoutineKind kind)
    {
        switch (kind)
        {
        case RoutineKind::Call:      return "call";
        case RoutineKind::Brk:       return "brk";
        case RoutineKind::Interrupt: return "interrupt";
        case RoutineKind::Procedure: return "procedure";
        default:                     return "top";
        }
    };



    for (const ProfileEntry & entry : data.opcodes)
    {
        opcodes.push_back (JsonValue (Members { { "mnemonic", MakeString (entry.mnemonic) },
                                                { "mode",     MakeString (entry.mode) },
                                                { "count",    MakeNumber ((int64_t) entry.count) },
                                                { "cycles",   MakeNumber ((int64_t) entry.cycles) } }));
    }

    for (const ProfileAddressEntry & entry : data.addresses)
    {
        Members  members { { "address", MakeNumber ((int64_t) entry.address) },
                           { "symbol",  entry.symbol.empty() ? JsonValue (nullptr) : MakeString (entry.symbol) },
                           { "cycles",  MakeNumber ((int64_t) entry.cycles) } };



        AddSpace (entry.at, entry.address, members);
        addresses.push_back (JsonValue (std::move (members)));
    }

    for (const ProfileRoutineEntry & entry : data.routines)
    {
        Members  members { { "address", (entry.procedure != nullptr) ? JsonValue (nullptr) : MakeNumber ((int64_t) entry.address) },
                           { "kind",    MakeString (kindName (entry.kind)) },
                           { "name",    MakeString (entry.GetName()) },
                           { "self",    MakeNumber ((int64_t) entry.self) },
                           { "total",   MakeNumber ((int64_t) entry.total) },
                           { "calls",   MakeNumber ((int64_t) entry.calls) } };



        AddSpace (entry.space, entry.address, members);

        if (entry.procedure != nullptr)
        {
            members.push_back ({ "segment",     MakeNumber (entry.procedure->segment) });
            members.push_back ({ "procedure",   MakeNumber (entry.procedure->procedure) });
            members.push_back ({ "segmentHash", MakeString (entry.procedure->segmentHash) });
        }

        routines.push_back (JsonValue (std::move (members)));
    }

    for (const ProfileTreeEntry & entry : data.tree)
    {
        tree.push_back (JsonValue (Members { { "routine", MakeNumber ((int64_t) entry.routine) },
                                             { "depth",   MakeNumber ((int64_t) entry.depth) },
                                             { "self",    MakeNumber ((int64_t) entry.self) },
                                             { "total",   MakeNumber ((int64_t) entry.total) },
                                             { "calls",   MakeNumber ((int64_t) entry.calls) } }));
    }

    for (const ProfileFrameEntry & entry : data.frames)
    {
        std::vector<JsonValue>  shares;



        for (const auto & [routine, cycles] : entry.shares)
        {
            shares.push_back (JsonValue (Members { { "routine", MakeNumber ((int64_t) routine) }, { "cycles", MakeNumber ((int64_t) cycles) } }));
        }

        frames.push_back (JsonValue (Members { { "frame",  MakeNumber ((int64_t) entry.index) },
                                               { "count",  MakeNumber ((int64_t) entry.count) },
                                               { "shares", JsonValue (std::move (shares)) },
                                               { "other",  MakeNumber ((int64_t) entry.other) } }));
    }

    result = Members { { "kind",         MakeString ("profile") },
                        { "on",           JsonValue (data.isOn) },
                        { "instructions", MakeNumber ((int64_t) data.instructions) },
                        { "cycles",       MakeNumber ((int64_t) data.cycles) },
                        { "opcodes",      JsonValue (std::move (opcodes)) },
                        { "penalties",    JsonValue (Members { { "pageCross",   MakeNumber ((int64_t) data.pageCross) },
                                                               { "branchTaken", MakeNumber ((int64_t) data.branchTaken) },
                                                               { "branchCross", MakeNumber ((int64_t) data.branchCross) } }) },
                        { "addresses",    JsonValue (std::move (addresses)) },
                        { "routines",     JsonValue (std::move (routines)) },
                        { "tree",         JsonValue (std::move (tree)) },
                        { "frames",       JsonValue (std::move (frames)) },
                        { "frameCycles",  MakeNumber ((int64_t) data.frameCycles) } };

    //  A profile of a Pascal program has two lists of routines.
    if (data.others.has_value())
    {
        result.push_back ({ "by", MakeString (data.isByProcedure ? "procedures" : "6502") });
    }

    return JsonValue (std::move (result));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeTrace
//
//  next is the index of the entry after the last one here, null when that is
//  the newest.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeTrace (const TraceData & data)
{
    std::vector<JsonValue>  entries;
    uint64_t                next    = data.first + data.entries.size();



    for (const TraceRecord & record : data.entries)
    {
        entries.push_back (MakeTraceRecord (record));
    }

    return JsonValue (Members { { "kind",         MakeString ("trace") },
                                { "on",           JsonValue (data.isOn) },
                                { "total",        MakeNumber ((int64_t) data.total) },
                                { "first",        MakeNumber ((int64_t) data.first) },
                                { "next",         (next < data.total) ? MakeNumber ((int64_t) next) : JsonValue (nullptr) },
                                { "historyStart", data.historyStart.has_value() ? MakeNumber ((int64_t) *data.historyStart) : JsonValue (nullptr) },
                                { "entries",      JsonValue (std::move (entries)) } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeTraceRecord
//
//  An entry with no memory access has a null access. interrupt is "irq" or
//  "nmi" on the first instruction of an interrupt handler, else null. An
//  interrupt's entry has no bytes, and "IRQ" or "NMI" as its instruction. A Z80
//  instruction's entry has cpu, and the Z80's registers in place of the 6502's.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeTraceRecord (const TraceRecord & record)
{
    JsonValue               access    (nullptr);
    JsonValue               interrupt (nullptr);
    std::vector<JsonValue>  bytes;



    if (record.dispatch == TraceInterrupt::None)
    {
        bytes = { MakeNumber (record.opcode), MakeNumber (record.op1), MakeNumber (record.op2) };
    }

    if (record.interrupt != TraceInterrupt::None)
    {
        interrupt = MakeString (record.interrupt == TraceInterrupt::Irq ? "irq" : "nmi");
    }

    if (record.hasAccess)
    {
        access = JsonValue (Members { { "address",   MakeNumber ((int64_t) record.accessAddress) },
                                      { "direction", MakeString (record.accessIsWrite ? "write" : "read") },
                                      { "data",      MakeNumber ((int64_t) record.accessData) },
                                      { "symbol",    record.accessSymbol.empty() ? JsonValue (nullptr) : MakeString (record.accessSymbol) } });
    }

    if (!record.isAvailable)
    {
        return JsonValue (Members { { "available",  JsonValue (false) },
                                    { "rebuilding", JsonValue (record.isRebuilding) } });
    }

    if (record.processor == DebugProcessor::Z80)
    {
        bytes.push_back (MakeNumber (record.op3));

        return JsonValue (Members { { "cpu",         MakeString (kpszZ80Cpu) },
                                    { "cycles",      MakeNumber ((int64_t) record.cycles) },
                                    { "pc",          MakeNumber ((int64_t) record.pc) },
                                    { "bytes",       JsonValue (std::move (bytes)) },
                                    { "instruction", MakeString (record.instruction) },
                                    { "symbol",      record.symbol.empty() ? JsonValue (nullptr) : MakeString (record.symbol) },
                                    { "af",          MakeNumber (record.z80.af) },
                                    { "bc",          MakeNumber (record.z80.bc) },
                                    { "de",          MakeNumber (record.z80.de) },
                                    { "hl",          MakeNumber (record.z80.hl) },
                                    { "sp",          MakeNumber (record.z80.sp) },
                                    { "ix",          MakeNumber (record.z80.ix) },
                                    { "iy",          MakeNumber (record.z80.iy) },
                                    { "interrupt",   JsonValue (nullptr) },
                                    { "access",      JsonValue (nullptr) } });
    }

    return JsonValue (Members { { "cycles",      MakeNumber ((int64_t) record.cycles) },
                                { "pc",          MakeNumber ((int64_t) record.pc) },
                                { "bytes",       JsonValue (std::move (bytes)) },
                                { "instruction", MakeString (record.instruction) },
                                { "symbol",      record.symbol.empty() ? JsonValue (nullptr) : MakeString (record.symbol) },
                                { "a",           MakeNumber (record.a) },
                                { "x",           MakeNumber (record.x) },
                                { "y",           MakeNumber (record.y) },
                                { "sp",          MakeNumber (record.sp) },
                                { "p",           MakeNumber (record.p) },
                                { "interrupt",   std::move (interrupt) },
                                { "access",      std::move (access) } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeMemory
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeMemory (const MemoryData & data)
{
    std::vector<JsonValue>  rows;
    Members                 members;



    for (const MemoryRow & row : data.rows)
    {
        std::vector<JsonValue>  bytes;



        for (const std::optional<Byte> & cell : row.bytes)
        {
            bytes.push_back (cell.has_value() ? MakeNumber (*cell) : JsonValue (nullptr));
        }

        rows.push_back (JsonValue (Members { { "address", MakeNumber (row.address) },
                                             { "bytes",   JsonValue (std::move (bytes)) },
                                             { "region",  MakeString (GetRegionName (row.region)) } }));
    }

    members = Members { { "kind", MakeString ("memory") }, { "rows", JsonValue (std::move (rows)) } };

    //  Only a dump of a bank has one.
    if (!data.space.empty())
    {
        members.emplace_back ("space", MakeString (data.space));
    }

    return JsonValue (std::move (members));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeRegionSpans
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeRegionSpans (const std::vector<RegionSpan> & spans)
{
    std::vector<JsonValue>  items;



    for (const RegionSpan & span : spans)
    {
        items.push_back (JsonValue (Members { { "first",  MakeNumber (span.first) },
                                              { "last",   MakeNumber (span.last) },
                                              { "region", MakeString (GetRegionName (span.region)) } }));
    }

    return JsonValue (std::move (items));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeDisassembly
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeDisassembly (const DisassemblyData & data)
{
    std::vector<JsonValue>  lines;
    Members                 disassembly;



    for (const DisassemblyLine & line : data.lines)
    {
        std::vector<JsonValue>  bytes;
        Members                 members;



        for (Byte b : line.instruction.bytes)
        {
            bytes.push_back (MakeNumber (b));
        }

        members = Members { { "address",        MakeNumber (line.instruction.address) },
                            { "bytes",          JsonValue (std::move (bytes)) },
                            { "mnemonic",       MakeString (line.instruction.mnemonic) },
                            { "operand",        MakeString (line.instruction.operand) },
                            { "operandAddress", line.instruction.hasOperandAddress ? MakeNumber (line.instruction.operandAddress) : JsonValue (nullptr) },
                            { "operandSymbol",  line.operandSymbol.empty() ? JsonValue (nullptr) : MakeString (line.operandSymbol) },
                            { "target",         line.instruction.hasTarget ? MakeNumber (line.instruction.target) : JsonValue (nullptr) },
                            { "label",          line.label.empty() ? JsonValue (nullptr) : MakeString (line.label) },
                            { "documented",     JsonValue (line.instruction.documented) } };

        //  A line has a comment only at a stop, for its resolved access.
        if (!line.instruction.comment.empty())
        {
            members.emplace_back ("comment", MakeString (line.instruction.comment));
        }

        lines.push_back (JsonValue (std::move (members)));
    }

    disassembly = Members { { "kind", MakeString ("disassembly") }, { "lines", JsonValue (std::move (lines)) } };

    //  Only a listing of a bank has one.
    if (!data.space.empty())
    {
        disassembly.emplace_back ("space", MakeString (data.space));
    }

    return JsonValue (std::move (disassembly));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeRegisterChange
//
//  What BPREG was given: the register's letter, and the value or the bit
//  and level when one was given.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeRegisterChange (const RegisterChangeSpec & spec)
{
    Members  members;



    members.emplace_back ("name", MakeString (RegisterChangeSpecText::GetLetter (spec.reg)));

    if (spec.bit.has_value())
    {
        members.emplace_back ("bit", MakeNumber (*spec.bit));
    }

    if (spec.value.has_value())
    {
        members.emplace_back ("value", MakeNumber (*spec.value));
    }

    return JsonValue (std::move (members));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeBeamStop
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeBeamStop (const BeamStop & beam)
{
    static constexpr const char  * kKinds[] = { "scanline", "position", "frame" };
    Members                        members;



    members.emplace_back ("kind", MakeString (kKinds[(int) beam.kind]));

    if (beam.kind != BeamStopKind::Frame)
    {
        members.emplace_back ("scanline", MakeNumber ((int64_t) beam.scanline));
    }

    if (beam.kind == BeamStopKind::Scanline)
    {
        members.emplace_back ("last", MakeNumber ((int64_t) beam.last));
    }

    if (beam.kind == BeamStopKind::Position)
    {
        members.emplace_back ("cycle", MakeNumber ((int64_t) beam.cycle));
    }

    return JsonValue (std::move (members));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeBreakpoint
//
//  Fields that do not apply to the kind are omitted.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeBreakpoint (const BreakpointInfo & breakpoint)
{
    Members  members;
    bool     hasRange = breakpoint.kind == BreakpointKind::Address || breakpoint.kind == BreakpointKind::Memory ||
                        breakpoint.kind == BreakpointKind::MemoryValue;



    members.emplace_back ("id",   MakeNumber (breakpoint.id));
    members.emplace_back ("kind", MakeString (GetBreakpointKindName (breakpoint.kind)));

    if (breakpoint.processor == DebugProcessor::Z80)
    {
        members.emplace_back ("cpu", MakeString (kpszZ80Cpu));
    }

    if (hasRange)
    {
        members.emplace_back ("address", MakeNumber (breakpoint.address));
        members.emplace_back ("last",    MakeNumber (breakpoint.last));

        AddSpace (breakpoint.space, breakpoint.address, members);
    }

    if (!breakpoint.moreAddresses.empty())
    {
        std::vector<JsonValue>  more;

        for (Word address : breakpoint.moreAddresses)
        {
            more.push_back (MakeNumber (address));
        }

        members.emplace_back ("moreAddresses", JsonValue (std::move (more)));
    }

    if (breakpoint.kind == BreakpointKind::Opcode)
    {
        members.emplace_back ("opcode", MakeNumber (breakpoint.opcode));
    }

    if (breakpoint.opcodePrefix != 0)
    {
        members.emplace_back ("prefix", MakeNumber (breakpoint.opcodePrefix));
    }

    if (breakpoint.value.has_value())
    {
        members.emplace_back ("value", MakeNumber (*breakpoint.value));
    }

    if (!breakpoint.condition.empty())
    {
        members.emplace_back ("condition", MakeString (breakpoint.condition));
    }

    if (breakpoint.kind == BreakpointKind::Memory)
    {
        members.emplace_back ("access", MakeString (GetAccessName (breakpoint.access)));
        members.emplace_back ("mode",   MakeString (GetWatchModeName (breakpoint.mode)));
    }

    if (breakpoint.disk.has_value())
    {
        members.emplace_back ("disk", MakeDiskSpec (*breakpoint.disk, breakpoint.resolved));
    }

    if (breakpoint.resolved.has_value())
    {
        members.emplace_back ("resolved", MakeNumber (*breakpoint.resolved));
    }

    if (breakpoint.kind == BreakpointKind::BasicLine)
    {
        members.emplace_back ("line", MakeNumber (breakpoint.address));
    }

    if (breakpoint.kind == BreakpointKind::BasicVariable)
    {
        members.emplace_back ("variable", MakeString (breakpoint.basicName));
    }

    if (breakpoint.pascalSpec.has_value())
    {
        members.emplace_back ("pascal", MakePascalSpec (*breakpoint.pascalSpec));
    }

    if (breakpoint.registerChange.has_value())
    {
        members.emplace_back ("register", MakeRegisterChange (*breakpoint.registerChange));
    }

    if (!breakpoint.name.empty())
    {
        members.emplace_back ("name", MakeString (breakpoint.name));
    }

    members.emplace_back ("enabled",   JsonValue (breakpoint.enabled));
    members.emplace_back ("temporary", JsonValue (breakpoint.temporary));
    members.emplace_back ("stops",     JsonValue (breakpoint.stops));
    members.emplace_back ("hits",      MakeNumber (breakpoint.hits));
    return JsonValue (std::move (members));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeWatchList
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeWatchList (const WatchListData & data)
{
    static constexpr const char * kKinds[] = { "watchList", "zeroPageList", "bookmarkList" };
    std::vector<JsonValue>  entries;



    for (const WatchEntry & entry : data.entries)
    {
        Members  members = { { "id",      MakeNumber (entry.id) },
                             { "address", MakeNumber (entry.address) },
                             { "enabled", JsonValue (entry.enabled) },
                             { "value",   entry.value.has_value() ? MakeNumber (*entry.value) : JsonValue (nullptr) } };



        if (entry.processor == DebugProcessor::Z80)
        {
            members.emplace_back ("cpu", MakeString (kpszZ80Cpu));
        }

        //  A BASIC watch has its variable and the value as PRINT writes it.
        if (!entry.basicName.empty())
        {
            members.emplace_back ("basic",      MakeString (entry.basicName));
            members.emplace_back ("basicValue", entry.basicValue.has_value() ? MakeString (*entry.basicValue) : JsonValue (nullptr));
        }

        //  A typed watch has its text, and a register's or an expression's
        //  value as hex text.
        if (!entry.expression.empty())
        {
            members.emplace_back ("expression", MakeString (entry.expression));
            members.emplace_back ("valueText",  entry.valueText.has_value() ? MakeString (*entry.valueText) : JsonValue (nullptr));
            members.emplace_back ("error",      entry.error.empty() ? JsonValue (nullptr) : MakeString (entry.error));
        }

        AddSpace (entry.space, entry.address, members);
        entries.push_back (JsonValue (std::move (members)));
    }

    return JsonValue (Members { { "kind", MakeString (kKinds[(int) data.kind]) }, { "entries", JsonValue (std::move (entries)) } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeStack
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeStack (const StackData & data)
{
    std::vector<JsonValue>  entries;



    for (const StackEntry & entry : data.entries)
    {
        entries.push_back (JsonValue (Members { { "address", MakeNumber (entry.address) }, { "value", MakeNumber (entry.value) } }));
    }

    return JsonValue (Members { { "kind", MakeString ("stack") }, { "sp", MakeNumber (data.sp) }, { "entries", JsonValue (std::move (entries)) } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeSoftSwitches
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeSoftSwitches (const SoftSwitchData & data)
{
    std::vector<JsonValue>  switches;



    for (const SoftSwitch & entry : data.switches)
    {
        switches.push_back (JsonValue (Members { { "name", MakeString (entry.name) }, { "value", JsonValue (entry.value) } }));
    }

    return JsonValue (Members { { "kind", MakeString ("softSwitches") }, { "switches", JsonValue (std::move (switches)) } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::AddSpace
//
//  An `at` field with the address in its bank, as `BANK2:3000`, for an
//  address outside the current view; nothing for the current view.
//
////////////////////////////////////////////////////////////////////////////////

void ReplyJson::AddSpace (const DebugAddress & space, Word address, Members & members)
{
    if (!space.IsCurrentView())
    {
        members.emplace_back ("at", MakeString (DebugAddress::MakeInSpace (space, address).Format (DebugAddress::kColon)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeSymbols
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeSymbols (const SymbolData & data)
{
    std::vector<JsonValue>  symbols;



    for (const SymbolInfo & symbol : data.symbols)
    {
        Members  members = { { "name",     MakeString (symbol.name) },
                             { "address",  MakeNumber (symbol.address) },
                             { "table",    MakeString (GetSymbolTableName (symbol.table)) },
                             { "constant", JsonValue (symbol.isConstant) },
                             { "size",     MakeNumber (symbol.size) } };



        AddSpace (symbol.space, symbol.address, members);
        symbols.push_back (JsonValue (std::move (members)));
    }

    return JsonValue (Members { { "kind", MakeString ("symbols") }, { "symbols", JsonValue (std::move (symbols)) } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakeTextArray
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakeTextArray (const std::vector<std::string> & lines)
{
    std::vector<JsonValue>  values;



    for (const std::string & line : lines)
    {
        values.push_back (MakeString (line));
    }

    return JsonValue (std::move (values));
}
