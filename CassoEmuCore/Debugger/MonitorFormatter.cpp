#include "Pch.h"

#include "Debugger/MonitorFormatter.h"

#include "Debugger/AppleWinFormatter.h"
#include "Debugger/SoftRegisterText.h"
#include "Debugger/Pascal/PascalReplyText.h"
#include "Debugger/Z80RegisterText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorFormatter::Format
//
//  The Monitor's own layouts where it has one, and the AppleWin text
//  otherwise -- which is what a reader who typed `/` asked for.
//
//  The Monitor's register line has no PC. A register set (/R PC 300, or R
//  under OUTPUT MONITOR) can change PC, so its reply is the AppleWin line,
//  which has PC.
//
////////////////////////////////////////////////////////////////////////////////

void MonitorFormatter::Format (Reply & reply)
{
    bool  isRegisterSet = std::holds_alternative<RegistersData> (reply.data) && reply.verb == DebugVerb::SetRegister;



    if (reply.status != CommandStatus::Ok)
    {
        FormatError (reply);
        return;
    }

    if (isRegisterSet || !TryFormatData (reply.data, reply.text))
    {
        AppleWinFormatter::Format (reply, DebugAddress::kSlash);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorFormatter::TryFormatData
//
//  A value that fits a byte prints as the Monitor's two digits, as its
//  arithmetic does; CALC's wider values keep all four.
//
////////////////////////////////////////////////////////////////////////////////

bool MonitorFormatter::TryFormatData (const ReplyData & data, Lines & lines)
{
    static constexpr Word  kByteMax    = 0xFF;
    static constexpr int   kByteDigits = 2;
    static constexpr int   kWordDigits = 4;



    if      (auto * v = std::get_if<MemoryData>      (&data)) { FormatMemory      (*v, lines); }
    else if (auto * v = std::get_if<DisassemblyData> (&data)) { FormatDisassembly (*v, lines); }
    else if (auto * v = std::get_if<CompareData>     (&data)) { FormatCompare     (*v, lines); }
    else if (auto * v = std::get_if<SearchHitsData>  (&data)) { FormatSearchHits  (*v, lines); }
    else if (auto * v = std::get_if<RegistersData>   (&data)) { FormatRegisterData (*v, lines); }
    else if (auto * v = std::get_if<CalcData>        (&data)) { lines.push_back (std::format ("={:0{}X}", v->value, v->value > kByteMax ? kWordDigits : kByteDigits)); }
    else
    {
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorFormatter::FormatMemory
//
//  `0300- A9 00 8D 00 03 60`, with no character column: the Monitor never
//  printed one.
//
////////////////////////////////////////////////////////////////////////////////

void MonitorFormatter::FormatMemory (const MemoryData & data, Lines & lines)
{
    for (const MemoryRow & row : data.rows)
    {
        std::string  text = std::format ("{}{}{:04X}-", DebugProcessorText::GetPrefix (data.processor, '/'), data.GetAddressPrefix ('/'), row.address);



        for (const std::optional<Byte> & cell : row.bytes)
        {
            text += cell.has_value() ? std::format (" {:02X}", *cell) : std::string (" ??");
        }

        lines.push_back (text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorFormatter::FormatDisassembly
//
//  `0300-   A9 00       LDA   #$00`. The byte field is a fixed width, so a
//  one-byte instruction and a three-byte one keep the mnemonic in the same
//  column; an instruction with no operand loses its trailing spaces rather
//  than carrying them to the end of the line.
//
//  The Monitor's layout has no label column, so a labeled line is preceded by
//  a line holding the label, as an assembly listing sets a label on its own
//  line; the instruction line itself keeps the Monitor's columns.
//
////////////////////////////////////////////////////////////////////////////////

void MonitorFormatter::FormatDisassembly (const DisassemblyData & data, Lines & lines)
{
    for (const DisassemblyLine & line : data.lines)
    {
        std::string  bytes;
        std::string  text;



        if (!line.label.empty())
        {
            lines.push_back (line.label + ":");
        }

        for (Byte value : line.instruction.bytes)
        {
            bytes += (bytes.empty() ? "" : " ") + std::format ("{:02X}", value);
        }

        bytes.resize (std::max (bytes.size(), kBytesColumn), ' ');

        text = std::format ("{}{}{:04X}-   {}{}   {}", DebugProcessorText::GetPrefix (data.processor, '/'), data.GetAddressPrefix ('/'),
                            line.instruction.address, bytes, line.instruction.mnemonic, line.GetShownOperand());

        while (!text.empty() && text.back() == ' ')
        {
            text.pop_back();
        }

        lines.push_back (text + line.GetShownComment());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorFormatter::FormatCompare
//
//  One line per difference, `0303-41 (42)`, the source byte in parentheses.
//  A verify that found nothing says nothing, which is how the Monitor
//  reports two ranges that match.
//
////////////////////////////////////////////////////////////////////////////////

void MonitorFormatter::FormatCompare (const CompareData & data, Lines & lines)
{
    for (const CompareDifference & difference : data.differences)
    {
        lines.push_back (std::format ("{}{:04X}-{:02X} ({:02X})", DebugProcessorText::GetPrefix (data.processor, '/'),
                                      difference.address, difference.value, difference.otherValue));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorFormatter::FormatSearchHits
//
//  The addresses alone, one per line.
//
////////////////////////////////////////////////////////////////////////////////

void MonitorFormatter::FormatSearchHits (const SearchHitsData & data, Lines & lines)
{
    for (size_t i = 0; i < data.addresses.size(); ++i)
    {
        MemoryRegion  region = (i < data.regions.size()) ? data.regions[i] : MemoryRegion::MainRam;



        lines.push_back (std::format ("{}{:04X}", AppleWinFormatter::GetBankPrefix (region, '/', data.processor), data.addresses[i]));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorFormatter::FormatRegisters
//
//  `A=00 X=00 Y=00 P=30 S=FF`, with no program counter: the Monitor's line
//  never had one. The machine's registers, as the Apple ///'s E, B and
//  Z, follow S in the same form.
//
////////////////////////////////////////////////////////////////////////////////

std::string MonitorFormatter::FormatRegisters (const Cpu6502Registers & registers, const std::vector<DebugMachineRegister> & machine)
{
    std::string  text = std::format ("A={:02X} X={:02X} Y={:02X} P={:02X} S={:02X}",
                                     registers.a, registers.x, registers.y, registers.p, registers.sp);



    for (const DebugMachineRegister & reg : machine)
    {
        text += std::format (" {}={:02X}", reg.name, reg.value);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorFormatter::FormatRegisterData
//
//  The registers line, and the imaginary registers under it while llvm-mos
//  debug info is loaded; a write to one of them replies with that register.
//
////////////////////////////////////////////////////////////////////////////////

void MonitorFormatter::FormatRegisterData (const RegistersData & data, Lines & lines)
{
    if (data.z80.has_value())
    {
        for (const std::string & line : Z80RegisterText::GetLines (*data.z80, data.only))
        {
            lines.push_back (line);
        }

        return;
    }

    if (!SoftRegisterText::IsRegisterName (data.only))
    {
        lines.push_back (FormatRegisters (data.registers, data.machine));
    }

    if (data.softRegisters.has_value())
    {
        for (const std::string & line : SoftRegisterText::GetLines (*data.softRegisters, data.only, '=', false))
        {
            lines.push_back (line);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorFormatter::FormatStop
//
////////////////////////////////////////////////////////////////////////////////

std::string MonitorFormatter::FormatStop (const StopEvent & stop)
{
    std::vector<std::string>  lines;
    std::string               text  = FormatRegisters (stop.registers);



    //  A step's reply has the instruction line, so its stop is the registers.
    //  Any other stop states why and where after them, as AppleWin's does.
    if (stop.reason != StopReason::Step)
    {
        return text + "\n" + AppleWinFormatter::FormatStop (stop);
    }

    if (stop.basic.has_value() && stop.basic->isBasicStop)
    {
        lines.push_back (AppleWinFormatter::DescribeBasicStop (stop));
    }

    if (stop.pascalReport.has_value())
    {
        lines.push_back ("Pascal " + PascalReplyText::GetPlace (*stop.pascalReport));
    }

    if (stop.disk.has_value())
    {
        AppleWinFormatter::FormatDiskReport (*stop.disk, lines);
    }

    for (const std::string & line : lines)
    {
        text += "\n" + line;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MonitorFormatter::FormatError
//
//  THE MONITOR'S `ERR` AND THE REASON BOTH.
//
//  A script reading Monitor output looks for ERR, which is all the real
//  Monitor ever gave it. A person needs to know which error it was, and the
//  ROM never told them. Printing both costs a line and leaves neither reader
//  worse off.
//
////////////////////////////////////////////////////////////////////////////////

void MonitorFormatter::FormatError (Reply & reply)
{
    reply.text.push_back ("ERR");
    reply.text.push_back ("Error: " + reply.error.label);

    if (!reply.error.detail.empty())
    {
        reply.text.push_back (std::string (kDetailIndent, ' ') + reply.error.detail);
    }
}
