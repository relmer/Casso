#pragma once

#include "Ca65Expr.h"
#include "OpcodeTable.h"





struct Ca65Context;
struct Ca65Position;
class  Ca65ExprParser;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Instructions
//
//  Assembles one instruction, choosing between zero page and absolute as ca65
//  does: from what is known where the instruction is written.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65Instructions
{
public:
    Ca65Instructions (Ca65Context & context, Ca65ExprParser & exprs);

    //  Starts at the mnemonic.
    void  Assemble();

private:
    using Mode = GlobalAddressingMode::AddressingMode;

    enum class Form
    {
        None,
        Implied,
        Accumulator,
        Immediate,
        Direct,             // addr
        IndexedX,           // addr,x
        IndexedY,           // addr,y
        Indirect,           // (addr)
        IndirectX,          // (addr,x)
        IndirectY,          // (addr),y
    };

    struct Operand
    {
        Form             form     = Form::None;
        Ca65Expr::Ptr    expr;
        Ca65AddressSize  override = Ca65AddressSize::Unknown;   // from z:, a:, or f:
    };

    Operand  ParseOperand  ();
    void     ParseIndirect (Operand & operand);

    void     AssembleBranch    (Byte opcode);
    void     AssembleBitBranch (Byte opcode);
    void     AssembleBreak     (const Operand & operand);
    void     AssembleOperand   (const std::string & mnemonic, const Operand & operand);
    void     AssembleImplied   (const std::string & mnemonic, Form form);

    bool           TryChooseMode     (const std::string & mnemonic, const Operand & operand, Mode & mode);
    bool           HasMode           (const std::string & mnemonic, Mode mode) const;
    void           RecordGuess       (const Ca65Expr & expr, const Ca65Position & position);
    void           CheckLowByte      (const std::string & mnemonic, const Operand & operand);
    void           CheckIndirectJump (const Ca65Expr::Ptr & target);
    void           EmitOpcode        (const std::string & mnemonic, Mode mode);
    Ca65Expr::Ptr  MakeDistance      (const Ca65Expr::Ptr & target, int32_t offset) const;

    static Mode  GetZeroPageMode (Form form);
    static Mode  GetAbsoluteMode (Form form);

    //  The mode for a form that has no zero page or no absolute version.
    static constexpr Mode  kNoMode = Mode::__Count;

    Ca65Context     & m_context;
    Ca65ExprParser  & m_exprs;
};
