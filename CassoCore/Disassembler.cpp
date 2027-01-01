#include "Pch.h"

#include "Disassembler.h"
#include "IDisassemblyMachine.h"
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
//  Disassembler::FormatLine
//
//  Address, the bytes padded to `bytesWidth` characters, mnemonic,
//  operand: three bytes for the 6502, four for the 65816.
//
////////////////////////////////////////////////////////////////////////////////

std::string Disassembler::FormatLine (const DisassembledInstruction & line, size_t bytesWidth)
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
    std::span<const Byte>                   bytes,
    Word                                    origin,
    const Microcode                       * instructionSet,
    std::vector<DisassembledInstruction>  & outLines,
    const DisassemblyContext              & options)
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
        DisassembledInstruction  line;
        Byte                     opcode = bytes[at];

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
            DisassembledInstruction  call;
            DisassembledInstruction  parameters;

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
    const DisassemblyContext    & options,
    DisassembledInstruction     & outLine)
{
    Byte                                  opcode       = 0;
    const UndocumentedOpcode            * undocumented = nullptr;
    GlobalAddressingMode::AddressingMode  mode         = GlobalAddressingMode::SingleByteNoOperand;
    size_t                                length       = 0;



    outLine = DisassembledInstruction();

    if (instructionSet == nullptr || at >= bytes.size())
    {
        return false;
    }

    opcode          = bytes[at];
    undocumented    = (!instructionSet[opcode].isLegal && options.nmosUndocumented) ? FindUndocumented (opcode) : nullptr;
    mode            = (undocumented != nullptr) ? undocumented->mode : instructionSet[opcode].globalAddressingMode;
    length          = 1 + OpcodeTable::GetOperandSize (mode);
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
    outLine.mnemonic   = (undocumented != nullptr) ? undocumented->mnemonic : instructionSet[opcode].instructionName;
    outLine.isDefined  = true;
    outLine.documented = undocumented == nullptr && !instructionSet[opcode].assemblerHidden;

    FormatOperand (mode, outLine.address, bytes.subspan (at, length), outLine);

    ApplySymbol (outLine, mode, options);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::IsCmos
//
//  BRA is a documented instruction only on a 65C02.
//
////////////////////////////////////////////////////////////////////////////////

bool Disassembler::IsCmos (const Microcode * instructionSet)
{
    static constexpr Byte  kBra = 0x80;



    return instructionSet != nullptr && instructionSet[kBra].isLegal && !instructionSet[kBra].assemblerHidden;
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

std::optional<Word> Disassembler::GetOperandAddress (const Microcode * instructionSet, const DisassembledInstruction & line)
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

void Disassembler::ApplySymbol (DisassembledInstruction & line, GlobalAddressingMode::AddressingMode mode, const DisassemblyContext & options)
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
//  Disassembler::Disassembler
//
//  The table is borrowed, not copied: it belongs to the CPU whose memory is
//  being disassembled, so a 6502 and a 65C02 each decode with their own.
//
////////////////////////////////////////////////////////////////////////////////

Disassembler::Disassembler (const Microcode * instructionSet) :
    m_instructionSet (instructionSet)
{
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

const std::string * Disassembler::FindSymbol (const DisassemblyContext & options, Word address, bool isStore, bool isIndexed)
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
//  Disassembler::GetLength
//
//  An opcode the table does not define is one byte long, which is how the
//  Monitor steps over it.
//
////////////////////////////////////////////////////////////////////////////////

size_t Disassembler::GetLength (Byte opcode) const
{
    const Microcode & microcode = m_instructionSet[opcode];
    size_t            length    = 1;



    if (microcode.isLegal)
    {
        length += OpcodeTable::GetOperandSize (microcode.globalAddressingMode);
    }

    return length;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::DisassembleOne
//
//  Decodes the instruction at the front of bytes, which must hold at least as
//  many bytes as the instruction is long. Undocumented opcodes are the ones
//  the table hides from the assembler; an undefined opcode decodes as ???.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Disassembler::DisassembleOne (
    Word                      address,
    std::span<const Byte>     bytes,
    DisassembledInstruction & instruction) const
{
    HRESULT   hr        = S_OK;
    size_t    available = bytes.size();
    size_t    length    = 0;
    bool      hasOpcode = available > 0;



    instruction = DisassembledInstruction();

    CBRAEx (m_instructionSet, E_UNEXPECTED);
    CBREx  (hasOpcode,        HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    length = GetLength (bytes[0]);
    CBREx (available >= length, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    Decode (address, bytes.first (length), instruction);

    if (m_machine != nullptr)
    {
        ApplyMachine (address, bytes, instruction);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::ApplyMachine
//
//  An inline call becomes one line over its opcode, call number and parameter
//  list address, `SOS OPEN, $3140`, so the next line starts after them. A
//  call number with no name is written as a number. Any other instruction
//  gets the address its access resolved to, where the machine reports it, as a
//  comment: `-> BANK3:4A10`.
//
////////////////////////////////////////////////////////////////////////////////

void Disassembler::ApplyMachine (
    Word                      address,
    std::span<const Byte>     bytes,
    DisassembledInstruction & instruction) const
{
    std::string  mnemonic;
    std::string  name;
    std::string  access;
    Word         parameters = 0;
    bool         isCall     = bytes.size() >= kInlineCallBytes && m_machine->TryGetInlineCall (bytes[0], bytes[1], mnemonic, name);



    if (isCall)
    {
        parameters = (Word) (bytes[2] | (bytes[3] << 8));

        instruction.bytes.assign (bytes.begin(), bytes.begin() + kInlineCallBytes);
        instruction.mnemonic          = mnemonic;
        instruction.operand           = (name.empty() ? "$" + FormatHexByte (bytes[1]) : name) + ", $" + FormatHexWord (parameters);
        instruction.hasOperandAddress = true;
        instruction.operandAddress    = parameters;
        instruction.isDefined         = true;
        return;
    }

    if (!m_machine->TryGetResolvedAccess (address, access))
    {
        return;
    }

    if (!instruction.comment.empty())
    {
        instruction.comment += "  ";
    }

    instruction.comment += "-> " + access;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::Decode
//
//  The decode itself, once the caller has established that bytes holds the
//  whole instruction. It cannot fail, which is what lets the buffer walk use
//  it without an error path for a case it has already ruled out.
//
////////////////////////////////////////////////////////////////////////////////

void Disassembler::Decode (
    Word                      address,
    std::span<const Byte>     bytes,
    DisassembledInstruction & instruction) const
{
    const Microcode & microcode = m_instructionSet[bytes[0]];



    instruction            = DisassembledInstruction();
    instruction.address    = address;
    instruction.bytes.assign (bytes.begin(), bytes.end());
    instruction.isDefined  = microcode.isLegal;
    instruction.documented = microcode.isLegal && !microcode.assemblerHidden;
    instruction.mnemonic   = microcode.isLegal ? microcode.instructionName : kUndefinedMnemonic;

    if (microcode.isLegal)
    {
        FormatOperand (microcode.globalAddressingMode, address, bytes, instruction);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::FormatOperand
//
//  Zero-page operands print two digits and everything else four, as the
//  Monitor's own listing does. Branches print their destination, not the
//  displacement, because the displacement is the one number nobody reading a
//  listing wants to add up by hand.
//
////////////////////////////////////////////////////////////////////////////////

void Disassembler::FormatOperand (
    GlobalAddressingMode::AddressingMode   mode,
    Word                                   address,
    std::span<const Byte>                  bytes,
    DisassembledInstruction              & instruction)
{
    static constexpr Word  kBranchLength    = 2;
    static constexpr Word  kBitBranchLength = 3;
    Byte                   zp               = 0;
    Word                   absolute         = 0;
    Word                   target           = 0;



    if (bytes.size() > 1)
    {
        zp = bytes[1];
    }

    if (bytes.size() > 2)
    {
        absolute = (Word) (bytes[1] | (bytes[2] << 8));
    }

    switch (mode)
    {
    case GlobalAddressingMode::Immediate:         instruction.operand = std::format ("#${:02X}",     zp);       break;
    case GlobalAddressingMode::ZeroPage:          instruction.operand = std::format ("${:02X}",      zp);       break;
    case GlobalAddressingMode::ZeroPageX:         instruction.operand = std::format ("${:02X},X",    zp);       break;
    case GlobalAddressingMode::ZeroPageY:         instruction.operand = std::format ("${:02X},Y",    zp);       break;
    case GlobalAddressingMode::ZeroPageXIndirect: instruction.operand = std::format ("(${:02X},X)",  zp);       break;
    case GlobalAddressingMode::ZeroPageIndirectY: instruction.operand = std::format ("(${:02X}),Y",  zp);       break;
    case GlobalAddressingMode::ZeroPageIndirect:  instruction.operand = std::format ("(${:02X})",    zp);       break;
    case GlobalAddressingMode::Absolute:          instruction.operand = std::format ("${:04X}",      absolute); break;
    case GlobalAddressingMode::AbsoluteX:         instruction.operand = std::format ("${:04X},X",    absolute); break;
    case GlobalAddressingMode::AbsoluteY:         instruction.operand = std::format ("${:04X},Y",    absolute); break;
    case GlobalAddressingMode::JumpIndirect:
    case GlobalAddressingMode::JumpIndirectCmos:  instruction.operand = std::format ("(${:04X})",    absolute); break;
    case GlobalAddressingMode::AbsoluteXIndirect: instruction.operand = std::format ("(${:04X},X)",  absolute); break;

    case GlobalAddressingMode::JumpAbsolute:
        instruction.hasTarget = true;
        instruction.target    = absolute;
        instruction.operand   = std::format ("${:04X}", absolute);
        break;

    case GlobalAddressingMode::Relative:
        target                = (Word) (address + kBranchLength + (SByte) zp);
        instruction.hasTarget = true;
        instruction.target    = target;
        instruction.operand   = std::format ("${:04X}", target);
        break;

    case GlobalAddressingMode::ZeroPageRelative:
        target                = (Word) (address + kBitBranchLength + (SByte) bytes[2]);
        instruction.hasTarget = true;
        instruction.target    = target;
        instruction.operand   = std::format ("${:02X},${:04X}", zp, target);
        break;

    case GlobalAddressingMode::Accumulator:
        instruction.operand = "A";
        break;

    case GlobalAddressingMode::SingleByteNoOperand:
    default:
        break;
    }

    SetOperandAddress (mode, zp, absolute, instruction);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::SetOperandAddress
//
//  A branch or jump names its destination, which FormatOperand has already
//  worked out as the target; every other mode that reaches memory names the
//  address in its operand bytes. Immediate, accumulator and implied modes
//  name none.
//
////////////////////////////////////////////////////////////////////////////////

void Disassembler::SetOperandAddress (
    GlobalAddressingMode::AddressingMode   mode,
    Byte                                   zp,
    Word                                   absolute,
    DisassembledInstruction              & instruction)
{
    switch (mode)
    {
    case GlobalAddressingMode::ZeroPage:
    case GlobalAddressingMode::ZeroPageX:
    case GlobalAddressingMode::ZeroPageY:
    case GlobalAddressingMode::ZeroPageXIndirect:
    case GlobalAddressingMode::ZeroPageIndirectY:
    case GlobalAddressingMode::ZeroPageIndirect:
        instruction.hasOperandAddress = true;
        instruction.operandAddress    = zp;
        break;

    case GlobalAddressingMode::Absolute:
    case GlobalAddressingMode::AbsoluteX:
    case GlobalAddressingMode::AbsoluteY:
    case GlobalAddressingMode::JumpIndirect:
    case GlobalAddressingMode::JumpIndirectCmos:
    case GlobalAddressingMode::AbsoluteXIndirect:
        instruction.hasOperandAddress = true;
        instruction.operandAddress    = absolute;
        break;

    default:
        instruction.hasOperandAddress = instruction.hasTarget;
        instruction.operandAddress    = instruction.target;
        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler::SubstituteSymbol
//
//  The four-digit form is tried before the two-digit one, and the LAST match
//  is the one replaced: a bit branch prints its zero-page byte first and its
//  destination last, and the destination is the address it names.
//
////////////////////////////////////////////////////////////////////////////////

std::string Disassembler::SubstituteSymbol (const std::string & operand, Word address, const std::string & name)
{
    static constexpr Word  kLastZeroPage = 0x00FF;
    std::string            forms[2]      = { std::format ("${:04X}", address), std::string() };
    std::string            result        = operand;
    size_t                 at            = std::string::npos;



    if (name.empty())
    {
        return result;
    }

    if (address <= kLastZeroPage)
    {
        forms[1] = std::format ("${:02X}", address);
    }

    for (const std::string & form : forms)
    {
        at = form.empty() ? std::string::npos : result.rfind (form);

        while (at != std::string::npos && !IsAddressAt (result, at, form.size()))
        {
            at = (at == 0) ? std::string::npos : result.rfind (form, at - 1);
        }

        if (at != std::string::npos)
        {
            return result.replace (at, form.size(), name);
        }
    }

    return result;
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

const std::string * Disassembler::FindLongSymbol (const DisassemblyContext & options, uint32_t address, bool isStore, bool isIndexed)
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
//  Disassembler::IsAddressAt
//
//  Whether the dollar form at `at` is a whole address: not an immediate
//  value (which is a number, not a location) and not the front of a longer
//  hex number.
//
////////////////////////////////////////////////////////////////////////////////

bool Disassembler::IsAddressAt (const std::string & operand, size_t at, size_t length)
{
    bool  isImmediate = at > 0 && operand[at - 1] == '#';
    bool  runsOn      = at + length < operand.size() && std::isxdigit ((unsigned char) operand[at + length]);



    return !isImmediate && !runsOn;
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
