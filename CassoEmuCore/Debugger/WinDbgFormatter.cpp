#include "Pch.h"

#include "Debugger/WinDbgFormatter.h"

#include "Debugger/AppleWinFormatter.h"
#include "Debugger/CallStack.h"
#include "Debugger/RegisterChangeSpecText.h"
#include "Debugger/ReplyJson.h"
#include "Debugger/SoftRegisterText.h"
#include "Debugger/Pascal/PascalReplyText.h"
#include "Debugger/Z80RegisterText.h"
#include "Z80/Z80Opcode.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::Format
//
//  Text a handler already wrote is kept, and data adds its lines after it,
//  as in AppleWin mode. The command picks a layout only when it was written
//  in WinDbg: a Monitor DA is the byte at $DA, not da.
//
////////////////////////////////////////////////////////////////////////////////

void WinDbgFormatter::Format (Reply & reply)
{
    std::string  name = (reply.mode == CommandMode::WinDbg) ? GetCommandName (reply.command) : std::string();



    if (reply.status != CommandStatus::Ok || !TryFormatData (name, reply.data, reply.text))
    {
        AppleWinFormatter::Format (reply);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::FormatStop
//
//  WinDbg's "Break instruction exception" means nothing here; the reason is
//  AppleWin mode's, and the registers follow as r prints them.
//
////////////////////////////////////////////////////////////////////////////////

std::string WinDbgFormatter::FormatStop (const StopEvent & stop)
{
    return AppleWinFormatter::FormatStop (stop) + "\n" + FormatRegisters (stop.registers);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::FormatRegisters
//
//  `a=41 x=00 y=00 sp=f9 pc=0300 nv-bdizc`, with the machine's registers,
//  as the Apple ///'s `e=f7 b=00 z=18`, before the flags.
//
////////////////////////////////////////////////////////////////////////////////

std::string WinDbgFormatter::FormatRegisters (const Cpu6502Registers & registers, const std::vector<DebugMachineRegister> & machine)
{
    std::string  text = std::format ("a={:02x} x={:02x} y={:02x} sp={:02x} pc={:04x}",
                                     registers.a, registers.x, registers.y, registers.sp, registers.pc);



    for (const DebugMachineRegister & reg : machine)
    {
        text += " " + FormatMachineRegister (reg);
    }

    return text + " " + FormatFlags (registers.p);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::FormatRegisterData
//
//  The registers, or the one that was asked for, then the imaginary registers
//  as `rc0-rc7= 00 ...` while llvm-mos debug info is loaded.
//
////////////////////////////////////////////////////////////////////////////////

void WinDbgFormatter::FormatRegisterData (const RegistersData & data, Lines & lines)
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
        lines.push_back (data.only.empty() ? FormatRegisters (data.registers, data.machine) : FormatRegister (data));
    }

    if (data.softRegisters.has_value())
    {
        for (const std::string & line : SoftRegisterText::GetLines (*data.softRegisters, data.only, '=', true))
        {
            lines.push_back (line);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::FormatRegister
//
//  One register under WinDbg's name for it: `a=41`, `sp=f9`, `pc=0300`,
//  `fl=30`, and the Apple ///'s `e=f7`.
//
////////////////////////////////////////////////////////////////////////////////

std::string WinDbgFormatter::FormatRegister (const RegistersData & data)
{
    const Cpu6502Registers  & registers = data.registers;
    const std::string       & name      = data.only;
    std::string               line;



    if      (name == "A")  { line = std::format ("a={:02x}",  registers.a);  }
    else if (name == "X")  { line = std::format ("x={:02x}",  registers.x);  }
    else if (name == "Y")  { line = std::format ("y={:02x}",  registers.y);  }
    else if (name == "S")  { line = std::format ("sp={:02x}", registers.sp); }
    else if (name == "PC") { line = std::format ("pc={:04x}", registers.pc); }
    else if (name == "P")  { line = std::format ("fl={:02x}", registers.p);  }
    else                   { line = FormatRegisters (registers, data.machine); }

    for (const DebugMachineRegister & reg : data.machine)
    {
        if (reg.name == name)
        {
            line = FormatMachineRegister (reg);
        }
    }

    return line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::FormatMachineRegister
//
//  `e=f7`: the name in lowercase, as WinDbg prints its registers.
//
////////////////////////////////////////////////////////////////////////////////

std::string WinDbgFormatter::FormatMachineRegister (const DebugMachineRegister & reg)
{
    std::string  name = reg.name;



    std::ranges::transform (name, name.begin(), [] (unsigned char ch) { return (char) tolower (ch); });
    return std::format ("{}={:02x}", name, reg.value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::FormatFlags
//
//  N V - B D I Z C, lowercase where clear and uppercase where set, as WinDbg
//  shows its flags. The unused bit is always a dash.
//
////////////////////////////////////////////////////////////////////////////////

std::string WinDbgFormatter::FormatFlags (Byte p)
{
    static constexpr const char  kLetters[]  = "nv-bdizc";
    static constexpr int         kFlagCount  = 8;
    static constexpr Byte        kHighBit    = 0x80;
    std::string                  flags;



    for (int i = 0; i < kFlagCount; ++i)
    {
        bool  isSet = (p & (kHighBit >> i)) != 0;



        flags += (isSet && kLetters[i] != '-') ? (char) toupper ((unsigned char) kLetters[i]) : kLetters[i];
    }

    return flags;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::TryFormatData
//
//  False for a kind with no WinDbg layout.
//
////////////////////////////////////////////////////////////////////////////////

bool WinDbgFormatter::TryFormatData (const std::string & name, const ReplyData & data, Lines & lines)
{
    static constexpr size_t  kWord       = 2;
    static constexpr size_t  kDoubleWord = 4;



    if (auto * v = std::get_if<RegistersData> (&data))
    {
        FormatRegisterData (*v, lines);
    }
    else if (auto * v = std::get_if<MemoryData> (&data))
    {
        if      (name == "dw") { FormatUnits  (*v, kWord,       lines); }
        else if (name == "dd") { FormatUnits  (*v, kDoubleWord, lines); }
        else if (name == "da") { FormatString (*v, lines); }
        else                   { FormatBytes  (*v, lines); }
    }
    else if (auto * v = std::get_if<DisassemblyData>    (&data)) { FormatDisassembly (*v, lines); }
    else if (auto * v = std::get_if<BreakpointListData> (&data)) { FormatBreakpoints (*v, lines); AppleWinFormatter::AppendVideoBreaks (*v, lines); }
    else if (auto * v = std::get_if<CallStackData>      (&data)) { FormatCallStack   (*v, lines); }
    else if (auto * v = std::get_if<CalcData>           (&data))
    {
        if (name == ".formats") { FormatFormats    (*v, lines); }
        else                    { FormatEvaluation (*v, lines); }
    }
    else
    {
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::FormatBytes
//
//  db: sixteen bytes a line from the address asked for, a dash between the
//  eighth and ninth, then the characters. A byte outside printable ASCII is
//  a period, as WinDbg shows it; an unreadable one is ?? and a question mark.
//
////////////////////////////////////////////////////////////////////////////////

void WinDbgFormatter::FormatBytes (const MemoryData & data, Lines & lines)
{
    static constexpr size_t           kHalf       = 8;
    static constexpr size_t           kHexWidth   = kBytesPerLine * 3 - 1;
    static constexpr Byte             kFirstPrint = 0x20;
    static constexpr Byte             kLastPrint  = 0x7E;
    std::vector<std::optional<Byte>>  bytes       = GetBytes (data);
    Word                              address     = data.rows.empty() ? 0 : data.rows.front().address;



    for (size_t line = 0; line < bytes.size(); line += kBytesPerLine)
    {
        std::string  hex;
        std::string  ascii;



        for (size_t i = line; i < bytes.size() && i < line + kBytesPerLine; i++)
        {
            const std::optional<Byte> & cell = bytes[i];



            hex   += (i == line) ? "" : (i - line == kHalf) ? "-" : " ";
            hex   += cell.has_value() ? std::format ("{:02x}", *cell) : std::string ("??");
            ascii += !cell.has_value()                            ? '?'
                   : (*cell >= kFirstPrint && *cell <= kLastPrint) ? (char) *cell
                   :                                                 '.';
        }

        hex.resize (kHexWidth, ' ');
        lines.push_back (std::format ("{}{}{:04x}  {}  {}", DebugProcessorText::GetPrefix (data.processor), data.GetAddressPrefix (':'), (Word) (address + line), hex, ascii));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::FormatUnits
//
//  dw and dd: little-endian words or double words, sixteen bytes a line. A
//  unit with an unreadable byte is question marks.
//
////////////////////////////////////////////////////////////////////////////////

void WinDbgFormatter::FormatUnits (const MemoryData & data, size_t unit, Lines & lines)
{
    static constexpr int              kBitsPerByte = 8;
    std::vector<std::optional<Byte>>  bytes        = GetBytes (data);
    Word                              address      = data.rows.empty() ? 0 : data.rows.front().address;



    for (size_t line = 0; line + unit <= bytes.size(); line += kBytesPerLine)
    {
        std::string  text = std::format ("{}{}{:04x} ", DebugProcessorText::GetPrefix (data.processor), data.GetAddressPrefix (':'), (Word) (address + line));



        for (size_t at = line; at < line + kBytesPerLine && at + unit <= bytes.size(); at += unit)
        {
            uint32_t  value    = 0;
            bool      isKnown  = true;



            for (size_t i = 0; i < unit; i++)
            {
                isKnown = isKnown && bytes[at + i].has_value();
                value  |= bytes[at + i].has_value() ? (uint32_t) *bytes[at + i] << (i * kBitsPerByte) : 0;
            }

            text += " " + (isKnown ? std::format ("{:0{}x}", value, unit * 2) : std::string (unit * 2, '?'));
        }

        lines.push_back (text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::FormatString
//
//  da: the characters up to the first zero byte, quoted. Apple II text sets
//  the high bit, so it is cleared before a character is judged printable.
//
////////////////////////////////////////////////////////////////////////////////

void WinDbgFormatter::FormatString (const MemoryData & data, Lines & lines)
{
    static constexpr Byte             kLowBits    = 0x7F;
    static constexpr Byte             kFirstPrint = 0x20;
    static constexpr Byte             kLastPrint  = 0x7E;
    std::vector<std::optional<Byte>>  bytes       = GetBytes (data);
    Word                              address     = data.rows.empty() ? 0 : data.rows.front().address;
    std::string                       text;



    for (const std::optional<Byte> & cell : bytes)
    {
        Byte  ch = cell.has_value() ? (Byte) (*cell & kLowBits) : 0;



        if (!cell.has_value() || *cell == 0)
        {
            break;
        }

        text += (ch >= kFirstPrint && ch <= kLastPrint) ? (char) ch : '.';
    }

    lines.push_back (std::format ("{}{}{:04x}  \"{}\"", DebugProcessorText::GetPrefix (data.processor), data.GetAddressPrefix (':'), address, text));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::FormatDisassembly
//
//  u: a label on a line of its own, then address, bytes and instruction.
//  The byte column fits the longest line, an instruction's three bytes or
//  a data line's eight. Quoted text in an operand keeps its case.
//
////////////////////////////////////////////////////////////////////////////////

void WinDbgFormatter::FormatDisassembly (const DisassemblyData & data, Lines & lines)
{
    static constexpr size_t  kHexPerByte       = 2;
    static constexpr size_t  kInstructionWidth = 6;
    size_t                   bytesWidth        = kInstructionWidth;



    for (const DisassemblyLine & line : data.lines)
    {
        bytesWidth = std::max (bytesWidth, line.instruction.bytes.size() * kHexPerByte);
    }

    for (const DisassemblyLine & line : data.lines)
    {
        std::string  bytes;
        std::string  mnemonic = line.instruction.mnemonic;
        std::string  operand  = line.GetShownOperand();
        std::string  text;
        char         quote    = 0;



        if (!line.label.empty())
        {
            lines.push_back (line.label + ":");
        }

        for (Byte b : line.instruction.bytes)
        {
            bytes += std::format ("{:02x}", b);
        }

        for (char & ch : mnemonic)
        {
            ch = (char) tolower ((unsigned char) ch);
        }

        //  Text in quotes is data and keeps its case.
        for (char & ch : operand)
        {
            if (quote == 0 && (ch == '"' || ch == '\''))
            {
                quote = ch;
            }
            else if (ch == quote)
            {
                quote = 0;
            }
            else if (quote == 0 && line.operandSymbol.empty())
            {
                ch = (char) tolower ((unsigned char) ch);
            }
        }

        text = std::format ("{}{}{:04x} {:<{}}  {} {}", DebugProcessorText::GetPrefix (data.processor), data.GetAddressPrefix (':'), line.instruction.address, bytes, bytesWidth, mnemonic, operand);

        while (!text.empty() && text.back() == ' ')
        {
            text.pop_back();
        }

        lines.push_back (text + line.GetShownComment());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::FormatBreakpoints
//
//  bl: id, e or d, the address, an access watchpoint's kind and size, and
//  WinDbg's pass count, which is always one: a Casso breakpoint stops on
//  its first hit. A value entry shows its byte. A condition follows, then the
//  hits and any flag that is off its default. A breakpoint on an opcode, a
//  register, BRK or an interrupt has no address, so what it stops on takes
//  that place. A disk breakpoint has `disk` there, and its event after the
//  counts. A breakpoint at several addresses has the others after the
//  first, separated by commas.
//
////////////////////////////////////////////////////////////////////////////////

void WinDbgFormatter::FormatBreakpoints (const BreakpointListData & data, Lines & lines)
{
    for (const BreakpointInfo & breakpoint : data.breakpoints)
    {
        std::string  cpu     = DebugProcessorText::GetPrefix (breakpoint.processor);
        std::string  prefix  = breakpoint.space.FormatPrefix (DebugAddress::kColon);
        std::string  address = (breakpoint.last > breakpoint.address)
                             ? std::format ("{}{}{:04x}-{}{:04x}", cpu, prefix, breakpoint.address, prefix, breakpoint.last)
                             : std::format ("{}{}{:04x}", cpu, prefix, breakpoint.address);
        std::string  kind;
        std::string  text;



        for (Word more : breakpoint.moreAddresses)
        {
            address += std::format (", {}{:04x}", cpu, more);
        }

        if (breakpoint.kind == BreakpointKind::Memory)
        {
            kind = std::format ("{}{} ",
                                breakpoint.access == WatchAccess::Read  ? "r"
                              : breakpoint.access == WatchAccess::Write ? "w"
                              :                                           "rw",
                                breakpoint.last - breakpoint.address + 1);
        }
        else if (breakpoint.kind == BreakpointKind::MemoryValue)
        {
            kind = std::format ("value {:02x} ", breakpoint.value.value_or (0));
        }
        else if (breakpoint.kind != BreakpointKind::Address)
        {
            address = DescribeTarget (breakpoint);
        }

        text = std::format ("{} {} {} {}0001 (0001)", breakpoint.id, breakpoint.enabled ? "e" : "d", address, kind);

        if (breakpoint.kind == BreakpointKind::Disk)
        {
            text += "  " + AppleWinFormatter::DescribeDisk (breakpoint);
        }

        if (!breakpoint.condition.empty() && breakpoint.kind != BreakpointKind::Register)
        {
            text += "  IF " + breakpoint.condition;
        }

        text += FormatBreakpointFlags (breakpoint);
        lines.push_back (text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::DescribeOpcode
//
////////////////////////////////////////////////////////////////////////////////

std::string WinDbgFormatter::DescribeOpcode (const BreakpointInfo & breakpoint)
{
    std::string  opcode = Z80Opcode { breakpoint.opcodePrefix, breakpoint.opcode }.Format();



    std::ranges::transform (opcode, opcode.begin(), [] (char ch) { return (char) std::tolower ((unsigned char) ch); });

    return "opcode " + opcode + (breakpoint.processor == DebugProcessor::Z80 ? " on the Z80" : "");
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::DescribeTarget
//
//  What a breakpoint with no address stops on: `opcode ea`, `register A=41`,
//  `brk` or `interrupt`.
//
////////////////////////////////////////////////////////////////////////////////

std::string WinDbgFormatter::DescribeTarget (const BreakpointInfo & breakpoint)
{
    switch (breakpoint.kind)
    {
    case BreakpointKind::Opcode:         return DescribeOpcode (breakpoint);
    case BreakpointKind::Register:       return "register " + breakpoint.condition + (breakpoint.processor == DebugProcessor::Z80 ? " on the Z80" : "");
    case BreakpointKind::Brk:            return "brk";
    case BreakpointKind::Interrupt:      return "interrupt";
    case BreakpointKind::Disk:           return "disk";
    case BreakpointKind::BasicLine:      return std::format ("basic line {}", breakpoint.address);
    case BreakpointKind::BasicVariable:  return "basic variable " + breakpoint.basicName;
    case BreakpointKind::BasicError:     return "basic error";
    case BreakpointKind::PascalCode:
    case BreakpointKind::PascalLine:
    case BreakpointKind::PascalChange:
    case BreakpointKind::PascalError:    return PascalReplyText::DescribeTarget (breakpoint);
    case BreakpointKind::RegisterChange: return RegisterChangeSpecText::GetDescription (breakpoint.registerChange.value_or (RegisterChangeSpec {}));
    default:                             return std::format ("{:04x}", breakpoint.address);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::FormatBreakpointFlags
//
//  `  hits 3, temporary, counts only`, each part only when it is not the
//  default, or nothing at all.
//
////////////////////////////////////////////////////////////////////////////////

std::string WinDbgFormatter::FormatBreakpointFlags (const BreakpointInfo & breakpoint)
{
    std::vector<std::string>  parts;
    std::string               text;



    if (breakpoint.hits > 0)
    {
        parts.push_back (std::format ("hits {}", breakpoint.hits));
    }

    if (breakpoint.temporary)
    {
        parts.push_back ("temporary");
    }

    if (!breakpoint.stops)
    {
        parts.push_back ("counts only");
    }

    for (const std::string & part : parts)
    {
        text += (text.empty() ? "  " : ", ") + part;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::FormatCallStack
//
//  k: a header, then a frame a line innermost first, numbered as WinDbg
//  numbers them. A break in the chain is a line beginning with dashes.
//
////////////////////////////////////////////////////////////////////////////////

void WinDbgFormatter::FormatCallStack (const CallStackData & data, Lines & lines)
{
    size_t  index = 0;



    PascalReplyText::FormatFrames (data.pascalView.get(), lines);

    if (data.rows.empty())
    {
        lines.push_back ("No calls are on the stack.");
        return;
    }

    lines.push_back ("#  call site  target        how");

    for (const CallStackRow & row : data.rows)
    {
        if (row.chainBreak.has_value())
        {
            lines.push_back (std::format ("-- {} --", CallStack::DescribeBreak (*row.chainBreak)));
        }
        else if (row.frame.has_value())
        {
            lines.push_back (std::format ("{:<3}{}", std::format ("{:02x}", index), FormatCallFrame (*row.frame)));
            index++;
        }
    }

    if (data.lastReturn.has_value())
    {
        lines.push_back ("Last return: " + FormatCallFrame (*data.lastReturn));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::FormatCallFrame
//
//  The call site, the target and its symbol, then how it was entered and
//  which mechanism found it. A long symbol pushes the rest right rather than
//  running into it.
//
////////////////////////////////////////////////////////////////////////////////

std::string WinDbgFormatter::FormatCallFrame (const CallStackFrame & frame)
{
    std::string  how = std::format ("{} {}", CallStack::GetKindName (frame),
                                    frame.provenance == CallProvenance::Recorded ? "recorded" : "guessed");



    if (!frame.isVerified)
    {
        how += ", unverified";
    }

    if (!frame.note.empty())
    {
        how += ", " + frame.note;
    }

    return std::format ("{:<11}{:<13} {}", std::format ("{}{:04x}", DebugProcessorText::GetPrefix (frame.processor), frame.callSite),
                        std::format ("{}{:04x} {}", DebugProcessorText::GetPrefix (CallStack::GetTargetProcessor (frame)), frame.target, frame.symbol), how);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::FormatEvaluation
//
//  ?: `Evaluate expression: 784 = 0310`.
//
////////////////////////////////////////////////////////////////////////////////

void WinDbgFormatter::FormatEvaluation (const CalcData & data, Lines & lines)
{
    lines.push_back (std::format ("Evaluate expression: {} = {:04x}", data.value, data.value));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::FormatFormats
//
//  .formats: the value in hex, decimal and binary, and its two bytes as
//  characters, high byte first, a period where one is not printable.
//
////////////////////////////////////////////////////////////////////////////////

void WinDbgFormatter::FormatFormats (const CalcData & data, Lines & lines)
{
    static constexpr int   kBitsPerByte = 8;
    static constexpr Byte  kFirstPrint  = 0x20;
    static constexpr Byte  kLastPrint   = 0x7E;
    Byte                   high         = (Byte) (data.value >> kBitsPerByte);
    Byte                   low          = (Byte) data.value;
    std::string            chars;



    for (Byte b : { high, low })
    {
        chars += (b >= kFirstPrint && b <= kLastPrint) ? (char) b : '.';
    }

    lines.push_back ("Evaluate expression:");
    lines.push_back (std::format ("  Hex:     {:04x}", data.value));
    lines.push_back (std::format ("  Decimal: {}", data.value));
    lines.push_back (std::format ("  Binary:  {:08b} {:08b}", high, low));
    lines.push_back (std::format ("  Chars:   {}", chars));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::GetCommandName
//
//  The first word of the line, lowercase; `?` stands alone whatever
//  follows it.
//
////////////////////////////////////////////////////////////////////////////////

std::string WinDbgFormatter::GetCommandName (const std::string & command)
{
    size_t       first = command.find_first_not_of (" \t");
    size_t       end   = 0;
    std::string  name;



    if (first == std::string::npos)
    {
        return name;
    }

    if (command[first] == '?')
    {
        return "?";
    }

    end  = command.find_first_of (" \t", first);
    name = command.substr (first, end == std::string::npos ? std::string::npos : end - first);

    for (char & ch : name)
    {
        ch = (char) tolower ((unsigned char) ch);
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WinDbgFormatter::GetBytes
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::optional<Byte>> WinDbgFormatter::GetBytes (const MemoryData & data)
{
    std::vector<std::optional<Byte>>  bytes;



    for (const MemoryRow & row : data.rows)
    {
        bytes.insert (bytes.end(), row.bytes.begin(), row.bytes.end());
    }

    return bytes;
}





