#include "Pch.h"

#include "Debugger/TraceLookahead.h"
#include "Disassembler.h"
#include "Z80/Z80Disassembler.h"
#include "Z80/Z80Registers.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceLookahead::FindNext
//
//  A byte that cannot be read ends the walk, as does an opcode the table has
//  no instruction for.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DisassembledInstruction> TraceLookahead::FindNext (
    const Microcode * instructionSet,
    Word              pc,
    Byte              p,
    const PeekFn    & peek,
    size_t            count)
{
    HRESULT                               hr          = S_OK;
    Disassembler                          disassembler (instructionSet);
    std::vector<DisassembledInstruction>  next;
    Word                                  address     = pc;
    bool                                  flagsKnown  = true;



    while (next.size() < count)
    {
        DisassembledInstruction  instruction;
        Byte                     bytes[Disassembler::kMaxInstructionBytes] = {};
        std::optional<bool>      taken;
        bool                     isRead                                    = false;



        isRead = peek (address, bytes[0]);

        if (!isRead)
        {
            break;
        }

        for (size_t i = 1; i < std::size (bytes); i++)
        {
            (void) peek ((Word) (address + i), bytes[i]);
        }

        hr = disassembler.DisassembleOne (address, bytes, instruction);

        if (FAILED (hr) || !instruction.isDefined)
        {
            break;
        }

        next.push_back (instruction);
        taken = IsBranchTaken (instruction.mnemonic, p);

        if (taken.has_value())
        {
            if (!flagsKnown)
            {
                break;
            }

            address = *taken ? instruction.target : (Word) (address + instruction.bytes.size());
            continue;
        }

        if (IsEnd (instruction.mnemonic))
        {
            break;
        }

        if (instruction.mnemonic == "JMP" || instruction.mnemonic == "JSR" || instruction.mnemonic == "BRA")
        {
            if (!instruction.hasTarget && !(instruction.mnemonic == "JSR" && instruction.hasOperandAddress))
            {
                break;
            }

            address = instruction.hasTarget ? instruction.target : instruction.operandAddress;
            continue;
        }

        flagsKnown = flagsKnown && DoesKeepFlags (instruction.mnemonic, p);
        address    = (Word) (address + instruction.bytes.size());
    }

    return next;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceLookahead::IsBranchTaken
//
////////////////////////////////////////////////////////////////////////////////

std::optional<bool> TraceLookahead::IsBranchTaken (const std::string & mnemonic, Byte p)
{
    static constexpr Byte  kCarry    = 0x01;
    static constexpr Byte  kZero     = 0x02;
    static constexpr Byte  kOverflow = 0x40;
    static constexpr Byte  kNegative = 0x80;



    if (mnemonic == "BPL") { return (p & kNegative) == 0; }
    if (mnemonic == "BMI") { return (p & kNegative) != 0; }
    if (mnemonic == "BVC") { return (p & kOverflow) == 0; }
    if (mnemonic == "BVS") { return (p & kOverflow) != 0; }
    if (mnemonic == "BCC") { return (p & kCarry)    == 0; }
    if (mnemonic == "BCS") { return (p & kCarry)    != 0; }
    if (mnemonic == "BNE") { return (p & kZero)     == 0; }
    if (mnemonic == "BEQ") { return (p & kZero)     != 0; }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceLookahead::DoesKeepFlags
//
//  Only instructions that leave the flags alone, or set one to a known value,
//  keep them known; anything else may change them.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceLookahead::DoesKeepFlags (const std::string & mnemonic, Byte & p)
{
    static constexpr Byte  kCarry     = 0x01;
    static constexpr Byte  kInterrupt = 0x04;
    static constexpr Byte  kDecimal   = 0x08;
    static constexpr Byte  kOverflow  = 0x40;
    static constexpr std::string_view  kKeepers[] = { "STA", "STX", "STY", "STZ", "NOP", "PHA", "PHP", "PHX", "PHY", "TXS" };



    if (mnemonic == "CLC") { p &= (Byte) ~kCarry;     return true; }
    if (mnemonic == "SEC") { p |= kCarry;             return true; }
    if (mnemonic == "CLI") { p &= (Byte) ~kInterrupt; return true; }
    if (mnemonic == "SEI") { p |= kInterrupt;         return true; }
    if (mnemonic == "CLD") { p &= (Byte) ~kDecimal;   return true; }
    if (mnemonic == "SED") { p |= kDecimal;           return true; }
    if (mnemonic == "CLV") { p &= (Byte) ~kOverflow;  return true; }

    return std::find (std::begin (kKeepers), std::end (kKeepers), mnemonic) != std::end (kKeepers);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceLookahead::IsEnd
//
//  A return goes where the stack says, a bit branch on a byte of memory, and
//  the rest stop or interrupt the machine.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceLookahead::IsEnd (const std::string & mnemonic)
{
    static constexpr std::string_view  kEnds[] = { "RTS", "RTI", "BRK", "STP", "WAI" };



    if (mnemonic.starts_with ("BBR") || mnemonic.starts_with ("BBS"))
    {
        return true;
    }

    return std::find (std::begin (kEnds), std::end (kEnds), mnemonic) != std::end (kEnds);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceLookahead::FindNextZ80
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DisassembledInstruction> TraceLookahead::FindNextZ80 (const Z80Registers & registers, const PeekFn & peek, size_t count)
{
    std::vector<DisassembledInstruction>  next;
    std::optional<Word>                   address       = registers.pc;
    bool                                  areFlagsKnown = true;



    while (address.has_value() && next.size() < count)
    {
        std::array<Byte, Z80Disassembler::kMaxInstructionBytes>  bytes  = {};
        Z80Instruction                                           instruction;
        bool                                                     isRead = true;



        for (size_t i = 0; i < bytes.size(); i++)
        {
            isRead = peek ((Word) (*address + i), bytes[i]) && isRead;
        }

        if (!isRead || !Z80Disassembler::TryDecode (*address, bytes, instruction))
        {
            break;
        }

        next.push_back (instruction.line);
        address = FindAfterZ80 (instruction, (Byte) registers.af, areFlagsKnown);
    }

    return next;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceLookahead::FindAfterZ80
//
//  A block instruction repeats an unknown number of times, and DJNZ's count can
//  have changed, so the walk ends at both.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> TraceLookahead::FindAfterZ80 (const Z80Instruction & instruction, Byte flags, bool & areFlagsKnown)
{
    static constexpr Byte            kDjnz = 0x10;
    const DisassembledInstruction  & line  = instruction.line;
    Word                             after = (Word) (line.address + line.bytes.size());



    switch (instruction.kind)
    {
    case Z80FlowKind::Plain:
        areFlagsKnown = areFlagsKnown && DoesKeepZ80Flags (line);
        return after;

    case Z80FlowKind::Jump:
    case Z80FlowKind::Call:
    case Z80FlowKind::Restart:
        return line.hasTarget ? std::optional<Word> (line.target) : std::nullopt;

    case Z80FlowKind::ConditionalJump:
    case Z80FlowKind::ConditionalCall:
        if (!areFlagsKnown || !line.hasTarget || line.bytes[0] == kDjnz)
        {
            return std::nullopt;
        }

        return IsZ80Taken (line.bytes[0], flags) ? line.target : after;

    case Z80FlowKind::ConditionalReturn:
        return (areFlagsKnown && !IsZ80Taken (line.bytes[0], flags)) ? std::optional<Word> (after) : std::nullopt;

    default:
        return std::nullopt;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceLookahead::IsZ80Taken
//
//  The condition is in bits 3 to 5 of the opcode: NZ, Z, NC, C, PO, PE, P, and M.
//  A JR has only the first four, with bit 5 set.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceLookahead::IsZ80Taken (Byte opcode, Byte flags)
{
    static constexpr Byte  kFlags[]    = { 0x40, 0x01, 0x04, 0x80 };   // zero, carry, parity, sign
    bool                   isJr        = opcode < 0x40;
    Byte                   condition   = (Byte) ((opcode >> 3) & (isJr ? 3 : 7));
    bool                   isSetWanted = (condition & 1) != 0;



    return ((flags & kFlags[condition >> 1]) != 0) == isSetWanted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceLookahead::DoesKeepZ80Flags
//
//  The instructions that never change the flags. LD does only from I and R.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceLookahead::DoesKeepZ80Flags (const DisassembledInstruction & line)
{
    static constexpr std::string_view  kKeepers[] = { "LD", "PUSH", "NOP", "NOP*", "EXX", "DI", "EI", "IM", "OUT", "SET", "RES" };
    bool                               isFromIr   = line.mnemonic == "LD" && (line.operand == "A,I" || line.operand == "A,R");



    return !isFromIr && std::ranges::contains (kKeepers, line.mnemonic);
}
