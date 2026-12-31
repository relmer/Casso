#pragma once

struct DisassembledInstruction;
struct Z80Instruction;
struct Z80Registers;
class Disassembler;

class Microcode;





////////////////////////////////////////////////////////////////////////////////
//
//  TraceLookahead
//
//  The instructions a stopped machine will run next, from the PC, as far as
//  the current registers decide them: a branch whose flags are known goes the
//  way it will go, and the walk ends at one whose flags an instruction on the
//  way may have changed, at a return, and at a jump through memory.
//
////////////////////////////////////////////////////////////////////////////////

class TraceLookahead
{
public:
    using PeekFn = std::function<bool (Word address, Byte & value)>;

    static std::vector<DisassembledInstruction>  FindNext (const Microcode * instructionSet,
                                                           Word              pc,
                                                           Byte              p,
                                                           const PeekFn    & peek,
                                                           size_t            count);

    //  The same for the Z80. The walk ends at the first jump, call, or return
    //  whose destination depends on memory or on a register that can change.
    static std::vector<DisassembledInstruction>  FindNextZ80 (const Z80Registers & registers,
                                                              const PeekFn       & peek,
                                                              size_t               count);

private:
    //  Where the walk goes after a Z80 instruction, none at its end. areFlagsKnown
    //  becomes false after an instruction that can change the flags.
    static std::optional<Word>  FindAfterZ80     (const Z80Instruction & instruction, Byte flags, bool & areFlagsKnown);
    static bool                 IsZ80Taken       (Byte opcode, Byte flags);
    static bool                 DoesKeepZ80Flags (const DisassembledInstruction & line);

    //  Whether a flag branch is taken with p; nothing for any other instruction.
    static std::optional<bool>  IsBranchTaken (const std::string & mnemonic, Byte p);

    //  Whether the flags are still known after the instruction, updating p for
    //  one that only sets or clears a flag.
    static bool  DoesKeepFlags (const std::string & mnemonic, Byte & p);

    //  Whether the walk ends after the instruction.
    static bool  IsEnd (const std::string & mnemonic);
};
