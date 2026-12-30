#include "Pch.h"

#include "Debugger/Pascal/PascalExpressionEvaluator.h"
#include "Debugger/Pascal/PascalTokenizer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::Fail
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::Fail (const std::string & reason)
{
    m_error = reason;
    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::FailTypes
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::FailTypes (PascalOperator op, const PascalValue & left, const PascalValue & right)
{
    return Fail (std::format ("{} isn't for {} and {}.", PascalOperators::GetText (op), left.GetTypeText (GetTypes()), right.GetTypeText (GetTypes())));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::TryEvaluate
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::TryEvaluate (const PascalSyntax & syntax, PascalValue & outValue, std::string & outError)
{
    bool  isEvaluated = false;



    m_depth     = 0;
    m_error     = "No listing has the variables of this procedure.";
    isEvaluated = m_context.GetDeclarations() != nullptr && Evaluate (syntax, outValue);
    outError    = isEvaluated ? std::string() : m_error;
    return isEvaluated;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::TryFindPlace
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::TryFindPlace (const PascalSyntax & syntax, PascalPlace & outPlace, std::string & outError)
{
    bool  isFound = false;



    m_depth  = 0;
    m_error  = "No listing has the variables of this procedure.";
    isFound  = m_context.GetDeclarations() != nullptr && FindPlace (syntax, outPlace);
    outError = isFound ? std::string() : m_error;
    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::TryTest
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::TryTest (const PascalSyntax & syntax, bool & outIsTrue, std::string & outError)
{
    PascalValue  value;



    if (!TryEvaluate (syntax, value, outError))
    {
        return false;
    }

    if (!IsOf (value, PascalTypes::kBoolean))
    {
        outError = std::format ("The condition is {}, not BOOLEAN.", value.GetTypeText (GetTypes()));
        return false;
    }

    outIsTrue = (value.ordinal & 1) != 0;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::IsOf
//
//  Whether an ordinal is of a type or of a subrange of it. A word that nothing
//  declares is of any.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::IsOf (const PascalValue & value, int type) const
{
    return value.kind == PascalValue::Kind::Ordinal && (value.type == PascalTypes::kUnknown || GetTypes().GetHost (value.type) == GetTypes().GetHost (type));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::IsSameType
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::IsSameType (const PascalValue & left, const PascalValue & right) const
{
    return left.type == PascalTypes::kUnknown || right.type == PascalTypes::kUnknown || GetTypes().GetHost (left.type) == GetTypes().GetHost (right.type);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::IsNumber
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::IsNumber (const PascalValue & value) const
{
    return value.kind == PascalValue::Kind::Real || value.kind == PascalValue::Kind::LongInteger || IsOf (value, PascalTypes::kInteger);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::IsText
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::IsText (const PascalValue & value)
{
    return value.kind == PascalValue::Kind::String || (value.kind == PascalValue::Kind::Ordinal && value.type == PascalTypes::kChar);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::GetText
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalExpressionEvaluator::GetText (const PascalValue & value)
{
    return (value.kind == PascalValue::Kind::String) ? value.text : std::string (1, (char) value.ordinal);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::GetReal
//
////////////////////////////////////////////////////////////////////////////////

double PascalExpressionEvaluator::GetReal (const PascalValue & value)
{
    return (value.kind == PascalValue::Kind::Real)        ? value.real
         : (value.kind == PascalValue::Kind::LongInteger) ? value.number.GetReal()
         :                                                  value.ordinal;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::GetLong
//
////////////////////////////////////////////////////////////////////////////////

PascalLongInteger PascalExpressionEvaluator::GetLong (const PascalValue & value)
{
    return (value.kind == PascalValue::Kind::LongInteger) ? value.number : PascalLongInteger (value.ordinal);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::MakeConstant
//
////////////////////////////////////////////////////////////////////////////////

PascalValue PascalExpressionEvaluator::MakeConstant (const PascalConstant & constant)
{
    switch (constant.kind)
    {
        case PascalConstant::Kind::Real:         return PascalValue::MakeReal   (constant.real);
        case PascalConstant::Kind::String:       return PascalValue::MakeString (constant.text);
        case PascalConstant::Kind::LongInteger:  return PascalValue::MakeLong   (PascalLongInteger (std::string_view (constant.text)));
        default:                                 return PascalValue::MakeOrdinal (constant.type, constant.ordinal);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::Evaluate
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::Evaluate (const PascalSyntax & syntax, PascalValue & outValue)
{
    bool  isEvaluated = false;



    if (m_depth >= kMaxDepth)
    {
        return Fail ("The expression has too many operators.");
    }

    m_depth++;
    isEvaluated = EvaluatePart (syntax, outValue);
    m_depth--;
    return isEvaluated;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::EvaluatePart
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::EvaluatePart (const PascalSyntax & syntax, PascalValue & outValue)
{
    PascalPlace  place;



    switch (syntax.kind)
    {
        case PascalSyntax::Kind::Constant:
            outValue = MakeConstant (syntax.constant);
            return true;

        case PascalSyntax::Kind::Nil:
            outValue      = {};
            outValue.kind = PascalValue::Kind::Pointer;
            return true;

        case PascalSyntax::Kind::Identifier:  return EvaluateIdentifier (syntax, outValue);
        case PascalSyntax::Kind::Call:        return EvaluateCall       (syntax, outValue);
        case PascalSyntax::Kind::Set:         return EvaluateSet        (syntax, outValue);
        case PascalSyntax::Kind::Unary:       return EvaluateUnary      (syntax, outValue);
        case PascalSyntax::Kind::Binary:      return EvaluateBinary     (syntax, outValue);
        default:                              return FindPlace (syntax, place) && Read (place, outValue);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::EvaluateIdentifier
//
//  A variable or a constant, by the scope rules of the program.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::EvaluateIdentifier (const PascalSyntax & syntax, PascalValue & outValue)
{
    const PascalDeclarations  & declarations = *m_context.GetDeclarations();
    const PascalConstant      * constant     = nullptr;
    PascalPlace                 place;



    if (!declarations.FindVariable (m_context.GetScope(), syntax.identifier).has_value())
    {
        constant = declarations.FindConstant (m_context.GetScope(), syntax.identifier);
    }

    if (constant != nullptr)
    {
        outValue = MakeConstant (*constant);
        return true;
    }

    return FindPlace (syntax, place) && Read (place, outValue);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::EvaluateSet
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::EvaluateSet (const PascalSyntax & syntax, PascalValue & outValue)
{
    PascalValue  set;



    set.kind = PascalValue::Kind::Set;

    for (const PascalSyntax & part : syntax.parts)
    {
        bool         isRange = part.kind == PascalSyntax::Kind::Range;
        PascalValue  first;
        PascalValue  last;



        if (!Evaluate (isRange ? part.parts.front() : part, first) || !Evaluate (isRange ? part.parts.back() : part, last))
        {
            return false;
        }

        if (first.kind != PascalValue::Kind::Ordinal || last.kind != PascalValue::Kind::Ordinal || !IsSameType (first, last) || !IsSameType (first, set))
        {
            return Fail ("The members of a set are ordinals of one type.");
        }

        if (first.ordinal <= last.ordinal && (first.ordinal < 0 || last.ordinal > PascalTypes::kMaxSetOrdinal))
        {
            return Fail (std::format ("The members of a set are from 0 to {}.", PascalTypes::kMaxSetOrdinal));
        }

        for (int i = first.ordinal; i <= last.ordinal; i++)
        {
            set.AddMember (i);
        }

        set.type = (first.type == PascalTypes::kUnknown) ? set.type : GetTypes().GetHost (first.type);
    }

    outValue = std::move (set);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::EvaluateUnary
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::EvaluateUnary (const PascalSyntax & syntax, PascalValue & outValue)
{
    PascalValue  operand;



    if (!Evaluate (syntax.parts.front(), operand))
    {
        return false;
    }

    if (syntax.op == PascalOperator::Not)
    {
        outValue = PascalValue::MakeOrdinal (PascalTypes::kBoolean, (operand.ordinal & 1) ^ 1);
        return IsOf (operand, PascalTypes::kBoolean) || Fail (std::format ("NOT needs a BOOLEAN value, not {}.", operand.GetTypeText (GetTypes())));
    }

    outValue = (operand.kind == PascalValue::Kind::Real)        ? PascalValue::MakeReal (-operand.real)
             : (operand.kind == PascalValue::Kind::LongInteger) ? PascalValue::MakeLong (operand.number.GetNegated())
             :                                                    PascalValue::MakeOrdinal (PascalTypes::kInteger, -operand.ordinal);
    return IsNumber (operand) || Fail (std::format ("- needs a number, not {}.", operand.GetTypeText (GetTypes())));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::EvaluateBinary
//
//  The right side of an AND or an OR isn't evaluated when the left one has the
//  result, so a condition can test a pointer for NIL and then use it.
//
//  AND and OR have both of their operands evaluated, as in a program.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::EvaluateBinary (const PascalSyntax & syntax, PascalValue & outValue)
{
    PascalValue  left;
    PascalValue  right;
    bool         isAnd = syntax.op == PascalOperator::And;
    bool         isOr  = syntax.op == PascalOperator::Or;



    if (!Evaluate (syntax.parts.front(), left))
    {
        return false;
    }

    if (IsOf (left, PascalTypes::kBoolean) && ((isAnd && (left.ordinal & 1) == 0) || (isOr && (left.ordinal & 1) != 0)))
    {
        outValue = left;
        return true;
    }

    if (!Evaluate (syntax.parts.back(), right))
    {
        return false;
    }

    switch (syntax.op)
    {
        case PascalOperator::And:
        case PascalOperator::Or:
            outValue = PascalValue::MakeOrdinal (PascalTypes::kBoolean, (isAnd ? left.ordinal & right.ordinal : left.ordinal | right.ordinal) & 1);
            return (IsOf (left, PascalTypes::kBoolean) && IsOf (right, PascalTypes::kBoolean)) ||
                   Fail (std::format ("{} needs BOOLEAN values. Put each comparison in parentheses.", PascalOperators::GetText (syntax.op)));

        case PascalOperator::In:
            outValue = PascalValue::MakeOrdinal (PascalTypes::kBoolean, right.IsMember (left.ordinal) ? 1 : 0);
            return (left.kind == PascalValue::Kind::Ordinal && right.kind == PascalValue::Kind::Set && IsSameType (left, right)) || FailTypes (syntax.op, left, right);

        case PascalOperator::Add:
        case PascalOperator::Subtract:
        case PascalOperator::Multiply:
        case PascalOperator::Divide:
        case PascalOperator::Div:
        case PascalOperator::Mod:
            return (left.kind == PascalValue::Kind::Set || right.kind == PascalValue::Kind::Set) ? Combine   (syntax.op, left, right, outValue)
                                                                                                 : Calculate (syntax.op, left, right, outValue);

        default:
            return Compare (syntax.op, left, right, outValue);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::Calculate
//
//  The p-machine's MOD is of the numbers without their signs, so it is never
//  negative.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::Calculate (PascalOperator op, const PascalValue & left, const PascalValue & right, PascalValue & outValue)
{
    bool  isReal  = left.kind == PascalValue::Kind::Real        || right.kind == PascalValue::Kind::Real || op == PascalOperator::Divide;
    bool  isLong  = left.kind == PascalValue::Kind::LongInteger || right.kind == PascalValue::Kind::LongInteger;
    bool  isWhole = op == PascalOperator::Div || op == PascalOperator::Mod;
    bool  isZero  = GetReal (right) == 0;
    int   result  = 0;



    if (!IsNumber (left) || !IsNumber (right) || (isReal && isWhole))
    {
        return FailTypes (op, left, right);
    }

    if (isZero && (isWhole || op == PascalOperator::Divide))
    {
        return Fail ("The expression divides by zero.");
    }

    if (isLong && !isReal)
    {
        return CalculateLong (op, left, right, outValue);
    }

    if (isReal)
    {
        double  l = GetReal (left);
        double  r = GetReal (right);



        outValue = PascalValue::MakeReal ((op == PascalOperator::Add) ? l + r : (op == PascalOperator::Subtract) ? l - r : (op == PascalOperator::Multiply) ? l * r : l / r);
        return true;
    }

    switch (op)
    {
        case PascalOperator::Add:       result = left.ordinal + right.ordinal;                       break;
        case PascalOperator::Subtract:  result = left.ordinal - right.ordinal;                       break;
        case PascalOperator::Multiply:  result = left.ordinal * right.ordinal;                       break;
        case PascalOperator::Div:       result = left.ordinal / right.ordinal;                       break;
        default:                        result = std::abs (left.ordinal) % std::abs (right.ordinal); break;
    }

    outValue = PascalValue::MakeOrdinal (PascalTypes::kInteger, result);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::CalculateLong
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::CalculateLong (PascalOperator op, const PascalValue & left, const PascalValue & right, PascalValue & outValue)
{
    PascalLongInteger  l = GetLong (left);
    PascalLongInteger  r = GetLong (right);



    switch (op)
    {
        case PascalOperator::Add:       outValue = PascalValue::MakeLong (l + r); break;
        case PascalOperator::Subtract:  outValue = PascalValue::MakeLong (l - r); break;
        case PascalOperator::Multiply:  outValue = PascalValue::MakeLong (l * r); break;
        case PascalOperator::Div:       outValue = PascalValue::MakeLong (l / r); break;
        default:                        return FailTypes (op, left, right);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::Combine
//
//  The union, difference, or intersection of two sets.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::Combine (PascalOperator op, const PascalValue & left, const PascalValue & right, PascalValue & outValue)
{
    PascalValue  set;
    int          count = (int) (std::max) (left.words.size(), right.words.size()) * PascalTypes::kWordBits;



    if (left.kind != right.kind || !IsSameType (left, right) || (op != PascalOperator::Add && op != PascalOperator::Subtract && op != PascalOperator::Multiply))
    {
        return FailTypes (op, left, right);
    }

    set.kind = PascalValue::Kind::Set;
    set.type = (left.type == PascalTypes::kUnknown) ? right.type : left.type;

    for (int i = 0; i < count; i++)
    {
        bool  isLeft  = left.IsMember  (i);
        bool  isRight = right.IsMember (i);



        if ((op == PascalOperator::Add) ? (isLeft || isRight) : (op == PascalOperator::Subtract) ? (isLeft && !isRight) : (isLeft && isRight))
        {
            set.AddMember (i);
        }
    }

    outValue = std::move (set);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::IsMet
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::IsMet (PascalOperator op, std::partial_ordering order)
{
    switch (op)
    {
        case PascalOperator::Equal:      return order == 0;
        case PascalOperator::NotEqual:   return order != 0;
        case PascalOperator::Less:       return order <  0;
        case PascalOperator::LessEqual:  return order <= 0;
        case PascalOperator::Greater:    return order >  0;
        default:                         return order >= 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::CompareSets
//
//  <= is whether every member of the left set is in the right one.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::CompareSets (PascalOperator op, const PascalValue & left, const PascalValue & right, PascalValue & outValue)
{
    int   count     = (int) (std::max) (left.words.size(), right.words.size()) * PascalTypes::kWordBits;
    bool  isWithin  = true;
    bool  isAround  = true;



    if (left.kind != right.kind || !IsSameType (left, right) || op == PascalOperator::Less || op == PascalOperator::Greater)
    {
        return FailTypes (op, left, right);
    }

    for (int i = 0; i < count; i++)
    {
        isWithin = isWithin && (!left.IsMember  (i) || right.IsMember (i));
        isAround = isAround && (!right.IsMember (i) || left.IsMember  (i));
    }

    outValue = PascalValue::MakeOrdinal (PascalTypes::kBoolean, ((op == PascalOperator::LessEqual)    ? isWithin
                                                               : (op == PascalOperator::GreaterEqual) ? isAround
                                                               : (op == PascalOperator::Equal)        ? isWithin && isAround
                                                               :                                        !isWithin || !isAround) ? 1 : 0);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::Compare
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::Compare (PascalOperator op, const PascalValue & left, const PascalValue & right, PascalValue & outValue)
{
    std::partial_ordering  order   = std::partial_ordering::unordered;
    bool                   isEqual = op == PascalOperator::Equal || op == PascalOperator::NotEqual;
    bool                   isReal  = left.kind == PascalValue::Kind::Real || right.kind == PascalValue::Kind::Real;
    bool                   isWhole = left.kind == PascalValue::Kind::Structure || left.kind == PascalValue::Kind::Pointer;



    if (left.kind == PascalValue::Kind::Set || right.kind == PascalValue::Kind::Set)
    {
        return CompareSets (op, left, right, outValue);
    }

    if (IsText (left) && IsText (right))
    {
        order = GetText (left).compare (GetText (right)) <=> 0;
    }
    else if (left.kind == PascalValue::Kind::Ordinal && right.kind == PascalValue::Kind::Ordinal && IsSameType (left, right))
    {
        order = left.ordinal <=> right.ordinal;
    }
    else if (IsNumber (left) && IsNumber (right))
    {
        order = isReal ? GetReal (left) <=> GetReal (right) : std::partial_ordering (GetLong (left) <=> GetLong (right));
    }
    else if (isWhole && isEqual && left.kind == right.kind && IsSameType (left, right))
    {
        order = (left.ordinal == right.ordinal && left.words == right.words) ? std::partial_ordering::equivalent : std::partial_ordering::less;
    }
    else
    {
        return FailTypes (op, left, right);
    }

    outValue = PascalValue::MakeOrdinal (PascalTypes::kBoolean, IsMet (op, order) ? 1 : 0);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::FindFunction
//
////////////////////////////////////////////////////////////////////////////////

PascalExpressionEvaluator::Function PascalExpressionEvaluator::FindFunction (const std::string & identifier)
{
    static constexpr std::pair<std::string_view, Function>  kFunctions[] =
    {
        { "ABS",    Function::Abs    }, { "CHR",  Function::Chr  }, { "EOF",   Function::Eof   }, { "EOLN", Function::Eoln },
        { "LENGTH", Function::Length }, { "ODD",  Function::Odd  }, { "ORD",   Function::Ord   }, { "PRED", Function::Pred },
        { "ROUND",  Function::Round  }, { "SQR",  Function::Sqr  }, { "SUCC",  Function::Succ  }, { "TRUNC", Function::Trunc },
    };
    auto  found = std::ranges::find (kFunctions, std::string_view (identifier), &std::pair<std::string_view, Function>::first);



    return (found != std::end (kFunctions)) ? found->second : Function::None;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::EvaluateCall
//
//  The compiler's functions that have one argument and change nothing. A call of
//  any other function would run the program.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::EvaluateCall (const PascalSyntax & syntax, PascalValue & outValue)
{
    Function     function = FindFunction (syntax.identifier);
    PascalValue  argument;
    PascalPlace  place;
    bool         isFit    = false;



    if (function == Function::None)
    {
        return Fail (std::format ("An expression can't call {}.", syntax.identifier));
    }

    if (function == Function::Eof || function == Function::Eoln)
    {
        return FindFileState (syntax, place) && Read (place, outValue);
    }

    if (syntax.parts.size() != 1)
    {
        return Fail (std::format ("{} has one argument.", syntax.identifier));
    }

    if (!Evaluate (syntax.parts.front(), argument))
    {
        return false;
    }

    bool  isOrdinal = argument.kind == PascalValue::Kind::Ordinal;
    bool  isReal    = argument.kind == PascalValue::Kind::Real;

    switch (function)
    {
        case Function::Abs:
            isFit    = IsNumber (argument);
            outValue = isReal ? PascalValue::MakeReal (std::abs (argument.real))
                     : isOrdinal ? PascalValue::MakeOrdinal (PascalTypes::kInteger, std::abs (argument.ordinal))
                     : PascalValue::MakeLong ((argument.number < PascalLongInteger()) ? argument.number.GetNegated() : argument.number);
            break;

        case Function::Sqr:
            isFit = IsNumber (argument) && Calculate (PascalOperator::Multiply, argument, argument, outValue);
            break;

        case Function::Chr:
            isFit    = IsOf (argument, PascalTypes::kInteger);
            outValue = PascalValue::MakeOrdinal (PascalTypes::kChar, argument.ordinal & UINT8_MAX);
            break;

        case Function::Ord:
            isFit    = isOrdinal || argument.kind == PascalValue::Kind::Pointer;
            outValue = PascalValue::MakeOrdinal (PascalTypes::kInteger, argument.ordinal);
            break;

        case Function::Odd:
            isFit    = IsOf (argument, PascalTypes::kInteger);
            outValue = PascalValue::MakeOrdinal (PascalTypes::kBoolean, argument.ordinal & 1);
            break;

        case Function::Pred:
        case Function::Succ:
            isFit    = isOrdinal;
            outValue = PascalValue::MakeOrdinal (argument.type, argument.ordinal + ((function == Function::Succ) ? 1 : -1));
            break;

        case Function::Length:
            isFit    = IsText (argument);
            outValue = PascalValue::MakeOrdinal (PascalTypes::kInteger, (int) GetText (argument).size());
            break;

        default:
            isFit = isReal && std::abs (argument.real) <= INT16_MAX;
            outValue = PascalValue::MakeOrdinal (PascalTypes::kInteger, isFit ? (int) ((function == Function::Round) ? std::round (argument.real) : std::trunc (argument.real)) : 0);
            break;
    }

    return isFit || Fail (std::format ("{} isn't for {}.", syntax.identifier, argument.GetTypeText (GetTypes())));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::Read
//
//  A packed value is the bits of its word.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::Read (const PascalPlace & place, PascalValue & outValue)
{
    const PascalTypes  & types  = GetTypes();
    const PascalType   & of     = types.Get (types.GetHost (place.type));
    std::vector<Word>    words;
    PascalValue          value;



    if (!m_context.TryRead (place, words) || words.empty())
    {
        return Fail ("Memory here can't be read.");
    }

    if (place.bitWidth > 0)
    {
        words[0] = (Word) ((words[0] >> place.bitOffset) & ((1 << place.bitWidth) - 1));
    }

    switch (of.kind)
    {
        case PascalType::Kind::Real:         value = PascalValue::MakeReal   (PascalValueText::GetReal (words));                                         break;
        case PascalType::Kind::LongInteger:  value = PascalValue::MakeLong   (PascalLongInteger (std::string_view (PascalValueText::Format (types, place.type, words)))); break;
        case PascalType::Kind::String:       value = PascalValue::MakeString (PascalValueText::GetChars (words, 1, (size_t) (std::min) ((int) PascalValueText::GetByte (words, 0), of.length))); break;

        case PascalType::Kind::Set:
            value.kind  = PascalValue::Kind::Set;
            value.type  = types.GetHost (of.base);
            value.words = std::move (words);
            break;

        case PascalType::Kind::Pointer:
            value      = PascalValue::MakeOrdinal (place.type, words[0]);
            value.kind = PascalValue::Kind::Pointer;
            break;

        case PascalType::Kind::Array:
        case PascalType::Kind::Record:
        case PascalType::Kind::File:
            if (PascalValueText::IsCharArray (types, place.type))
            {
                value = PascalValue::MakeString (PascalValueText::GetChars (words, 0, (size_t) (of.last - of.first + 1)));
                break;
            }

            value.kind  = PascalValue::Kind::Structure;
            value.type  = place.type;
            value.words = std::move (words);
            break;

        default:
            value = PascalValue::MakeOrdinal (place.type, words[0]);
            break;
    }

    outValue = std::move (value);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::FindPlace
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::FindPlace (const PascalSyntax & syntax, PascalPlace & outPlace)
{
    if (syntax.kind == PascalSyntax::Kind::Identifier)
    {
        return m_context.TryFindVariable (syntax.identifier, outPlace, m_error);
    }

    if (syntax.kind == PascalSyntax::Kind::Call)
    {
        return FindFileState (syntax, outPlace);
    }

    if (syntax.kind != PascalSyntax::Kind::Index && syntax.kind != PascalSyntax::Kind::Field && syntax.kind != PascalSyntax::Kind::Deref)
    {
        return Fail ("The expression isn't a variable.");
    }

    if (!FindPlace (syntax.parts.front(), outPlace))
    {
        return false;
    }

    return (syntax.kind == PascalSyntax::Kind::Index) ? FindElement (syntax, outPlace)
         : (syntax.kind == PascalSyntax::Kind::Field) ? FindField   (syntax, outPlace)
         :                                              FindTarget  (outPlace);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::FindElement
//
//  An array's element, or a string's character: 1 is the first, and 0 is the
//  byte with the length.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::FindElement (const PascalSyntax & syntax, PascalPlace & ioPlace)
{
    const PascalTypes  & types    = GetTypes();
    const PascalType   & type     = types.Get (ioPlace.type);
    bool                 isString = type.kind == PascalType::Kind::String;
    int                  first    = isString ? 0 : type.first;
    int                  last     = isString ? type.length : type.last;
    int                  index    = isString ? PascalTypes::kInteger : type.index;
    PascalValue          value;



    if (!isString && type.kind != PascalType::Kind::Array)
    {
        return Fail (std::format ("{} has no elements.", types.GetText (ioPlace.type)));
    }

    if (!Evaluate (syntax.parts.back(), value))
    {
        return false;
    }

    if (!IsOf (value, index))
    {
        return Fail (std::format ("The index is {}, not {}.", value.GetTypeText (types), types.GetText (index)));
    }

    if (value.ordinal < first || value.ordinal > last)
    {
        return Fail (std::format ("The index {} is outside {}..{}.", types.GetOrdinalText (index, value.ordinal), types.GetOrdinalText (index, first), types.GetOrdinalText (index, last)));
    }

    ioPlace = ioPlace.GetPart (isString ? PascalPart { PascalTypes::kChar, value.ordinal / PascalTypes::kCharsPerWord, (value.ordinal % PascalTypes::kCharsPerWord) * PascalTypes::kCharBits, PascalTypes::kCharBits }
                                        : types.GetElement (ioPlace.type, value.ordinal));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::FindField
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::FindField (const PascalSyntax & syntax, PascalPlace & ioPlace)
{
    const PascalType  & type        = GetTypes().Get (ioPlace.type);
    std::string         significant = PascalTokenizer::GetSignificant (syntax.identifier);
    auto                found       = std::ranges::find_if (type.fields, [&significant] (const PascalField & each) { return PascalTokenizer::GetSignificant (each.identifier) == significant; });



    if (found == type.fields.end())
    {
        return Fail (std::format ("{} has no field {}.", (type.kind == PascalType::Kind::Record && type.identifier.empty()) ? std::string ("The record") : GetTypes().GetText (ioPlace.type), syntax.identifier));
    }

    ioPlace = ioPlace.GetPart (found->part);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::FindTarget
//
//  What a pointer is to, or a file's buffer variable.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::FindTarget (PascalPlace & ioPlace)
{
    const PascalType  & type    = GetTypes().Get (ioPlace.type);
    PascalPlace         pointer = ioPlace;



    if (type.kind == PascalType::Kind::File && GetTypes().IsType (type.base))
    {
        ioPlace = ioPlace.GetPart ({ type.base, PascalTypes::kFileBufferStart, 0, 0 });
        return true;
    }

    if (type.kind != PascalType::Kind::Pointer)
    {
        return Fail (std::format ("{} isn't a pointer.", GetTypes().GetText (ioPlace.type)));
    }

    return m_context.TryDeref (pointer, ioPlace, m_error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionEvaluator::FindFileState
//
////////////////////////////////////////////////////////////////////////////////

bool PascalExpressionEvaluator::FindFileState (const PascalSyntax & syntax, PascalPlace & outPlace)
{
    Function  function = FindFunction (syntax.identifier);
    int       word     = (function == Function::Eof) ? PascalValueText::kFileEof : PascalValueText::kFileEoln;



    if ((function != Function::Eof && function != Function::Eoln) || syntax.parts.size() != 1)
    {
        return Fail (std::format ("{} isn't a variable.", syntax.identifier));
    }

    if (!FindPlace (syntax.parts.front(), outPlace))
    {
        return false;
    }

    if (GetTypes().Get (outPlace.type).kind != PascalType::Kind::File)
    {
        return Fail (std::format ("{} needs a file.", syntax.identifier));
    }

    outPlace = outPlace.GetPart ({ PascalTypes::kBoolean, word, 0, 0 });
    return true;
}
