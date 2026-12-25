#include "Pch.h"

#include "Debugger/CDebug/CExpressionEvaluator.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CDebug/CExpressionParser.h"
#include "Debugger/CDebug/CTypeFormatter.h"
#include "Debugger/CDebug/ICExpressionContext.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::CExpressionEvaluator
//
////////////////////////////////////////////////////////////////////////////////

CExpressionEvaluator::CExpressionEvaluator (const CDebugInfo & info, ICExpressionContext & context) :
    m_info    (info),
    m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::TryEvaluate
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionEvaluator::TryEvaluate (const CExpression & expression, CValue & value, std::string & error)
{
    error.clear();

    if (expression.root < 0)
    {
        error = "The expression is incomplete.";
        return false;
    }

    return TryEvaluateNode (expression, expression.root, value, error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::TryGetNumber
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionEvaluator::TryGetNumber (const CValue & value, int64_t & number, std::string & error) const
{
    Scalar  scalar;



    number = 0;

    if (!TryGetScalar (value, scalar, error))
    {
        return false;
    }

    number = scalar.number;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::GetTypeName
//
//  A partly indexed array is its element type and the dimensions left; a
//  computed pointer is the program's pointer type to its target when there
//  is one.
//
////////////////////////////////////////////////////////////////////////////////

std::string CExpressionEvaluator::GetTypeName (const CValue & value) const
{
    static constexpr const char  * kSigned[]   = { "signed char", "int", "", "long", "", "", "", "long long" };
    static constexpr const char  * kUnsigned[] = { "unsigned char", "unsigned int", "", "unsigned long", "", "", "", "unsigned long long" };
    int                            underlying  = -1;
    std::string                    name;



    switch (value.kind)
    {
        case CValue::Kind::Integer:
            return (value.size >= 1 && value.size <= kMaxSize) ? (value.isSigned ? kSigned : kUnsigned)[value.size - 1] : "int";

        case CValue::Kind::Pointer:
            for (size_t i = 0; i < m_info.types.size(); i++)
            {
                if (m_info.types[i].kind == CType::Kind::Pointer && m_info.types[i].target == value.type)
                {
                    return CTypeFormatter::GetTypeName (m_info, (int) i);
                }
            }

            return (value.type < 0 ? std::string ("void") : CTypeFormatter::GetTypeName (m_info, value.type)) + " *";

        case CValue::Kind::Typed:
            break;
    }

    if (value.skippedDimensions == 0)
    {
        return CTypeFormatter::GetTypeName (m_info, value.type);
    }

    underlying = CTypeFormatter::GetUnderlyingType (m_info, value.type);
    name       = CTypeFormatter::GetTypeName (m_info, m_info.types[underlying].target) + " ";

    for (size_t i = value.skippedDimensions; i < m_info.types[underlying].dimensions.size(); i++)
    {
        name += std::format ("[{}]", m_info.types[underlying].dimensions[i]);
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::TryEvaluateNode
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionEvaluator::TryEvaluateNode (const CExpression & expression, int index, CValue & value, std::string & error)
{
    const CExpressionNode  & node = expression.nodes[index];
    Word                     reg  = 0;



    switch (node.kind)
    {
        case CExpressionNode::Kind::Number:
            value = MakeInteger (node.number, node.size, node.isSigned);
            return true;

        case CExpressionNode::Kind::Name:
            return TryEvaluateName (node, value, error);

        case CExpressionNode::Kind::Register:
            if (!m_context.TryGetRegister (node.name, reg))
            {
                error = CTypeFormatter::kpszNotAvailable;
                return false;
            }

            value = MakeInteger (reg, node.name == "PC" ? sizeof (Word) : sizeof (Byte), false);
            return true;

        case CExpressionNode::Kind::Unary:
            return TryEvaluateUnary (expression, node, value, error);

        case CExpressionNode::Kind::Binary:
            return (node.op == COperator::LogicalAnd || node.op == COperator::LogicalOr) ? TryEvaluateLogical (expression, node, value, error)
                                                                                        : TryEvaluateBinary  (expression, node, value, error);

        case CExpressionNode::Kind::Member:
        case CExpressionNode::Kind::Arrow:
            return TryEvaluateMember (expression, node, value, error);

        case CExpressionNode::Kind::Index:
            return TryEvaluateIndex (expression, node, value, error);

        case CExpressionNode::Kind::Cast:
            return TryEvaluateCast (expression, node, value, error);
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::TryEvaluateName
//
//  In C code a name is a variable in scope, then an RC or RS register, then
//  a symbol. Elsewhere a symbol comes first. A name that is a variable of
//  the program but not in scope is an error, never a symbol.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionEvaluator::TryEvaluateName (const CExpressionNode & node, CValue & value, std::string & error)
{
    std::string  notInScope = std::format ("'{}' isn't in scope here", node.name);
    Word         address    = 0;
    int          variable   = -1;
    bool         isInC      = m_context.IsInCCode();



    if (!isInC && node.file.empty() && m_context.TryResolveSymbol (node.name, address))
    {
        value = MakeInteger (address, sizeof (Word), false);
        return true;
    }

    variable = m_context.FindVariable (node.file, node.name);

    if (variable >= 0)
    {
        if (!m_context.TryReadVariable (variable, value))
        {
            error = CTypeFormatter::kpszNotAvailable;
            return false;
        }

        return true;
    }

    if (!node.file.empty() || IsProgramVariable (node.name))
    {
        error          = notInScope;
        m_isOutOfScope = true;
        return false;
    }

    if (TryReadRegisterName (node.name, value))
    {
        return true;
    }

    if (m_context.TryResolveSymbol (node.name, address))
    {
        value = MakeInteger (address, sizeof (Word), false);
        return true;
    }

    error = notInScope;
    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::TryReadRegisterName
//
//  RC0-RC31 as bytes, RS0-RS15 as words.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionEvaluator::TryReadRegisterName (const std::string & name, CValue & value) const
{
    constexpr uint32_t  kRcNames = 32;
    constexpr uint32_t  kRsNames = kRcNames / 2;
    CRegister           reg;
    uint32_t            index    = 0;
    uint32_t            read     = 0;
    bool                isRs     = name.starts_with ("RS");
    const char        * digits   = name.c_str() + 2;
    const char        * end      = name.c_str() + name.size();



    if ((!name.starts_with ("RC") && !isRs) || name.size() <= 2 || std::from_chars (digits, end, index).ptr != end)
    {
        return false;
    }

    if (index >= (isRs ? kRsNames : kRcNames))
    {
        return false;
    }

    reg.kind  = isRs ? CRegisterKind::Rs : CRegisterKind::Rc;
    reg.index = index;

    if (!m_context.TryReadRegister (reg, read))
    {
        return false;
    }

    value = MakeInteger (read, isRs ? sizeof (Word) : sizeof (Byte), false);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::TryEvaluateUnary
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionEvaluator::TryEvaluateUnary (const CExpression & expression, const CExpressionNode & node, CValue & value, std::string & error)
{
    CValue  operand;
    Scalar  scalar;
    Scalar  promoted;



    if (!TryEvaluateNode (expression, node.left, operand, error))
    {
        return false;
    }

    if (node.op == COperator::AddressOf)
    {
        return TryTakeAddress (operand, value, error);
    }

    if (!TryGetScalar (operand, scalar, error))
    {
        return false;
    }

    if (node.op == COperator::Dereference)
    {
        if (!scalar.isPointer)
        {
            error = "Only a pointer can be dereferenced.";
            return false;
        }

        return TryDereference (scalar, value, error);
    }

    if (node.op == COperator::LogicalNot)
    {
        value = MakeInteger (scalar.number == 0 ? 1 : 0, kIntSize, true);
        return true;
    }

    if (scalar.isPointer)
    {
        error = "This operator doesn't take a pointer.";
        return false;
    }

    promoted = Promote (scalar);

    switch (node.op)
    {
        case COperator::Negate:     promoted.number = -promoted.number; break;
        case COperator::Complement: promoted.number = ~promoted.number; break;
        default:                    break;
    }

    value = MakeInteger (Truncate (promoted.number, promoted.size, promoted.isSigned), promoted.size, promoted.isSigned);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::TryEvaluateBinary
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionEvaluator::TryEvaluateBinary (const CExpression & expression, const CExpressionNode & node, CValue & value, std::string & error)
{
    CValue  left;
    CValue  right;
    Scalar  lhs;
    Scalar  rhs;



    if (!TryEvaluateNode (expression, node.left, left, error) || !TryGetScalar (left, lhs, error))
    {
        return false;
    }

    if (!TryEvaluateNode (expression, node.right, right, error) || !TryGetScalar (right, rhs, error))
    {
        return false;
    }

    if (lhs.isPointer || rhs.isPointer)
    {
        return TryApplyPointer (node.op, lhs, rhs, value, error);
    }

    return TryApplyArithmetic (node.op, lhs, rhs, value, error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::TryEvaluateLogical
//
//  The right side is evaluated only when the result depends on it, so
//  `p && p->x` reads nothing through a null `p`.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionEvaluator::TryEvaluateLogical (const CExpression & expression, const CExpressionNode & node, CValue & value, std::string & error)
{
    CValue  operand;
    Scalar  scalar;
    bool    isTrue = false;
    bool    isAnd  = node.op == COperator::LogicalAnd;



    if (!TryEvaluateNode (expression, node.left, operand, error) || !TryGetScalar (operand, scalar, error))
    {
        return false;
    }

    isTrue = scalar.number != 0;

    if (isTrue != isAnd)
    {
        value = MakeInteger (isTrue ? 1 : 0, kIntSize, true);
        return true;
    }

    if (!TryEvaluateNode (expression, node.right, operand, error) || !TryGetScalar (operand, scalar, error))
    {
        return false;
    }

    value = MakeInteger (scalar.number != 0 ? 1 : 0, kIntSize, true);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::TryEvaluateMember
//
//  `->` dereferences first. A member that doesn't exist is reported with
//  the text of the value it was looked for in.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionEvaluator::TryEvaluateMember (const CExpression & expression, const CExpressionNode & node, CValue & value, std::string & error)
{
    CValue         operand;
    Scalar         pointer;
    int            underlying = -1;
    const CType  * type       = nullptr;



    if (!TryEvaluateNode (expression, node.left, operand, error))
    {
        return false;
    }

    if (node.kind == CExpressionNode::Kind::Arrow)
    {
        if (!TryGetScalar (operand, pointer, error))
        {
            return false;
        }

        if (!pointer.isPointer)
        {
            error = "Only a pointer can be dereferenced.";
            return false;
        }

        if (!TryDereference (pointer, operand, error))
        {
            return false;
        }
    }

    underlying = operand.kind == CValue::Kind::Typed && operand.skippedDimensions == 0 ? CTypeFormatter::GetUnderlyingType (m_info, operand.type) : -1;
    type       = underlying >= 0 ? &m_info.types[underlying] : nullptr;

    if (type != nullptr && (type->kind == CType::Kind::Struct || type->kind == CType::Kind::Union))
    {
        for (const CMember & member : type->members)
        {
            if (member.name == node.name)
            {
                value = GetMember (operand, member);
                return true;
            }
        }
    }

    error = std::format ("'{}' has no member '{}'", expression.nodes[node.left].text, node.name);
    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::TryEvaluateIndex
//
//  An array's element, or another array for each dimension left to
//  index; through a pointer, the element at the pointer plus the index.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionEvaluator::TryEvaluateIndex (const CExpression & expression, const CExpressionNode & node, CValue & value, std::string & error)
{
    CValue         array;
    CValue         subscript;
    Scalar         index;
    Scalar         pointer;
    int            underlying  = -1;
    const CType  * type        = nullptr;
    uint32_t       elementSize = 0;
    uint32_t       count       = 0;
    uint32_t       skipped     = 0;



    if (!TryEvaluateNode (expression, node.left, array, error) ||
        !TryEvaluateNode (expression, node.right, subscript, error) || !TryGetScalar (subscript, index, error))
    {
        return false;
    }

    if (index.isPointer)
    {
        error = "An index has to be an integer.";
        return false;
    }

    underlying = array.kind == CValue::Kind::Typed ? CTypeFormatter::GetUnderlyingType (m_info, array.type) : -1;
    type       = underlying >= 0 ? &m_info.types[underlying] : nullptr;

    if (type != nullptr && type->kind == CType::Kind::Array && array.skippedDimensions < type->dimensions.size())
    {
        skipped     = array.skippedDimensions;
        count       = type->dimensions[skipped];
        elementSize = CTypeFormatter::GetSize (m_info, type->target);

        for (size_t i = skipped + 1; i < type->dimensions.size(); i++)
        {
            elementSize *= type->dimensions[i];
        }

        if (index.number < 0 || (count != 0 && index.number >= (int64_t) count))
        {
            error = std::format ("Index {} is past the end of the array.", index.number);
            return false;
        }

        value = GetSlice (array, (uint32_t) index.number * elementSize, elementSize);

        if (skipped + 1 < type->dimensions.size())
        {
            value.type              = array.type;
            value.skippedDimensions = skipped + 1;
        }
        else
        {
            value.type = type->target;
        }

        return true;
    }

    if (!TryGetScalar (array, pointer, error))
    {
        return false;
    }

    if (!pointer.isPointer)
    {
        error = "Only an array or a pointer can be indexed.";
        return false;
    }

    pointer.number = (pointer.number + index.number * (int64_t) GetPointeeSize (pointer.pointee)) & kAddressMask;
    return TryDereference (pointer, value, error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::TryEvaluateCast
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionEvaluator::TryEvaluateCast (const CExpression & expression, const CExpressionNode & node, CValue & value, std::string & error)
{
    CValue         operand;
    Scalar         scalar;
    int            pointee    = node.castType;
    int            underlying = -1;
    const CType  * type       = nullptr;
    uint32_t       size       = 0;
    bool           isSigned   = false;
    int64_t        number     = 0;



    if (!TryEvaluateNode (expression, node.left, operand, error) || !TryGetScalar (operand, scalar, error))
    {
        return false;
    }

    if (node.castPointers > 0)
    {
        for (int i = 1; i < node.castPointers; i++)
        {
            auto  found = std::ranges::find_if (m_info.types, [pointee] (const CType & t) { return t.kind == CType::Kind::Pointer && t.target == pointee; });

            if (found == m_info.types.end())
            {
                error = std::format ("'{}' isn't a type in the program.", node.text);
                return false;
            }

            pointee = (int) (found - m_info.types.begin());
        }

        value = MakePointer (scalar.number, pointee);
        return true;
    }

    if (node.castType < 0)
    {
        value = MakeInteger (Truncate (scalar.number, node.castSize, node.isSigned), node.castSize, node.isSigned);
        return true;
    }

    underlying = CTypeFormatter::GetUnderlyingType (m_info, node.castType);
    type       = underlying >= 0 ? &m_info.types[underlying] : nullptr;

    if (type != nullptr && type->kind == CType::Kind::Pointer)
    {
        value = MakePointer (scalar.number, type->target);
        return true;
    }

    if (type == nullptr || (type->kind != CType::Kind::Base && type->kind != CType::Kind::Enum))
    {
        error = std::format ("A value can't be cast to {}.", CTypeFormatter::GetTypeName (m_info, node.castType));
        return false;
    }

    size     = type->byteSize;
    isSigned = type->encoding == CBaseEncoding::Signed || type->encoding == CBaseEncoding::SignedChar;
    number   = Truncate (scalar.number, size, isSigned);
    value    = CValue();

    value.type = node.castType;

    for (uint32_t i = 0; i < size; i++)
    {
        value.bytes.bytes.push_back ((Byte) ((uint64_t) number >> (i * kBitsPerByte)));
        value.bytes.states.push_back (CByteState::Available);
        value.targets.push_back (std::nullopt);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::TryGetScalar
//
//  An array is the address of its first element. A value with a byte
//  missing is an error with the byte's state.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionEvaluator::TryGetScalar (const CValue & value, Scalar & scalar, std::string & error) const
{
    int            underlying = -1;
    const CType  * type       = nullptr;
    uint64_t       raw        = 0;
    std::string    missing;
    uint32_t       bits       = 0;



    scalar = Scalar();

    switch (value.kind)
    {
        case CValue::Kind::Integer:
            scalar.number   = value.number;
            scalar.size     = value.size;
            scalar.isSigned = value.isSigned;
            return true;

        case CValue::Kind::Pointer:
            scalar.isPointer = true;
            scalar.pointee   = value.type;
            scalar.number    = value.number;
            scalar.isSigned  = false;
            return true;

        case CValue::Kind::Typed:
            break;
    }

    underlying = CTypeFormatter::GetUnderlyingType (m_info, value.type);
    type       = underlying >= 0 ? &m_info.types[underlying] : nullptr;

    if (type != nullptr && type->kind == CType::Kind::Array)
    {
        if (value.skippedDimensions + 1 != type->dimensions.size() && !type->dimensions.empty())
        {
            error = std::format ("A {} can't be used as a number.", GetTypeName (value));
            return false;
        }

        if (value.targets.empty() || !value.targets[0].has_value() || value.targets[0]->isRegister)
        {
            error = kpszNoAddress;
            return false;
        }

        scalar.isPointer = true;
        scalar.pointee   = type->target;
        scalar.number    = value.targets[0]->address;
        scalar.isSigned  = false;
        return true;
    }

    missing = CTypeFormatter::GetMissingText (value.bytes);

    if (!missing.empty())
    {
        error = missing;
        return false;
    }

    if (type == nullptr || (type->kind != CType::Kind::Base && type->kind != CType::Kind::Enum && type->kind != CType::Kind::Pointer))
    {
        error = std::format ("A {} can't be used as a number.", GetTypeName (value));
        return false;
    }

    if (value.bitSize != 0)
    {
        raw  = CTypeFormatter::GetBits (value.bytes.bytes, value.bitOffset, value.bitSize);
        bits = value.bitSize;
    }
    else
    {
        for (size_t i = 0; i < value.bytes.bytes.size() && i < kMaxSize; i++)
        {
            raw |= (uint64_t) value.bytes.bytes[i] << (i * kBitsPerByte);
        }

        bits = (uint32_t) std::min<size_t> (value.bytes.bytes.size(), kMaxSize) * kBitsPerByte;
    }

    scalar.size      = type->kind == CType::Kind::Pointer ? sizeof (Word) : std::max<uint32_t> (type->byteSize, 1);
    scalar.isPointer = type->kind == CType::Kind::Pointer;
    scalar.pointee   = scalar.isPointer ? type->target : -1;
    scalar.isSigned  = type->encoding == CBaseEncoding::Signed || type->encoding == CBaseEncoding::SignedChar ||
                       (type->kind == CType::Kind::Enum && std::ranges::any_of (type->enumerators, [] (const CEnumerator & e) { return e.value < 0; }));
    scalar.number    = (int64_t) raw;

    if (scalar.isSigned && bits > 0 && bits < kMaxSize * kBitsPerByte && (raw >> (bits - 1)) & 1)
    {
        scalar.number = (int64_t) (raw | (~(uint64_t) 0 << bits));
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::TryApplyArithmetic
//
//  Both sides are converted to their common type, an `int` at least, and
//  the result wraps to that type's size. A signed division by -1 is a
//  subtraction from 0, since the CPU traps on INT64_MIN / -1.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionEvaluator::TryApplyArithmetic (COperator op, const Scalar & lhs, const Scalar & rhs, CValue & value, std::string & error) const
{
    Scalar    common = Convert (lhs, rhs);
    Scalar    left   = Promote (lhs);
    int64_t   a      = Truncate (lhs.number, common.size, common.isSigned);
    int64_t   b      = Truncate (rhs.number, common.size, common.isSigned);
    uint64_t  ua     = (uint64_t) a;
    uint64_t  ub     = (uint64_t) b;
    int64_t   result = 0;
    bool      isLess = common.isSigned ? a < b : ua < ub;



    switch (op)
    {
        case COperator::Less:           value = MakeInteger (isLess ? 1 : 0, kIntSize, true);           return true;
        case COperator::GreaterOrEqual: value = MakeInteger (isLess ? 0 : 1, kIntSize, true);           return true;
        case COperator::Greater:        value = MakeInteger (!isLess && a != b ? 1 : 0, kIntSize, true); return true;
        case COperator::LessOrEqual:    value = MakeInteger (isLess || a == b ? 1 : 0, kIntSize, true);  return true;
        case COperator::Equal:          value = MakeInteger (a == b ? 1 : 0, kIntSize, true);            return true;
        case COperator::NotEqual:       value = MakeInteger (a != b ? 1 : 0, kIntSize, true);            return true;

        case COperator::ShiftLeft:
        case COperator::ShiftRight:
            a      = Truncate (lhs.number, left.size, left.isSigned);
            result = op == COperator::ShiftLeft ? (int64_t) ((uint64_t) a << (rhs.number & (kMaxSize * kBitsPerByte - 1)))
                   : left.isSigned              ? a >> (rhs.number & (kMaxSize * kBitsPerByte - 1))
                   :                              (int64_t) ((uint64_t) a >> (rhs.number & (kMaxSize * kBitsPerByte - 1)));
            value  = MakeInteger (Truncate (result, left.size, left.isSigned), left.size, left.isSigned);
            return true;

        case COperator::Divide:
        case COperator::Modulo:
            if (b == 0)
            {
                error = kpszDivideByZero;
                return false;
            }

            if (common.isSigned && b == -1)
            {
                result = op == COperator::Divide ? (int64_t) (0 - ua) : 0;
                break;
            }

            result = op == COperator::Divide ? (common.isSigned ? a / b : (int64_t) (ua / ub))
                                             : (common.isSigned ? a % b : (int64_t) (ua % ub));
            break;

        case COperator::Multiply: result = (int64_t) (ua * ub); break;
        case COperator::Add:      result = (int64_t) (ua + ub); break;
        case COperator::Subtract: result = (int64_t) (ua - ub); break;
        case COperator::BitAnd:   result = a & b;               break;
        case COperator::BitXor:   result = a ^ b;               break;
        case COperator::BitOr:    result = a | b;               break;

        default:
            error = "This operator doesn't take a number.";
            return false;
    }

    value = MakeInteger (Truncate (result, common.size, common.isSigned), common.size, common.isSigned);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::TryApplyPointer
//
//  A pointer plus or minus an integer moves by whole elements, and the
//  difference of two pointers is a count of elements. Pointers compare by
//  address.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionEvaluator::TryApplyPointer (COperator op, const Scalar & lhs, const Scalar & rhs, CValue & value, std::string & error) const
{
    const Scalar  & pointer     = lhs.isPointer ? lhs : rhs;
    const Scalar  & offset      = lhs.isPointer ? rhs : lhs;
    int64_t         elementSize = GetPointeeSize (pointer.pointee);
    int64_t         a           = lhs.number & kAddressMask;
    int64_t         b           = rhs.number & kAddressMask;



    switch (op)
    {
        case COperator::Less:           value = MakeInteger (a <  b ? 1 : 0, kIntSize, true); return true;
        case COperator::LessOrEqual:    value = MakeInteger (a <= b ? 1 : 0, kIntSize, true); return true;
        case COperator::Greater:        value = MakeInteger (a >  b ? 1 : 0, kIntSize, true); return true;
        case COperator::GreaterOrEqual: value = MakeInteger (a >= b ? 1 : 0, kIntSize, true); return true;
        case COperator::Equal:          value = MakeInteger (a == b ? 1 : 0, kIntSize, true); return true;
        case COperator::NotEqual:       value = MakeInteger (a != b ? 1 : 0, kIntSize, true); return true;
        default:                        break;
    }

    if ((op != COperator::Add && op != COperator::Subtract) || (op == COperator::Subtract && !lhs.isPointer))
    {
        error = "This operator doesn't take a pointer.";
        return false;
    }

    if (elementSize == 0)
    {
        error = "A pointer to void can't be used in arithmetic.";
        return false;
    }

    if (lhs.isPointer && rhs.isPointer)
    {
        if (op == COperator::Add)
        {
            error = "This operator doesn't take a pointer.";
            return false;
        }

        value = MakeInteger (Truncate ((int64_t) (int16_t) (a - b) / elementSize, kIntSize, true), kIntSize, true);
        return true;
    }

    value = MakePointer (op == COperator::Add ? pointer.number + offset.number * elementSize : pointer.number - offset.number * elementSize, pointer.pointee);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::TryDereference
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionEvaluator::TryDereference (const Scalar & pointer, CValue & value, std::string & error) const
{
    if (GetPointeeSize (pointer.pointee) == 0)
    {
        error = std::format ("A {} can't be dereferenced.", GetTypeName (MakePointer (pointer.number, pointer.pointee)));
        return false;
    }

    return TryReadMemory ((Word) (pointer.number & kAddressMask), pointer.pointee, value, error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::TryTakeAddress
//
//  Only a value in memory has an address: a register variable, a constant,
//  a computed value, and a bit field don't.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionEvaluator::TryTakeAddress (const CValue & operand, CValue & value, std::string & error) const
{
    bool  isRegister = std::ranges::any_of (operand.targets, [] (const std::optional<CByteTarget> & target) { return target.has_value() && target->isRegister; });
    bool  isMemory   = !operand.targets.empty() &&
                       std::ranges::all_of (operand.targets, [] (const std::optional<CByteTarget> & target) { return target.has_value() && !target->isRegister; });
    int   underlying = -1;



    if (operand.kind != CValue::Kind::Typed || (!isMemory && !isRegister))
    {
        error = kpszNoAddress;
        return false;
    }

    if (isRegister)
    {
        error = kpszRegisterAddress;
        return false;
    }

    if (!isMemory || operand.bitSize != 0)
    {
        error = operand.bitSize != 0 ? "A bit field has no address." : kpszNoAddress;
        return false;
    }

    underlying = CTypeFormatter::GetUnderlyingType (m_info, operand.type);
    value      = MakePointer (operand.targets[0]->address, operand.skippedDimensions == 0 ? operand.type : m_info.types[underlying].target);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::TryReadMemory
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionEvaluator::TryReadMemory (Word address, int type, CValue & value, std::string & error) const
{
    uint32_t  size = CTypeFormatter::GetSize (m_info, type);
    Byte      byte = 0;



    value      = CValue();
    value.type = type;

    for (uint32_t i = 0; i < size; i++)
    {
        Word  at = (Word) (address + i);

        if (!m_context.TryReadMemory (at, byte))
        {
            error = std::format ("can't read memory at ${:04X}", at);
            return false;
        }

        value.bytes.bytes.push_back (byte);
        value.bytes.states.push_back (CByteState::Available);
        value.targets.push_back (CByteTarget { .address = at });
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::GetMember
//
//  A bit field is the bytes its bits are in.
//
////////////////////////////////////////////////////////////////////////////////

CValue CExpressionEvaluator::GetMember (const CValue & value, const CMember & member) const
{
    uint32_t  size = member.bitSize != 0 ? (member.bitOffset + member.bitSize + kBitsPerByte - 1) / kBitsPerByte
                                         : CTypeFormatter::GetSize (m_info, member.type);
    CValue    part = GetSlice (value, member.offset, size);



    part.type      = member.type;
    part.bitOffset = member.bitOffset;
    part.bitSize   = member.bitSize;
    return part;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::GetSlice
//
////////////////////////////////////////////////////////////////////////////////

CValue CExpressionEvaluator::GetSlice (const CValue & value, uint32_t offset, uint32_t size) const
{
    CValue  part;



    part.type               = value.type;
    part.bytes.missingText  = value.bytes.missingText;

    for (size_t i = offset; i < (size_t) offset + size; i++)
    {
        bool  isIn = i < value.bytes.bytes.size();

        part.bytes.bytes.push_back (isIn ? value.bytes.bytes[i] : 0);
        part.bytes.states.push_back (isIn ? value.bytes.states[i] : CByteState::NotAvailable);
        part.targets.push_back (i < value.targets.size() ? value.targets[i] : std::nullopt);
    }

    return part;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::GetPointeeSize
//
////////////////////////////////////////////////////////////////////////////////

uint32_t CExpressionEvaluator::GetPointeeSize (int pointee) const
{
    return pointee < 0 ? 0 : CTypeFormatter::GetSize (m_info, pointee);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::IsProgramVariable
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionEvaluator::IsProgramVariable (const std::string & name) const
{
    return std::ranges::any_of (m_info.variables, [&name] (const CVariable & variable) { return variable.name == name; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::Promote
//
//  A type smaller than `int` becomes `int`, which can represent all its
//  values.
//
////////////////////////////////////////////////////////////////////////////////

CExpressionEvaluator::Scalar CExpressionEvaluator::Promote (const Scalar & scalar)
{
    Scalar  promoted = scalar;



    if (promoted.size < kIntSize)
    {
        promoted.size     = kIntSize;
        promoted.isSigned = true;
    }

    return promoted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::Convert
//
//  The common type of two promoted operands: the larger, or unsigned when
//  they are the same size and either is.
//
////////////////////////////////////////////////////////////////////////////////

CExpressionEvaluator::Scalar CExpressionEvaluator::Convert (const Scalar & lhs, const Scalar & rhs)
{
    Scalar  left  = Promote (lhs);
    Scalar  right = Promote (rhs);



    if (left.size != right.size)
    {
        return left.size > right.size ? left : right;
    }

    left.isSigned = left.isSigned && right.isSigned;
    return left;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::Truncate
//
////////////////////////////////////////////////////////////////////////////////

int64_t CExpressionEvaluator::Truncate (int64_t number, uint32_t size, bool isSigned)
{
    uint32_t  bits = size * kBitsPerByte;
    uint64_t  raw  = (uint64_t) number;



    if (size == 0 || size >= kMaxSize)
    {
        return number;
    }

    raw &= ((uint64_t) 1 << bits) - 1;

    if (isSigned && (raw >> (bits - 1)) & 1)
    {
        raw |= ~(uint64_t) 0 << bits;
    }

    return (int64_t) raw;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::MakeInteger
//
////////////////////////////////////////////////////////////////////////////////

CValue CExpressionEvaluator::MakeInteger (int64_t number, uint32_t size, bool isSigned)
{
    CValue  value;



    value.kind     = CValue::Kind::Integer;
    value.number   = Truncate (number, size, isSigned);
    value.size     = size;
    value.isSigned = isSigned;
    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionEvaluator::MakePointer
//
////////////////////////////////////////////////////////////////////////////////

CValue CExpressionEvaluator::MakePointer (int64_t address, int pointee)
{
    CValue  value;



    value.kind     = CValue::Kind::Pointer;
    value.type     = pointee;
    value.number   = address & kAddressMask;
    value.size     = sizeof (Word);
    value.isSigned = false;
    return value;
}
