#include "Pch.h"

#include "Disassembler.h"
#include "Microcode.h"
#include "OpcodeTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::FormatHexByte
//
////////////////////////////////////////////////////////////////////////////////

std::string Disassembler::FormatHexByte (Byte value)
{
    return std::format ("{:02X}", (unsigned) value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::FormatHexWord
//
////////////////////////////////////////////////////////////////////////////////

std::string Disassembler::FormatHexWord (Word value)
{
    return std::format ("{:04X}", (unsigned) value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::FormatOperand
//
//  The text form each addressing mode takes. A branch shows its TARGET rather
//  than its displacement, because the displacement is the one number nobody
//  reading a listing wants to add up by hand.
//
////////////////////////////////////////////////////////////////////////////////

std::string Disassembler::FormatOperand (
    GlobalAddressingMode::AddressingMode    mode,
    std::span<const Byte>                   operand,
    Word                                    instructionAddress)
{
    constexpr size_t  kBranchLength    = 2;
    constexpr size_t  kBitBranchLength = 3;



    Byte  low  = (operand.size() >= 1) ? operand[0] : 0;
    Byte  high = (operand.size() >= 2) ? operand[1] : 0;
    Word  word = (Word) (low | (high << 8));



    switch (mode)
    {
        case GlobalAddressingMode::Immediate:          return "#$" + FormatHexByte (low);
        case GlobalAddressingMode::ZeroPage:           return "$" + FormatHexByte (low);
        case GlobalAddressingMode::ZeroPageX:          return "$" + FormatHexByte (low) + ",X";
        case GlobalAddressingMode::ZeroPageY:          return "$" + FormatHexByte (low) + ",Y";
        case GlobalAddressingMode::Absolute:           return "$" + FormatHexWord (word);
        case GlobalAddressingMode::JumpAbsolute:       return "$" + FormatHexWord (word);
        case GlobalAddressingMode::AbsoluteX:          return "$" + FormatHexWord (word) + ",X";
        case GlobalAddressingMode::AbsoluteY:          return "$" + FormatHexWord (word) + ",Y";
        case GlobalAddressingMode::ZeroPageXIndirect:  return "($" + FormatHexByte (low) + ",X)";
        case GlobalAddressingMode::ZeroPageIndirectY:  return "($" + FormatHexByte (low) + "),Y";
        case GlobalAddressingMode::ZeroPageIndirect:   return "($" + FormatHexByte (low) + ")";
        case GlobalAddressingMode::AbsoluteXIndirect:  return "($" + FormatHexWord (word) + ",X)";
        case GlobalAddressingMode::JumpIndirect:       return "($" + FormatHexWord (word) + ")";
        case GlobalAddressingMode::JumpIndirectCmos:   return "($" + FormatHexWord (word) + ")";
        case GlobalAddressingMode::Accumulator:        return "A";
        case GlobalAddressingMode::SingleByteNoOperand: return "";

        case GlobalAddressingMode::Relative:
            return "$" + FormatHexWord ((Word) (instructionAddress + kBranchLength + (SByte) low));

        case GlobalAddressingMode::ZeroPageRelative:
            return "$" + FormatHexByte (low) + ",$"
                 + FormatHexWord ((Word) (instructionAddress + kBitBranchLength + (SByte) high));

        default:
            return "";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::FormatLine
//
//  Address, the bytes padded to `bytesWidth` characters, mnemonic,
//  operand: three bytes for the 6502, four for the 65816.
//
////////////////////////////////////////////////////////////////////////////////

std::string Disassembler::FormatLine (const DisassembledLine & line, size_t bytesWidth)
{
    std::string  text = FormatHexWord (line.address) + "  ";
    std::string  hex;



    for (Byte value : line.bytes)
    {
        hex += FormatHexByte (value);
        hex += ' ';
    }

    while (hex.size() < bytesWidth)
    {
        hex += ' ';
    }

    text += hex;
    text += ' ';
    text += line.mnemonic;

    if (!line.operand.empty())
    {
        text += ' ';
        text += line.operand;
    }

    if (!line.comment.empty())
    {
        text += "  ; ";
        text += line.comment;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::Disassemble
//
//  One line per instruction, or per byte the table cannot place. An operand
//  the buffer ends inside is not guessed at: the bytes that remain become one
//  undefined line, so the tail of the file is visible without being described
//  as something it is not.
//
////////////////////////////////////////////////////////////////////////////////

void Disassembler::Disassemble (
    std::span<const Byte>            bytes,
    Word                             origin,
    const Microcode                * instructionSet,
    std::vector<DisassembledLine>  & outLines,
    const DisassemblyOptions       & options)
{
    size_t  at    = 0;
    size_t  count = bytes.size();



    outLines.clear();

    if (instructionSet == nullptr)
    {
        return;
    }

    while (at < count)
    {
        DisassembledLine  line;
        Byte              opcode = bytes[at];

        if (!TryDecodeOne (bytes, at, origin, instructionSet, options, line))
        {
            outLines.push_back (line);
            at += line.bytes.size();
            continue;
        }

        outLines.push_back (line);
        at += line.bytes.size();

        //  The MLI returns past its call number and parameter list's address,
        //  so the three bytes after its JSR are data.
        if (opcode == s_kJsrOpcode && options.mliEntry.has_value() && at + 3 <= count &&
            (Word) (line.bytes[1] | (line.bytes[2] << 8)) == *options.mliEntry)
        {
            DisassembledLine  call;
            DisassembledLine  parameters;

            call.address   = (Word) (origin + at);
            call.bytes     = { bytes[at] };
            call.mnemonic  = kByteDirective;
            call.operand   = "$" + FormatHexByte (bytes[at]);
            call.isDefined = true;

            if (options.mliCalls != nullptr && options.mliCalls->contains (bytes[at]))
            {
                call.comment = options.mliCalls->at (bytes[at]);
            }

            parameters.address   = (Word) (origin + at + 1);
            parameters.bytes     = { bytes[at + 1], bytes[at + 2] };
            parameters.mnemonic  = kWordDirective;
            parameters.operand   = "$" + FormatHexWord ((Word) (bytes[at + 1] | (bytes[at + 2] << 8)));
            parameters.isDefined = true;

            outLines.push_back (call);
            outLines.push_back (parameters);
            at += 3;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::TryDecodeOne
//
//  The instruction at `at`. An opcode the table has no instruction for is one
//  undefined byte; an instruction the bytes end inside is the bytes that
//  remain, undefined. Both return false.
//
////////////////////////////////////////////////////////////////////////////////

bool Disassembler::TryDecodeOne (
    std::span<const Byte>         bytes,
    size_t                        at,
    Word                          origin,
    const Microcode             * instructionSet,
    const DisassemblyOptions    & options,
    DisassembledLine            & outLine)
{
    Byte                                  opcode       = 0;
    const UndocumentedOpcode            * undocumented = nullptr;
    GlobalAddressingMode::AddressingMode  mode         = GlobalAddressingMode::SingleByteNoOperand;
    size_t                                operandSize  = 0;
    size_t                                length       = 0;



    outLine = DisassembledLine();

    if (instructionSet == nullptr || at >= bytes.size())
    {
        return false;
    }

    opcode          = bytes[at];
    undocumented    = (!instructionSet[opcode].isLegal && options.nmosUndocumented) ? FindUndocumented (opcode) : nullptr;
    mode            = (undocumented != nullptr) ? undocumented->mode : instructionSet[opcode].globalAddressingMode;
    operandSize     = OpcodeTable::GetOperandSize (mode);
    length          = 1 + operandSize;
    outLine.address = (Word) (origin + at);

    if (!instructionSet[opcode].isLegal && undocumented == nullptr)
    {
        outLine.bytes    = { opcode };
        outLine.mnemonic = kUndefinedMnemonic;
        return false;
    }

    if (at + length > bytes.size())
    {
        outLine.bytes.assign (bytes.begin() + (ptrdiff_t) at, bytes.end());
        outLine.mnemonic = kUndefinedMnemonic;
        return false;
    }

    outLine.bytes.assign (bytes.begin() + (ptrdiff_t) at, bytes.begin() + (ptrdiff_t) (at + length));
    outLine.mnemonic  = (undocumented != nullptr) ? undocumented->mnemonic : instructionSet[opcode].instructionName;
    outLine.operand   = FormatOperand (mode, bytes.subspan (at + 1, operandSize), outLine.address);
    outLine.isDefined = true;

    if (options.symbols != nullptr)
    {
        ApplySymbol (outLine, mode, *options.symbols);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::IsUndocumented
//
////////////////////////////////////////////////////////////////////////////////

bool Disassembler::IsUndocumented (const Microcode * instructionSet, Byte opcode)
{
    return instructionSet != nullptr && !instructionSet[opcode].isLegal && FindUndocumented (opcode) != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::GetOperandAddress
//
//  The address a decoded instruction's operand refers to: a branch's
//  destination, or an absolute or zero page location, pointer or jump
//  target. None for an implied or immediate operand.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> Disassembler::GetOperandAddress (const Microcode * instructionSet, const DisassembledLine & line)
{
    GlobalAddressingMode::AddressingMode  mode = GlobalAddressingMode::SingleByteNoOperand;



    if (instructionSet == nullptr || !line.isDefined || line.bytes.size() < 2)
    {
        return std::nullopt;
    }

    mode = instructionSet[line.bytes[0]].isLegal ? instructionSet[line.bytes[0]].globalAddressingMode : FindUndocumented (line.bytes[0])->mode;

    switch (mode)
    {
        case GlobalAddressingMode::Relative:
        case GlobalAddressingMode::ZeroPageRelative:
            return (Word) (line.address + line.bytes.size() + (int8_t) line.bytes.back());

        case GlobalAddressingMode::Immediate:
        case GlobalAddressingMode::SingleByteNoOperand:
        case GlobalAddressingMode::Accumulator:
            return std::nullopt;

        default:
            break;
    }

    return (line.bytes.size() == 3) ? (Word) (line.bytes[1] | (line.bytes[2] << 8)) : (Word) line.bytes[1];
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::FindUndocumented
//
////////////////////////////////////////////////////////////////////////////////

const Disassembler::UndocumentedOpcode * Disassembler::FindUndocumented (Byte opcode)
{
    for (const UndocumentedOpcode & entry : s_kUndocumentedOpcodes)
    {
        if (entry.opcode == opcode)
        {
            return &entry;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::ApplySymbol
//
//  An absolute operand at a known address is written as the address's name,
//  with its index or indirection in place: `STA TXTCLR`, `JMP (SOFTEV)`,
//  `LDA KBD,X`.
//
////////////////////////////////////////////////////////////////////////////////

void Disassembler::ApplySymbol (DisassembledLine & line, GlobalAddressingMode::AddressingMode mode, const std::map<Word, std::string> & symbols)
{
    Word                                         target = 0;
    std::string                                  number;
    size_t                                       at     = 0;
    std::map<Word, std::string>::const_iterator  found;



    switch (mode)
    {
        case GlobalAddressingMode::Absolute:
        case GlobalAddressingMode::JumpAbsolute:
        case GlobalAddressingMode::AbsoluteX:
        case GlobalAddressingMode::AbsoluteY:
        case GlobalAddressingMode::AbsoluteXIndirect:
        case GlobalAddressingMode::JumpIndirect:
        case GlobalAddressingMode::JumpIndirectCmos:
            break;

        default:
            return;
    }

    target = (Word) (line.bytes[1] | (line.bytes[2] << 8));
    found  = symbols.find (target);

    if (found == symbols.end())
    {
        return;
    }

    number = "$" + FormatHexWord (target);
    at     = line.operand.find (number);

    if (at != std::string::npos)
    {
        line.operand.replace (at, number.size(), found->second);
    }
}
