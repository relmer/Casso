#include "Pch.h"

#include "FileTypes/SourceDisassembler.h"
#include "Assembler.h"
#include "Ca65Processor.h"
#include "FileTypes/Ca65SourceBuilder.h"
#include "FileTypes/ExecutionTrace.h"
#include "FileTypes/ListingData.h"
#include "FileTypes/DisassemblySyntax.h"
#include "InstructionSetProvider.h"
#include "Microcode.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::Disassemble
//
////////////////////////////////////////////////////////////////////////////////

SourceDisassembly SourceDisassembler::Disassemble (const SourceDisassemblyRequest & request)
{
    SourceDisassembler  disassembler { request };



    disassembler.ReadTrace();
    disassembler.m_walk.FindCode();
    disassembler.AddLabels();
    disassembler.FindUnfollowed();
    disassembler.WriteHeader();
    disassembler.WriteEquates();
    disassembler.WriteBody();
    disassembler.Verify();

    return std::move (disassembler.m_result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::MakeLabel
//
////////////////////////////////////////////////////////////////////////////////

std::string SourceDisassembler::MakeLabel (Word address, const std::map<Word, std::string> & callerLabels)
{
    std::string  label   = ListingData::MakeLabel (address);
    auto         isTaken = [&] { return std::ranges::any_of (callerLabels, [&] (const auto & entry) { return entry.second == label; }); };



    while (isTaken())
    {
        label += '_';
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::SourceDisassembler
//
//  A JSR to $BF00 is a ProDOS MLI call, with three bytes of data after it,
//  unless the program itself is at that address.
//
////////////////////////////////////////////////////////////////////////////////

SourceDisassembler::SourceDisassembler (const SourceDisassemblyRequest & request) :
    m_request (request),
    m_syntax  (DisassemblySyntax::Get (request.dialect)),
    m_opcodes (MakeOpcodes (request)),
    m_walk    (request.bytes, request.origin, request.instructionSet, m_options, m_hints)
{
    m_options.nmosUndocumented = !request.isCmos;
    m_hints.entryPoints        = request.entryPoints;
    m_hints.dataRanges         = request.dataRanges;
    m_hints.brkIsCode          = true;

    if (!m_walk.IsInProgram (kMliEntry))
    {
        m_options.mliEntry = kMliEntry;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::MakeOpcodes
//
//  The instructions the assembler has. ca65 has undocumented ones for the 6502.
//
////////////////////////////////////////////////////////////////////////////////

OpcodeTable SourceDisassembler::MakeOpcodes (const SourceDisassemblyRequest & request)
{
    InstructionSetProvider  instructionSets (request.instructionSet);
    Ca65Processor           processor       (instructionSets);



    if (request.dialect == DialectId::Ca65 && !request.isCmos)
    {
        processor.Select (Ca65Processor::Model::Nmos6502X);
    }

    return processor.GetOpcodes();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::ReadTrace
//
//  The addresses in the program that ran. An address that ran with a different
//  opcode had some other code at it, or the program changed itself, so it is
//  counted and not followed.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDisassembler::ReadTrace()
{
    if (m_request.trace == nullptr)
    {
        return;
    }

    for (size_t at = 0; at < m_request.bytes.size(); at++)
    {
        Word  address = (Word) (m_request.origin + at);

        if (m_request.trace->DidRun (address, m_request.bytes[at]))
        {
            m_hints.executed.push_back (address);
            m_result.tracedInProgram++;
        }
        else if (m_request.trace->DidRunAnyOpcode (address))
        {
            m_result.tracedDifferent++;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::AddLabels
//
//  A label goes at each entry point and each address the code refers to, where
//  a line can start there. A caller's label that has no line, because it is
//  outside the program or inside an instruction, is an equate.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDisassembler::AddLabels()
{
    std::set<uint32_t>  addresses = m_walk.GetReferences();



    for (Word entry : m_request.entryPoints)
    {
        if (m_walk.IsInProgram (entry))
        {
            addresses.insert (entry);
        }
    }

    for (uint32_t address : addresses)
    {
        if (m_walk.CanStartLine (address) && !m_request.labels.contains ((Word) address))
        {
            m_labels.emplace (address, MakeLabel ((Word) address, m_request.labels));
        }
    }

    for (const auto & [address, label] : m_request.labels)
    {
        bool  hasLine = m_walk.IsInProgram (address) && m_walk.CanStartLine (address);

        (hasLine ? m_labels : m_equates).emplace (address, label);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::FindUnfollowed
//
////////////////////////////////////////////////////////////////////////////////

void SourceDisassembler::FindUnfollowed()
{
    for (const UnfollowedJump & jump : m_walk.GetUnfollowedJumps())
    {
        m_unfollowed.emplace (jump.address, jump);
        m_result.unfollowed.push_back (DescribeUnfollowed (jump));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::DescribeUnfollowed
//
//  `$6012  JMP (L6030)`, and where it went if a trace has it.
//
////////////////////////////////////////////////////////////////////////////////

std::string SourceDisassembler::DescribeUnfollowed (const UnfollowedJump & jump) const
{
    std::string              text = "$" + Disassembler::FormatHexWord (jump.address) + "  ";
    std::set<Word>           destinations;
    DisassembledInstruction  line;



    Disassembler::TryDecodeOne (m_request.bytes, jump.address - m_request.origin, m_request.origin, m_request.instructionSet, m_options, line);

    text += line.mnemonic;
    text += line.operand.empty() ? "" : " " + FormatOperand (line);

    if (jump.reason == UnfollowedJump::Reason::PushedAddress)
    {
        text += " to an address the program pushed";
    }

    if (jump.reason == UnfollowedJump::Reason::NoInstruction)
    {
        return text + ", where no instruction starts";
    }

    if (m_request.trace != nullptr && m_request.trace->DidRun (jump.address, line.bytes[0]))
    {
        destinations = m_request.trace->GetDestinations (jump.address);
    }

    if (!destinations.empty())
    {
        std::string  separator = ", which went to ";

        for (Word destination : destinations)
        {
            text      += separator + DescribeAddress (destination);
            separator  = ", ";
        }

        text += " in the trace";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::DescribeAddress
//
////////////////////////////////////////////////////////////////////////////////

std::string SourceDisassembler::DescribeAddress (Word address) const
{
    auto  label  = m_labels.find (address);
    auto  equate = m_equates.find (address);



    if (label != m_labels.end())
    {
        return label->second;
    }

    return (equate != m_equates.end()) ? equate->second : "$" + Disassembler::FormatHexWord (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::WriteHeader
//
//  The program, how to assemble it, and the jumps the walk couldn't follow.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDisassembler::WriteHeader()
{
    std::string  comment = std::string (m_syntax.commentLine);
    std::string  span    = "$" + Disassembler::FormatHexWord (m_request.origin) + "-$" + Disassembler::FormatHexWord ((Word) (GetEnd() - 1));
    std::string  command = m_request.isCmos ? m_syntax.assembleCommandCmos : m_syntax.assembleCommand;
    std::string  cpu     = m_request.isCmos ? m_syntax.cmosDirective : HasUndocumented() ? m_syntax.undocumentedDirective : m_syntax.nmosDirective;



    if (m_request.bytes.size() > m_syntax.maxCommandBytes)
    {
        command = m_syntax.assembleCommandLarge;
    }

    m_result.source += comment + " " + (m_request.title.empty() ? span : m_request.title + ", " + span) + "\n";
    m_result.source += comment + " Assemble with: CassoCli " + command + "\n";

    if (!m_result.unfollowed.empty())
    {
        m_result.source += comment + "\n" + comment + " Jumps not followed:\n";

        for (const std::string & jump : m_result.unfollowed)
        {
            m_result.source += comment + "   " + jump + "\n";
        }
    }

    m_result.source += "\n";

    if (!cpu.empty())
    {
        WriteLine (cpu);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::HasUndocumented
//
//  Whether a line of the source is an undocumented instruction.
//
////////////////////////////////////////////////////////////////////////////////

bool SourceDisassembler::HasUndocumented() const
{
    for (const auto & [address, widths] : m_walk.GetInstructions())
    {
        DisassembledInstruction  line;

        Disassembler::TryDecodeOne (m_request.bytes, address - m_request.origin, m_request.origin, m_request.instructionSet, m_options, line);

        if (DoesAssemble (line) && Ca65Processor::FindUndocumented (line.bytes[0]) != nullptr && !m_request.isCmos)
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::WriteEquates
//
////////////////////////////////////////////////////////////////////////////////

void SourceDisassembler::WriteEquates()
{
    size_t  width = m_syntax.textColumn;



    for (const auto & [address, label] : m_equates)
    {
        width = (std::max) (width, label.size() + 1);
    }

    for (const auto & [address, label] : m_equates)
    {
        std::string  value = (address < kPageSize) ? Disassembler::FormatHexByte ((Byte) address) : Disassembler::FormatHexWord ((Word) address);

        m_result.source += std::format ("{:<{}}{:<{}}${}\n", label, width, m_syntax.equateOperator, kOperandColumn, value);
    }

    m_result.source += m_equates.empty() ? "" : "\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::WriteBody
//
////////////////////////////////////////////////////////////////////////////////

void SourceDisassembler::WriteBody()
{
    uint32_t  address = m_request.origin;



    WriteLine (FormatStatement (m_syntax.originDirective, "$" + Disassembler::FormatHexWord (m_request.origin)));
    m_result.source += "\n";

    while (address < GetEnd())
    {
        auto  label = m_labels.find (address);

        if (label != m_labels.end())
        {
            WriteLabel (label->second);
        }

        if (m_walk.GetInstructions().contains (address))
        {
            WriteInstruction (address);
        }
        else if (m_walk.GetMliCalls().contains (address))
        {
            WriteMliCall (address);
        }
        else
        {
            WriteData (address);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::WriteInstruction
//
//  A blank line follows an instruction that ends a path, such as RTS.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDisassembler::WriteInstruction (uint32_t & ioAddress)
{
    DisassembledInstruction  line;
    std::string              text;
    std::string              comment;
    auto                     jump    = m_unfollowed.find (ioAddress);
    OpcodeEntry              entry   = {};



    Disassembler::TryDecodeOne (m_request.bytes, ioAddress - m_request.origin, m_request.origin, m_request.instructionSet, m_options, line);

    text = FormatStatement (GetMnemonic (line), FormatOperand (line));

    if (jump != m_unfollowed.end())
    {
        comment = (jump->second.reason == UnfollowedJump::Reason::NoInstruction) ? "no instruction starts there" : "not followed";
    }

    if (!DoesAssemble (line))
    {
        bool  isDocumented = m_request.instructionSet[line.bytes[0]].isLegal &&
                             m_opcodes.TryLookup (line.mnemonic, m_request.instructionSet[line.bytes[0]].globalAddressingMode, entry) &&
                             entry.opcode == line.bytes[0];

        comment = line.mnemonic + (line.operand.empty() ? "" : " " + FormatOperand (line)) + (isDocumented ? "" : " (undocumented)");
        text    = FormatStatement (m_syntax.byteDirective, FormatBytes (line.bytes));
    }

    WriteLine (text, comment);

    if (CodeWalk6502::EndsPath (line))
    {
        m_result.source += "\n";
    }

    m_result.codeBytes += line.bytes.size();
    ioAddress          += (uint32_t) line.bytes.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::WriteMliCall
//
//  The call number and the parameter list's address after a JSR to the ProDOS
//  MLI.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDisassembler::WriteMliCall (uint32_t & ioAddress)
{
    std::span<const Byte>  call = m_request.bytes.subspan (ioAddress - m_request.origin);
    Word                   list = 0;



    if (call.size() < CodeWalk6502::kMliBytes)
    {
        WriteData (ioAddress);
        return;
    }

    list = (Word) (call[1] | (call[2] << 8));

    WriteLine (FormatStatement (m_syntax.byteDirective, FormatBytes (call.first (1))), "MLI call number");
    WriteLine (FormatStatement (m_syntax.wordDirective, DescribeAddress (list)),       "and its parameter list");

    ioAddress += CodeWalk6502::kMliBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::WriteData
//
//  One line of bytes, ending at the next label or instruction.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDisassembler::WriteData (uint32_t & ioAddress)
{
    uint32_t               limit = (std::min) (GetDataLimit (ioAddress), ioAddress + (uint32_t) kBytesPerLine);
    std::span<const Byte>  data  = m_request.bytes.subspan (ioAddress - m_request.origin, limit - ioAddress);



    WriteLine (FormatStatement (m_syntax.byteDirective, FormatBytes (data)), FormatText (data));

    ioAddress = limit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::WriteLabel
//
//  The label's line, or the start of the next line WriteLine writes.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDisassembler::WriteLabel (const std::string & label)
{
    std::string  text = label + m_syntax.labelSuffix;



    if (m_syntax.isLabelOnOwnLine)
    {
        m_result.source += text + "\n";
    }
    else
    {
        m_nextLabel = text;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::WriteLine
//
////////////////////////////////////////////////////////////////////////////////

void SourceDisassembler::WriteLine (const std::string & text, const std::string & comment)
{
    std::string  line   = std::exchange (m_nextLabel, std::string());
    size_t       column = line.empty() ? m_syntax.textColumn : (std::max) (line.size() + 1, m_syntax.textColumn);



    line.resize (column, ' ');
    line += text;

    if (!comment.empty())
    {
        line.resize ((std::max) (line.size() + 1, kCommentColumn), ' ');
        line += "; " + comment;
    }

    m_result.source += line + "\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::GetMnemonic
//
//  ca65 has different mnemonics for some undocumented opcodes, such as AXS for
//  SBX.
//
////////////////////////////////////////////////////////////////////////////////

std::string SourceDisassembler::GetMnemonic (const DisassembledInstruction & line) const
{
    const Ca65Processor::UndocumentedInstruction  * undocumented = nullptr;



    if (m_request.dialect == DialectId::Ca65 && !m_request.isCmos)
    {
        undocumented = Ca65Processor::FindUndocumented (line.bytes[0]);
    }

    return undocumented != nullptr ? undocumented->mnemonic : line.mnemonic;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::DoesAssemble
//
//  Whether the assembler produces this instruction's bytes from its text. The
//  opcode table has no entry for an undocumented opcode, or has another opcode
//  for the same instruction. An absolute operand in zero page gets the zero
//  page form where the instruction has one, unless the assembler has a prefix
//  for the absolute form. A branch past either end of memory is out of the
//  assembler's range.
//
////////////////////////////////////////////////////////////////////////////////

bool SourceDisassembler::DoesAssemble (const DisassembledInstruction & line) const
{
    using AM = GlobalAddressingMode::AddressingMode;

    const Microcode & microcode   = m_request.instructionSet[line.bytes[0]];
    AM                mode        = microcode.isLegal ? microcode.globalAddressingMode : AM::SingleByteNoOperand;
    OpcodeEntry       entry       = {};
    int               destination = 0;



    if (!m_opcodes.TryLookup (GetMnemonic (line), mode, entry) || entry.opcode != line.bytes[0])
    {
        return false;
    }

    if (mode == AM::Relative || mode == AM::ZeroPageRelative)
    {
        destination = line.address + (int) line.bytes.size() + (SByte) line.bytes.back();
        return destination >= 0 && destination < (int) kMemorySize;
    }

    return !HasShortForm (line) || m_syntax.absolutePrefix[0] != '\0';
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::HasShortForm
//
//  Whether the operand is an absolute address in zero page, and the
//  instruction has a zero page form too.
//
////////////////////////////////////////////////////////////////////////////////

bool SourceDisassembler::HasShortForm (const DisassembledInstruction & line) const
{
    using AM = GlobalAddressingMode::AddressingMode;

    AM  shortMode = AM::SingleByteNoOperand;



    switch (m_request.instructionSet[line.bytes[0]].globalAddressingMode)
    {
        case AM::Absolute:   shortMode = AM::ZeroPage;   break;
        case AM::AbsoluteX:  shortMode = AM::ZeroPageX;  break;
        case AM::AbsoluteY:  shortMode = AM::ZeroPageY;  break;
        default:             return false;
    }

    return line.bytes.size() > 2 && line.bytes[2] == 0 && m_opcodes.HasMode (GetMnemonic (line), shortMode);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::FormatOperand
//
//  The operand with a label in place of its address. A label in the program
//  isn't used for a zero page operand: the assembler doesn't have its value yet
//  when it is further down, and writes the longer form. An absolute operand
//  that has a shorter form gets the assembler's prefix, if there is one.
//
////////////////////////////////////////////////////////////////////////////////

std::string SourceDisassembler::FormatOperand (const DisassembledInstruction & line) const
{
    std::string          operand  = line.operand;
    std::string          prefix   = HasShortForm (line) ? m_syntax.absolutePrefix : "";
    std::optional<Word>  address  = Disassembler::GetOperandAddress (m_request.instructionSet, line);
    bool                 isShort  = line.bytes.size() == 2 && !CodeWalk6502::IsBranch (line);
    size_t               start    = operand.rfind ('$');
    size_t               end      = start;
    bool                 hasLabel = false;



    if (operand == kAccumulator && !m_syntax.hasAccumulatorOperand)
    {
        return std::string();
    }

    hasLabel = address.has_value() && (m_equates.contains (*address) || (!isShort && m_labels.contains (*address)));

    if (!hasLabel || start == std::string::npos)
    {
        return prefix + operand;
    }

    for (end = start + 1; end < operand.size() && std::isxdigit ((unsigned char) operand[end]); end++)
    {
    }

    return prefix + operand.replace (start, end - start, DescribeAddress (*address));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::GetDataLimit
//
////////////////////////////////////////////////////////////////////////////////

uint32_t SourceDisassembler::GetDataLimit (uint32_t address) const
{
    uint32_t  limit = GetEnd();
    auto      label = m_labels.upper_bound (address);
    auto      code  = m_walk.GetInstructions().upper_bound (address);
    auto      call  = m_walk.GetMliCalls().upper_bound (address);



    limit = (label != m_labels.end())                 ? (std::min) (limit, label->first) : limit;
    limit = (code  != m_walk.GetInstructions().end()) ? (std::min) (limit, code->first)  : limit;
    limit = (call  != m_walk.GetMliCalls().end())     ? (std::min) (limit, *call)        : limit;

    return limit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::FormatStatement
//
//  An instruction or a directive, with its operand in the operand column.
//
////////////////////////////////////////////////////////////////////////////////

std::string SourceDisassembler::FormatStatement (const std::string & operation, const std::string & operand)
{
    return operand.empty() ? operation : std::format ("{:<{}}{}", operation, kOperandColumn, operand);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::FormatBytes
//
////////////////////////////////////////////////////////////////////////////////

std::string SourceDisassembler::FormatBytes (std::span<const Byte> bytes)
{
    std::string  text;



    for (Byte value : bytes)
    {
        text += text.empty() ? "$" : ",$";
        text += Disassembler::FormatHexByte (value);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::FormatText
//
//  The bytes as characters, with a period for each one that isn't printable, or
//  nothing unless enough in a row are printable with the same high bit. A
//  backslash is a period too, since one at the end of a line joins the next
//  line to it.
//
////////////////////////////////////////////////////////////////////////////////

std::string SourceDisassembler::FormatText (std::span<const Byte> bytes)
{
    std::string  text;
    size_t       run      = 0;
    size_t       longest  = 0;
    bool         wasHigh  = false;



    for (Byte value : bytes)
    {
        Byte  character = (Byte) (value & ~kHighBit);
        bool  isHigh    = (value & kHighBit) != 0;
        bool  isText    = character >= kFirstPrintable && character <= kLastPrintable && character != '\\';

        run      = !isText ? 0 : (run > 0 && isHigh != wasHigh) ? 1 : run + 1;
        longest  = (std::max) (longest, run);
        wasHigh  = isHigh;
        text    += isText ? (char) character : '.';
    }

    return (longest >= kMinText) ? text : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDisassembler::Verify
//
//  Assembles the source and compares its bytes with the program's. The program's
//  instruction set is also the one a source selects with XC.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDisassembler::Verify()
{
    AssemblerOptions  options;
    AssemblyResult    assembled;
    size_t            at      = 0;



    if (m_request.dialect == DialectId::Ca65)
    {
        assembled.success = Ca65SourceBuilder::TryBuild (m_result.source, m_request.instructionSet, assembled.bytes, m_result.problem);
    }
    else
    {
        options.warningMode      = WarningMode::NoWarn;
        options.dialect          = m_request.dialect;
        options.dialectSelection = DialectSelection::Stated;
        assembled                = Assembler (m_request.instructionSet, m_request.instructionSet, options).Assemble (m_result.source);
    }

    m_result.matches = assembled.success && std::ranges::equal (assembled.bytes, m_request.bytes);

    if (m_result.matches || !m_result.problem.empty())
    {
        return;
    }

    if (!assembled.errors.empty())
    {
        m_result.problem = std::format ("line {}: {}", assembled.errors[0].lineNumber, assembled.errors[0].message);
        return;
    }

    while (at < assembled.bytes.size() && at < m_request.bytes.size() && assembled.bytes[at] == m_request.bytes[at])
    {
        at++;
    }

    m_result.problem = "the bytes differ at $" + Disassembler::FormatHexWord ((Word) (m_request.origin + at));
}
