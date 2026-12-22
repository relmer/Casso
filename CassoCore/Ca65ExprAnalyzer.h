#pragma once

#include "Ca65Expr.h"





class Ca65Segments;
class Ca65SymbolTable;
class Ca65UnnamedLabels;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprSummary
//
//  What is known about an expression at one point in the source.
//
////////////////////////////////////////////////////////////////////////////////

struct Ca65ExprSummary
{
    bool                                 isLinear      = true;   // a value plus segments and symbols
    int32_t                              value         = 0;
    Ca65AddressSize                      addressSize   = Ca65AddressSize::Unknown;
    std::map<int, int>                   segments;   // how many times each segment is added
    std::map<const Ca65Symbol *, int>    symbols;   // the same for imported symbols
    const Ca65Symbol                   * circular      = nullptr;
    bool                                 dividesByZero = false;
    bool                                 isTooDeep     = false;

    bool  IsConstant() const;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprAnalyzer
//
//  Finds an expression's value and address size as ca65 does: from what the
//  source has defined so far.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65ExprAnalyzer
{
public:
    Ca65ExprAnalyzer (const Ca65Segments      & segments,
                      const Ca65SymbolTable   & symbols,
                      const Ca65UnnamedLabels & labels);

    Ca65ExprSummary  Analyze          (const Ca65Expr & expr) const;
    bool             TryGetConstant   (const Ca65Expr & expr, int32_t & value) const;

    //  The value once every segment has an address. False when the expression
    //  divides by zero or has no value.
    bool             TryEvaluate      (const Ca65Expr & expr, std::span<const uint32_t> segmentAddresses, int32_t & value) const;

    //  True when the symbol's value is defined in terms of the symbol.
    bool             IsCircular       (const Ca65Symbol & symbol) const;

private:
    struct StudyPath
    {
        std::vector<const Ca65Symbol *>  symbols;
        int                              depth = 0;
    };

    Ca65ExprSummary  Study            (const Ca65Expr & expr, StudyPath & path) const;
    Ca65ExprSummary  StudyNode        (const Ca65Expr & expr, StudyPath & path) const;
    Ca65ExprSummary  StudySymbol      (const Ca65Expr & expr, StudyPath & path) const;
    Ca65ExprSummary  StudyUnary       (const Ca65Expr & expr, StudyPath & path) const;
    Ca65ExprSummary  StudyBinary      (const Ca65Expr & expr, StudyPath & path) const;
    Ca65ExprSummary  StudyLogical     (const Ca65Expr & expr, StudyPath & path) const;

    bool             TryEvaluateNode  (const Ca65Expr            & expr,
                                       std::span<const uint32_t>   segmentAddresses,
                                       int                         depth,
                                       int32_t                   & value) const;

    static int32_t  AddSegments (const Ca65ExprSummary & summary, std::span<const uint32_t> segmentAddresses);

    static void  AddScaled   (Ca65ExprSummary & left, const Ca65ExprSummary & right, int scale);
    static void  MergeSizes  (Ca65ExprOp op, bool isLeftConstant, bool isRightConstant,
                              Ca65ExprSummary & left, const Ca65ExprSummary & right);
    static void  MergeFaults (Ca65ExprSummary & left, const Ca65ExprSummary & right);

    const Ca65Segments       & m_segments;
    const Ca65SymbolTable    & m_symbols;
    const Ca65UnnamedLabels  & m_labels;

    //  Symbols whose value cannot change. Each symbol in a long chain is then
    //  studied once.
    mutable std::unordered_map<const Ca65Symbol *, Ca65ExprSummary>  m_studied;
};
