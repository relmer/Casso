#include "Pch.h"

#include "Debugger/AppleWinFormatter.h"
#include "Debugger/Pascal/PascalReplyText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::DescribeBeamStop
//
//  A scanline or beam breakpoint is removed at its first stop.
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinFormatter::DescribeBeamStop (const StopEvent & stop)
{
    const BeamStop  & beam = *stop.beam;
    std::string       text;



    switch (beam.kind)
    {
    case BeamStopKind::Frame:
        return std::format ("Frame complete, at {}${:04X}", DebugProcessorText::GetPrefix (stop.processor), stop.pc);

    case BeamStopKind::Scanline:
        text = (beam.last > beam.scanline) ? std::format ("Scanlines ${:02X}-${:02X}", beam.scanline, beam.last)
                                           : std::format ("Scanline ${:02X}", beam.scanline);
        break;

    default:
        text = std::format ("Beam position, scanline ${:02X}, cycle ${:02X}", beam.scanline, beam.cycle);
        break;
    }

    return text + std::format (", at {}${:04X}. Breakpoint removed.", DebugProcessorText::GetPrefix (stop.processor), stop.pc);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::DescribeBreakpointStop
//
//  The breakpoint, its name in quotes, what it was set on, what happened there,
//  the source line and, for a temporary one, that it was removed. A disk
//  report's other lines follow.
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinFormatter::DescribeBreakpointStop (const StopEvent & stop)
{
    const BreakpointInfo  & breakpoint = *stop.breakpoint;
    bool                    isWatch    = stop.watch.has_value();
    bool                    isDisk     = stop.reason == StopReason::Disk && stop.disk.has_value();
    bool                    isBasic    = stop.basic.has_value() && stop.basic->isBasicStop;
    bool                    isPascal   = stop.pascalReport.has_value() && stop.pascalReport->isPascalStop;
    std::string             text       = std::format ("{} #{}", isWatch ? "Data breakpoint" : isDisk ? "Disk breakpoint" : "Breakpoint", breakpoint.id);
    std::string             report;
    Lines                   lines;



    text += breakpoint.name.empty() ? std::string (" ") : " \"" + breakpoint.name + "\" ";
    text += DescribeStopPlace (stop);

    if (!stop.conditionError.empty())
    {
        text += ", which can't be evaluated: " + stop.conditionError;
    }

    if (isWatch)
    {
        text += ": " + DescribeWatchHit (stop);
    }
    else if (isDisk)
    {
        FormatDiskReport (*stop.disk, lines);
        text += ": " + DescribeDiskEvent (*stop.disk);

        for (size_t i = 1; i < lines.size(); i++)
        {
            report += "\n" + lines[i];
        }
    }
    else if (isBasic && stop.reason == StopReason::BasicError)
    {
        text += ": " + FormatBasicError (*stop.basic);
    }
    else if (isBasic && !stop.basic->variable.empty())
    {
        text += ": " + FormatBasicChange (*stop.basic);
    }
    else if (isPascal)
    {
        text += ": " + PascalReplyText::DescribeResult (*stop.pascalReport);
    }
    else if (!isBasic && breakpoint.kind != BreakpointKind::Address)
    {
        text += std::format (", at {}${:04X}", DebugProcessorText::GetPrefix (stop.processor), stop.pc);
    }

    if (!isWatch && !isDisk && !isBasic && stop.sourceLine > 0)
    {
        text += std::format (", {} line {}", stop.sourceFile, stop.sourceLine);
    }

    if (!isWatch && !isDisk && !isBasic && stop.basic.has_value() && stop.basic->line.has_value())
    {
        text += std::format (", BASIC line {}", *stop.basic->line);
    }

    if (!isWatch && !isDisk && !isPascal && stop.pascalReport.has_value())
    {
        text += ", Pascal " + PascalReplyText::GetPlace (*stop.pascalReport);
    }

    if (breakpoint.temporary)
    {
        text += text.ends_with ('.') ? " Breakpoint removed." : ". Breakpoint removed.";
    }

    return text + (isDisk ? report : JoinDiskReport (stop));
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::DescribeStopPlace
//
//  What the breakpoint was set on, as BPL has it, with the symbol of a single
//  address. A breakpoint on code has the address the machine stopped at, and
//  the range when it was set on one.
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinFormatter::DescribeStopPlace (const StopEvent & stop)
{
    BreakpointInfo  breakpoint = *stop.breakpoint;
    std::string     symbol     = breakpoint.symbol.empty() ? std::string() : " (" + breakpoint.symbol + ")";
    std::string     address;
    std::string     text;
    size_t          found      = std::string::npos;



    breakpoint.temporary = false;
    breakpoint.stops     = true;

    if (breakpoint.kind == BreakpointKind::Address)
    {
        text  = std::format ("at {}${:04X}", DebugProcessorText::GetPrefix (breakpoint.processor), stop.pc) + symbol;
        text += (breakpoint.last > breakpoint.address) ? std::format (" in {}${:04X}-${:04X}", DebugProcessorText::GetPrefix (breakpoint.processor), breakpoint.address, breakpoint.last) : std::string();
        text += breakpoint.condition.empty() ? std::string() : " if " + breakpoint.condition;

        return text;
    }

    //  The text has "Disk breakpoint" ahead of this.
    if (breakpoint.kind == BreakpointKind::Disk)
    {
        return "on " + DescribeDisk (breakpoint) + (breakpoint.condition.empty() ? std::string() : " if " + breakpoint.condition);
    }

    text    = DescribeBreakpoint (breakpoint);
    address = FormatAddress      (breakpoint);
    found   = text.find (address);

    if (!symbol.empty() && found != std::string::npos)
    {
        text.insert (found + address.size(), symbol);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::DescribeWatchHit
//
//  The access and the instruction that made it. The address is in the text only
//  when the breakpoint is on a range. Before the access, there is no value.
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinFormatter::DescribeWatchHit (const StopEvent & stop)
{
    const WatchHit  & hit     = *stop.watch;
    bool              isRead  = hit.access == WatchAccess::Read;
    bool              isRange = stop.breakpoint->last > stop.breakpoint->address;
    std::string       text;



    if (hit.mode == WatchMode::Before)
    {
        text = isRead ? "read" : "write";
        text += isRange ? std::format (" of {}${:04X}", DebugProcessorText::GetPrefix (hit.space), hit.address) : std::string();
    }
    else
    {
        text  = std::format ("{} ${:02X}", isRead ? "read" : "wrote", hit.value);
        text += isRange ? std::format (" {} {}${:04X}", isRead ? "from" : "to", DebugProcessorText::GetPrefix (hit.space), hit.address) : std::string();
        text += hit.previous.has_value() ? std::format (" (was ${:02X})", *hit.previous) : std::string();
    }

    return text + std::format (", by {}${:04X}", DebugProcessorText::GetPrefix (hit.processor), hit.accessPc);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatBasicChange
//
//  A string variable's values are in quotes.
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinFormatter::FormatBasicChange (const BasicStopReport & report)
{
    std::string  quote = report.variable.ends_with ('$') ? "\"" : "";



    return std::format ("changed from {}{}{} to {}{}{}{}, stopped at {}",
                        quote, report.previous, quote, quote, report.value, quote,
                        report.changeLine.has_value() ? std::format (" in line {}", *report.changeLine) : std::string(),
                        report.line.has_value() ? std::format ("line {}", *report.line) : std::string ("direct mode"));
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinFormatter::FormatBasicError
//
//  The error as Applesoft prints it, its code, and whether ONERR was on.
//
////////////////////////////////////////////////////////////////////////////////

std::string AppleWinFormatter::FormatBasicError (const BasicStopReport & report)
{
    return std::format ("?{} ERROR{} (code ${:02X}{})",
                        report.error,
                        report.line.has_value() ? std::format (" IN {}", *report.line) : std::string(),
                        report.errorCode.value_or (0),
                        report.isHandled ? ", ONERR on" : "");
}
