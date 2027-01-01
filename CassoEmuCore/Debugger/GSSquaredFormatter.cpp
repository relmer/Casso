#include "Pch.h"

#include "Debugger/GSSquaredFormatter.h"

#include "Debugger/AppleWinFormatter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  GSSquaredFormatter::Format
//
//  GSSquared's own layouts where it has one, and the AppleWin text
//  otherwise.
//
////////////////////////////////////////////////////////////////////////////////

void GSSquaredFormatter::Format (Reply & reply)
{
    if (reply.status != CommandStatus::Ok || !TryFormatData (reply, reply.text))
    {
        AppleWinFormatter::Format (reply, DebugAddress::kSlash);
        return;
    }

    TrimTrailingSpaces (reply.text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GSSquaredFormatter::TryFormatData
//
//  A deposit says how many bytes it wrote and where, and clearing one
//  breakpoint or watch keeps the AppleWin line saying which, though
//  GSSquared's own print nothing: every change is confirmed. A watch that
//  was just set is reported by its id, and a list by its entries.
//
////////////////////////////////////////////////////////////////////////////////

bool GSSquaredFormatter::TryFormatData (const Reply & reply, Lines & lines)
{
    const ReplyData  & data = reply.data;



    if (auto * v = std::get_if<MemoryData> (&data); v != nullptr && reply.verb == DebugVerb::EnterBytes)
    {
        size_t  count = 0;



        for (const MemoryRow & row : v->rows)
        {
            count += row.bytes.size();
        }

        lines.push_back (std::format ("Wrote {} byte{} at {}", count, count == 1 ? "" : "s", FormatAddress (v->rows.empty() ? (Word) 0 : v->rows.front().address, v->processor)));
        return true;
    }

    if      (auto * v = std::get_if<MemoryData>         (&data)) { FormatMemory         (*v, reply.command.find ('.') == std::string::npos, lines); }
    else if (auto * v = std::get_if<DisassemblyData>    (&data)) { FormatDisassembly    (*v, lines); }
    else if (auto * v = std::get_if<BreakpointListData> (&data)) { FormatBreakpointList (*v, lines); AppleWinFormatter::AppendVideoBreaks (*v, lines); }
    else if (auto * v = std::get_if<SymbolData>         (&data)) { FormatSymbols        (*v, lines); }
    else if (auto * v = std::get_if<BreakpointSetData>  (&data)) { lines.push_back (std::format ("Breakpoint id={} set", v->breakpoint.id)); }
    else if (auto * v = std::get_if<WatchListData>      (&data); v != nullptr && v->kind == WatchListKind::Watch)
    {
        FormatWatchList (*v, reply.verb == DebugVerb::AddWatch, lines);
    }
    else if (auto * v = std::get_if<FileIoData>         (&data); v != nullptr && reply.verb == DebugVerb::SaveBinary)
    {
        lines.push_back (std::format ("Saved {} bytes to {}", v->transferred, v->path));
    }
    else if (reply.verb == DebugVerb::ClearSymbols)
    {
        lines.push_back ("Cleared symbol table");
    }
    else
    {
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GSSquaredFormatter::FormatMemory
//
//  One byte from a bare address is GSSquared's examine, `00/0300: A9`; a
//  command with a `first.last` range is always a dump. The dump is sixteen
//  bytes a line from the first address, each byte followed by a space, then
//  a space and the characters with the high bit dropped and anything outside
//  printable ASCII as a period, then a blank line. A short last line is
//  padded so its characters line up with the lines above.
//
////////////////////////////////////////////////////////////////////////////////

void GSSquaredFormatter::FormatMemory (const MemoryData & data, bool isExamine, Lines & lines)
{
    static constexpr Byte             kLowBits    = 0x7F;
    static constexpr Byte             kFirstPrint = 0x20;
    static constexpr Byte             kLastPrint  = 0x7E;
    std::vector<std::optional<Byte>>  bytes;
    Word                              first       = data.rows.empty() ? 0 : data.rows.front().address;



    for (const MemoryRow & row : data.rows)
    {
        bytes.insert (bytes.end(), row.bytes.begin(), row.bytes.end());
    }

    if (bytes.size() == 1 && isExamine)
    {
        lines.push_back (FormatRowAddress (data, first) + (bytes[0].has_value() ? std::format (": {:02X}", *bytes[0]) : std::string (": ??")));
        return;
    }

    for (size_t start = 0; start < bytes.size(); start += kBytesPerLine)
    {
        std::string  hex  = FormatRowAddress (data, (Word) (first + start)) + ": ";
        std::string  text;
        Byte         low  = 0;



        for (size_t i = start; i < start + kBytesPerLine; ++i)
        {
            if (i >= bytes.size())
            {
                hex  += "   ";
                text += ' ';
                continue;
            }

            low   = bytes[i].has_value() ? (Byte) (*bytes[i] & kLowBits) : 0;
            hex  += bytes[i].has_value() ? std::format ("{:02X} ", *bytes[i]) : std::string ("?? ");
            text += (bytes[i].has_value() && low >= kFirstPrint && low <= kLastPrint) ? (char) low : '.';
        }

        lines.push_back (hex + " " + text);
    }

    lines.push_back (std::string());
}





////////////////////////////////////////////////////////////////////////////////
//
//  GSSquaredFormatter::FormatRowAddress
//
//  A dump of a bank has the bank's word in place of GSSquared's `00` bank, as
//  `BANK2/3000`.
//
////////////////////////////////////////////////////////////////////////////////

std::string GSSquaredFormatter::FormatRowAddress (const MemoryData & data, Word address)
{
    return data.space.empty() ? FormatAddress (address, data.processor) : std::format ("{}{:04X}", data.GetAddressPrefix ('/'), address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GSSquaredFormatter::FormatDisassembly
//
//  GSSquared's `list` prints the register widths it assumed, which on a 6502
//  are always 8, then one line per instruction: `0300: A9 41` with the bytes
//  in a field wide enough for four, the mnemonic, and the operand. GSSquared
//  shows no labels in this listing.
//
////////////////////////////////////////////////////////////////////////////////

void GSSquaredFormatter::FormatDisassembly (const DisassemblyData & data, Lines & lines)
{
    std::string  prefix = DebugProcessorText::GetPrefix (data.processor, '/') + data.GetAddressPrefix ('/');



    if (data.processor == DebugProcessor::M6502)
    {
        lines.push_back ("M=8 X=8");
    }

    for (const DisassemblyLine & line : data.lines)
    {
        std::string  text = std::format ("{:04X}: ", line.instruction.address);



        for (Byte value : line.instruction.bytes)
        {
            text += std::format ("{:02X} ", value);
        }

        text.resize (std::max (text.size(), kMnemonicColumn), ' ');
        text += line.instruction.mnemonic;
        text.resize (std::max (text.size(), kOperandColumn), ' ');
        text += line.instruction.operand;

        lines.push_back (prefix + text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GSSquaredFormatter::FormatBreakpointList
//
//  `[id] exec 00/0300`, `[id] exec 00/0300.030F`, `[id] data 00/C019 r`,
//  `[id] disk sector read, ...`. A kind GSSquared has no word for has
//  AppleWin's text for it. A breakpoint at several addresses has the others
//  after the first, separated by commas.
//  A condition, BEFORE and the entry's state follow.
//
////////////////////////////////////////////////////////////////////////////////

void GSSquaredFormatter::FormatBreakpointList (const BreakpointListData & data, Lines & lines)
{
    static constexpr const char * kAccess[] = { "r", "w", "rw" };



    lines.push_back ("Current breakpoints:");

    for (const BreakpointInfo & breakpoint : data.breakpoints)
    {
        std::string  place       = FormatAddress (breakpoint.space, breakpoint.address, breakpoint.processor);
        std::string  text;
        bool         isDescribed = false;



        if (breakpoint.last > breakpoint.address)
        {
            place += std::format (".{:04X}", breakpoint.last);
        }

        for (Word more : breakpoint.moreAddresses)
        {
            place += ", " + FormatAddress (more, breakpoint.processor);
        }

        switch (breakpoint.kind)
        {
        case BreakpointKind::Address:
            text = std::format ("[{}] exec {}", breakpoint.id, place);
            break;

        case BreakpointKind::Memory:
            text = std::format ("[{}] data {} {}", breakpoint.id, place, kAccess[(int) breakpoint.access]);
            break;

        case BreakpointKind::Disk:
            text = std::format ("[{}] disk {}", breakpoint.id, AppleWinFormatter::DescribeDisk (breakpoint));
            break;

        default:
            text = std::format ("[{}] {}", breakpoint.id, AppleWinFormatter::DescribeBreakpoint (breakpoint));
            isDescribed = true;
            break;
        }

        lines.push_back (text + DescribeFlags (breakpoint, !isDescribed));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GSSquaredFormatter::DescribeFlags
//
//  What decides whether a listed entry stops, when it is off its default:
//  the condition, a watch that stops before the access, temporary, counts
//  only, and disabled, then the hits. An entry with none of these lists
//  exactly as GSSquared lists it. The condition and the flags are left to
//  an AppleWin description, which already gives them.
//
////////////////////////////////////////////////////////////////////////////////

std::string GSSquaredFormatter::DescribeFlags (const BreakpointInfo & breakpoint, bool includeFlags)
{
    std::string  text;



    if (includeFlags && !breakpoint.condition.empty())
    {
        text += " if " + breakpoint.condition;
    }

    if (includeFlags && breakpoint.kind == BreakpointKind::Memory && breakpoint.mode == WatchMode::Before)
    {
        text += ", before the access";
    }

    if (includeFlags && breakpoint.temporary)
    {
        text += ", temporary";
    }

    if (includeFlags && !breakpoint.stops)
    {
        text += ", counts only";
    }

    if (!breakpoint.enabled)
    {
        text += ", disabled";
    }

    if (breakpoint.hits > 0)
    {
        text += std::format (", hits {}", breakpoint.hits);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GSSquaredFormatter::FormatWatchList
//
//  `Watch id=N set` for each watch just added, or the list: `[id] 00/0006`.
//  A BASIC variable lists as its name, and a typed watch as its text.
//
////////////////////////////////////////////////////////////////////////////////

void GSSquaredFormatter::FormatWatchList (const WatchListData & data, bool isAdd, Lines & lines)
{
    if (isAdd)
    {
        for (const WatchEntry & entry : data.entries)
        {
            lines.push_back (std::format ("Watch id={} set", entry.id));
        }

        return;
    }

    lines.push_back ("Current memory watches:");

    for (const WatchEntry & entry : data.entries)
    {
        lines.push_back (std::format ("[{}] {}", entry.id, !entry.basicName.empty()  ? entry.basicName  :
                                                           !entry.expression.empty() ? DebugProcessorText::GetPrefix (entry.processor, '/') + entry.expression :
                                                                                       FormatAddress (entry.space, entry.address, entry.processor)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GSSquaredFormatter::FormatSymbols
//
//  `slookup`: `00/0300: NAME`, one line per name at the address, with
//  `(constant)` after the name of an equate.
//
////////////////////////////////////////////////////////////////////////////////

void GSSquaredFormatter::FormatSymbols (const SymbolData & data, Lines & lines)
{
    for (const SymbolInfo & symbol : data.symbols)
    {
        lines.push_back (std::format ("{}: {}{}", FormatAddress (symbol.space, symbol.address), symbol.name, symbol.isConstant ? " (constant)" : ""));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GSSquaredFormatter::FormatAddress
//
////////////////////////////////////////////////////////////////////////////////

std::string GSSquaredFormatter::FormatAddress (Word address, DebugProcessor processor)
{
    return (processor == DebugProcessor::Z80) ? std::format ("{}{:04X}", DebugProcessorText::GetPrefix (processor, '/'), address)
                                              : std::format ("00/{:04X}", address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GSSquaredFormatter::FormatAddress
//
//  An address in an Apple /// space has the space's word in place of
//  GSSquared's `00` bank, as `BANK2/3000`.
//
////////////////////////////////////////////////////////////////////////////////

std::string GSSquaredFormatter::FormatAddress (const DebugAddress & space, Word address, DebugProcessor processor)
{
    return space.IsCurrentView() ? FormatAddress (address, processor) : DebugAddress::MakeInSpace (space, address).Format (DebugAddress::kSlash);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GSSquaredFormatter::TrimTrailingSpaces
//
////////////////////////////////////////////////////////////////////////////////

void GSSquaredFormatter::TrimTrailingSpaces (Lines & lines)
{
    for (std::string & line : lines)
    {
        while (!line.empty() && line.back() == ' ')
        {
            line.pop_back();
        }
    }
}
