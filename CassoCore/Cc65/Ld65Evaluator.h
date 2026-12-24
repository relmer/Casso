#pragma once

struct Cc65ExprNode;
struct Ld65Definition;
struct Ld65Program;
struct Ld65Symbol;





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Evaluator
//
//  Evaluates the expressions of a link. An expression is constant once every
//  address it uses is placed.
//
////////////////////////////////////////////////////////////////////////////////

class Ld65Evaluator
{
public:
    explicit Ld65Evaluator (Ld65Program & program);

    bool     IsConst    (size_t module, int32_t expr);
    int32_t  Evaluate   (size_t module, int32_t expr);

    //  What was wrong in the last IsConst or Evaluate, or empty.
    const std::string &  GetProblem() const { return m_problem; }

    //  The value of a symbol's definition.
    int32_t  EvaluateDefinition (const Ld65Definition & definition);

    //  The segment of an address, or Ld65Segment::kNoSegment for another value.
    size_t   GetSegment (size_t module, int32_t expr);

    //  The symbols of an expression, for messages.
    std::string  DescribeSymbols (size_t module, int32_t expr, bool isUndefinedOnly) const;

    //  Every address is placed, so the values of symbols do not change.
    void  SetPlaced () { m_isPlaced = true; }

private:
    //  The segment an operand of .BANK is in.
    struct SegmentUse
    {
        size_t  segment    = SIZE_MAX;
        size_t  nodeCount  = 0;
        bool    isComplex  = false;
    };

    bool     IsNodeConst       (size_t module, int32_t expr);
    bool     IsSymbolConst     (Ld65Symbol & symbol);
    bool     IsBankConst       (size_t module, int32_t operand);
    int32_t  EvaluateNode      (size_t module, int32_t expr);
    int32_t  EvaluateSymbol    (Ld65Symbol & symbol);
    int32_t  EvaluateLeaf      (size_t module, const Cc65ExprNode & node);
    int32_t  EvaluateUnary     (size_t module, const Cc65ExprNode & node);
    int32_t  EvaluateBinary    (size_t module, const Cc65ExprNode & node);
    int32_t  EvaluateBank      (size_t module, int32_t operand);
    void     FindSegment       (size_t module, int32_t expr, SegmentUse & use);
    void     CollectSymbols    (size_t module, int32_t expr, bool isUndefinedOnly, std::vector<std::string> & names) const;
    void     SetProblem        (const std::string & problem);
    void     Start             ();

    static int32_t  Compute (Byte op, int32_t left, int32_t right);

    Ld65Program  & m_program;
    std::string    m_problem;
    uint32_t       m_visit    = 0;
    int            m_depth    = 0;
    bool           m_isPlaced = false;
};
