#include "Pch.h"

#include "Ca65ExprAnalyzer.h"
#include "Ca65Segments.h"
#include "Ca65SymbolTable.h"
#include "Ca65UnnamedLabels.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprSummary::IsConstant
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65ExprSummary::IsConstant() const
{
    bool  isConstant = isLinear;



    for (const std::pair<const int, int> & entry : segments)
    {
        isConstant = isConstant && entry.second == 0;
    }

    for (const std::pair<const Ca65Symbol * const, int> & entry : symbols)
    {
        isConstant = isConstant && entry.second == 0;
    }

    return isConstant;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprAnalyzer::Ca65ExprAnalyzer
//
////////////////////////////////////////////////////////////////////////////////

Ca65ExprAnalyzer::Ca65ExprAnalyzer (
    const Ca65Segments      & segments,
    const Ca65SymbolTable   & symbols,
    const Ca65UnnamedLabels & labels) :
    m_segments (segments),
    m_symbols  (symbols),
    m_labels   (labels)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprAnalyzer::Analyze
//
//  Once segments and symbols have canceled out, the size left is the largest of
//  the ones that remain, or of the value.
//
////////////////////////////////////////////////////////////////////////////////

Ca65ExprSummary Ca65ExprAnalyzer::Analyze (const Ca65Expr & expr) const
{
    StudyPath        path;
    Ca65ExprSummary  summary = Study (expr, path);



    if (summary.IsConstant())
    {
        summary.addressSize = std::max (summary.addressSize, Ca65Expr::GetConstantSize (summary.value));
    }
    else if (summary.isLinear)
    {
        summary.addressSize = Ca65AddressSize::Unknown;

        for (const std::pair<const int, int> & entry : summary.segments)
        {
            if (entry.second != 0)
            {
                summary.addressSize = std::max (summary.addressSize, m_segments.Get (entry.first).addressSize);
            }
        }

        for (const std::pair<const Ca65Symbol * const, int> & entry : summary.symbols)
        {
            if (entry.second != 0)
            {
                summary.addressSize = std::max (summary.addressSize, entry.first->addressSize);
            }
        }
    }

    return summary;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprAnalyzer::TryGetConstant
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65ExprAnalyzer::TryGetConstant (const Ca65Expr & expr, int32_t & value) const
{
    Ca65ExprSummary  summary    = Analyze (expr);
    bool             isConstant = summary.IsConstant();



    if (isConstant)
    {
        value = summary.value;
    }

    return isConstant;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprAnalyzer::IsCircular
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65ExprAnalyzer::IsCircular (const Ca65Symbol & symbol) const
{
    StudyPath  path;



    if (symbol.value == nullptr || m_studied.contains (&symbol))
    {
        return false;
    }

    path.symbols.push_back (&symbol);

    return Study (*symbol.value, path).circular == &symbol;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprAnalyzer::Study
//
//  An expression nested past the limit has no value.
//
////////////////////////////////////////////////////////////////////////////////

Ca65ExprSummary Ca65ExprAnalyzer::Study (const Ca65Expr & expr, StudyPath & path) const
{
    Ca65ExprSummary  summary;



    if (path.depth >= Ca65Expr::kMaxDepth)
    {
        summary.isLinear  = false;
        summary.isTooDeep = true;
    }
    else
    {
        path.depth++;
        summary = StudyNode (expr, path);
        path.depth--;
    }

    return summary;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprAnalyzer::StudyNode
//
////////////////////////////////////////////////////////////////////////////////

Ca65ExprSummary Ca65ExprAnalyzer::StudyNode (const Ca65Expr & expr, StudyPath & path) const
{
    Ca65ExprSummary  summary;
    Ca65Expr::Ptr    label;



    if (expr.op == Ca65ExprOp::Literal)
    {
        summary.value       = expr.value;
        summary.addressSize = Ca65Expr::GetConstantSize (expr.value);
    }
    else if (expr.op == Ca65ExprOp::Symbol)
    {
        summary = StudySymbol (expr, path);
    }
    else if (expr.op == Ca65ExprOp::Segment)
    {
        summary.segments[expr.value] = 1;
        summary.addressSize          = m_segments.Get (expr.value).addressSize;
    }
    else if (expr.op == Ca65ExprOp::UnnamedLabel)
    {
        label            = m_labels.Resolve (expr.value);
        summary.isLinear = label != nullptr;

        if (label != nullptr)
        {
            summary = Study (*label, path);
        }
    }
    else if (Ca65Expr::IsUnary (expr.op))
    {
        summary = StudyUnary (expr, path);
    }
    else if (expr.op == Ca65ExprOp::BoolAnd || expr.op == Ca65ExprOp::BoolOr)
    {
        summary = StudyLogical (expr, path);
    }
    else
    {
        summary = StudyBinary (expr, path);
    }

    return summary;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprAnalyzer::StudySymbol
//
//  A symbol that is not defined yet has no size, unless an enclosing scope has
//  a symbol with the same name. ca65 takes the size from that one, because the
//  reference means that symbol if this scope never defines its version.
//
////////////////////////////////////////////////////////////////////////////////

Ca65ExprSummary Ca65ExprAnalyzer::StudySymbol (const Ca65Expr & expr, StudyPath & path) const
{
    const Ca65Symbol  & symbol = expr.symbol->Resolve();
    const Ca65Symbol  * outer  = nullptr;
    Ca65ExprSummary     summary;
    bool                isOpen = std::ranges::find (path.symbols, &symbol) != path.symbols.end();



    if (isOpen)
    {
        summary.isLinear = false;
        summary.circular = &symbol;
    }
    else if (symbol.value != nullptr)
    {
        if (m_studied.contains (&symbol))
        {
            summary = m_studied.at (&symbol);
        }
        else
        {
            path.symbols.push_back (&symbol);
            summary = Study (*symbol.value, path);
            path.symbols.pop_back();
        }

        if (summary.isLinear && summary.symbols.empty())
        {
            m_studied[&symbol] = summary;
        }

        if (symbol.addressSize != Ca65AddressSize::Unknown)
        {
            summary.addressSize = std::min (summary.addressSize, symbol.addressSize);
        }
    }
    else if (symbol.isImported)
    {
        summary.symbols[&symbol] = 1;
        summary.addressSize      = symbol.addressSize;
    }
    else
    {
        summary.isLinear    = false;
        summary.addressSize = symbol.addressSize;

        if (symbol.addressSize == Ca65AddressSize::Unknown && symbol.scope != nullptr &&
            symbol.scope->parent != nullptr && symbol.scope == &m_symbols.GetCurrent())
        {
            outer = m_symbols.FindUpward (*symbol.scope->parent, symbol.name);

            if (outer != nullptr)
            {
                summary.addressSize = outer->addressSize;
            }
        }
    }

    return summary;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprAnalyzer::StudyUnary
//
////////////////////////////////////////////////////////////////////////////////

Ca65ExprSummary Ca65ExprAnalyzer::StudyUnary (const Ca65Expr & expr, StudyPath & path) const
{
    Ca65ExprSummary  summary = Study (*expr.left, path);
    Ca65ExprSummary  negated;



    if (expr.op == Ca65ExprOp::Negate && summary.isLinear)
    {
        negated.addressSize = summary.addressSize;
        AddScaled (negated, summary, -1);
        summary = negated;
    }
    else if (summary.IsConstant())
    {
        summary.value = Ca65Expr::ApplyUnary (expr.op, summary.value);
    }
    else
    {
        summary.isLinear = false;
    }

    switch (expr.op)
    {
        case Ca65ExprOp::BoolNot:
        case Ca65ExprOp::Byte0:
        case Ca65ExprOp::Byte1:
        case Ca65ExprOp::Byte2:
            summary.addressSize = Ca65AddressSize::ZeroPage;
            break;

        case Ca65ExprOp::Word0:
        case Ca65ExprOp::Word1:
            summary.addressSize = Ca65AddressSize::Absolute;
            break;

        default:
            break;
    }

    return summary;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprAnalyzer::StudyLogical
//
//  The right side is not read when the left side is enough for the result.
//
////////////////////////////////////////////////////////////////////////////////

Ca65ExprSummary Ca65ExprAnalyzer::StudyLogical (const Ca65Expr & expr, StudyPath & path) const
{
    Ca65ExprSummary  summary   = Study (*expr.left, path);
    bool             isAnd     = expr.op == Ca65ExprOp::BoolAnd;
    bool             isDecided = summary.IsConstant() && (summary.value != 0) != isAnd;



    if (isDecided)
    {
        summary.value = isAnd ? 0 : 1;
    }
    else if (summary.IsConstant())
    {
        summary = Study (*expr.right, path);

        if (summary.IsConstant())
        {
            summary.value = summary.value != 0;
        }
        else
        {
            summary.isLinear = false;
        }
    }
    else
    {
        summary.isLinear = false;
    }

    summary.addressSize = Ca65AddressSize::ZeroPage;

    return summary;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprAnalyzer::StudyBinary
//
////////////////////////////////////////////////////////////////////////////////

Ca65ExprSummary Ca65ExprAnalyzer::StudyBinary (const Ca65Expr & expr, StudyPath & path) const
{
    Ca65ExprSummary  summary         = Study (*expr.left, path);
    Ca65ExprSummary  right           = Study (*expr.right, path);
    Ca65ExprSummary  scaled;
    bool             isLeftConstant  = summary.IsConstant();
    bool             isRightConstant = right.IsConstant();
    bool             areLinear       = summary.isLinear && right.isLinear;
    bool             isSum           = expr.op == Ca65ExprOp::Add || expr.op == Ca65ExprOp::Subtract;
    bool             isProduct       = expr.op == Ca65ExprOp::Multiply;
    bool             isComparison    = (expr.op >= Ca65ExprOp::Equal && expr.op <= Ca65ExprOp::GreaterEqual) ||
                                       expr.op == Ca65ExprOp::BoolXor;



    if (isSum && areLinear)
    {
        AddScaled  (summary, right, expr.op == Ca65ExprOp::Add ? 1 : -1);
        MergeSizes (expr.op, isLeftConstant, isRightConstant, summary, right);
    }
    else if (isProduct && areLinear && (isLeftConstant || isRightConstant))
    {
        AddScaled  (scaled, isLeftConstant ? right : summary, isLeftConstant ? summary.value : right.value);
        MergeSizes (expr.op, isLeftConstant, isRightConstant, summary, right);
        scaled.addressSize = summary.addressSize;
        summary            = scaled;
    }
    else if (isLeftConstant && isRightConstant)
    {
        summary.dividesByZero = !Ca65Expr::TryApplyBinary (expr.op, summary.value, right.value, summary.value);
        summary.isLinear      = !summary.dividesByZero;
    }
    else
    {
        MergeSizes (expr.op, isLeftConstant, isRightConstant, summary, right);
        summary.isLinear = false;
    }

    if (isComparison)
    {
        summary.addressSize = Ca65AddressSize::ZeroPage;
    }

    MergeFaults (summary, right);

    return summary;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprAnalyzer::AddScaled
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ExprAnalyzer::AddScaled (Ca65ExprSummary & left, const Ca65ExprSummary & right, int scale)
{
    left.value = (int32_t) ((uint32_t) left.value + (uint32_t) right.value * (uint32_t) scale);

    for (const std::pair<const int, int> & entry : right.segments)
    {
        left.segments[entry.first] += entry.second * scale;
    }

    for (const std::pair<const Ca65Symbol * const, int> & entry : right.symbols)
    {
        left.symbols[entry.first] += entry.second * scale;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprAnalyzer::MergeSizes
//
//  The larger size, except that & with a constant takes the smaller: label &
//  $FF fits in zero page.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ExprAnalyzer::MergeSizes (
    Ca65ExprOp              op,
    bool                    isLeftConstant,
    bool                    isRightConstant,
    Ca65ExprSummary       & left,
    const Ca65ExprSummary & right)
{
    Ca65AddressSize  constant  = isLeftConstant ? left.addressSize  : right.addressSize;
    Ca65AddressSize  other     = isLeftConstant ? right.addressSize : left.addressSize;
    bool             isUnknown = (left.addressSize  == Ca65AddressSize::Unknown && !left.isLinear) ||
                                 (right.addressSize == Ca65AddressSize::Unknown && !right.isLinear);



    if (op == Ca65ExprOp::And && (isLeftConstant || isRightConstant))
    {
        left.addressSize = other == Ca65AddressSize::Unknown ? constant : std::min (constant, other);
    }
    else if (isUnknown)
    {
        left.addressSize = Ca65AddressSize::Unknown;
    }
    else
    {
        left.addressSize = std::max (left.addressSize, right.addressSize);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprAnalyzer::MergeFaults
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ExprAnalyzer::MergeFaults (Ca65ExprSummary & left, const Ca65ExprSummary & right)
{
    left.dividesByZero = left.dividesByZero || right.dividesByZero;
    left.isTooDeep     = left.isTooDeep || right.isTooDeep;
    left.circular      = left.circular != nullptr ? left.circular : right.circular;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprAnalyzer::TryEvaluate
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65ExprAnalyzer::TryEvaluate (
    const Ca65Expr            & expr,
    std::span<const uint32_t>   segmentAddresses,
    int32_t                   & value) const
{
    return TryEvaluateNode (expr, segmentAddresses, 0, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprAnalyzer::AddSegments
//
//  The value of a studied symbol once every segment has an address.
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65ExprAnalyzer::AddSegments (const Ca65ExprSummary & summary, std::span<const uint32_t> segmentAddresses)
{
    uint32_t  value = (uint32_t) summary.value;



    for (const std::pair<const int, int> & entry : summary.segments)
    {
        value += segmentAddresses[(size_t) entry.first] * (uint32_t) entry.second;
    }

    return (int32_t) value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprAnalyzer::TryEvaluateNode
//
//  An imported symbol is worth zero here. Each use of one has been reported
//  already.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65ExprAnalyzer::TryEvaluateNode (
    const Ca65Expr            & expr,
    std::span<const uint32_t>   segmentAddresses,
    int                         depth,
    int32_t                   & value) const
{
    const Ca65Symbol  * symbol  = nullptr;
    Ca65Expr::Ptr       label;
    int32_t             left    = 0;
    int32_t             right   = 0;
    bool                isKnown = depth < Ca65Expr::kMaxDepth;



    if (!isKnown)
    {
        return false;
    }

    switch (expr.op)
    {
        case Ca65ExprOp::Literal:
            value = expr.value;
            break;

        case Ca65ExprOp::Segment:
            value = (int32_t) segmentAddresses[(size_t) expr.value];
            break;

        case Ca65ExprOp::Symbol:
            symbol = &expr.symbol->Resolve();
            value  = 0;

            if (m_studied.contains (symbol))
            {
                value = AddSegments (m_studied.at (symbol), segmentAddresses);
            }
            else
            {
                isKnown = symbol->value != nullptr ? TryEvaluateNode (*symbol->value, segmentAddresses, depth + 1, value)
                                                   : symbol->isImported;
            }

            break;

        case Ca65ExprOp::UnnamedLabel:
            label   = m_labels.Resolve (expr.value);
            isKnown = label != nullptr && TryEvaluateNode (*label, segmentAddresses, depth + 1, value);
            break;

        default:
            isKnown = TryEvaluateNode (*expr.left, segmentAddresses, depth + 1, left);

            if (Ca65Expr::IsUnary (expr.op))
            {
                value = Ca65Expr::ApplyUnary (expr.op, left);
            }
            else
            {
                isKnown = isKnown && TryEvaluateNode (*expr.right, segmentAddresses, depth + 1, right) &&
                          Ca65Expr::TryApplyBinary (expr.op, left, right, value);
            }

            break;
    }

    return isKnown;
}
