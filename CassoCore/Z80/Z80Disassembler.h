#pragma once

#include "Pch.h"

#include "Disassembler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80FlowKind
//
//  What an instruction does to the program counter.
//
////////////////////////////////////////////////////////////////////////////////

enum class Z80FlowKind
{
    Plain,
    Jump,
    ConditionalJump,
    Call,
    ConditionalCall,
    Return,
    ConditionalReturn,
    Restart,
    RepeatingBlock,
    Halt,
};





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Instruction
//
//  The line is the struct the 6502's disassembler fills in, so a listing
//  formats either one.
//
////////////////////////////////////////////////////////////////////////////////

struct Z80Instruction
{
    DisassembledInstruction  line;
    Z80FlowKind              kind = Z80FlowKind::Plain;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler
//
//  Decodes one Z80 instruction by the bit fields CpuZ80 uses, in Zilog's
//  mnemonics and with $ for hex. The undocumented instructions are included,
//  with `documented` false: SLL, the halves of IX and IY, the DDCB and FDCB
//  forms that copy their result to a register, and the duplicates in the ED
//  group.
//
//  An opcode that does nothing is NOP*, so it can't be mistaken for opcode 00.
//  A DD or FD before another DD, FD, or ED is one of those, one byte long. A
//  DD or FD before any other opcode is part of that instruction, even where
//  the instruction doesn't use the index register.
//
////////////////////////////////////////////////////////////////////////////////

class Z80Disassembler
{
public:
    static constexpr size_t        kMaxInstructionBytes = 4;
    static constexpr const char  * kUndefinedMnemonic   = Disassembler::kUndefinedMnemonic;
    static constexpr const char  * kNoOperationMnemonic = "NOP*";

    //  False when the bytes end inside the instruction. The line is then the
    //  bytes there are, with kUndefinedMnemonic.
    static bool         TryDecode (Word address, std::span<const Byte> bytes, Z80Instruction & outInstruction);

    //  The length and the kind with no text, for a caller that needs them at
    //  every instruction. The length is 0 when the bytes end inside it.
    static size_t       GetLength (std::span<const Byte> bytes);
    static Z80FlowKind  GetKind   (std::span<const Byte> bytes);

private:
    enum class Index
    {
        kHL,
        kIX,
        kIY,
    };

    enum class Group
    {
        kMain,
        kCb,
        kEd,
        kPrefixAlone,
    };

    //  Where the parts of an instruction are in its bytes.
    struct Layout
    {
        std::array<Byte, kMaxInstructionBytes>  bytes          = {};
        Index                                   index          = Index::kHL;
        Group                                   group          = Group::kMain;
        Byte                                    opcode         = 0;
        size_t                                  displacementAt = 0;
        size_t                                  operandAt      = 0;
        size_t                                  length         = 0;

        int   GetX    () const { return opcode >> 6; }
        int   GetY    () const { return (opcode >> 3) & 7; }
        int   GetZ    () const { return opcode & 7; }
        Byte  GetByte () const { return bytes[operandAt]; }
        Word  GetWord () const { return (Word) (bytes[operandAt] | (bytes[operandAt + 1] << 8)); }
    };

    static bool         TryReadLayout       (std::span<const Byte> bytes, Layout & outLayout);
    static size_t       GetOperandSize      (Byte opcode);
    static bool         IsMemoryForm        (Byte opcode);
    static bool         IsIndexPairForm     (Byte opcode);
    static bool         IsDocumented        (const Layout & layout);
    static bool         IsEdDocumented      (const Layout & layout);
    static Z80FlowKind  GetLayoutKind       (const Layout & layout);
    static Z80FlowKind  GetMainKind         (const Layout & layout);

    static void         FormatMain          (const Layout & layout, DisassembledInstruction & line);
    static void         FormatBlock0        (const Layout & layout, DisassembledInstruction & line);
    static void         FormatRelativeGroup (const Layout & layout, DisassembledInstruction & line);
    static void         FormatIndirectLoad  (const Layout & layout, DisassembledInstruction & line);
    static void         FormatBlock3        (const Layout & layout, DisassembledInstruction & line);
    static void         FormatPopGroup      (const Layout & layout, DisassembledInstruction & line);
    static void         FormatJumpGroup     (const Layout & layout, DisassembledInstruction & line);
    static void         FormatPushGroup     (const Layout & layout, DisassembledInstruction & line);
    static void         FormatAlu           (int operation, const std::string & value, DisassembledInstruction & line);
    static void         FormatCb            (const Layout & layout, DisassembledInstruction & line);
    static void         FormatEd            (const Layout & layout, DisassembledInstruction & line);
    static void         FormatEdBlock1      (const Layout & layout, DisassembledInstruction & line);

    static void         SetText             (DisassembledInstruction & line, const std::string & mnemonic, const std::string & operand = {});
    static void         SetTarget           (DisassembledInstruction & line, Word target);
    static void         SetAddress          (DisassembledInstruction & line, Word address);
    static std::string  GetRegisterText     (const Layout & layout, int code);
    static std::string  GetMemoryText       (const Layout & layout);
    static std::string  GetIndexText        (const Layout & layout);
    static std::string  GetPairText         (const Layout & layout, int code);
    static std::string  FormatByte          (Byte value);
    static std::string  FormatWord          (Word value);
};
