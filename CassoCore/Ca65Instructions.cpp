#include "Pch.h"

#include "Ca65Instructions.h"
#include "Ca65Context.h"
#include "Ca65ExprParser.h"
#include "Utils.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Instructions::Ca65Instructions
//
////////////////////////////////////////////////////////////////////////////////

Ca65Instructions::Ca65Instructions (Ca65Context & context, Ca65ExprParser & exprs) :
    m_context (context),
    m_exprs   (exprs)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Instructions::Assemble
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Instructions::Assemble()
{
    const OpcodeTable  & opcodes  = m_context.processor.GetOpcodes();
    std::string          mnemonic = Utils::ToUpperCase (m_context.tokens.Current().text);
    OpcodeEntry          entry    = {};
    Operand              operand;



    m_context.tokens.Advance();

    if (opcodes.TryLookup (mnemonic, Mode::Relative, entry))
    {
        AssembleBranch (entry.opcode);
        return;
    }

    if (opcodes.TryLookup (mnemonic, Mode::ZeroPageRelative, entry))
    {
        AssembleBitBranch (entry.opcode);
        return;
    }

    operand = ParseOperand();

    if (mnemonic == "BRK")
    {
        AssembleBreak (operand);
    }
    else if (operand.form == Form::Implied || operand.form == Form::Accumulator)
    {
        AssembleImplied (mnemonic, operand.form);
    }
    else if (operand.form != Form::None)
    {
        AssembleOperand (mnemonic, operand);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Instructions::ParseOperand
//
////////////////////////////////////////////////////////////////////////////////

Ca65Instructions::Operand Ca65Instructions::ParseOperand()
{
    Ca65TokenStream  & tokens  = m_context.tokens;
    Ca65TokenKind      bracket = m_context.features.bracketAsIndirect ? Ca65TokenKind::LeftBracket : Ca65TokenKind::LeftParen;
    Operand            operand;



    if (tokens.TryAccept (Ca65TokenKind::OverrideZeroPage))
    {
        operand.override = Ca65AddressSize::ZeroPage;
    }
    else if (tokens.TryAccept (Ca65TokenKind::OverrideAbsolute))
    {
        operand.override = Ca65AddressSize::Absolute;
    }
    else if (tokens.TryAccept (Ca65TokenKind::OverrideFar))
    {
        operand.override = Ca65AddressSize::Far;
    }

    if (tokens.IsEndOfLine())
    {
        operand.form = Form::Implied;
    }
    else if (tokens.TryAccept (Ca65TokenKind::RegisterA))
    {
        operand.form = Form::Accumulator;
    }
    else if (tokens.TryAccept (Ca65TokenKind::Hash))
    {
        operand.form = Form::Immediate;
        operand.expr = m_exprs.Parse();
    }
    else if (tokens.TryAccept (bracket))
    {
        ParseIndirect (operand);
    }
    else
    {
        operand.form = Form::Direct;
        operand.expr = m_exprs.Parse();

        if (tokens.TryAccept (Ca65TokenKind::Comma))
        {
            operand.form = tokens.Is (Ca65TokenKind::RegisterX) ? Form::IndexedX
                         : tokens.Is (Ca65TokenKind::RegisterY) ? Form::IndexedY
                                                                : Form::None;

            if (operand.form == Form::None)
            {
                tokens.ReportExpected ("X or Y");
                tokens.SkipToEndOfLine();
            }
            else
            {
                tokens.Advance();
            }
        }
    }

    return operand;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Instructions::ParseIndirect
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Instructions::ParseIndirect (Operand & operand)
{
    Ca65TokenStream  & tokens    = m_context.tokens;
    bool               isBracket = m_context.features.bracketAsIndirect;
    Ca65TokenKind      close     = isBracket ? Ca65TokenKind::RightBracket : Ca65TokenKind::RightParen;
    const char       * closeName = isBracket ? "a closing bracket" : "a closing parenthesis";
    bool               isValid   = true;



    operand.expr = m_exprs.Parse();

    if (tokens.TryAccept (Ca65TokenKind::Comma))
    {
        operand.form = Form::IndirectX;
        isValid      = tokens.TryConsume (Ca65TokenKind::RegisterX, "X") && tokens.TryConsume (close, closeName);
    }
    else
    {
        operand.form = Form::Indirect;
        isValid      = tokens.TryConsume (close, closeName);

        if (isValid && tokens.TryAccept (Ca65TokenKind::Comma))
        {
            operand.form = Form::IndirectY;
            isValid      = tokens.TryConsume (Ca65TokenKind::RegisterY, "Y");
        }
    }

    if (!isValid)
    {
        operand.form = Form::None;
        tokens.SkipToEndOfLine();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Instructions::MakeDistance
//
//  The distance from `offset` bytes after the program counter.
//
////////////////////////////////////////////////////////////////////////////////

Ca65Expr::Ptr Ca65Instructions::MakeDistance (const Ca65Expr::Ptr & target, int32_t offset) const
{
    Ca65Expr::Ptr  next = Ca65Expr::MakeBinary (Ca65ExprOp::Add, m_context.segments.MakeProgramCounter(), Ca65Expr::MakeLiteral (offset));



    return Ca65Expr::MakeBinary (Ca65ExprOp::Subtract, target, next);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Instructions::AssembleBranch
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Instructions::AssembleBranch (Byte opcode)
{
    constexpr int32_t  kBranchLength = 2;
    Ca65Expr::Ptr      distance      = MakeDistance (m_exprs.Parse(), kBranchLength);



    m_context.segments.EmitByte (opcode);
    m_context.segments.EmitExpr (distance, 1, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Instructions::AssembleBitBranch
//
//  BBR0 zp,target
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Instructions::AssembleBitBranch (Byte opcode)
{
    Ca65Expr::Ptr  target;



    m_context.segments.EmitByte (opcode);
    m_context.segments.EmitExpr (m_exprs.Parse(), 1, false);
    m_context.tokens.TryConsume (Ca65TokenKind::Comma, "a comma");
    target = m_exprs.Parse();
    m_context.segments.EmitExpr (MakeDistance (target, 1), 1, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Instructions::AssembleBreak
//
//  BRK may have a signature byte, written with or without a #.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Instructions::AssembleBreak (const Operand & operand)
{
    bool  hasOverride = operand.override != Ca65AddressSize::Unknown;
    bool  isShort     = operand.expr != nullptr && operand.override != Ca65AddressSize::Absolute && operand.override != Ca65AddressSize::Far &&
                        m_context.analyzer.Analyze (*operand.expr).addressSize <= Ca65AddressSize::ZeroPage;



    if (operand.form == Form::Implied)
    {
        m_context.segments.EmitByte (0);
    }
    else if ((operand.form == Form::Immediate && !hasOverride) || (operand.form == Form::Direct && isShort))
    {
        m_context.segments.EmitByte (0);
        m_context.segments.EmitExpr (operand.expr, 1, false);
    }
    else if (operand.form != Form::None)
    {
        m_context.tokens.ReportHere ("BRK does not have this addressing mode");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Instructions::AssembleImplied
//
//  ASL alone is the same as ASL A. INA and DEA have no operand.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Instructions::AssembleImplied (const std::string & mnemonic, Form form)
{
    bool         isAlias = mnemonic == "INA" || mnemonic == "DEA";
    std::string  name    = !isAlias ? mnemonic : mnemonic == "INA" ? "INC" : "DEC";



    if (form == Form::Implied && !isAlias && HasMode (name, Mode::SingleByteNoOperand))
    {
        EmitOpcode (name, Mode::SingleByteNoOperand);
    }
    else if (HasMode (name, Mode::Accumulator) && !(isAlias && form == Form::Accumulator))
    {
        EmitOpcode (name, Mode::Accumulator);
    }
    else
    {
        m_context.tokens.ReportHere (form == Form::Implied ? mnemonic + " needs an operand"
                                                           : mnemonic + " cannot use the accumulator as its operand");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Instructions::AssembleOperand
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Instructions::AssembleOperand (const std::string & mnemonic, const Operand & operand)
{
    Ca65Expr::Ptr  expr = operand.expr;
    Mode           mode = kNoMode;
    uint32_t       size = 0;



    if (!TryChooseMode (mnemonic, operand, mode))
    {
        m_context.tokens.ReportHere (mnemonic + " does not have this addressing mode");
        return;
    }

    size = OpcodeTable::GetOperandSize (mode);

    if (operand.form == Form::Immediate && m_context.features.forceRange)
    {
        expr = Ca65Expr::MakeUnary (Ca65ExprOp::Byte0, expr);
    }

    if (operand.form == Form::Direct && size == 1)
    {
        CheckLowByte (mnemonic, operand);
    }

    if (mode == Mode::JumpIndirect)
    {
        CheckIndirectJump (expr);
    }

    EmitOpcode (mnemonic, mode);
    m_context.segments.EmitExpr (expr, size, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Instructions::TryChooseMode
//
//  An address of unknown size uses the only version the instruction has, or
//  absolute when it has both.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Instructions::TryChooseMode (const std::string & mnemonic, const Operand & operand, Mode & mode)
{
    Mode             zeroPage   = GetZeroPageMode (operand.form);
    Mode             absolute   = GetAbsoluteMode (operand.form);
    bool             isPlain    = operand.form == Form::Direct || operand.form == Form::IndexedX || operand.form == Form::IndexedY;
    bool             isOverride = operand.override != Ca65AddressSize::Unknown;
    bool             hasZero    = false;
    bool             hasAbs     = false;
    Ca65AddressSize  size       = m_context.analyzer.Analyze (*operand.expr).addressSize;



    if (operand.form == Form::Direct && !HasMode (mnemonic, absolute))
    {
        absolute = Mode::JumpAbsolute;
    }

    if (operand.form == Form::Indirect && !HasMode (mnemonic, absolute))
    {
        absolute = Mode::JumpIndirectCmos;
    }

    if (operand.form == Form::Immediate)
    {
        mode = Mode::Immediate;
        return !isOverride && HasMode (mnemonic, mode);
    }

    hasZero = HasMode (mnemonic, zeroPage);
    hasAbs  = HasMode (mnemonic, absolute);

    if (isOverride)
    {
        hasZero = hasZero && isPlain && operand.override == Ca65AddressSize::ZeroPage;
        hasAbs  = hasAbs  && isPlain && operand.override == Ca65AddressSize::Absolute;
    }

    if (size == Ca65AddressSize::Unknown && hasZero && hasAbs)
    {
        RecordGuess (*operand.expr, m_context.tokens.Current().position);
        size = Ca65AddressSize::Absolute;
    }

    if (size == Ca65AddressSize::Absolute || size == Ca65AddressSize::Far)
    {
        hasZero = hasZero && operand.form == Form::IndirectY;
        hasAbs  = hasAbs  && size == Ca65AddressSize::Absolute;
    }

    mode = hasZero ? zeroPage : absolute;

    return hasZero || hasAbs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Instructions::GetZeroPageMode
//
////////////////////////////////////////////////////////////////////////////////

Ca65Instructions::Mode Ca65Instructions::GetZeroPageMode (Form form)
{
    Mode  mode = kNoMode;



    switch (form)
    {
        case Form::Direct:
            mode = Mode::ZeroPage;
            break;

        case Form::IndexedX:
            mode = Mode::ZeroPageX;
            break;

        case Form::IndexedY:
            mode = Mode::ZeroPageY;
            break;

        case Form::Indirect:
            mode = Mode::ZeroPageIndirect;
            break;

        case Form::IndirectX:
            mode = Mode::ZeroPageXIndirect;
            break;

        case Form::IndirectY:
            mode = Mode::ZeroPageIndirectY;
            break;

        default:
            break;
    }

    return mode;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Instructions::GetAbsoluteMode
//
////////////////////////////////////////////////////////////////////////////////

Ca65Instructions::Mode Ca65Instructions::GetAbsoluteMode (Form form)
{
    Mode  mode = kNoMode;



    switch (form)
    {
        case Form::Direct:
            mode = Mode::Absolute;
            break;

        case Form::IndexedX:
            mode = Mode::AbsoluteX;
            break;

        case Form::IndexedY:
            mode = Mode::AbsoluteY;
            break;

        case Form::Indirect:
            mode = Mode::JumpIndirect;
            break;

        case Form::IndirectX:
            mode = Mode::AbsoluteXIndirect;
            break;

        default:
            break;
    }

    return mode;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Instructions::HasMode
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Instructions::HasMode (const std::string & mnemonic, Mode mode) const
{
    return mode != kNoMode && m_context.processor.GetOpcodes().HasMode (mnemonic, mode);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Instructions::EmitOpcode
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Instructions::EmitOpcode (const std::string & mnemonic, Mode mode)
{
    OpcodeEntry  entry   = {};
    bool         isFound = m_context.processor.GetOpcodes().TryLookup (mnemonic, mode, entry);



    if (isFound)
    {
        m_context.segments.EmitByte (entry.opcode);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Instructions::RecordGuess
//
//  The layout warns if one of these symbols turns out to be in zero page.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Instructions::RecordGuess (const Ca65Expr & expr, const Ca65Position & position)
{
    if (expr.op == Ca65ExprOp::Symbol && !expr.symbol->Resolve().isDefined && !expr.symbol->absoluteGuess.has_value())
    {
        expr.symbol->absoluteGuess = position;
    }

    if (expr.left != nullptr)
    {
        RecordGuess (*expr.left, position);
    }

    if (expr.right != nullptr)
    {
        RecordGuess (*expr.right, position);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Instructions::CheckLowByte
//
//  LDA <label reads zero page. The # is often left out by mistake.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Instructions::CheckLowByte (const std::string & mnemonic, const Operand & operand)
{
    bool  isByte   = operand.expr->op == Ca65ExprOp::Byte0 || operand.expr->op == Ca65ExprOp::Byte1;
    bool  isSymbol = isByte && operand.expr->left->op == Ca65ExprOp::Symbol;



    if (isSymbol && operand.override == Ca65AddressSize::Unknown && HasMode (mnemonic, Mode::Immediate) &&
        operand.expr->left->symbol->Resolve().addressSize != Ca65AddressSize::ZeroPage)
    {
        m_context.diagnostics.AddWarning (m_context.tokens.Current().position,
                                          "This uses one byte of the address as a zero page address. To use the byte itself, put # before it", 1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Instructions::CheckIndirectJump
//
//  The 6502 reads the wrong high byte when the pointer is at the end of a page.
//  --relax-checks turns the check off.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Instructions::CheckIndirectJump (const Ca65Expr::Ptr & target)
{
    constexpr int32_t       kLastInPage = 0xFF;
    Ca65Context::Assertion  assertion;



    if (m_context.options.ca65.relaxChecks)
    {
        return;
    }

    assertion.expr     = Ca65Expr::MakeBinary (Ca65ExprOp::NotEqual,
                                               Ca65Expr::MakeUnary (Ca65ExprOp::Byte0, target),
                                               Ca65Expr::MakeLiteral (kLastInPage));
    assertion.message  = "The JMP pointer crosses a page, and the 6502 reads its high byte from the wrong address";
    assertion.linkerMessage = assertion.message;
    assertion.isError       = true;
    assertion.position      = m_context.tokens.Current().position;

    m_context.AddAssertion (std::move (assertion));
}
