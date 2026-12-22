#pragma once





struct Ca65Symbol;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65AddressSize
//
//  In increasing order, so the larger of two sizes is the larger value.
//
////////////////////////////////////////////////////////////////////////////////

enum class Ca65AddressSize
{
    Unknown,
    ZeroPage,
    Absolute,
    Far,
    Long,
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprOp
//
////////////////////////////////////////////////////////////////////////////////

enum class Ca65ExprOp
{
    Literal,
    Symbol,
    Segment,            // the start address of a segment
    UnnamedLabel,

    Negate,
    Not,
    BoolNot,
    Swap,               // the low two bytes, exchanged
    Byte0,
    Byte1,
    Byte2,
    Word0,
    Word1,
    Bank,               // the bank of the memory area; only the linker can find it

    Add,
    Subtract,
    Multiply,
    Divide,
    Modulo,
    Or,
    Xor,
    And,
    ShiftLeft,
    ShiftRight,
    Equal,
    NotEqual,
    Less,
    Greater,
    LessEqual,
    GreaterEqual,
    BoolAnd,
    BoolOr,
    BoolXor,
    Max,
    Min,
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Expr
//
//  An expression as an immutable tree. Two constants combine as the tree is
//  built, so a tree with operators in it depends on something not known yet.
//
////////////////////////////////////////////////////////////////////////////////

struct Ca65Expr
{
    using Ptr = std::shared_ptr<const Ca65Expr>;

    //  How many levels an expression can have, with its symbols followed. The
    //  functions that walk one call themselves for each level.
    static constexpr int  kMaxDepth = 200;

    Ca65ExprOp     op     = Ca65ExprOp::Literal;
    int32_t        value  = 0;          // literal value, segment index, or unnamed label index
    Ca65Symbol   * symbol = nullptr;
    Ptr            left;
    Ptr            right;
    int            depth  = 1;          // levels in the tree below and including this one

    static Ptr  MakeLiteral      (int32_t value);
    static Ptr  MakeSymbol       (Ca65Symbol & symbol);
    static Ptr  MakeSegment      (int segment, int32_t offset);
    static Ptr  MakeUnnamedLabel (int label);
    static Ptr  MakeUnary        (Ca65ExprOp op, const Ptr & operand);

    //  The caller reports a division by a constant zero as an error.
    static Ptr  MakeBinary       (Ca65ExprOp op, const Ptr & left, const Ptr & right);

    //  True for a literal, and for a symbol whose definition is one.
    static bool  TryGetLiteral   (const Ptr & expr, int32_t & value);

    static Ca65AddressSize  GetConstantSize (int32_t value);

    //  The words for an address size in a message.
    static const char     * DescribeSize    (Ca65AddressSize size);

    static bool     IsUnary      (Ca65ExprOp op) { return op >= Ca65ExprOp::Negate && op <= Ca65ExprOp::Bank; }
    static bool     IsLeaf       (Ca65ExprOp op) { return op <= Ca65ExprOp::UnnamedLabel; }
    static int32_t  ApplyUnary   (Ca65ExprOp op, int32_t operand);

    //  False for a division by zero.
    static bool     TryApplyBinary (Ca65ExprOp op, int32_t left, int32_t right, int32_t & result);
};
