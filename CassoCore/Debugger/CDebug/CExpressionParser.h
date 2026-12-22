#pragma once

class CDebugInfo;





////////////////////////////////////////////////////////////////////////////////
//
//  COperator
//
////////////////////////////////////////////////////////////////////////////////

enum class COperator
{
    Multiply,
    Divide,
    Modulo,
    Add,
    Subtract,
    ShiftLeft,
    ShiftRight,
    Less,
    LessOrEqual,
    Greater,
    GreaterOrEqual,
    Equal,
    NotEqual,
    BitAnd,
    BitXor,
    BitOr,
    LogicalAnd,
    LogicalOr,
    Negate,
    Plus,
    LogicalNot,
    Complement,
    Dereference,
    AddressOf,
};





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionNode
//
//  One node of a parsed C expression. A Number has its value, size, and
//  signedness by C's rules for a literal. A Name has its identifier and,
//  for `file.c::name`, its file. A Register is `@A` through `@PC`, in
//  capitals. Unary and Binary have their operator; Member and Arrow have the
//  member in `name`; Index has the array in `left` and the index in
//  `right`. A Cast has the program type in `castType`, or -1 with
//  `castSize` and `isSigned` for a base type the program doesn't have, and
//  the count of `*`s after it. `text` is the source text of the node.
//
////////////////////////////////////////////////////////////////////////////////

struct CExpressionNode
{
    enum class Kind
    {
        Number,
        Name,
        Register,
        Unary,
        Binary,
        Member,
        Arrow,
        Index,
        Cast,
    };

    Kind         kind         = Kind::Number;
    COperator    op           = COperator::Add;
    int64_t      number       = 0;
    uint32_t     size         = sizeof (Word);
    bool         isSigned     = true;
    std::string  name;
    std::string  file;
    int          left         = -1;
    int          right        = -1;
    int          castType     = -1;
    uint32_t     castSize     = 0;
    int          castPointers = 0;
    std::string  text;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CExpression
//
////////////////////////////////////////////////////////////////////////////////

struct CExpression
{
    std::string                   text;
    std::vector<CExpressionNode>  nodes;
    int                           root = -1;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser
//
//  C expressions for watches and conditions: identifiers, numbers as C writes
//  them, `$` hex, `@` registers, member access, indexing, casts to the
//  program's types, and C's unary and binary operators with C's
//  precedence. Calls and assignments are errors.
//
////////////////////////////////////////////////////////////////////////////////

class CExpressionParser
{
public:
    static constexpr const char  * kpszCallError       = "Function calls aren't supported in watches.";
    static constexpr const char  * kpszAssignmentError = "Assignments aren't supported in watches; edit the value instead.";
    static constexpr const char  * kpszTooDeep         = "The expression is nested too deep.";

    //  The program's info, when given, supplies the types for casts and the
    //  variables that begin with `$`.
    static HRESULT  Parse (const std::string & text, const CDebugInfo * info, CExpression & expression, std::string & error);

    //  Whether a name in the text, other than a member after `.` or `->`, is
    //  a C variable of the program.
    static bool  HasCVariable (const CDebugInfo & info, const std::string & text);

    //  Whether a breakpoint condition is a C expression: it has a C variable
    //  in it that isn't a bare register letter, or only C's grammar reads it.
    static bool  IsCCondition (const CDebugInfo & info, const std::string & text);

private:
    struct Token
    {
        enum class Kind
        {
            End,
            Number,
            Name,
            Register,
            Punctuator,
        };

        Kind         kind     = Kind::End;
        std::string  text;
        std::string  file;
        int64_t      number   = 0;
        uint32_t     size     = sizeof (Word);
        bool         isSigned = true;
        size_t       begin    = 0;
        size_t       end      = 0;
    };

    struct BinaryLevel
    {
        const char  * text;
        COperator     op;
        int           precedence;
    };

    static const BinaryLevel  s_kBinaryOperators[18];

    static constexpr int       kLowestPrecedence = 1;

    //  Limits on the stack an expression uses: nested calls while it is
    //  parsed, and levels of its tree, which evaluation recurses through. C
    //  requires a compiler to accept 63 nested parentheses.
    static constexpr int       kMaxParseDepth    = 128;
    static constexpr int       kMaxTreeDepth     = 128;

    static constexpr uint32_t  kLongSize         = 4;
    static constexpr uint32_t  kLongLongSize     = 8;

    explicit CExpressionParser (const std::string & text, const CDebugInfo * info);

    bool  TryTokenize       (std::string & error);
    bool  TryReadNumber     (size_t & pos, Token & token, std::string & error) const;
    bool  TryReadDollar     (size_t & pos, Token & token, std::string & error) const;
    bool  TryReadCharacter  (size_t & pos, Token & token, std::string & error) const;
    bool  TryReadName       (size_t & pos, Token & token) const;
    bool  TryReadRegister   (size_t & pos, Token & token, std::string & error) const;
    void  ReadPunctuator    (size_t & pos, Token & token) const;
    bool  IsVariableName    (const std::string & name) const;
    bool  IsVariableAt      (size_t index) const;
    bool  IsRegisterAt      (size_t index) const;

    bool  TryParseBinary    (int precedence, int & node, std::string & error);
    bool  TryParseUnary     (int & node, std::string & error);
    bool  TryParseCast      (int & node, bool & isCast, std::string & error);
    bool  TryParsePostfix   (int & node, std::string & error);
    bool  TryParsePrimary   (int & node, std::string & error);
    bool  TryResolveType    (const std::vector<std::string> & words, int & type, uint32_t & size, bool & isSigned) const;
    bool  IsTypeStart       (size_t index) const;
    bool  TryAddNode        (CExpressionNode node, size_t firstToken, int & index, std::string & error);
    bool  TryParseOperand   (int precedence, int & node, std::string & error);
    bool  TryParsePrefixed  (int & node, std::string & error);
    bool  IsPunctuator      (const char * text) const;
    bool  IsAssignment      () const;

    static void  SetLiteralType (uint64_t value, bool isDecimal, bool isUnsignedSuffix, bool isLongSuffix, Token & token);
    static int   GetDigitValue  (char ch);

    const std::string                   & m_text;
    const CDebugInfo                    * m_info;
    std::vector<Token>                    m_tokens;
    size_t                                m_next       = 0;
    std::vector<CExpressionNode>          m_nodes;
    std::vector<int>                      m_treeDepths;
    int                                   m_parseDepth = 0;
};
