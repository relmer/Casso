#include "Pch.h"

#include "Cc65/Ld65Evaluator.h"
#include "Cc65/Cc65ExprOp.h"
#include "Cc65/Ld65Program.h"



//  An expression can refer to a symbol whose expression refers to another, so
//  the depth over all of them is limited.
static constexpr int     kMaxDepth     = 1500;
static constexpr size_t  kMaxBankNodes = 10000;





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator::Ld65Evaluator
//
////////////////////////////////////////////////////////////////////////////////

Ld65Evaluator::Ld65Evaluator (Ld65Program & program) :
    m_program (program)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator::IsConst
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65Evaluator::IsConst (size_t module, int32_t expr)
{
    Start();

    return IsNodeConst (module, expr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator::Evaluate
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ld65Evaluator::Evaluate (size_t module, int32_t expr)
{
    Start();

    return EvaluateNode (module, expr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator::EvaluateDefinition
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ld65Evaluator::EvaluateDefinition (const Ld65Definition & definition)
{
    return definition.expr == Cc65ExprNode::kNone ? definition.value : Evaluate (definition.module, definition.expr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator::GetSegment
//
////////////////////////////////////////////////////////////////////////////////

size_t Ld65Evaluator::GetSegment (size_t module, int32_t expr)
{
    SegmentUse  use;



    Start();
    FindSegment (module, expr, use);

    return use.isComplex ? Ld65Segment::kNoSegment : use.segment;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator::Start
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Evaluator::Start()
{
    m_problem.clear();
    m_depth = 0;
    m_visit++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator::SetProblem
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Evaluator::SetProblem (const std::string & problem)
{
    if (m_problem.empty())
    {
        m_problem = problem;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator::IsNodeConst
//
//  && and || skip a right operand that has no effect.
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65Evaluator::IsNodeConst (size_t module, int32_t expr)
{
    static const Cc65ExprNode  s_kNone    = { Cc65Format::kExprLiteral };
    const Ld65Module         & owner      = m_program.modules[module];
    const Cc65ExprNode       & node       = expr != Cc65ExprNode::kNone ? owner.object->exprs[(size_t) expr] : s_kNone;
    bool                       isConst    = false;
    bool                       leftValue  = false;
    size_t                     segment    = 0;



    m_depth++;

    if (m_depth > kMaxDepth)
    {
        SetProblem ("The expression is too deep");
    }
    else if (node.op == Cc65Format::kExprLiteral)
    {
        isConst = true;
    }
    else if (node.op == Cc65Format::kExprSymbol)
    {
        isConst = IsSymbolConst (m_program.symbols.GetSymbol (owner.symbols[node.number]));
    }
    else if (node.op == Cc65Format::kExprSection || node.op == Cc65Format::kExprSegment)
    {
        segment = node.op == Cc65Format::kExprSection ? owner.sections[node.number].segment : node.number;
        isConst = m_program.segments[segment].area != Ld65Segment::kNoArea;
    }
    else if (node.op == Cc65Format::kExprMemArea)
    {
        isConst = m_program.areas[node.number].isPlaced;
    }
    else if (node.op == Cc65ExprOp::kBank)
    {
        isConst = IsBankConst (module, node.left);
    }
    else if (node.op == Cc65ExprOp::kBoolAnd || node.op == Cc65ExprOp::kBoolOr)
    {
        isConst   = IsNodeConst (module, node.left);
        leftValue = isConst && EvaluateNode (module, node.left) != 0;
        isConst   = isConst && (leftValue == (node.op == Cc65ExprOp::kBoolOr) || IsNodeConst (module, node.right));
    }
    else
    {
        isConst = IsNodeConst (module, node.left) && IsNodeConst (module, node.right);
    }

    m_depth--;

    return isConst;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator::IsSymbolConst
//
//  The answer is saved, since many expressions can refer to one symbol.
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65Evaluator::IsSymbolConst (Ld65Symbol & symbol)
{
    if (symbol.isEvaluated)
    {
        SetProblem (std::format ("The value of \"{}\" depends on itself", symbol.name));
    }
    else if (!symbol.isConst && symbol.IsDefined() && symbol.visit != m_visit)
    {
        const Ld65Definition & definition = symbol.definitions.front();

        symbol.isEvaluated = true;
        symbol.isConst     = definition.expr == Cc65ExprNode::kNone || IsNodeConst (definition.module, definition.expr);
        symbol.isEvaluated = false;
        symbol.visit       = m_visit;
    }

    return symbol.isConst;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator::IsBankConst
//
////////////////////////////////////////////////////////////////////////////////

bool Ld65Evaluator::IsBankConst (size_t module, int32_t operand)
{
    SegmentUse  use;
    bool        isConst = false;
    size_t      area    = Ld65Segment::kNoArea;
    int32_t     bank    = Cc65ExprNode::kNone;



    FindSegment (module, operand, use);

    if (!use.isComplex && use.segment < m_program.segments.size())
    {
        area = m_program.segments[use.segment].area;
    }

    if (area != Ld65Segment::kNoArea)
    {
        bank    = m_program.areas[area].source->bank;
        isConst = bank != Cc65ExprNode::kNone && IsNodeConst (Ld65Program::kLinkerModule, bank);
    }

    return isConst;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator::EvaluateNode
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ld65Evaluator::EvaluateNode (size_t module, int32_t expr)
{
    int32_t  value = 0;



    m_depth++;

    if (m_depth > kMaxDepth)
    {
        SetProblem ("The expression is too deep");
    }
    else if (expr != Cc65ExprNode::kNone)
    {
        const Cc65ExprNode & node = m_program.modules[module].object->exprs[(size_t) expr];

        if ((node.op & Cc65Format::kExprTypeMask) == Cc65Format::kExprLeaf)
        {
            value = EvaluateLeaf (module, node);
        }
        else if ((node.op & Cc65Format::kExprTypeMask) == Cc65Format::kExprUnary)
        {
            value = EvaluateUnary (module, node);
        }
        else
        {
            value = EvaluateBinary (module, node);
        }
    }

    m_depth--;

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator::EvaluateSymbol
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ld65Evaluator::EvaluateSymbol (Ld65Symbol & symbol)
{
    int32_t  value = symbol.value;



    if (symbol.isEvaluated)
    {
        SetProblem (std::format ("The value of \"{}\" depends on itself", symbol.name));
    }
    else if (!symbol.IsDefined())
    {
        SetProblem (std::format ("The symbol \"{}\" is not defined", symbol.name));
    }
    else if (!symbol.hasValue)
    {
        const Ld65Definition & definition = symbol.definitions.front();

        symbol.isEvaluated = true;
        value              = definition.expr == Cc65ExprNode::kNone ? definition.value : EvaluateNode (definition.module, definition.expr);
        symbol.isEvaluated = false;
        symbol.value       = value;
        symbol.hasValue    = m_isPlaced || symbol.isConst;
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator::EvaluateLeaf
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ld65Evaluator::EvaluateLeaf (size_t module, const Cc65ExprNode & node)
{
    const Ld65Module  & owner = m_program.modules[module];
    int32_t             value = 0;



    if (node.op == Cc65Format::kExprLiteral)
    {
        value = node.value;
    }
    else if (node.op == Cc65Format::kExprSymbol)
    {
        value = EvaluateSymbol (m_program.symbols.GetSymbol (owner.symbols[node.number]));
    }
    else if (node.op == Cc65Format::kExprSection)
    {
        const Ld65Section & section = owner.sections[node.number];

        value = (int32_t) (m_program.segments[section.segment].address + section.offset);
    }
    else if (node.op == Cc65Format::kExprSegment)
    {
        value = (int32_t) m_program.segments[node.number].address;
    }
    else if (node.op == Cc65Format::kExprMemArea)
    {
        value = (int32_t) m_program.areas[node.number].start;
    }
    else
    {
        SetProblem ("The object file has an unknown expression");
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator::EvaluateUnary
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ld65Evaluator::EvaluateUnary (size_t module, const Cc65ExprNode & node)
{
    constexpr uint32_t  kByteMask  = 0xFF;
    constexpr uint32_t  kWordMask  = 0xFFFF;
    constexpr uint32_t  kFarMask   = 0xFFFFFF;
    constexpr int       kByteShift = 8;
    constexpr int       kWordShift = 16;
    constexpr int       kTopShift  = 24;
    uint32_t            operand    = node.op != Cc65ExprOp::kBank ? (uint32_t) EvaluateNode (module, node.left) : 0;
    uint32_t            value      = 0;



    switch (node.op)
    {
    case Cc65ExprOp::kNegate:       value = 0 - operand;                               break;
    case Cc65ExprOp::kNot:          value = ~operand;                                  break;
    case Cc65ExprOp::kBoolNot:      value = operand == 0;                              break;
    case Cc65ExprOp::kBank:         value = (uint32_t) EvaluateBank (module, node.left); break;
    case Cc65ExprOp::kByte0:        value = operand & kByteMask;                       break;
    case Cc65ExprOp::kByte1:        value = (operand >> kByteShift) & kByteMask;       break;
    case Cc65ExprOp::kByte2:        value = (operand >> kWordShift) & kByteMask;       break;
    case Cc65ExprOp::kByte3:        value = operand >> kTopShift;                      break;
    case Cc65ExprOp::kWord0:        value = operand & kWordMask;                       break;
    case Cc65ExprOp::kWord1:        value = operand >> kWordShift;                     break;
    case Cc65ExprOp::kFarAddress:   value = operand & kFarMask;                        break;
    case Cc65ExprOp::kDword:        value = operand;                                   break;
    case Cc65ExprOp::kNearAddress:  value = operand & kWordMask;                       break;

    case Cc65ExprOp::kSwap:
        value = ((operand >> kByteShift) & kByteMask) | ((operand & kByteMask) << kByteShift);
        break;

    default:
        SetProblem ("The object file has an unknown expression");
        break;
    }

    return (int32_t) value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator::EvaluateBinary
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ld65Evaluator::EvaluateBinary (size_t module, const Cc65ExprNode & node)
{
    int32_t  left      = EvaluateNode (module, node.left);
    bool     isDivide  = node.op == Cc65ExprOp::kDivide || node.op == Cc65ExprOp::kModulo;
    bool     isSkipped = (node.op == Cc65ExprOp::kBoolAnd && left == 0) || (node.op == Cc65ExprOp::kBoolOr && left != 0);
    int32_t  right     = isSkipped ? 0 : EvaluateNode (module, node.right);
    int32_t  value     = 0;



    if (isDivide && right == 0)
    {
        SetProblem ("Division by zero");
    }
    else if (node.op < Cc65ExprOp::kAdd || node.op > Cc65ExprOp::kMin)
    {
        SetProblem ("The object file has an unknown expression");
    }
    else
    {
        value = Compute (node.op, left, right);
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator::Compute
//
//  32-bit signed arithmetic that wraps. The caller checks for a division by
//  zero.
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ld65Evaluator::Compute (Byte op, int32_t left, int32_t right)
{
    constexpr uint32_t  kShiftMask = 31;
    uint32_t            shift      = (uint32_t) right & kShiftMask;
    int32_t             value      = 0;



    switch (op)
    {
    case Cc65ExprOp::kAdd:           value = (int32_t) ((uint32_t) left + (uint32_t) right);  break;
    case Cc65ExprOp::kSubtract:      value = (int32_t) ((uint32_t) left - (uint32_t) right);  break;
    case Cc65ExprOp::kMultiply:      value = (int32_t) ((uint32_t) left * (uint32_t) right);  break;
    case Cc65ExprOp::kDivide:        value = (int32_t) ((int64_t) left / right);              break;
    case Cc65ExprOp::kModulo:        value = (int32_t) ((int64_t) left % right);              break;
    case Cc65ExprOp::kOr:            value = left | right;                                    break;
    case Cc65ExprOp::kXor:           value = left ^ right;                                    break;
    case Cc65ExprOp::kAnd:           value = left & right;                                    break;
    case Cc65ExprOp::kShiftLeft:     value = (int32_t) ((uint32_t) left << shift);            break;
    case Cc65ExprOp::kShiftRight:    value = left >> shift;                                   break;
    case Cc65ExprOp::kEqual:         value = left == right;                                   break;
    case Cc65ExprOp::kNotEqual:      value = left != right;                                   break;
    case Cc65ExprOp::kLess:          value = left <  right;                                   break;
    case Cc65ExprOp::kGreater:       value = left >  right;                                   break;
    case Cc65ExprOp::kLessEqual:     value = left <= right;                                   break;
    case Cc65ExprOp::kGreaterEqual:  value = left >= right;                                   break;
    case Cc65ExprOp::kBoolAnd:       value = left != 0 && right != 0;                         break;
    case Cc65ExprOp::kBoolOr:        value = left != 0 || right != 0;                         break;
    case Cc65ExprOp::kBoolXor:       value = (left != 0) != (right != 0);                     break;
    case Cc65ExprOp::kMax:           value = std::max (left, right);                          break;
    case Cc65ExprOp::kMin:           value = std::min (left, right);                          break;
    default:                                                                                  break;
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator::EvaluateBank
//
//  The BANK attribute of the memory area the operand is in.
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ld65Evaluator::EvaluateBank (size_t module, int32_t operand)
{
    SegmentUse  use;
    size_t      area  = Ld65Segment::kNoArea;
    int32_t     value = 0;



    FindSegment (module, operand, use);

    if (!use.isComplex && use.segment < m_program.segments.size())
    {
        area = m_program.segments[use.segment].area;
    }

    if (use.isComplex)
    {
        SetProblem ("The argument of .BANK is too complex");
    }
    else if (use.segment == SIZE_MAX)
    {
        SetProblem ("The argument of .BANK is not an address in a segment");
    }
    else if (area == Ld65Segment::kNoArea)
    {
        SetProblem (std::format (".BANK is used on the segment \"{}\", which is not in a memory area", m_program.segments[use.segment].name));
    }
    else if (m_program.areas[area].source->bank == Cc65ExprNode::kNone)
    {
        SetProblem (std::format (".BANK is used on the memory area \"{}\", which has no BANK attribute", m_program.areas[area].source->name));
    }
    else
    {
        value = EvaluateNode (Ld65Program::kLinkerModule, m_program.areas[area].source->bank);
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator::FindSegment
//
//  Sums and differences with one address are not too complex.
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Evaluator::FindSegment (size_t module, int32_t expr, SegmentUse & use)
{
    static const Cc65ExprNode  s_kNone = { Cc65Format::kExprLiteral };
    const Ld65Module         & owner   = m_program.modules[module];
    const Cc65ExprNode       & node    = expr != Cc65ExprNode::kNone ? owner.object->exprs[(size_t) expr] : s_kNone;



    m_depth++;
    use.nodeCount++;

    if (m_depth > kMaxDepth || use.nodeCount > kMaxBankNodes || use.isComplex)
    {
        use.isComplex = true;
    }
    else if (node.op == Cc65Format::kExprSymbol)
    {
        Ld65Symbol & symbol = m_program.symbols.GetSymbol (owner.symbols[node.number]);

        if (symbol.isEvaluated)
        {
            SetProblem (std::format ("The value of \"{}\" depends on itself", symbol.name));
        }
        else if (symbol.IsDefined())
        {
            symbol.isEvaluated = true;
            FindSegment (symbol.definitions.front().module, symbol.definitions.front().expr, use);
            symbol.isEvaluated = false;
        }
    }
    else if (node.op == Cc65Format::kExprSection || node.op == Cc65Format::kExprSegment)
    {
        use.isComplex = use.segment != SIZE_MAX;
        use.segment   = node.op == Cc65Format::kExprSection ? owner.sections[node.number].segment : node.number;
    }
    else if (node.op == Cc65ExprOp::kAdd || node.op == Cc65ExprOp::kSubtract)
    {
        FindSegment (module, node.left,  use);
        FindSegment (module, node.right, use);
    }
    else if (node.op != Cc65Format::kExprLiteral)
    {
        use.isComplex = true;
    }

    m_depth--;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator::DescribeSymbols
//
////////////////////////////////////////////////////////////////////////////////

std::string Ld65Evaluator::DescribeSymbols (size_t module, int32_t expr, bool isUndefinedOnly) const
{
    std::vector<std::string>  names;
    std::string               text;



    CollectSymbols (module, expr, isUndefinedOnly, names);

    for (const std::string & name : names)
    {
        text += (text.empty() ? "" : ", ") + name;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator::CollectSymbols
//
////////////////////////////////////////////////////////////////////////////////

void Ld65Evaluator::CollectSymbols (size_t module, int32_t expr, bool isUndefinedOnly, std::vector<std::string> & names) const
{
    if (expr != Cc65ExprNode::kNone)
    {
        const Ld65Module    & owner = m_program.modules[module];
        const Cc65ExprNode  & node  = owner.object->exprs[(size_t) expr];

        if (node.op == Cc65Format::kExprSymbol)
        {
            const Ld65Symbol & symbol = m_program.symbols.GetSymbol (owner.symbols[node.number]);

            if (!(isUndefinedOnly && symbol.IsDefined()) && std::ranges::find (names, symbol.name) == names.end())
            {
                names.push_back (symbol.name);
            }
        }

        CollectSymbols (module, node.left,  isUndefinedOnly, names);
        CollectSymbols (module, node.right, isUndefinedOnly, names);
    }
}
