#pragma once

#include "Ca65Expr.h"





struct Ca65Context;
struct Ca65Scope;
struct Ca65Symbol;
struct Ca65Token;
enum class Ca65TokenKind;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser
//
//  Reads expressions and symbols from the token stream.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65ExprParser
{
public:
    explicit Ca65ExprParser (Ca65Context & context);

    Ca65Expr::Ptr    Parse();

    //  Reports an error and returns zero when the value is not known yet.
    int32_t          ParseConstant();

    //  A symbol, with any scope prefix. FindSymbol returns null when there is
    //  no such symbol; ParseSymbol creates it.
    Ca65Symbol  * FindSymbol  ();
    Ca65Symbol  * ParseSymbol ();
    Ca65Scope   * FindScope   ();

    //  The size after a colon, as in .segment "DATA": absolute. Unknown when
    //  there is no colon.
    Ca65AddressSize  ParseOptionalSize();

    //  Reads a list of tokens that ends at `terminator`, or a list in braces.
    //  The current token is left on the terminator, or after the brace.
    std::vector<Ca65Token>  ParseTokenList (Ca65TokenKind terminator);

private:
    struct ScopedName
    {
        Ca65Scope    * scope    = nullptr;
        std::string    name;
        std::string    fullName;
        bool           hasScope = false;
        bool           isValid  = false;
    };

    struct OperatorLevel
    {
        std::span<const std::pair<Ca65TokenKind, Ca65ExprOp>>  operators;
    };

    Ca65Expr::Ptr  ParseLevel        (size_t level);
    Ca65Expr::Ptr  ParseNested       ();
    Ca65Expr::Ptr  ParseFactor       ();
    Ca65Expr::Ptr  ParsePrefixed     (Ca65ExprOp op);
    Ca65Expr::Ptr  ParseSymbolValue  ();
    Ca65Expr::Ptr  ParseFunction     ();
    Ca65Expr::Ptr  ParseFunctionBody (enum class Ca65Keyword function);
    Ca65Expr::Ptr  Combine           (Ca65ExprOp op, const Ca65Expr::Ptr & left, const Ca65Expr::Ptr & right);
    ScopedName     ParseScopedName   ();

    int32_t  GetAddressSize      ();
    int32_t  GetByteSize         ();
    int32_t  MatchTokens         (bool isExact);
    int32_t  ReadStringCharacter ();
    int32_t  ReadStringLength    ();
    int32_t  ReadCapabilities    ();
    int32_t  TestMacroName       ();
    int32_t  TestMnemonic        ();
    int32_t  TestSymbol          (bool isDefinition);
    void     ReportDepth         ();

    //  How many parentheses and unary operators can be open at once.
    static constexpr int  kMaxDepth = 64;

    Ca65Context  & m_context;
    int            m_depth = 0;
};
