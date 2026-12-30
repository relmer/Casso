#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDialectId
//
//  Apple Pascal 1.0 to 1.3 on the Apple II compile the same p-code.
//
////////////////////////////////////////////////////////////////////////////////

enum class PCodeDialectId
{
    Apple2,
};





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeOperand
//
//  What follows an opcode. A Big is one byte below 128, or two bytes, the
//  first with its high bit set and the high seven bits of the value.
//
////////////////////////////////////////////////////////////////////////////////

enum class PCodeOperand : Byte
{
    None, UByte, Big, LexBig, SegBig, Jump, Word, TwoBytes, Chars,
    Constant, Case, Compare, Standard, Undefined,
};





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeOp
//
//  The opcodes by their numbers. Below ABI are the 128 short constants. The
//  sixteen opcodes from SLDL load a local word, the sixteen from SLDO a
//  global one, and the eight from SIND an indirect one.
//
////////////////////////////////////////////////////////////////////////////////

enum class PCodeOp : Byte
{
    Abi  = 128, Abr,  Adi,  Adr,  Land, Dif,  Dvi,  Dvr,
    Chk  = 136, Flo,  Flt,  Inn,  Int,  Lor,  Modi, Mpi,
    Mpr  = 144, Ngi,  Ngr,  Lnot, Srs,  Sbi,  Sbr,  Sgs,
    Sqi  = 152, Sqr,  Sto,  Ixs,  Uni,  Lde,  Csp,  Ldcn,
    Adj  = 160, Fjp,  Inc,  Ind,  Ixa,  Lao,  Lsa,  Lae,
    Mov  = 168, Ldo,  Sas,  Sro,  Xjp,  Rnp,  Cip,  Equ,
    Geq  = 176, Grt,  Lda,  Ldc,  Leq,  Les,  Lod,  Neq,
    Str  = 184, Ujp,  Ldp,  Stp,  Ldm,  Stm,  Ldb,  Stb,
    Ixp  = 192, Rbp,  Cbp,  Equi, Geqi, Grti, Lla,  Ldci,
    Leqi = 200, Lesi, Ldl,  Neqi, Stl,  Cxp,  Clp,  Cgp,
    Lpa  = 208, Ste,
    Efj  = 211, Nfj,  Bpt,  Xit,  Nop,
    Sldl = 216,
    Sldo = 232,
    Sind = 248,
};





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeStandard
//
//  The standard procedures CSP calls by number.
//
////////////////////////////////////////////////////////////////////////////////

enum class PCodeStandard : Byte
{
    Ioc   = 0,  New,   MoveLeft, MoveRight, Exit,  UnitRead, UnitWrite, IdSearch,
    TreeSearch = 8, Time, FillChar, Scan, UnitStatus,
    LoadSegment = 21, ReleaseSegment, Trunc,
    Round = 24, Sin,   Cos,   Log,   Atan,  Ln,   Exp,   Sqrt,
    Mark  = 32, Release, IoResult, UnitBusy, PowerOfTen, UnitWait, UnitClear, Halt,
    MemAvail = 40,
};





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeOpcode
//
////////////////////////////////////////////////////////////////////////////////

struct PCodeOpcode
{
    const char    * mnemonic = nullptr;
    PCodeOperand    operand  = PCodeOperand::Undefined;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDialect
//
//  The p-code one family of compilers writes: the opcodes and their
//  operands, the standard procedures CSP calls by number, and the texts of
//  the execution errors. The tables are from the Apple Pascal Operating
//  System Reference Manual.
//
////////////////////////////////////////////////////////////////////////////////

class PCodeDialect
{
public:
    static constexpr Byte          kFirstOpcode       = 128;
    static constexpr int           kShortLoads        = 16;
    static constexpr int           kShortIndirects    = 8;
    static constexpr const char  * kpszUndefined      = "???";

    static constexpr PCodeDialectId  kDialects[] = { PCodeDialectId::Apple2 };

    static const PCodeDialect & Get (PCodeDialectId id);

    PCodeDialectId  GetId () const { return m_id; }

    //  The opcodes from 128 to 215. The short forms on both sides of them
    //  have no row: their operand is in the opcode. An opcode with no row is
    //  Undefined.
    const PCodeOpcode &  GetOpcode (Byte opcode) const;

    //  The mnemonic of a standard procedure, or nullptr.
    const char *  GetStandardProcedure (Byte number) const;

    //  The text Apple's system prints for an execution error, or nullptr.
    const char *  GetErrorText (int number) const;

private:
    PCodeDialect (PCodeDialectId id, std::span<const PCodeOpcode> opcodes, std::span<const char * const> standard, std::span<const char * const> errors) :
        m_id       (id),
        m_opcodes  (opcodes),
        m_standard (standard),
        m_errors   (errors)
    {
    }

    PCodeDialectId                 m_id;
    std::span<const PCodeOpcode>   m_opcodes;
    std::span<const char * const>  m_standard;
    std::span<const char * const>  m_errors;
};
