#pragma once

#include "Debugger/CDebug/CValue.h"

class CDebugInfo;
class ICExpressionContext;
enum class COperator;
struct CExpression;
struct CExpressionNode;
struct CMember;





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator
//
//  A parsed C expression evaluated at a stop, with C's rules: operands
//  promoted to a 16-bit `int`, the usual arithmetic conversions, signed or
//  unsigned comparison by type, pointer arithmetic by element size, and
//  `&&` and `||` evaluated left to right, as far as their result needs.
//
////////////////////////////////////////////////////////////////////////////////

class CExpressionEvaluator
{
public:
    static constexpr const char  * kpszRegisterAddress = "A register variable has no address.";
    static constexpr const char  * kpszNoAddress       = "This value is a constant in the optimized code, so it has no address.";
    static constexpr const char  * kpszDivideByZero    = "The expression divides by zero.";

    CExpressionEvaluator (const CDebugInfo & info, ICExpressionContext & context);

    bool  TryEvaluate  (const CExpression & expression, CValue & value, std::string & error);

    //  A value as a number, for a condition or an operator: a pointer's or
    //  an array's address, an integer, enum, bool, or bit field by its type.
    bool  TryGetNumber (const CValue & value, int64_t & number, std::string & error) const;

    //  The type name of a computed value: `int`, `unsigned long`, `ball *`.
    std::string  GetTypeName (const CValue & value) const;

    //  Whether TryEvaluate failed on a variable that isn't in scope.
    bool  IsOutOfScope () const { return m_isOutOfScope; }

private:
    //  An operand ready for an operator: a number of `size` bytes, or an
    //  address and the type it points to.
    struct Scalar
    {
        bool      isPointer = false;
        int       pointee   = -1;
        int64_t   number    = 0;
        uint32_t  size      = sizeof (Word);
        bool      isSigned  = true;
    };

    static constexpr int       kBitsPerByte = 8;
    static constexpr uint32_t  kIntSize     = sizeof (Word);
    static constexpr uint32_t  kMaxSize     = sizeof (uint64_t);
    static constexpr int64_t   kAddressMask = 0xFFFF;

    bool  TryEvaluateNode    (const CExpression & expression, int node, CValue & value, std::string & error);
    bool  TryEvaluateName    (const CExpressionNode & node, CValue & value, std::string & error);
    bool  TryEvaluateUnary   (const CExpression & expression, const CExpressionNode & node, CValue & value, std::string & error);
    bool  TryEvaluateBinary  (const CExpression & expression, const CExpressionNode & node, CValue & value, std::string & error);
    bool  TryEvaluateLogical (const CExpression & expression, const CExpressionNode & node, CValue & value, std::string & error);
    bool  TryEvaluateMember  (const CExpression & expression, const CExpressionNode & node, CValue & value, std::string & error);
    bool  TryEvaluateIndex   (const CExpression & expression, const CExpressionNode & node, CValue & value, std::string & error);
    bool  TryEvaluateCast    (const CExpression & expression, const CExpressionNode & node, CValue & value, std::string & error);

    bool      TryGetScalar        (const CValue & value, Scalar & scalar, std::string & error) const;
    bool      TryApplyArithmetic  (COperator op, const Scalar & lhs, const Scalar & rhs, CValue & value, std::string & error) const;
    bool      TryApplyPointer     (COperator op, const Scalar & lhs, const Scalar & rhs, CValue & value, std::string & error) const;
    bool      TryDereference      (const Scalar & pointer, CValue & value, std::string & error) const;
    bool      TryTakeAddress      (const CValue & operand, CValue & value, std::string & error) const;
    bool      TryReadMemory       (Word address, int type, CValue & value, std::string & error) const;
    bool      TryReadRegisterName (const std::string & name, CValue & value) const;
    CValue    GetMember           (const CValue & value, const CMember & member) const;
    CValue    GetSlice            (const CValue & value, uint32_t offset, uint32_t size) const;
    uint32_t  GetPointeeSize      (int pointee) const;
    bool      IsProgramVariable   (const std::string & name) const;

    static Scalar  Promote            (const Scalar & scalar);
    static Scalar  Convert            (const Scalar & lhs, const Scalar & rhs);
    static int64_t Truncate           (int64_t number, uint32_t size, bool isSigned);
    static CValue  MakeInteger        (int64_t number, uint32_t size, bool isSigned);
    static CValue  MakePointer        (int64_t address, int pointee);

    const CDebugInfo     & m_info;
    ICExpressionContext  & m_context;
    bool                   m_isOutOfScope = false;
};
