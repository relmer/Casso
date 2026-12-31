#include "Pch.h"

#include "Ca65ExprParser.h"
#include "Ca65Context.h"
#include "Utils.h"



using Ca65OperatorPair = std::pair<Ca65TokenKind, Ca65ExprOp>;



static constexpr Ca65OperatorPair  s_kOrOperators[] =
{
    { Ca65TokenKind::BoolOr,       Ca65ExprOp::BoolOr       },
};



static constexpr Ca65OperatorPair  s_kAndOperators[] =
{
    { Ca65TokenKind::BoolAnd,      Ca65ExprOp::BoolAnd      },
    { Ca65TokenKind::BoolXor,      Ca65ExprOp::BoolXor      },
};



static constexpr Ca65OperatorPair  s_kComparisons[] =
{
    { Ca65TokenKind::Equal,        Ca65ExprOp::Equal        },
    { Ca65TokenKind::NotEqual,     Ca65ExprOp::NotEqual     },
    { Ca65TokenKind::Less,         Ca65ExprOp::Less         },
    { Ca65TokenKind::Greater,      Ca65ExprOp::Greater      },
    { Ca65TokenKind::LessEqual,    Ca65ExprOp::LessEqual    },
    { Ca65TokenKind::GreaterEqual, Ca65ExprOp::GreaterEqual },
};



static constexpr Ca65OperatorPair  s_kSums[] =
{
    { Ca65TokenKind::Plus,         Ca65ExprOp::Add          },
    { Ca65TokenKind::Minus,        Ca65ExprOp::Subtract     },
    { Ca65TokenKind::Or,           Ca65ExprOp::Or           },
};



static constexpr Ca65OperatorPair  s_kProducts[] =
{
    { Ca65TokenKind::Star,         Ca65ExprOp::Multiply     },
    { Ca65TokenKind::Slash,        Ca65ExprOp::Divide       },
    { Ca65TokenKind::Modulo,       Ca65ExprOp::Modulo       },
    { Ca65TokenKind::And,          Ca65ExprOp::And          },
    { Ca65TokenKind::Xor,          Ca65ExprOp::Xor          },
    { Ca65TokenKind::ShiftLeft,    Ca65ExprOp::ShiftLeft    },
    { Ca65TokenKind::ShiftRight,   Ca65ExprOp::ShiftRight   },
};



//  From the loosest binding to the tightest. | binds like +, and & like *.
static constexpr std::span<const Ca65OperatorPair>  s_kLevels[] =
{
    s_kOrOperators,
    s_kAndOperators,
    s_kComparisons,
    s_kSums,
    s_kProducts,
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::Ca65ExprParser
//
////////////////////////////////////////////////////////////////////////////////

Ca65ExprParser::Ca65ExprParser (Ca65Context & context) :
    m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::Parse
//
////////////////////////////////////////////////////////////////////////////////

Ca65Expr::Ptr Ca65ExprParser::Parse()
{
    return ParseLevel (0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::ParseConstant
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65ExprParser::ParseConstant()
{
    Ca65Position     position = m_context.tokens.Current().position;
    Ca65Expr::Ptr    expr     = Parse();
    Ca65ExprSummary  summary  = m_context.analyzer.Analyze (*expr);
    int32_t          value    = summary.IsConstant() ? summary.value : 0;



    if (summary.dividesByZero)
    {
        m_context.diagnostics.AddError (position, "Division by zero");
    }
    else if (!summary.IsConstant())
    {
        m_context.diagnostics.AddError (position, "The value must be known here. Define its symbols earlier in the source");
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::ParseLevel
//
////////////////////////////////////////////////////////////////////////////////

Ca65Expr::Ptr Ca65ExprParser::ParseLevel (size_t level)
{
    Ca65Expr::Ptr  expr;
    bool           isDone = false;



    if (level == std::size (s_kLevels))
    {
        return ParseNested();
    }

    expr = ParseLevel (level + 1);

    while (!isDone)
    {
        isDone = true;

        for (const Ca65OperatorPair & entry : s_kLevels[level])
        {
            if (m_context.tokens.Is (entry.first))
            {
                m_context.tokens.Advance();
                expr   = Combine (entry.second, expr, ParseLevel (level + 1));
                isDone = false;
                break;
            }
        }
    }

    return expr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::Combine
//
////////////////////////////////////////////////////////////////////////////////

Ca65Expr::Ptr Ca65ExprParser::Combine (Ca65ExprOp op, const Ca65Expr::Ptr & left, const Ca65Expr::Ptr & right)
{
    int32_t  divisor    = 1;
    bool     isDivision = op == Ca65ExprOp::Divide || op == Ca65ExprOp::Modulo;
    bool     isByZero   = isDivision && Ca65Expr::TryGetLiteral (right, divisor) && divisor == 0;
    bool     isTooDeep  = std::max (left->depth, right->depth) >= Ca65Expr::kMaxDepth;



    if (isByZero)
    {
        m_context.tokens.ReportHere ("Division by zero");
    }
    else if (isTooDeep)
    {
        ReportDepth();
    }

    return isByZero || isTooDeep ? Ca65Expr::MakeLiteral (0) : Ca65Expr::MakeBinary (op, left, right);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::ParseNested
//
////////////////////////////////////////////////////////////////////////////////

Ca65Expr::Ptr Ca65ExprParser::ParseNested()
{
    Ca65Expr::Ptr  expr = Ca65Expr::MakeLiteral (0);



    if (m_depth >= kMaxDepth)
    {
        ReportDepth();
    }
    else
    {
        m_depth++;
        expr = ParseFactor();
        m_depth--;
    }

    return expr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::ReportDepth
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ExprParser::ReportDepth()
{
    m_context.tokens.ReportHere ("The expression is nested too deeply");
    m_context.tokens.SkipToEndOfLine();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::ParseFactor
//
////////////////////////////////////////////////////////////////////////////////

Ca65Expr::Ptr Ca65ExprParser::ParseFactor()
{
    Ca65TokenStream  & tokens = m_context.tokens;
    Ca65Token          token  = tokens.Current();
    Ca65Expr::Ptr      expr   = Ca65Expr::MakeLiteral (0);



    switch (token.kind)
    {
        case Ca65TokenKind::Integer:
            tokens.Advance();
            expr = Ca65Expr::MakeLiteral (token.value);
            break;

        case Ca65TokenKind::Character:
            tokens.Advance();
            expr = Ca65Expr::MakeLiteral (m_context.Translate ((char) token.value));
            break;

        case Ca65TokenKind::Identifier:
        case Ca65TokenKind::CheapLocal:
        case Ca65TokenKind::Scope:
            expr = ParseSymbolValue();
            break;

        case Ca65TokenKind::UnnamedReference:
            expr = m_context.labels.Reference (token.value, token.position);

            if (expr == nullptr)
            {
                tokens.ReportHere (token.value == 0 ? "Expected + or - after the colon"
                                                    : "There is no unnamed label that far back");
                expr = m_context.segments.MakeProgramCounter();
            }

            tokens.Advance();
            break;

        case Ca65TokenKind::Star:
        case Ca65TokenKind::ProgramCounter:
            tokens.Advance();
            expr = m_context.segments.MakeProgramCounter();
            break;

        case Ca65TokenKind::Plus:
            tokens.Advance();
            expr = ParseNested();
            break;

        case Ca65TokenKind::Minus:
            expr = ParsePrefixed (Ca65ExprOp::Negate);
            break;

        case Ca65TokenKind::Not:
            expr = ParsePrefixed (Ca65ExprOp::Not);
            break;

        case Ca65TokenKind::Less:
            expr = ParsePrefixed (Ca65ExprOp::Byte0);
            break;

        case Ca65TokenKind::Greater:
            expr = ParsePrefixed (Ca65ExprOp::Byte1);
            break;

        case Ca65TokenKind::Xor:
            expr = ParsePrefixed (Ca65ExprOp::Byte2);
            break;

        case Ca65TokenKind::BoolNot:
            tokens.Advance();
            expr = Ca65Expr::MakeUnary (Ca65ExprOp::BoolNot, Parse());
            break;

        case Ca65TokenKind::LeftParen:
            tokens.Advance();
            expr = Parse();
            tokens.TryConsume (Ca65TokenKind::RightParen, "a closing parenthesis");
            break;

        case Ca65TokenKind::Keyword:
            expr = ParseFunction();
            break;

        case Ca65TokenKind::String:
            if (m_context.features.looseCharTerm && token.text.size() == 1)
            {
                tokens.Advance();
                expr = Ca65Expr::MakeLiteral (m_context.Translate (token.text[0]));
            }
            else
            {
                tokens.ReportExpected ("an expression");
            }

            break;

        default:
            tokens.ReportExpected ("an expression");
            break;
    }

    return expr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::ParsePrefixed
//
////////////////////////////////////////////////////////////////////////////////

Ca65Expr::Ptr Ca65ExprParser::ParsePrefixed (Ca65ExprOp op)
{
    m_context.tokens.Advance();

    return Ca65Expr::MakeUnary (op, ParseNested());
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::ParseSymbolValue
//
//  A symbol made with .set can change later, so its value now goes into the
//  expression.
//
////////////////////////////////////////////////////////////////////////////////

Ca65Expr::Ptr Ca65ExprParser::ParseSymbolValue()
{
    Ca65Position    position = m_context.tokens.Current().position;
    Ca65Symbol    * symbol   = ParseSymbol();
    Ca65Expr::Ptr   expr     = Ca65Expr::MakeLiteral (0);



    if (symbol != nullptr)
    {
        m_context.symbols.AddReference (*symbol, position);

        expr = symbol->isVariable ? symbol->variableValue : Ca65Expr::MakeSymbol (*symbol);
    }

    return expr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::ParseFunction
//
//  Reads the parentheses around a function's arguments. A few functions have
//  no arguments and no parentheses.
//
////////////////////////////////////////////////////////////////////////////////

Ca65Expr::Ptr Ca65ExprParser::ParseFunction()
{
    constexpr int32_t    kByteRegisterBits = 8;
    constexpr int32_t    kCa65Version      = 0x0213;    // 2.19
    Ca65TokenStream    & tokens            = m_context.tokens;
    Ca65Keyword          function          = tokens.Current().keyword;
    Ca65Expr::Ptr        expr              = Ca65Expr::MakeLiteral (0);



    if (!Ca65KeywordTable::IsFunction (function))
    {
        tokens.ReportExpected ("an expression");
        return expr;
    }

    switch (function)
    {
        case Ca65Keyword::AccumulatorSize:
        case Ca65Keyword::IndexSize:
            tokens.Advance();
            expr = Ca65Expr::MakeLiteral (kByteRegisterBits);
            break;

        case Ca65Keyword::Cpu:
            tokens.Advance();
            expr = Ca65Expr::MakeLiteral (m_context.processor.GetInstructionSets());
            break;

        case Ca65Keyword::Time:
            tokens.Advance();
            expr = Ca65Expr::MakeLiteral ((int32_t) std::chrono::system_clock::to_time_t (std::chrono::system_clock::now()));
            break;

        case Ca65Keyword::Version:
            tokens.Advance();
            expr = Ca65Expr::MakeLiteral (kCa65Version);
            break;

        case Ca65Keyword::ParamCount:
            tokens.ReportHere (".paramcount is only valid in a macro");
            tokens.Advance();
            break;

        default:
            tokens.Advance();

            if (tokens.TryConsume (Ca65TokenKind::LeftParen, "an opening parenthesis"))
            {
                expr = ParseFunctionBody (function);
                tokens.TryConsume (Ca65TokenKind::RightParen, "a closing parenthesis");
            }

            break;
    }

    return expr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::ParseFunctionBody
//
////////////////////////////////////////////////////////////////////////////////

Ca65Expr::Ptr Ca65ExprParser::ParseFunctionBody (Ca65Keyword function)
{
    Ca65TokenStream  & tokens = m_context.tokens;
    Ca65Expr::Ptr      expr;
    int32_t            value  = 0;



    switch (function)
    {
        case Ca65Keyword::LoByte:
            return Ca65Expr::MakeUnary (Ca65ExprOp::Byte0, Parse());

        case Ca65Keyword::HiByte:
            return Ca65Expr::MakeUnary (Ca65ExprOp::Byte1, Parse());

        case Ca65Keyword::BankByte:
            return Ca65Expr::MakeUnary (Ca65ExprOp::Byte2, Parse());

        case Ca65Keyword::LoWord:
            return Ca65Expr::MakeUnary (Ca65ExprOp::Word0, Parse());

        case Ca65Keyword::HiWord:
            return Ca65Expr::MakeUnary (Ca65ExprOp::Word1, Parse());

        case Ca65Keyword::Max:
        case Ca65Keyword::Min:
            expr = Parse();
            tokens.TryConsume (Ca65TokenKind::Comma, "a comma");
            return Ca65Expr::MakeBinary (function == Ca65Keyword::Max ? Ca65ExprOp::Max : Ca65ExprOp::Min, expr, Parse());

        case Ca65Keyword::Bank:
            return Ca65Expr::MakeUnary (Ca65ExprOp::Bank, Parse());

        case Ca65Keyword::AddrSize:
            value = GetAddressSize();
            break;

        case Ca65Keyword::Blank:
            value = ParseTokenList (Ca65TokenKind::RightParen).empty();
            break;

        case Ca65Keyword::TokenCount:
            value = (int32_t) ParseTokenList (Ca65TokenKind::RightParen).size();
            break;

        case Ca65Keyword::Cap:
            value = ReadCapabilities();
            break;

        case Ca65Keyword::Const:
            value = m_context.analyzer.Analyze (*Parse()).IsConstant();
            break;

        case Ca65Keyword::Defined:
        case Ca65Keyword::Referenced:
            value = TestSymbol (function == Ca65Keyword::Defined);
            break;

        case Ca65Keyword::DefinedMacro:
            value = TestMacroName();
            break;

        case Ca65Keyword::IsMnemonic:
            value = TestMnemonic();
            break;

        case Ca65Keyword::Match:
        case Ca65Keyword::ExactMatch:
            value = MatchTokens (function == Ca65Keyword::ExactMatch);
            break;

        case Ca65Keyword::SizeOf:
            value = GetByteSize();
            break;

        case Ca65Keyword::StrAt:
            value = ReadStringCharacter();
            break;

        case Ca65Keyword::StrLen:
            value = ReadStringLength();
            break;

        default:
            tokens.ReportExpected ("an expression");
            break;
    }

    return Ca65Expr::MakeLiteral (value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::ParseTokenList
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Ca65Token> Ca65ExprParser::ParseTokenList (Ca65TokenKind terminator)
{
    Ca65TokenStream         & tokens   = m_context.tokens;
    std::vector<Ca65Token>    list;
    bool                      isBraced = tokens.TryAccept (Ca65TokenKind::LeftBrace);
    Ca65TokenKind             end      = isBraced ? Ca65TokenKind::RightBrace : terminator;



    while (!tokens.Is (end) && !tokens.IsEndOfLine())
    {
        list.push_back (tokens.Current());
        tokens.Advance();
    }

    if (isBraced)
    {
        tokens.TryConsume (Ca65TokenKind::RightBrace, "a closing brace");
    }

    return list;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::MatchTokens
//
//  .match compares the kinds of tokens and .xmatch the tokens themselves.
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65ExprParser::MatchTokens (bool isExact)
{
    std::vector<Ca65Token>  left    = ParseTokenList (Ca65TokenKind::Comma);
    std::vector<Ca65Token>  right;
    bool                    isMatch = false;



    m_context.tokens.TryConsume (Ca65TokenKind::Comma, "a comma");
    right   = ParseTokenList (Ca65TokenKind::RightParen);
    isMatch = left.size() == right.size();

    for (size_t i = 0; isMatch && i < left.size(); i++)
    {
        isMatch = left[i].kind == right[i].kind && left[i].keyword == right[i].keyword;

        if (isMatch && isExact)
        {
            switch (left[i].kind)
            {
                case Ca65TokenKind::Identifier:
                case Ca65TokenKind::CheapLocal:
                case Ca65TokenKind::String:
                    isMatch = left[i].text == right[i].text;
                    break;

                case Ca65TokenKind::Integer:
                case Ca65TokenKind::Character:
                case Ca65TokenKind::UnnamedReference:
                    isMatch = left[i].value == right[i].value;
                    break;

                default:
                    break;
            }
        }
    }

    return isMatch;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::TestSymbol
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65ExprParser::TestSymbol (bool isDefinition)
{
    Ca65Symbol  * symbol = FindSymbol();



    return symbol != nullptr && (isDefinition ? symbol->isDefined : symbol->isReferenced);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::TestMacroName
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65ExprParser::TestMacroName()
{
    bool  isIdentifier = m_context.tokens.TryExpect (Ca65TokenKind::Identifier, "a macro name");
    bool  isMacro      = isIdentifier && m_context.macros.Find (m_context.tokens.Current().text, false) != nullptr;



    if (isIdentifier)
    {
        m_context.tokens.Advance();
    }

    return isMacro;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::TestMnemonic
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65ExprParser::TestMnemonic()
{
    bool  isIdentifier = m_context.tokens.TryExpect (Ca65TokenKind::Identifier, "an identifier");
    bool  isMnemonic   = isIdentifier && m_context.processor.IsInstruction (m_context.tokens.Current().text);



    if (isIdentifier)
    {
        m_context.tokens.Advance();
    }

    return isMnemonic;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::ReadCapabilities
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65ExprParser::ReadCapabilities()
{
    bool  hasAll  = true;
    bool  isKnown = false;
    bool  isCmos  = false;



    do
    {
        if (!m_context.tokens.TryExpect (Ca65TokenKind::Identifier, "a capability"))
        {
            hasAll = false;
            break;
        }

        isCmos = Ca65Processor::IsCmosCapability (Utils::ToUpperCase (m_context.tokens.Current().text), isKnown);
        hasAll = hasAll && isCmos && m_context.processor.IsCmos();

        if (!isKnown)
        {
            m_context.tokens.ReportHere ("Unknown capability: " + m_context.tokens.Current().text);
        }

        m_context.tokens.Advance();
    }
    while (m_context.tokens.TryAccept (Ca65TokenKind::Comma));

    return hasAll;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::ReadStringLength
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65ExprParser::ReadStringLength()
{
    int32_t  length = 0;



    if (m_context.tokens.TryExpect (Ca65TokenKind::String, "a string"))
    {
        length = (int32_t) m_context.tokens.Current().text.size();
        m_context.tokens.Advance();
    }

    return length;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::ReadStringCharacter
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65ExprParser::ReadStringCharacter()
{
    std::string  text;
    int32_t      index = 0;
    int32_t      value = 0;



    if (m_context.tokens.TryExpect (Ca65TokenKind::String, "a string"))
    {
        text = m_context.tokens.Current().text;
        m_context.tokens.Advance();
        m_context.tokens.TryConsume (Ca65TokenKind::Comma, "a comma");
        index = ParseConstant();

        if (index >= 0 && (size_t) index < text.size())
        {
            value = m_context.Translate (text[(size_t) index]);
        }
        else
        {
            m_context.tokens.ReportHere (std::format ("The string has no character at index {}", index));
        }
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::ParseScopedName
//
//  Reads name, scope::name, or ::name. A scope that does not exist yet is
//  created, because the source may open it later.
//
////////////////////////////////////////////////////////////////////////////////

Ca65ExprParser::ScopedName Ca65ExprParser::ParseScopedName()
{
    Ca65TokenStream  & tokens = m_context.tokens;
    Ca65SymbolTable  & table  = m_context.symbols;
    ScopedName         result;



    if (tokens.TryAccept (Ca65TokenKind::Scope))
    {
        result.scope    = &table.GetRoot();
        result.hasScope = true;
        result.fullName = "::";
    }

    result.isValid = tokens.TryExpect (Ca65TokenKind::Identifier, "an identifier");

    if (result.isValid)
    {
        result.name = tokens.Current().text;
        tokens.Advance();
    }

    while (result.isValid && tokens.TryAccept (Ca65TokenKind::Scope))
    {
        Ca65Scope  * outer = result.hasScope ? nullptr : table.FindScopeUpward (table.GetCurrent(), result.name);

        result.fullName += result.name + "::";
        result.scope     = outer != nullptr ? outer
                                            : &table.GetOrAddScope (result.hasScope ? *result.scope : table.GetCurrent(), result.name);
        result.hasScope  = true;
        result.isValid   = tokens.TryExpect (Ca65TokenKind::Identifier, "an identifier");

        if (result.isValid)
        {
            result.name = tokens.Current().text;
            tokens.Advance();
        }
    }

    if (!result.hasScope)
    {
        result.scope = &table.GetCurrent();
    }

    result.fullName += result.name;

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::FindSymbol
//
////////////////////////////////////////////////////////////////////////////////

Ca65Symbol * Ca65ExprParser::FindSymbol()
{
    Ca65SymbolTable  & table  = m_context.symbols;
    Ca65Token          token  = m_context.tokens.Current();
    Ca65Symbol       * symbol = nullptr;
    ScopedName         name;



    if (token.Is (Ca65TokenKind::CheapLocal))
    {
        symbol = table.FindCheapLocal (token.text);
        m_context.tokens.Advance();
    }
    else
    {
        name = ParseScopedName();

        if (name.isValid)
        {
            symbol = name.hasScope ? table.Find (*name.scope, name.name) : table.FindUpward (*name.scope, name.name);
        }
    }

    return symbol;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::ParseSymbol
//
////////////////////////////////////////////////////////////////////////////////

Ca65Symbol * Ca65ExprParser::ParseSymbol()
{
    Ca65SymbolTable  & table  = m_context.symbols;
    Ca65Token          token  = m_context.tokens.Current();
    Ca65Symbol       * symbol = nullptr;
    ScopedName         name;



    if (token.Is (Ca65TokenKind::CheapLocal))
    {
        symbol = table.GetOrAddCheapLocal (token.text);

        if (symbol == nullptr)
        {
            m_context.tokens.ReportHere ("A cheap local label needs an ordinary label before it: " + token.text);
        }

        m_context.tokens.Advance();
    }
    else
    {
        name = ParseScopedName();

        if (name.isValid)
        {
            symbol = &table.GetOrAdd (*name.scope, name.name);
        }
    }

    return symbol;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::FindScope
//
////////////////////////////////////////////////////////////////////////////////

Ca65Scope * Ca65ExprParser::FindScope()
{
    Ca65SymbolTable  & table = m_context.symbols;
    ScopedName         name  = ParseScopedName();



    return !name.isValid ? nullptr
         : name.hasScope ? table.FindScope (*name.scope, name.name)
                         : table.FindScopeUpward (*name.scope, name.name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::GetAddressSize
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65ExprParser::GetAddressSize()
{
    std::string    text   = m_context.tokens.Current().text;
    Ca65Position   where  = m_context.tokens.Current().position;
    Ca65Symbol   * symbol = FindSymbol();



    if (symbol == nullptr)
    {
        m_context.diagnostics.AddError (where, "Symbol is not defined: " + text);
    }
    else if (symbol->addressSize == Ca65AddressSize::Unknown)
    {
        m_context.diagnostics.AddWarning (where, "The address size is not known here: " + text, 1);
    }

    return symbol != nullptr ? (int32_t) symbol->addressSize : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::GetByteSize
//
//  A scope and a symbol may have the same name. The scope comes first.
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65ExprParser::GetByteSize()
{
    Ca65SymbolTable         & table  = m_context.symbols;
    Ca65Token                 token  = m_context.tokens.Current();
    Ca65Symbol              * symbol = nullptr;
    Ca65Scope               * scope  = nullptr;
    std::optional<int32_t>    size;
    ScopedName                name;



    if (token.Is (Ca65TokenKind::CheapLocal))
    {
        symbol        = FindSymbol();
        name.fullName = token.text;
    }
    else
    {
        name = ParseScopedName();

        if (name.isValid)
        {
            scope  = name.hasScope ? table.FindScope (*name.scope, name.name)
                                   : table.FindScopeUpward (*name.scope, name.name);
            symbol = name.hasScope ? table.Find (*name.scope, name.name)
                                   : table.FindUpward (*name.scope, name.name);
        }
    }

    if (scope != nullptr)
    {
        size = scope->byteSize;
    }
    else if (symbol != nullptr)
    {
        size = symbol->byteSize;
    }

    if (!size.has_value())
    {
        m_context.diagnostics.AddError (token.position, "The size is not known here: " + name.fullName);
    }

    return size.value_or (0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ExprParser::ParseOptionalSize
//
////////////////////////////////////////////////////////////////////////////////

Ca65AddressSize Ca65ExprParser::ParseOptionalSize()
{
    static const std::map<std::string, Ca65AddressSize>  s_kSizes =
    {
        { "DIRECT",   Ca65AddressSize::ZeroPage },
        { "ZEROPAGE", Ca65AddressSize::ZeroPage },
        { "ZP",       Ca65AddressSize::ZeroPage },
        { "ABSOLUTE", Ca65AddressSize::Absolute },
        { "ABS",      Ca65AddressSize::Absolute },
        { "NEAR",     Ca65AddressSize::Absolute },
    };
    std::map<std::string, Ca65AddressSize>::const_iterator  found = s_kSizes.end();
    Ca65AddressSize                                         size  = Ca65AddressSize::Unknown;



    if (m_context.tokens.TryAccept (Ca65TokenKind::Colon))
    {
        found = s_kSizes.find (Utils::ToUpperCase (m_context.tokens.Current().text));

        if (found != s_kSizes.end())
        {
            size = found->second;
        }
        else
        {
            m_context.tokens.ReportExpected ("zeropage or absolute");
        }

        m_context.tokens.Advance();
    }

    return size;
}
