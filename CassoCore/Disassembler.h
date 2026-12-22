#pragma once

#include "Pch.h"

#include "GlobalAddressingModes.h"


class Microcode;





////////////////////////////////////////////////////////////////////////////////
//
//  DisassembledLine
//
//  One instruction as a hex view shows it: where it sits, the bytes it
//  occupies, and the text an assembler would accept for it.
//
//  `isDefined` is false for an opcode the table has no instruction for and for
//  an instruction the buffer ends inside. Both render as `???` over the bytes
//  they cover, so the view never invents an operand the file does not hold.
//
////////////////////////////////////////////////////////////////////////////////

struct DisassembledLine
{
    Word               address   = 0;
    std::vector<Byte>  bytes;
    std::string        mnemonic;
    std::string        operand;
    std::string        comment;
    bool               isDefined = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyOptions
//
//  Context for a disassembly beyond the bytes: names for known addresses, the
//  NMOS opcodes undefined in an instruction table, and the ProDOS MLI's
//  calling convention, whose JSR is followed by a call number and the address
//  of a parameter list rather than by the next instruction.
//
////////////////////////////////////////////////////////////////////////////////

struct DisassemblyOptions
{
    //  An absolute operand at one of these addresses is written as its name.
    //  Zero page is left as numbers, since programs reuse it for their
    //  variables.
    const std::map<Word, std::string>  * symbols = nullptr;

    //  The names for a store, used in place of `symbols` where the switch a
    //  write selects differs from what a read returns: a read of $C000 is the
    //  keyboard, and a write turns 80STORE off.
    const std::map<Word, std::string>  * writeSymbols = nullptr;

    //  The names for $C080-$C08F indexed by X or Y. Code accesses a slot
    //  card's I/O that way, with the slot times 16 in the index, so these
    //  addresses get a slot card's names and never the language card's.
    const std::map<Word, std::string>  * slotSymbols = nullptr;

    //  The names for a 65816 long operand, by its 24-bit address.
    const std::map<uint32_t, std::string>  * longSymbols = nullptr;

    //  Opcodes the table has no instruction for are decoded as the NMOS
    //  6502 decodes them. JAM is the only one with no NMOS table entry.
    bool                                 nmosUndocumented = false;

    //  A JSR to `mliEntry` is followed by a call number, which is written
    //  as a DFB with the call's name from `mliCalls`, and by a DW of the
    //  parameter list's address.
    std::optional<Word>                  mliEntry;
    const std::map<Byte, std::string>  * mliCalls = nullptr;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler
//
//  A linear walk over one instruction table. It has no opinion about which
//  core the bytes are for: the caller hands over the NMOS table from a Cpu or
//  the CMOS table the emulator library builds, and the same loop reads either,
//  because the table itself holds each opcode's mnemonic, addressing mode
//  and legality.
//
//  Disassemble is a straight walk from the first byte to the last.
//  Listing6502 follows the code instead, with TryDecodeOne and
//  GetOperandAddress.
//
////////////////////////////////////////////////////////////////////////////////

class Disassembler
{
public:
    static void  Disassemble (std::span<const Byte>           bytes,
                              Word                            origin,
                              const Microcode               * instructionSet,
                              std::vector<DisassembledLine> & outLines,
                              const DisassemblyOptions      & options = {});

    //  One instruction at `at`, for a caller that follows code itself. False
    //  for an opcode the table has no instruction for, or one the bytes end
    //  inside; `outLine` is then the undefined bytes.
    static bool  TryDecodeOne (std::span<const Byte>        bytes,
                               size_t                       at,
                               Word                         origin,
                               const Microcode            * instructionSet,
                               const DisassemblyOptions   & options,
                               DisassembledLine           & outLine);

    //  A branch's destination, or the location, pointer or jump target an
    //  absolute or zero page operand refers to.
    static std::optional<Word>  GetOperandAddress (const Microcode * instructionSet, const DisassembledLine & line);

    //  An NMOS opcode that real code rarely has: JAM, an unstable opcode, or
    //  one of the immediate combined operations and LAS.
    static bool  IsUndocumented (const Microcode * instructionSet, Byte opcode);

    //  The operand text for one addressing mode, given the operand bytes and
    //  the address of the instruction they follow.
    static std::string  FormatOperand (GlobalAddressingMode::AddressingMode  mode,
                                       std::span<const Byte>                 operand,
                                       Word                                  instructionAddress);

    //  `2000  A9 00     LDA #$00`, one line per instruction.
    static std::string  FormatLine (const DisassembledLine & line, size_t bytesWidth = kShortBytesWidth);

    static constexpr size_t        kShortBytesWidth   = 9;    // "AA BB CC "
    static constexpr size_t        kLongBytesWidth    = 12;   // "AA BB CC DD "

    static constexpr const char *  kUndefinedMnemonic = "???";
    static constexpr const char *  kByteDirective     = "DFB";
    static constexpr const char *  kWordDirective     = "DW";

    static std::string  FormatHexByte (Byte value);
    static std::string  FormatHexWord (Word value);

    //  The name for an absolute operand at `address`, or nullptr.
    static const std::string *  FindSymbol     (const DisassemblyOptions & options, Word address, bool isStore, bool isIndexed);
    static const std::string *  FindLongSymbol (const DisassemblyOptions & options, uint32_t address, bool isStore, bool isIndexed);

    //  STA, STX, STY and STZ.
    static bool  IsStore (const std::string & mnemonic);

private:
    //  An NMOS undocumented opcode that real code rarely has.
    struct UndocumentedOpcode
    {
        Byte                                  opcode;
        const char                          * mnemonic;
        GlobalAddressingMode::AddressingMode  mode;
    };

    //  The unstable operations, the immediate combined operations and LAS,
    //  and the opcodes that halt the CPU. Source: groepaz,
    //  "No More Secrets: NMOS 6510 Unintended Opcodes", whose opcodes the
    //  6502 shares.
    static constexpr UndocumentedOpcode  s_kUndocumentedOpcodes[] =
    {
        { 0x0B, "ANC", GlobalAddressingMode::Immediate },
        { 0x2B, "ANC", GlobalAddressingMode::Immediate },
        { 0x4B, "ALR", GlobalAddressingMode::Immediate },
        { 0x6B, "ARR", GlobalAddressingMode::Immediate },
        { 0x8B, "ANE", GlobalAddressingMode::Immediate },
        { 0xAB, "LXA", GlobalAddressingMode::Immediate },
        { 0xCB, "SBX", GlobalAddressingMode::Immediate },
        { 0xEB, "SBC", GlobalAddressingMode::Immediate },
        { 0x93, "SHA", GlobalAddressingMode::ZeroPageIndirectY },
        { 0x9F, "SHA", GlobalAddressingMode::AbsoluteY },
        { 0x9E, "SHX", GlobalAddressingMode::AbsoluteY },
        { 0x9C, "SHY", GlobalAddressingMode::AbsoluteX },
        { 0x9B, "TAS", GlobalAddressingMode::AbsoluteY },
        { 0xBB, "LAS", GlobalAddressingMode::AbsoluteY },
        { 0x02, "JAM", GlobalAddressingMode::SingleByteNoOperand },
        { 0x12, "JAM", GlobalAddressingMode::SingleByteNoOperand },
        { 0x22, "JAM", GlobalAddressingMode::SingleByteNoOperand },
        { 0x32, "JAM", GlobalAddressingMode::SingleByteNoOperand },
        { 0x42, "JAM", GlobalAddressingMode::SingleByteNoOperand },
        { 0x52, "JAM", GlobalAddressingMode::SingleByteNoOperand },
        { 0x62, "JAM", GlobalAddressingMode::SingleByteNoOperand },
        { 0x72, "JAM", GlobalAddressingMode::SingleByteNoOperand },
        { 0x92, "JAM", GlobalAddressingMode::SingleByteNoOperand },
        { 0xB2, "JAM", GlobalAddressingMode::SingleByteNoOperand },
        { 0xD2, "JAM", GlobalAddressingMode::SingleByteNoOperand },
        { 0xF2, "JAM", GlobalAddressingMode::SingleByteNoOperand },
    };

    static constexpr Byte      s_kJsrOpcode   = 0x20;
    static constexpr Word      kSlotIoFirst   = 0xC080;
    static constexpr Word      kSlotIoLast    = 0xC08F;
    static constexpr Word      kIoFirst       = 0xC000;
    static constexpr Word      kIoLast        = 0xC0FF;
    static constexpr uint32_t  kBankMask      = 0xFF0000;
    static constexpr uint32_t  kOffsetMask    = 0x00FFFF;
    static constexpr uint32_t  kBank0         = 0x000000;
    static constexpr uint32_t  kBankE0        = 0xE00000;
    static constexpr uint32_t  kBankE1        = 0xE10000;

    static const UndocumentedOpcode  * FindUndocumented (Byte opcode);
    static void                        ApplySymbol      (DisassembledLine & line, GlobalAddressingMode::AddressingMode mode, const DisassemblyOptions & options);
};
