#include "Pch.h"

#include "Debugger/AppleWinFormatter.h"

#include "Debugger/CallStack.h"
#include "Debugger/CommandModeNames.h"
#include "Debugger/DiskBreakSpecText.h"
#include "Debugger/Pascal/PascalReplyText.h"
#include "Debugger/RegisterChangeSpecText.h"
#include "Debugger/ReplyJson.h"
#include "Debugger/SoftRegisterText.h"
#include "Debugger/Z80RegisterText.h"
#include "Debugger/TraceInterruptMarks.h"
#include "Utils.h"
#include "Z80/Z80RegisterNames.h"
#include "Z80/Z80Opcode.h"





//  Each trace column's width in a line of text, and the blanks after it, by
//  TraceColumn.
static constexpr std::pair<size_t, size_t>  s_kTraceCells[TraceColumns::kCount] =
{
    { 12, 2 },   // cycles
    { 4,  2 },   // PC
    { 8,  2 },   // bytes
    { 8,  1 },   // label
    { 14, 1 },   // instruction
    { 29, 2 },   // registers
    { 20, 2 },   // access
    { 4,  1 },   // A
    { 4,  1 },   // X
    { 4,  1 },   // Y
    { 5,  1 },   // SP
    { 8,  2 },   // flags
    { 5,  2 },   // processor
    { 7,  1 },   // AF
    { 7,  1 },   // BC
    { 7,  1 },   // DE
    { 7,  1 },   // HL
    { 7,  1 },   // IX
    { 7,  1 },   // IY
};

//  The bytes' width on a machine with a Z80, whose instructions have up to four.
static constexpr size_t  s_kZ80BytesWidth = 11;





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::Format
//
//  The data's lines go after any text a handler wrote. The separator goes
//  between a bank and its address in the watch, bookmark, symbol and data
//  block lists: `/` for the Monitor and GSSquared modes.
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::Format (Reply & reply, char separator)
{
    if (reply.status != CommandStatus::Ok)
    {
        FormatError (reply);
        return;
    }

    FormatData (reply.data, separator, reply.text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatStop
//
//  The stop's description, then each of its notes on a line of its own.
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinFormatter::FormatStop (const StopEvent & stop)
{
    std::string  text = DescribeStop (stop);



    for (const std::string & note : stop.notes)
    {
        text += "\n" + note;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::DescribeStop
//
//  A watchpoint stop says who touched what: the access, the value, the byte
//  a write replaced when it is known, and the instruction that did it. A
//  before-mode stop has no value yet. A read before written says so, with
//  the value read. A disk stop is its report, and any other stop with a disk
//  report has the report's lines after it. An unstable opcode's stop has the
//  mnemonic. Any other stop is its reason and PC. A stop with its breakpoint
//  or its place in the video frame has that in the text.
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinFormatter::DescribeStop (const StopEvent & stop)
{
    static constexpr const char * kReasons[] = { "Breakpoint", "Data breakpoint", "Step", "Stopped", "Budget", "Paused", "BRK", "Invalid opcode", "Reset", "Disk breakpoint",
                                                 "BASIC step", "BASIC error", "Unstable opcode", "Pascal step", "Pascal error" };
    std::string                   text;



    if (stop.beam.has_value())
    {
        return DescribeBeamStop (stop) + JoinDiskReport (stop);
    }

    if (stop.breakpoint.has_value())
    {
        return DescribeBreakpointStop (stop);
    }

    if (stop.reason == StopReason::Watchpoint && stop.watch.has_value())
    {
        const WatchHit & hit = *stop.watch;



        if (hit.isUnwritten)
        {
            return std::format ("Read before written: ${:02X} from ${:04X} by ${:04X}", hit.value, hit.address, hit.accessPc);
        }

        if (hit.mode == WatchMode::Before)
        {
            text = std::format ("Data breakpoint #{}: {} of {}${:04X} by {}${:04X}, before the access",
                                hit.id, hit.access == WatchAccess::Read ? "read" : "write",
                                DebugProcessorText::GetPrefix (hit.space), hit.address, DebugProcessorText::GetPrefix (hit.processor), hit.accessPc);
        }
        else
        {
            text = std::format ("Data breakpoint #{}: {} ${:02X} {} {}${:04X} by {}${:04X}",
                                hit.id,
                                hit.access == WatchAccess::Read ? "Read" : "Write",
                                hit.value,
                                hit.access == WatchAccess::Read ? "from" : "to",
                                DebugProcessorText::GetPrefix (hit.space),
                                hit.address,
                                DebugProcessorText::GetPrefix (hit.processor),
                                hit.accessPc);

            if (hit.previous.has_value())
            {
                text += std::format (" (was ${:02X})", *hit.previous);
            }
        }

        return text + FormatCondition (stop) + JoinDiskReport (stop);
    }

    if (stop.basic.has_value() && stop.basic->isBasicStop)
    {
        return DescribeBasicStop (stop) + JoinDiskReport (stop);
    }

    if (stop.pascalReport.has_value() && stop.pascalReport->isPascalStop)
    {
        return PascalReplyText::DescribeStop (stop) + FormatCondition (stop) + JoinDiskReport (stop);
    }

    if (stop.reason == StopReason::Disk && stop.disk.has_value())
    {
        Lines  lines;



        FormatDiskReport (*stop.disk, lines);
        lines.front() += FormatCondition (stop);

        for (const std::string & line : lines)
        {
            text += (text.empty() ? "" : "\n") + line;
        }

        return text;
    }

    text = std::format ("{} at {}${:04X}", kReasons[(int) stop.reason], DebugProcessorText::GetPrefix (stop.processor), stop.pc);

    if (stop.reason == StopReason::UnstableOpcode)
    {
        text = std::format ("{}: {} at ${:04X}", kReasons[(int) stop.reason], stop.mnemonic, stop.pc);
    }

    if (stop.breakpointId.has_value())
    {
        text = std::format ("Breakpoint #{} at {}${:04X}", *stop.breakpointId, DebugProcessorText::GetPrefix (stop.processor), stop.pc);
    }

    text += FormatCondition (stop);

    if (stop.sourceLine > 0)
    {
        text += std::format (", {} line {}", stop.sourceFile, stop.sourceLine);
    }

    if (stop.basic.has_value() && stop.basic->line.has_value())
    {
        text += std::format (", BASIC line {}", *stop.basic->line);
    }

    if (stop.pascalReport.has_value())
    {
        text += ", Pascal " + PascalReplyText::GetPlace (*stop.pascalReport);
    }

    return text + JoinDiskReport (stop);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::DescribeBasicStop
//
//  An error reads as Applesoft prints it, ?SYNTAX ERROR IN 20, with its code
//  and whether ONERR was on to take it. A string variable's values are in
//  quotes.
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinFormatter::DescribeBasicStop (const StopEvent & stop)
{
    const BasicStopReport  & report  = *stop.basic;
    std::string              at      = report.line.has_value() ? std::format ("line {}", *report.line) : std::string ("direct mode");



    if (stop.reason == StopReason::BasicStep)
    {
        return "BASIC step to " + at;
    }

    if (stop.reason == StopReason::BasicError)
    {
        return "BASIC error: " + FormatBasicError (report);
    }

    if (!report.variable.empty())
    {
        return std::format ("Breakpoint #{}: {} {}", stop.breakpointId.value_or (0), report.variable, FormatBasicChange (report));
    }

    return std::format ("Breakpoint #{} at BASIC {}", stop.breakpointId.value_or (0), at);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::JoinDiskReport
//
//  A disk report's lines, each after a newline, for a stop that came
//  another way; nothing when the stop has none.
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinFormatter::JoinDiskReport (const StopEvent & stop)
{
    Lines        lines;
    std::string  text;



    if (stop.disk.has_value())
    {
        FormatDiskReport (*stop.disk, lines);
    }

    for (const std::string & line : lines)
    {
        text += "\n" + line;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatCondition
//
//  The IF expression that let the stop through and its value, or the
//  reason it couldn't be evaluated, or nothing.
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinFormatter::FormatCondition (const StopEvent & stop)
{
    if (!stop.condition.empty() && !stop.conditionError.empty())
    {
        return std::format (", IF {} can't be evaluated: {}", stop.condition, stop.conditionError);
    }

    if (stop.condition.empty() || !stop.conditionValue.has_value())
    {
        return std::string();
    }

    int32_t  value = *stop.conditionValue;



    if (value < 0)
    {
        return std::format (", IF {} is -${:X}", stop.condition, (uint32_t) -(int64_t) value);
    }

    return std::format (", IF {} is ${:X}", stop.condition, (uint32_t) value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatFlags
//
//  NVRBDIZC, most significant first, with a letter for a set flag and a
//  period for a clear one.
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinFormatter::FormatFlags (Byte p)
{
    static constexpr const char  kLetters[] = "NVRBDIZC";
    static constexpr int         kFlagCount = 8;
    std::string                  flags;



    for (int i = 0; i < kFlagCount; ++i)
    {
        flags += (p & (0x80 >> i)) ? kLetters[i] : '.';
    }

    return flags;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatAddress
//
//  A single address or an inclusive range, each with its bank in front, then
//  the other addresses of a source line breakpoint.
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinFormatter::FormatAddress (const BreakpointInfo & breakpoint)
{
    std::string  prefix = DebugProcessorText::GetPrefix (breakpoint.processor);
    std::string  space  = breakpoint.space.FormatPrefix (DebugAddress::kColon);
    std::string  text   = (breakpoint.last > breakpoint.address)
                        ? std::format ("{}{}${:04X}-{}${:04X}", prefix, space, breakpoint.address, space, breakpoint.last)
                        : std::format ("{}{}${:04X}", prefix, space, breakpoint.address);



    for (Word address : breakpoint.moreAddresses)
    {
        text += std::format (", {}{}${:04X}", prefix, space, address);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatError
//
//  Line 1 is the label; line 2 states the detail, indented under the label's
//  text.
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatError (Reply & reply)
{
    reply.text.push_back ("Error: " + reply.error.label);

    if (!reply.error.detail.empty())
    {
        reply.text.push_back (std::string (kDetailIndent, ' ') + reply.error.detail);
    }

    if (!reply.error.usage.empty())
    {
        reply.text.push_back (std::string (kDetailIndent, ' ') + "Usage: " + reply.error.usage);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatData
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatData (const ReplyData & data, char separator, Lines & lines)
{
    if      (auto * v = std::get_if<RegistersData>      (&data)) { FormatRegisters      (*v, lines); }
    else if (auto * v = std::get_if<MemoryData>         (&data)) { FormatMemory         (*v, lines); }
    else if (auto * v = std::get_if<DisassemblyData>    (&data)) { FormatDisassembly    (*v, lines); }
    else if (auto * v = std::get_if<BreakpointSetData>  (&data)) { FormatBreakpointSet  (*v, lines); }
    else if (auto * v = std::get_if<BreakpointListData> (&data)) { FormatBreakpointList (*v, lines); }
    else if (auto * v = std::get_if<WatchListData>      (&data)) { FormatWatchList      (*v, separator, lines); }
    else if (auto * v = std::get_if<SearchHitsData>     (&data)) { FormatSearchHits     (*v, lines); }
    else if (auto * v = std::get_if<StackData>          (&data)) { FormatStack          (*v, lines); }
    else if (auto * v = std::get_if<SoftSwitchData>     (&data)) { FormatSoftSwitches   (*v, lines); }
    else if (auto * v = std::get_if<SymbolData>         (&data)) { FormatSymbols        (*v, separator, lines); }
    else if (auto * v = std::get_if<FileIoData>         (&data)) { FormatFileIo         (*v, lines); }
    else if (auto * v = std::get_if<CompareData>        (&data)) { FormatCompare        (*v, lines); }
    else if (auto * v = std::get_if<DataBlockListData>  (&data)) { FormatDataBlocks     (*v, separator, lines); }
    else if (auto * v = std::get_if<ProfileData>        (&data)) { FormatProfile        (*v, lines); }
    else if (auto * v = std::get_if<TraceData>          (&data)) { FormatTrace          (*v, lines); }
    else if (auto * v = std::get_if<CalcData>           (&data)) { FormatCalc           (*v, lines); }
    else if (auto * v = std::get_if<StepFilterData>     (&data)) { FormatStepFilter     (*v, lines); }
    else if (auto * v = std::get_if<CallStackData>      (&data)) { FormatCallStack      (*v, lines); }
    else if (auto * v = std::get_if<BasicVariablesData> (&data)) { FormatBasicVariables (*v, lines); }
    else if (auto * v = std::get_if<BasicStackData>     (&data)) { FormatBasicStack     (*v, lines); }
    else if (auto * v = std::get_if<PascalData>         (&data)) { PascalReplyText::Format   (*v, lines); }
    else if (auto * v = std::get_if<ProjectData>        (&data))
    {
        for (const ProjectData::Entry & entry : v->levels)
        {
            lines.push_back (std::format ("{:<7}  {}: {} {}{}", ProjectLevelNames::GetName (entry.level), entry.label, entry.items,
                                          Utils::GetSingularOrPluralForm ((long long) entry.items, "item", "items"), (entry.level == v->newItems) ? ", new items are kept here" : ""));
            lines.push_back ("         " + entry.file);
        }
    }
    else if (auto * v = std::get_if<TextScreenData>     (&data)) { lines.insert (lines.end(), v->rows.begin(), v->rows.end()); }
    else if (auto * v = std::get_if<PanelData>          (&data)) { FormatPanel (*v, lines); }
    else if (auto * v = std::get_if<ScreenshotData>     (&data)) { lines.push_back (std::format ("Saved a {}x{} screenshot to {}", v->width, v->height, v->path)); }
    else if (auto * v = std::get_if<CallStackModeData>  (&data)) { lines.push_back (std::format ("Call stack: {}", CallStack::GetMechanismName (v->mechanism))); }
    else if (auto * v = std::get_if<MessageData>        (&data)) { lines.insert (lines.end(), v->lines.begin(), v->lines.end()); }
    else if (auto * v = std::get_if<BreakpointMessagesData> (&data))
    {
        lines.insert (lines.end(), v->messages.begin(), v->messages.end());

        if (v->messages.empty())
        {
            lines.push_back ("No breakpoint messages.");
        }
    }
    else if (auto * v = std::get_if<CyclesData>         (&data)) { lines.push_back (std::format ("Cycles: {}", v->count)); }
    else if (auto * v = std::get_if<ModeData>           (&data)) { lines.push_back ("Mode: " + CommandModeNames::GetUpperName (v->mode)); }
    else if (auto * v = std::get_if<ProcessorData>      (&data)) { lines.push_back ("CPU: " + v->name); }
    else if (auto * v = std::get_if<VideoInfoData>      (&data)) { lines.push_back (std::format ("Scanline ${:X}, cycle ${:X}", v->scanline, v->cycleInLine)); }
    else if (auto * v = std::get_if<BranchRecordData>   (&data)) { lines.push_back (v->address.has_value() ? std::format ("Last branch at ${:04X}", *v->address) : std::string ("No branch recorded.")); }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatRegisters
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatRegisters (const RegistersData & data, Lines & lines)
{
    const Cpu6502Registers  & r    = data.registers;
    std::string               text = std::format ("A:{:02X} X:{:02X} Y:{:02X} P:{:02X} S:{:02X} PC:{:04X}",
                                                  r.a, r.x, r.y, r.p, r.sp, r.pc);



    if (data.z80.has_value())
    {
        for (const std::string & line : Z80RegisterText::GetLines (*data.z80, data.only))
        {
            lines.push_back (line);
        }

        return;
    }

    for (const DebugMachineRegister & reg : data.machine)
    {
        text += std::format (" {}:{:02X}", reg.name, reg.value);
    }

    if (!SoftRegisterText::IsRegisterName (data.only))
    {
        lines.push_back (std::format ("{}  {}", text, FormatFlags (r.p)));
    }

    if (data.softRegisters.has_value())
    {
        for (const std::string & line : SoftRegisterText::GetLines (*data.softRegisters, data.only, ':', false))
        {
            lines.push_back (line);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatMemory
//
//  Eight bytes per row and their characters with the high bit stripped. An
//  unreadable I/O byte shows as ?? and a period.
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatMemory (const MemoryData & data, Lines & lines)
{
    static constexpr Byte  kLowBits    = 0x7F;
    static constexpr Byte  kFirstPrint = 0x20;
    static constexpr Byte  kLastPrint  = 0x7E;



    for (const MemoryRow & row : data.rows)
    {
        std::string  hex   = std::format ("{}{}{:04X}:", DebugProcessorText::GetPrefix (data.processor), data.GetAddressPrefix (':'), row.address);
        std::string  ascii;



        for (const std::optional<Byte> & cell : row.bytes)
        {
            Byte  ch = cell.has_value() ? (Byte) (*cell & kLowBits) : 0;



            hex   += cell.has_value() ? std::format (" {:02X}", *cell) : std::string (" ??");
            ascii += (cell.has_value() && ch >= kFirstPrint && ch <= kLastPrint) ? (char) ch : '.';
        }

        hex.append ((size_t) (kBytesPerRow - (int) row.bytes.size()) * 3, ' ');
        lines.push_back (hex + "  " + ascii);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatDisassembly
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatDisassembly (const DisassemblyData & data, Lines & lines)
{
    static constexpr size_t  kBytesColumn    = 9;
    static constexpr size_t  kZ80BytesColumn = 12;
    size_t                   bytesColumn     = (data.processor == DebugProcessor::Z80) ? kZ80BytesColumn : kBytesColumn;
    size_t                   labelWidth      = 0;



    for (const DisassemblyLine & line : data.lines)
    {
        labelWidth = std::max (labelWidth, line.label.size());
    }

    for (const DisassemblyLine & line : data.lines)
    {
        std::string  bytes;
        std::string  label;
        std::string  text;



        for (Byte b : line.instruction.bytes)
        {
            bytes += std::format ("{:02X} ", b);
        }

        bytes.resize (std::max (bytes.size(), bytesColumn), ' ');

        if (labelWidth > 0)
        {
            label = std::format ("{:<{}} ", line.label, labelWidth);
        }

        text = std::format ("{}{}{:04X}: {}{}{:<4} {}", DebugProcessorText::GetPrefix (data.processor), data.GetAddressPrefix (':'), line.instruction.address, bytes, label,
                            line.instruction.mnemonic, line.GetShownOperand());

        while (!text.empty() && text.back() == ' ')
        {
            text.pop_back();
        }

        lines.push_back (text + line.GetShownComment());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatBreakpointSet
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatBreakpointSet (const BreakpointSetData & data, Lines & lines)
{
    const BreakpointInfo  & info   = data.breakpoint;
    bool                    isCall = info.disk.has_value() && (info.disk->event == DiskEvent::RwtsCall || info.disk->event == DiskEvent::DriverCall);
    const char            * vector = (isCall && info.disk->event == DiskEvent::RwtsCall) ? "$03D9 has no JMP" : "the device vector has no routine";



    if (info.kind != BreakpointKind::Disk)
    {
        lines.push_back (std::format ("Breakpoint #{} set {}", info.id, DescribeBreakpoint (info)));
    }
    else
    {
        lines.push_back (std::format ("Set disk breakpoint #{} ({}){}", info.id, DiskBreakSpecText::GetDescription (*info.disk),
                                      (isCall && !info.resolved.has_value()) ? std::format (", unresolved: {} yet", vector) : std::string()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::AppendVideoBreaks
//
//  The BPV scanline break and the BPBEAM break, after the list, in every
//  mode's list layout: they have no id, so no layout has a column for them.
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::AppendVideoBreaks (const BreakpointListData & data, std::vector<std::string> & lines)
{
    if (data.videoBreak.has_value())
    {
        lines.push_back (std::format ("Video break on scanlines ${:X}-${:X}, removed after its first stop.", data.videoBreak->first, data.videoBreak->second));
    }

    if (data.beamBreak.has_value())
    {
        lines.push_back (std::format ("Beam break at scanline ${:X}, cycle ${:X}, removed after its first stop.", data.beamBreak->first, data.beamBreak->second));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatBreakpointList
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatBreakpointList (const BreakpointListData & data, Lines & lines)
{
    if (data.breakpoints.empty() && !data.videoBreak.has_value() && !data.beamBreak.has_value())
    {
        lines.push_back ("No breakpoints.");
        return;
    }

    for (const BreakpointInfo & breakpoint : data.breakpoints)
    {
        lines.push_back (std::format ("#{} {} {}{}, hits {}",
                                      breakpoint.id,
                                      breakpoint.enabled ? "enabled " : "disabled",
                                      DescribeBreakpoint (breakpoint),
                                      breakpoint.name.empty() ? std::string() : std::format (", \"{}\"", breakpoint.name),
                                      breakpoint.hits));
    }

    AppendVideoBreaks (data, lines);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatWatchList
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatWatchList (const WatchListData & data, char separator, Lines & lines)
{
    static constexpr const char * kEmpty[] = { "No watches.", "No zero-page pointers.", "No bookmarks." };



    if (data.entries.empty())
    {
        lines.push_back (kEmpty[(int) data.kind]);
        return;
    }

    for (const WatchEntry & entry : data.entries)
    {
        std::string  prefix = DebugProcessorText::GetPrefix (entry.processor, separator);
        std::string  text   = !entry.basicName.empty()  ? std::format ("#{} {}", entry.id, entry.basicName)
                            : !entry.expression.empty() ? std::format ("#{} {}{}", entry.id, prefix, entry.expression)
                            :                             std::format ("#{} {}{}${:04X}", entry.id, prefix, entry.space.FormatPrefix (separator), entry.address);



        if (!entry.basicName.empty())
        {
            text += " = " + entry.basicValue.value_or ("--");
        }
        else if (entry.valueText.has_value())
        {
            text += (entry.valueText->starts_with ('"') ? " = " : " = $") + *entry.valueText;
        }
        else if (!entry.expression.empty() && !entry.value.has_value())
        {
            text += entry.error.empty() ? std::string (" = --") : " = -- (" + entry.error + ")";
        }
        else if (entry.value.has_value() && data.kind == WatchListKind::ZeroPage)
        {
            text += std::format (" -> ${:04X}", *entry.value);
        }
        else if (entry.value.has_value())
        {
            text += std::format (" = ${:04X}", *entry.value);
        }

        if (!entry.enabled)
        {
            text += " (disabled)";
        }

        lines.push_back (text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::GetBankPrefix
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinFormatter::GetBankPrefix (MemoryRegion region, char separator, DebugProcessor processor)
{
    std::string  prefix = DebugProcessorText::GetPrefix (processor, separator);



    if (prefix.empty() && region == MemoryRegion::AuxRam)
    {
        prefix = std::format ("AUX{}", separator);
    }
    else if (region == MemoryRegion::SystemBank)
    {
        prefix = std::format ("SYSTEM{}", separator);
    }
    else if (region >= MemoryRegion::Bank0 && region <= MemoryRegion::BankLast)
    {
        prefix = std::format ("BANK{:X}{}", (int) region - (int) MemoryRegion::Bank0, separator);
    }

    return prefix;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatSearchHits
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatSearchHits (const SearchHitsData & data, Lines & lines)
{
    std::string  text = std::format ("Found {}:", data.addresses.size());



    if (data.addresses.empty())
    {
        lines.push_back ("Not found.");
        return;
    }

    for (size_t i = 0; i < data.addresses.size(); ++i)
    {
        MemoryRegion  region = (i < data.regions.size()) ? data.regions[i] : MemoryRegion::MainRam;



        text += std::format (" {}${:04X}", GetBankPrefix (region, ':', data.processor), data.addresses[i]);
    }

    lines.push_back (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatStack
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatStack (const StackData & data, Lines & lines)
{
    if (data.processor == DebugProcessor::Z80)
    {
        lines.push_back (std::format ("SP:{:04X}", data.sp));

        for (const StackEntry & entry : data.entries)
        {
            lines.push_back (std::format ("{}{:04X}: {:04X}", DebugProcessorText::GetPrefix (data.processor), entry.address, entry.value));
        }

        return;
    }

    lines.push_back (std::format ("S:{:02X}", data.sp));

    for (const StackEntry & entry : data.entries)
    {
        lines.push_back (std::format ("{:04X}: {:02X}", entry.address, entry.value));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatSoftSwitches
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatSoftSwitches (const SoftSwitchData & data, Lines & lines)
{
    for (const SoftSwitch & entry : data.switches)
    {
        lines.push_back (std::format ("{:<10} {}", entry.name, entry.value ? "on" : "off"));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatSymbols
//
//  `$FDED COUT (main)`, with `, constant` after the table for an equate.
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatSymbols (const SymbolData & data, char separator, Lines & lines)
{
    if (data.symbols.empty())
    {
        lines.push_back ("No symbols.");
        return;
    }

    for (const SymbolInfo & symbol : data.symbols)
    {
        lines.push_back (std::format ("{}${:04X} {} ({}{})", symbol.space.FormatPrefix (separator), symbol.address, symbol.name, ReplyJson::GetSymbolTableName (symbol.table),
                                      symbol.isConstant ? ", constant" : ""));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatFileIo
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatFileIo (const FileIoData & data, Lines & lines)
{
    std::string  prefix = DebugProcessorText::GetPrefix (data.processor);
    std::string  text   = data.isLoad
                            ? std::format ("Loaded {} bytes at {}${:04X}{}", data.transferred, prefix, data.address, data.echo)
                            : std::format ("Saved {} bytes from {}${:04X}{}", data.transferred, prefix, data.address, data.echo);



    if (data.mismatch)
    {
        text += "; the file and the range differ in size";
    }

    lines.push_back (text);

    if (data.entry.has_value())
    {
        lines.push_back (std::format ("PC set to the entry point, ${:04X}.", *data.entry));
    }

    for (size_t at = 0; at < data.companion.size(); )
    {
        size_t  end = (std::min) (data.companion.find ('\n', at), data.companion.size());



        lines.push_back (data.companion.substr (at, end - at));
        at = end + 1;
    }

    //  Only a save that read aux RAM lists its regions; an all-main save
    //  matches what a typed address reads.
    if (data.processor == DebugProcessor::M6502 && std::ranges::any_of (data.regions, [] (const RegionSpan & span) { return span.region == MemoryRegion::AuxRam; }))
    {
        for (const RegionSpan & span : data.regions)
        {
            lines.push_back (std::format ("  ${:04X}-${:04X} from {}", span.first, span.last, span.region == MemoryRegion::AuxRam ? "aux RAM" : "main memory"));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatCompare
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatCompare (const CompareData & data, Lines & lines)
{
    std::string  prefix = DebugProcessorText::GetPrefix (data.processor);



    lines.push_back (std::format ("Compared {} byte{}, {} differ.", data.compared, data.compared == 1 ? "" : "s", data.differences.size()));

    for (const CompareDifference & difference : data.differences)
    {
        lines.push_back (std::format ("{}{:04X}: {:02X}  {}{:04X}: {:02X}", prefix, difference.address, difference.value, prefix, difference.other, difference.otherValue));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatDataBlocks
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatDataBlocks (const DataBlockListData & data, char separator, Lines & lines)
{
    static constexpr const char * kKinds[] = { "bytes", "words", "address", "text", "float" };



    if (data.blocks.empty())
    {
        lines.push_back ("No data blocks.");
        return;
    }

    for (const DataBlock & block : data.blocks)
    {
        std::string  prefix = block.space.FormatPrefix (separator);



        lines.push_back (std::format ("{:<12} {}${:04X}-{}${:04X}  {}", block.name, prefix, block.first, prefix, block.last, kKinds[(int) block.kind]));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatStepFilter
//
//  One routine a line: its name when it was given one, then its address or
//  range.
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatStepFilter (const StepFilterData & data, Lines & lines)
{
    std::string  where;



    if (data.entries.empty())
    {
        lines.push_back ("The step filter is empty.");
        return;
    }

    for (const StepFilterEntry & entry : data.entries)
    {
        where = (entry.first == entry.last) ? std::format ("${:04X}", entry.first) : std::format ("${:04X}-${:04X}", entry.first, entry.last);
        lines.push_back (entry.name.empty() ? where : std::format ("{:<12} {}", entry.name, where));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatTrace
//
//  A line for the state and the count retained, one for where history starts
//  when the window starts before it, then one per entry.
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatTrace (const TraceData & data, Lines & lines)
{
    if (data.isFromHistory)
    {
        lines.push_back (std::format ("The Wayback Machine has {} {}.", data.total, data.total == 1 ? "instruction" : "instructions"));
    }
    else
    {
        lines.push_back (std::format ("Trace {}, {} {} retained.", data.isOn ? "on" : "off", data.total, data.total == 1 ? "entry" : "entries"));
    }

    if (data.historyStart.has_value())
    {
        lines.push_back (std::format ("History starts at cycle {}.", *data.historyStart));
    }

    for (const TraceRecord & record : data.entries)
    {
        lines.push_back (FormatTraceLine (record, data.hasZ80));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatTraceLine
//
//  Cycle count, address, the opcode bytes, the address's symbol, the
//  instruction, the registers before it, and the access: R or W, the
//  address, the byte, and the address's symbol. An interrupt handler's first
//  instruction is marked. On a machine with a Z80 the processor is after the
//  cycle count, and a Z80 instruction has the Z80's registers and no access.
//
//         5678901  0300  AD 00 C0  START    LDA $C000      A=00 X=00 Y=00 SP=FF nv-BdIzc  R C000=8D KBD
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinFormatter::FormatTraceLine (const TraceRecord & record, bool hasZ80)
{
    std::string  line;



    AppendTraceLine (line, record, TraceColumns::GetDefault (hasZ80), 0);
    return line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::AppendTraceLine
//
//  Each cell starts where the one before it ends or at the end of its width,
//  whichever is further, so the columns line up. The blanks are written only
//  ahead of a cell with text, so a line never ends in blanks. The mark of an
//  interrupt handler's first instruction is one more cell, after the ones
//  chosen. Without the processor's column, a Z80 address has its prefix.
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::AppendTraceLine (std::string & out, const TraceRecord & record, const TraceColumns & columns, uint64_t firstCycle)
{
    size_t  next   = out.size();
    bool    hasCpu = columns.IsShown (TraceColumn::Cpu);



    if (!record.isAvailable)
    {
        out += record.isRebuilding ? "  (being rebuilt from history)" : "  (not available: history could not be replayed here)";
        return;
    }

    for (const TraceColumns::Place & place : columns.GetPlaces())
    {
        const auto & [usual, gap] = s_kTraceCells[(size_t) place.column];
        size_t         width        = (hasCpu && place.column == TraceColumn::Bytes) ? s_kZ80BytesWidth : usual;
        size_t         end          = out.size();
        size_t         start        = next;

        if (!place.isShown)
        {
            continue;
        }

        out.append (start - end, ' ');

        if (!hasCpu && place.column == TraceColumn::Pc)
        {
            out += DebugProcessorText::GetPrefix (record.processor);
        }

        AppendTraceCell (out, record, place.column, firstCycle);

        next = std::max (out.size(), start + width) + gap;

        if (out.size() == start)
        {
            out.resize (end);
        }
    }

    TraceInterruptMarks::Append (out, record);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::AppendTraceCell
//
//  The digits are written one at a time, since std::format for each field
//  is most of the time a long save takes.
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::AppendTraceCell (std::string & out, const TraceRecord & record, TraceColumn column, uint64_t firstCycle)
{
    static constexpr char     kHex[]      = "0123456789ABCDEF";
    static constexpr size_t   kCycleWidth = 12;
    bool                      isZ80       = record.processor == DebugProcessor::Z80;
    const Byte                bytes[]     = { record.opcode, record.op1, record.op2, record.op3 };
    Byte                      kept        = isZ80 ? (Byte) 4 : (Byte) 3;
    Byte                      count       = (record.length == 0 || record.length > kept) ? kept : record.length;
    char                      digits[24]  = {};
    char                    * end         = nullptr;



    auto  byte  = [&out] (Byte value)                             { out += kHex[value >> 4]; out += kHex[value & 0xF]; };
    auto  word  = [&byte] (Word value)                            { byte ((Byte) (value >> 8)); byte ((Byte) value); };
    auto  reg   = [&out, &byte] (const char * name, Byte value)   { out += name; byte (value); };
    auto  pair  = [&out, &word] (const char * name, Word value)   { out += name; word (value); };



    if (isZ80 && (column == TraceColumn::X || column == TraceColumn::Y || column == TraceColumn::Access))
    {
        return;
    }

    if (!isZ80 && column >= TraceColumn::Af)
    {
        return;
    }

    switch (column)
    {
    case TraceColumn::Cycles:
        end = std::to_chars (std::begin (digits), std::end (digits), record.cycles - firstCycle).ptr;

        out.append (((size_t) (end - digits) < kCycleWidth) ? kCycleWidth - (size_t) (end - digits) : 0, ' ');
        out.append (digits, end);
        break;

    case TraceColumn::Pc:
        word (record.pc);
        break;

    case TraceColumn::Bytes:
        for (Byte i = 0; i < count && record.dispatch == TraceInterrupt::None; i++)
        {
            if (i != 0)
            {
                out += ' ';
            }

            byte (bytes[i]);
        }

        break;

    case TraceColumn::Label:
        out += record.symbol;
        break;

    case TraceColumn::Instruction:
        out += record.instruction;
        break;

    case TraceColumn::Registers:
        if (isZ80)
        {
            pair ("AF=",  record.z80.af);
            pair (" BC=", record.z80.bc);
            pair (" DE=", record.z80.de);
            pair (" HL=", record.z80.hl);
            pair (" SP=", record.z80.sp);
            pair (" IX=", record.z80.ix);
            pair (" IY=", record.z80.iy);
            out += ' ';
            out += Z80RegisterNames::FormatFlags ((Byte) record.z80.af);
            break;
        }

        reg ("A=",   record.a);
        reg (" X=",  record.x);
        reg (" Y=",  record.y);
        reg (" SP=", record.sp);
        out += ' ';
        out += FormatFlags (record.p);
        break;

    case TraceColumn::Access:
        if (record.hasAccess)
        {
            out += record.accessIsWrite ? 'W' : 'R';
            out += ' ';

            if (record.accessSpace.GetSpace() == DebugAddressSpace::Bank)
            {
                out += FormatTraceAccess (record);
            }
            else
            {
                word (record.accessAddress);
            }

            out += '=';
            byte (record.accessData);

            if (!record.accessSymbol.empty())
            {
                out += ' ';
                out += record.accessSymbol;
            }
        }

        break;

    case TraceColumn::A:     reg ("A=",  isZ80 ? (Byte) (record.z80.af >> 8) : record.a); break;
    case TraceColumn::X:     reg ("X=",  record.x);  break;
    case TraceColumn::Y:     reg ("Y=",  record.y);  break;
    case TraceColumn::Cpu:   out += record.processorName;         break;
    case TraceColumn::Af:    pair ("AF=", record.z80.af);         break;
    case TraceColumn::Bc:    pair ("BC=", record.z80.bc);         break;
    case TraceColumn::De:    pair ("DE=", record.z80.de);         break;
    case TraceColumn::Hl:    pair ("HL=", record.z80.hl);         break;
    case TraceColumn::Ix:    pair ("IX=", record.z80.ix);         break;
    case TraceColumn::Iy:    pair ("IY=", record.z80.iy);         break;

    case TraceColumn::Sp:
        if (isZ80)
        {
            pair ("SP=", record.z80.sp);
            break;
        }

        reg ("SP=", record.sp);
        break;

    case TraceColumn::Flags:
        out += isZ80 ? Z80RegisterNames::FormatFlags ((Byte) record.z80.af) : FormatFlags (record.p);
        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatTraceAccess
//
//  An access in a numbered bank prints as BANK2:3000, so the same address in
//  two banks reads as two places. Any other access prints as four hex digits.
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinFormatter::FormatTraceAccess (const TraceRecord & record)
{
    if (record.accessSpace.GetSpace() == DebugAddressSpace::Bank)
    {
        return record.accessSpace.Format (DebugAddress::kColon);
    }

    return std::format ("{:04X}", record.accessAddress);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatTraceBytes
//
//  An entry not yet disassembled has no length, so its text is every byte in
//  the trace.
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinFormatter::FormatTraceBytes (const TraceRecord & record)
{
    std::string  text;



    AppendTraceCell (text, record, TraceColumn::Bytes, 0);
    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatCallStack
//
//  A line a frame, innermost first: the call site, how it was entered, the
//  routine and its symbol, and which mechanism found it. A break is a line
//  of its own between dashes.
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatCallStack (const CallStackData & data, Lines & lines)
{
    PascalReplyText::FormatFrames (data.pascalView.get(), lines);

    if (data.rows.empty())
    {
        lines.push_back ("No calls are on the stack.");
    }

    for (const CallStackRow & row : data.rows)
    {
        if (row.chainBreak.has_value())
        {
            lines.push_back (std::format ("-- {} --", CallStack::DescribeBreak (*row.chainBreak)));
        }
        else if (row.frame.has_value())
        {
            lines.push_back (FormatCallFrame (*row.frame));
        }
    }

    if (data.lastReturn.has_value())
    {
        lines.push_back ("Last return: " + FormatCallFrame (*data.lastReturn));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatCallFrame
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinFormatter::FormatCallFrame (const CallStackFrame & frame)
{
    std::string  line = std::format ("{}{}  {} {}{} {:<12} {}",
                                     DebugProcessorText::GetPrefix (frame.processor), DebugAddress::MakeInSpace (frame.siteSpace, frame.callSite).FormatListed(),
                                     CallStack::GetKindName (frame), DebugProcessorText::GetPrefix (CallStack::GetTargetProcessor (frame)),
                                     DebugAddress::MakeInSpace (frame.targetSpace, frame.target).FormatListed(), frame.symbol,
                                     frame.provenance == CallProvenance::Recorded ? "recorded" : "guessed");



    if (!frame.isVerified)
    {
        line += ", unverified";
    }

    if (!frame.note.empty())
    {
        line += ", " + frame.note;
    }

    return line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatBasicVariables
//
//  A variable a line, as a program would assign it. An array is its name
//  with its DIM subscripts, then its first elements, the first
//  subscript varying fastest, and how many more there are.
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatBasicVariables (const BasicVariablesData & data, Lines & lines)
{
    static constexpr size_t  kShown = 16;



    if (data.variables.empty() && data.arrays.empty())
    {
        lines.push_back ("No BASIC variables.");
        return;
    }

    for (const BasicVariable & variable : data.variables)
    {
        lines.push_back (std::format ("{} = {}", variable.name, (variable.type == BasicType::String) ? "\"" + variable.value + "\"" : variable.value));
    }

    for (const BasicArray & array : data.arrays)
    {
        std::string  dims;
        std::string  values;



        for (int size : array.sizes)
        {
            dims += std::format ("{}{}", dims.empty() ? "" : ",", size - 1);
        }

        for (size_t i = 0; i < array.values.size() && i < kShown; i++)
        {
            values += (i == 0 ? "" : ", ") + ((array.type == BasicType::String) ? "\"" + array.values[i] + "\"" : array.values[i]);
        }

        if (array.values.size() > kShown)
        {
            values += std::format (", and {} more", array.values.size() - kShown);
        }

        lines.push_back (std::format ("{}({}) = {}", array.name, dims, values));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatBasicStack
//
//  Newest first: a GOSUB with the line it was made on, a FOR loop with its
//  variable, limit, step and line.
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatBasicStack (const BasicStackData & data, Lines & lines)
{
    if (data.frames.empty())
    {
        lines.push_back ("No GOSUB or FOR is active.");
        return;
    }

    for (const BasicFrame & frame : data.frames)
    {
        lines.push_back ((frame.kind == BasicFrameKind::Gosub)
                         ? std::format ("GOSUB in line {}", frame.line)
                         : std::format ("FOR {} TO {} STEP {} in line {}", frame.variable, frame.limit, frame.step, frame.line));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatPanel
//
//  The panel's title, then each group's title over its rows, with the values
//  lined up past the group's longest label.
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatPanel (const PanelData & data, Lines & lines)
{
    lines.push_back (data.title);

    for (const PanelGroup & group : data.groups)
    {
        size_t  width = 0;



        for (const PanelRow & row : group.rows)
        {
            width = std::max (width, row.label.size());
        }

        if (!group.title.empty())
        {
            lines.push_back ("  " + group.title);
        }

        for (const PanelRow & row : group.rows)
        {
            lines.push_back (std::format ("    {:<{}}  {}", row.label, width, row.value));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatProfile
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatProfile (const ProfileData & data, Lines & lines)
{
    lines.push_back (std::format ("Instructions: {}, cycles: {}", data.instructions, data.cycles));

    if (data.instructions == 0)
    {
        return;
    }

    switch (data.list)
    {
    case ProfileList::Addresses: FormatProfileAddresses (data, lines); break;
    case ProfileList::Routines:  FormatProfileRoutines  (data, lines); break;
    case ProfileList::Tree:      FormatProfileTree      (data, lines); break;
    default:                     FormatProfileOpcodes   (data, lines); break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatProfileOpcodes
//
//  Count, base cycles and share per mnemonic and addressing mode, then the
//  avoidable cycles by kind. Each share is of the total, penalties included,
//  so the rows add up to 100%.
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatProfileOpcodes (const ProfileData & data, Lines & lines)
{
    lines.push_back (std::format ("{:<6} {:<20} {:>10} {:>10} {:>7}", "Opcode", "Mode", "Count", "Cycles", "Percent"));

    for (const ProfileEntry & entry : data.opcodes)
    {
        lines.push_back (std::format ("{:<6} {:<20} {:>10} {:>10} {:>6.1f}%", entry.mnemonic, entry.mode, entry.count, entry.cycles, GetShare (entry.cycles, data.cycles)));
    }

    lines.push_back (std::format ("{:<38} {:>10} {:>7}", "Penalty", "Cycles", "Percent"));
    lines.push_back (std::format ("{:<38} {:>10} {:>6.1f}%", "Page crossing",            data.pageCross,   GetShare (data.pageCross,   data.cycles)));
    lines.push_back (std::format ("{:<38} {:>10} {:>6.1f}%", "Taken branches",           data.branchTaken, GetShare (data.branchTaken, data.cycles)));
    lines.push_back (std::format ("{:<38} {:>10} {:>6.1f}%", "Branches crossing a page", data.branchCross, GetShare (data.branchCross, data.cycles)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatProfileAddresses
//
//  The address column widens to fit a bank prefix, as in BANK2:$3000; an
//  address without one fits the narrow column.
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatProfileAddresses (const ProfileData & data, Lines & lines)
{
    constexpr size_t           kMinWidth = 7;
    size_t                     width     = kMinWidth;
    std::vector<std::string>   addresses;



    for (const ProfileAddressEntry & entry : data.addresses)
    {
        addresses.push_back (std::format ("{}${:04X}", entry.at.FormatPrefix (DebugAddress::kColon), entry.address));
        width = std::max (width, addresses.back().size());
    }

    lines.push_back (std::format ("{:<{}} {:<20} {:>10} {:>7}", "Address", width, "Symbol", "Cycles", "Percent"));

    for (size_t i = 0; i < data.addresses.size(); i++)
    {
        const ProfileAddressEntry  & entry = data.addresses[i];



        lines.push_back (std::format ("{:<{}} {:<20} {:>10} {:>6.1f}%", addresses[i], width, entry.symbol, entry.cycles, GetShare (entry.cycles, data.cycles)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatProfileRoutines
//
//  Each routine's own cycles and its total, each with its share of every
//  cycle counted, its calls and its total per call. Top level is never
//  called, so it has no cycles per call.
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatProfileRoutines (const ProfileData & data, Lines & lines)
{
    lines.push_back (std::format ("{:<24} {:>10} {:>7} {:>10} {:>7} {:>8} {:>8}", "Routine", "Self", "Percent", "Total", "Percent", "Calls", "Per call"));

    for (const ProfileRoutineEntry & entry : data.routines)
    {
        std::string  perCall = (entry.calls != 0) ? std::to_string (entry.total / entry.calls) : std::string ("-");



        lines.push_back (std::format ("{:<24} {:>10} {:>6.1f}% {:>10} {:>6.1f}% {:>8} {:>8}", entry.GetName(), entry.self, GetShare (entry.self, data.cycles),
                                      entry.total, GetShare (entry.total, data.cycles), entry.calls, perCall));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatProfileTree
//
//  Each routine under its caller, two spaces in for each level.
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatProfileTree (const ProfileData & data, Lines & lines)
{
    lines.push_back (std::format ("{:<40} {:>10} {:>10} {:>7} {:>8}", "Routine", "Self", "Total", "Percent", "Calls"));

    for (const ProfileTreeEntry & entry : data.tree)
    {
        std::string  name = std::string ((size_t) entry.depth * 2, ' ') + data.routines[entry.routine].GetName();



        lines.push_back (std::format ("{:<40} {:>10} {:>10} {:>6.1f}% {:>8}", name, entry.self, entry.total, GetShare (entry.total, data.cycles), entry.calls));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::GetShare
//
////////////////////////////////////////////////////////////////////////////////

double AppleWinFormatter::GetShare (uint64_t part, uint64_t total)
{
    static constexpr double  kPercent = 100.0;



    return total == 0 ? 0.0 : (double) part * kPercent / (double) total;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatCalc
//
//  Hex, binary of the low byte, decimal and the character, with a note where
//  the byte has its high bit set or is a control character.
//
////////////////////////////////////////////////////////////////////////////////

void AppleWinFormatter::FormatCalc (const CalcData & data, Lines & lines)
{
    static constexpr Byte  kLowBits    = 0x7F;
    static constexpr Byte  kHighBit    = 0x80;
    static constexpr Byte  kFirstPrint = 0x20;
    static constexpr Byte  kDelete     = 0x7F;
    Byte                   low         = (Byte) data.value;
    Byte                   ch          = (Byte) (low & kLowBits);
    bool                   isHigh      = (low & kHighBit) != 0;
    bool                   isControl   = ch < kFirstPrint || ch == kDelete;
    std::string            text;



    text = std::format ("${:04X}  0z{:08b}  {:5}  '{}'", data.value, low, data.value, isControl ? ' ' : (char) ch);

    if (isHigh && isControl)      { text += " (High Ctrl)"; }
    else if (isHigh)              { text += " (High)"; }
    else if (isControl)           { text += " (Ctrl)"; }

    lines.push_back (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::DescribeBreakpoint
//
//  The kind and place, then any flag that is off its default.
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinFormatter::DescribeBreakpoint (const BreakpointInfo & breakpoint)
{
    static constexpr const char * kAccess[] = { "read", "write", "read or write" };
    std::string                   text;



    switch (breakpoint.kind)
    {
    case BreakpointKind::Opcode:    text = "on opcode " + Z80Opcode { breakpoint.opcodePrefix, breakpoint.opcode }.Format ("$") + (breakpoint.processor == DebugProcessor::Z80 ? " on the Z80" : ""); break;
    case BreakpointKind::Register:  text = "when " + breakpoint.condition + (breakpoint.processor == DebugProcessor::Z80 ? " on the Z80" : ""); break;
    case BreakpointKind::Memory:    text = std::format ("on {} of {}{}", kAccess[(int) breakpoint.access], FormatAddress (breakpoint),
                                                        breakpoint.mode == WatchMode::Before ? ", before the access" : "");     break;
    case BreakpointKind::Brk:       text = "on BRK";                                                                              break;
    case BreakpointKind::Interrupt: text = "on interrupt";                                                                        break;
    case BreakpointKind::MemoryValue:
        text = std::format ("when {}{} becomes ${:02X}", (breakpoint.last > breakpoint.address) ? "a byte of " : "", FormatAddress (breakpoint),
                            breakpoint.value.value_or (0));
        break;
    case BreakpointKind::Disk:
        text = "on disk " + DescribeDisk (breakpoint);
        break;
    case BreakpointKind::BasicLine:
        text = std::format ("on BASIC line {}", breakpoint.address);
        break;
    case BreakpointKind::BasicVariable:
        text = "on BASIC variable " + breakpoint.basicName + " changing";
        break;
    case BreakpointKind::BasicError:
        text = "on BASIC error";
        break;
    case BreakpointKind::PascalCode:
    case BreakpointKind::PascalLine:
    case BreakpointKind::PascalChange:
    case BreakpointKind::PascalError:
        text = "on " + PascalReplyText::DescribeTarget (breakpoint);
        break;
    case BreakpointKind::RegisterChange:
        text = "on " + RegisterChangeSpecText::GetDescription (breakpoint.registerChange.value_or (RegisterChangeSpec {}));
        break;
    default:                        text = "at " + FormatAddress (breakpoint);                                                    break;
    }

    if (breakpoint.kind != BreakpointKind::Register && !breakpoint.condition.empty())
    {
        text += " if " + breakpoint.condition;
    }

    if (breakpoint.temporary)
    {
        text += ", temporary";
    }

    if (!breakpoint.stops)
    {
        text += ", counts only";
    }

    return text;
}
