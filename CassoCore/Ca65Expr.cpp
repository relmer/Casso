#include "Pch.h"

#include "Ca65Expr.h"
#include "Ca65Symbol.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Expr::MakeLiteral
//
////////////////////////////////////////////////////////////////////////////////

Ca65Expr::Ptr Ca65Expr::MakeLiteral (int32_t value)
{
    std::shared_ptr<Ca65Expr>  expr = std::make_shared<Ca65Expr>();



    expr->value = value;

    return expr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Expr::MakeSymbol
//
////////////////////////////////////////////////////////////////////////////////

Ca65Expr::Ptr Ca65Expr::MakeSymbol (Ca65Symbol & symbol)
{
    std::shared_ptr<Ca65Expr>  expr = std::make_shared<Ca65Expr>();



    expr->op     = Ca65ExprOp::Symbol;
    expr->symbol = &symbol;

    return expr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Expr::MakeSegment
//
////////////////////////////////////////////////////////////////////////////////

Ca65Expr::Ptr Ca65Expr::MakeSegment (int segment, int32_t offset)
{
    std::shared_ptr<Ca65Expr>  base = std::make_shared<Ca65Expr>();
    Ptr                        expr;



    base->op    = Ca65ExprOp::Segment;
    base->value = segment;
    expr        = base;

    if (offset != 0)
    {
        expr = MakeBinary (Ca65ExprOp::Add, base, MakeLiteral (offset));
    }

    return expr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Expr::MakeUnnamedLabel
//
////////////////////////////////////////////////////////////////////////////////

Ca65Expr::Ptr Ca65Expr::MakeUnnamedLabel (int label)
{
    std::shared_ptr<Ca65Expr>  expr = std::make_shared<Ca65Expr>();



    expr->op    = Ca65ExprOp::UnnamedLabel;
    expr->value = label;

    return expr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Expr::MakeUnary
//
////////////////////////////////////////////////////////////////////////////////

Ca65Expr::Ptr Ca65Expr::MakeUnary (Ca65ExprOp op, const Ptr & operand)
{
    std::shared_ptr<Ca65Expr>  expr  = std::make_shared<Ca65Expr>();
    int32_t                    value = 0;



    if (op != Ca65ExprOp::Bank && TryGetLiteral (operand, value))
    {
        expr->value = ApplyUnary (op, value);
    }
    else
    {
        expr->op    = op;
        expr->left  = operand;
        expr->depth = operand->depth + 1;
    }

    return expr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Expr::MakeBinary
//
////////////////////////////////////////////////////////////////////////////////

Ca65Expr::Ptr Ca65Expr::MakeBinary (Ca65ExprOp op, const Ptr & left, const Ptr & right)
{
    std::shared_ptr<Ca65Expr>  expr       = std::make_shared<Ca65Expr>();
    int32_t                    leftValue  = 0;
    int32_t                    rightValue = 0;
    int32_t                    result     = 0;
    bool                       areBoth    = TryGetLiteral (left, leftValue) && TryGetLiteral (right, rightValue);



    if (areBoth && TryApplyBinary (op, leftValue, rightValue, result))
    {
        expr->value = result;
    }
    else
    {
        expr->op    = op;
        expr->left  = left;
        expr->right = right;
        expr->depth = std::max (left->depth, right->depth) + 1;
    }

    return expr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Expr::TryGetLiteral
//
//  Follows a chain of symbols. A symbol defined in terms of itself makes the
//  chain endless, so the walk stops at a fixed depth.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Expr::TryGetLiteral (const Ptr & expr, int32_t & value)
{
    constexpr int     kMaxChain = 256;
    const Ca65Expr  * walk      = expr.get();
    bool              isLiteral = false;



    for (int depth = 0; walk != nullptr && walk->op == Ca65ExprOp::Symbol && depth < kMaxChain; depth++)
    {
        walk = walk->symbol->Resolve().value.get();
    }

    isLiteral = walk != nullptr && walk->op == Ca65ExprOp::Literal;

    if (isLiteral)
    {
        value = walk->value;
    }

    return isLiteral;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Expr::ApplyUnary
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65Expr::ApplyUnary (Ca65ExprOp op, int32_t operand)
{
    constexpr uint32_t  kByteMask    = 0xFF;
    constexpr uint32_t  kWordMask    = 0xFFFF;
    constexpr int       kBitsPerByte = 8;
    constexpr int       kBitsPerWord = 16;
    uint32_t            bits         = (uint32_t) operand;



    switch (op)
    {
        case Ca65ExprOp::Negate:
            bits = 0 - bits;
            break;

        case Ca65ExprOp::Not:
            bits = ~bits;
            break;

        case Ca65ExprOp::BoolNot:
            bits = bits == 0;
            break;

        case Ca65ExprOp::Swap:
            bits = (bits & ~kWordMask) | ((bits >> kBitsPerByte) & kByteMask) | ((bits & kByteMask) << kBitsPerByte);
            break;

        case Ca65ExprOp::Byte0:
            bits = bits & kByteMask;
            break;

        case Ca65ExprOp::Byte1:
            bits = (bits >> kBitsPerByte) & kByteMask;
            break;

        case Ca65ExprOp::Byte2:
            bits = (bits >> kBitsPerWord) & kByteMask;
            break;

        case Ca65ExprOp::Word0:
            bits = bits & kWordMask;
            break;

        case Ca65ExprOp::Word1:
            bits = bits >> kBitsPerWord;
            break;

        default:
            break;
    }

    return (int32_t) bits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Expr::GetConstantSize
//
////////////////////////////////////////////////////////////////////////////////

Ca65AddressSize Ca65Expr::GetConstantSize (int32_t value)
{
    constexpr uint32_t  kMaxZeroPage = 0xFF;
    constexpr uint32_t  kMaxAbsolute = 0xFFFF;
    constexpr uint32_t  kMaxFar      = 0xFFFFFF;
    uint32_t            bits         = (uint32_t) value;



    return bits <= kMaxZeroPage ? Ca65AddressSize::ZeroPage
         : bits <= kMaxAbsolute ? Ca65AddressSize::Absolute
         : bits <= kMaxFar      ? Ca65AddressSize::Far
                                : Ca65AddressSize::Long;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Expr::TryApplyBinary
//
//  32-bit arithmetic that wraps. Shifts are logical, and a shift of 32 or more
//  returns zero.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Expr::TryApplyBinary (Ca65ExprOp op, int32_t left, int32_t right, int32_t & result)
{
    constexpr uint32_t  kBitsPerValue = 32;
    uint32_t            leftBits      = (uint32_t) left;
    uint32_t            rightBits     = (uint32_t) right;
    bool                isDivision    = op == Ca65ExprOp::Divide || op == Ca65ExprOp::Modulo;



    if (isDivision && right == 0)
    {
        return false;
    }

    switch (op)
    {
        case Ca65ExprOp::Add:
            result = (int32_t) (leftBits + rightBits);
            break;

        case Ca65ExprOp::Subtract:
            result = (int32_t) (leftBits - rightBits);
            break;

        case Ca65ExprOp::Multiply:
            result = (int32_t) (leftBits * rightBits);
            break;

        case Ca65ExprOp::Divide:
            result = (int32_t) ((int64_t) left / right);
            break;

        case Ca65ExprOp::Modulo:
            result = (int32_t) ((int64_t) left % right);
            break;

        case Ca65ExprOp::Or:
            result = left | right;
            break;

        case Ca65ExprOp::Xor:
            result = left ^ right;
            break;

        case Ca65ExprOp::And:
            result = left & right;
            break;

        case Ca65ExprOp::ShiftLeft:
            result = rightBits < kBitsPerValue ? (int32_t) (leftBits << rightBits) : 0;
            break;

        case Ca65ExprOp::ShiftRight:
            result = rightBits < kBitsPerValue ? (int32_t) (leftBits >> rightBits) : 0;
            break;

        case Ca65ExprOp::Equal:
            result = left == right;
            break;

        case Ca65ExprOp::NotEqual:
            result = left != right;
            break;

        case Ca65ExprOp::Less:
            result = left < right;
            break;

        case Ca65ExprOp::Greater:
            result = left > right;
            break;

        case Ca65ExprOp::LessEqual:
            result = left <= right;
            break;

        case Ca65ExprOp::GreaterEqual:
            result = left >= right;
            break;

        case Ca65ExprOp::BoolAnd:
            result = left != 0 && right != 0;
            break;

        case Ca65ExprOp::BoolOr:
            result = left != 0 || right != 0;
            break;

        case Ca65ExprOp::BoolXor:
            result = (left != 0) != (right != 0);
            break;

        case Ca65ExprOp::Max:
            result = std::max (left, right);
            break;

        case Ca65ExprOp::Min:
            result = std::min (left, right);
            break;

        default:
            result = 0;
            break;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Expr::DescribeSize
//
////////////////////////////////////////////////////////////////////////////////

const char * Ca65Expr::DescribeSize (Ca65AddressSize size)
{
    const char  * text = "of unknown size";



    switch (size)
    {
        case Ca65AddressSize::ZeroPage:  text = "zero page";  break;
        case Ca65AddressSize::Absolute:  text = "absolute";   break;
        case Ca65AddressSize::Far:       text = "far";        break;
        case Ca65AddressSize::Long:      text = "long";       break;
        default:                                              break;
    }

    return text;
}
