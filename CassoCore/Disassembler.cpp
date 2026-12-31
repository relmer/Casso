#include "Pch.h"

#include "Disassembler.h"
#include "Microcode.h"
#include "OpcodeTable.h"





static constexpr char  s_kHexDigits[] = "0123456789ABCDEF";





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::FormatHexByte
//
//  Called for each byte of a listing, so it doesn't use std::format.
//
////////////////////////////////////////////////////////////////////////////////

std::string Disassembler::FormatHexByte (Byte value)
{
    return { s_kHexDigits[value >> 4], s_kHexDigits[value & 0x0F] };
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::FormatHexWord
//
////////////////////////////////////////////////////////////////////////////////

std::string Disassembler::FormatHexWord (Word value)
{
    return { s_kHexDigits[value >> 12], s_kHexDigits[(value >> 8) & 0x0F], s_kHexDigits[(value >> 4) & 0x0F], s_kHexDigits[value & 0x0F] };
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

    ApplySymbol (outLine, mode, options);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::IsUndocumented
//
//  One of the opcodes in s_kUndocumentedOpcodes, on an NMOS table. The 65C02
//  has instructions or NOPs in those slots.
//
////////////////////////////////////////////////////////////////////////////////

bool Disassembler::IsUndocumented (const Microcode * instructionSet, Byte opcode)
{
    const Microcode  * entry      = nullptr;
    bool               isExecuted = false;



    if (instructionSet == nullptr || FindUndocumented (opcode) == nullptr)
    {
        return false;
    }

    entry      = &instructionSet[opcode];
    isExecuted = entry->isLegal && entry->assemblerHidden && entry->operation != Microcode::NoOperation;

    return !entry->isLegal || isExecuted;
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

void Disassembler::ApplySymbol (DisassembledLine & line, GlobalAddressingMode::AddressingMode mode, const DisassemblyOptions & options)
{
    Word                  target    = 0;
    std::string           number;
    size_t                at        = 0;
    bool                  isIndexed = false;
    const std::string   * name      = nullptr;



    switch (mode)
    {
        case GlobalAddressingMode::AbsoluteX:
        case GlobalAddressingMode::AbsoluteY:
            isIndexed = true;
            break;

        case GlobalAddressingMode::Absolute:
        case GlobalAddressingMode::JumpAbsolute:
        case GlobalAddressingMode::AbsoluteXIndirect:
        case GlobalAddressingMode::JumpIndirect:
        case GlobalAddressingMode::JumpIndirectCmos:
            break;

        default:
            return;
    }

    target = (Word) (line.bytes[1] | (line.bytes[2] << 8));
    name   = FindSymbol (options, target, IsStore (line.mnemonic), isIndexed);

    if (name == nullptr)
    {
        return;
    }

    number = "$" + FormatHexWord (target);
    at     = line.operand.find (number);

    if (at != std::string::npos)
    {
        line.operand.replace (at, number.size(), *name);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::FindSymbol
//
//  $C080-$C08F indexed is a slot card's I/O, so only `slotSymbols` has a
//  name for it.
//  A store takes its name from `writeSymbols` when that has one.
//
////////////////////////////////////////////////////////////////////////////////

const std::string * Disassembler::FindSymbol (const DisassemblyOptions & options, Word address, bool isStore, bool isIndexed)
{
    const std::map<Word, std::string>            * table    = options.symbols;
    bool                                           isSlotIo = isIndexed && address >= kSlotIoFirst && address <= kSlotIoLast;
    bool                                           isWrite  = isStore && options.writeSymbols != nullptr && options.writeSymbols->contains (address);
    std::map<Word, std::string>::const_iterator    found;



    if (isSlotIo)
    {
        table = options.slotSymbols;
    }
    else if (isWrite)
    {
        table = options.writeSymbols;
    }

    if (table == nullptr)
    {
        return nullptr;
    }

    found = table->find (address);

    return (found == table->end()) ? nullptr : &found->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::FindLongSymbol
//
//  A 24-bit address in `longSymbols` gets that name. Otherwise, in bank $00,
//  $E0 or $E1, an I/O address gets its 16-bit address's name: all three
//  banks map the I/O space at $C000-$C0FF.
//
////////////////////////////////////////////////////////////////////////////////

const std::string * Disassembler::FindLongSymbol (const DisassemblyOptions & options, uint32_t address, bool isStore, bool isIndexed)
{
    uint32_t                                         bank   = address & kBankMask;
    Word                                             offset = (Word) (address & kOffsetMask);
    bool                                             isIo   = (bank == kBank0 || bank == kBankE0 || bank == kBankE1) && offset >= kIoFirst && offset <= kIoLast;
    std::map<uint32_t, std::string>::const_iterator  found;



    if (options.longSymbols != nullptr)
    {
        found = options.longSymbols->find (address);

        if (found != options.longSymbols->end())
        {
            return &found->second;
        }
    }

    return isIo ? FindSymbol (options, offset, isStore, isIndexed) : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::IsStore
//
////////////////////////////////////////////////////////////////////////////////

bool Disassembler::IsStore (const std::string & mnemonic)
{
    return mnemonic == "STA" || mnemonic == "STX" || mnemonic == "STY" || mnemonic == "STZ";
}
