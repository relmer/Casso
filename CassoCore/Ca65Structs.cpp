#include "Pch.h"

#include "Ca65Structs.h"
#include "Ca65Conditionals.h"
#include "Ca65Context.h"
#include "Ca65ExprParser.h"
#include "Ca65Macros.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Structs::Ca65Structs
//
////////////////////////////////////////////////////////////////////////////////

Ca65Structs::Ca65Structs (Ca65Context & context, Ca65ExprParser & exprs, Ca65Macros & macros, Ca65Conditionals & conditionals) :
    m_context      (context),
    m_exprs        (exprs),
    m_macros       (macros),
    m_conditionals (conditionals)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Structs::IsBlock
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Structs::IsBlock (Ca65Keyword directive)
{
    return directive == Ca65Keyword::Struct || directive == Ca65Keyword::Union || directive == Ca65Keyword::Enum;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Structs::Run
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Structs::Run (Ca65Keyword directive)
{
    if (directive == Ca65Keyword::Enum)
    {
        ReadEnum();
    }
    else
    {
        ReadStruct (0, directive == Ca65Keyword::Union);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Structs::TryExpandMacro
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Structs::TryExpandMacro()
{
    Ca65MacroTable::MacroPtr  macro = m_context.macros.Find (m_context.tokens.Current().text, false);



    if (macro != nullptr)
    {
        m_macros.Expand (macro);
    }

    return macro != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Structs::ReadStruct
//
//  A block with a name has a scope, and its members start at zero. The members
//  of a block without one are in the scope around it, and go on from
//  `offset`. Returns the size of the block.
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65Structs::ReadStruct (int32_t offset, bool isUnion)
{
    Ca65TokenStream  & tokens    = m_context.tokens;
    Ca65Position       position  = tokens.Current().position;
    Ca65Keyword        end       = isUnion ? Ca65Keyword::EndUnion : Ca65Keyword::EndStruct;
    bool               hasName   = tokens.Is (Ca65TokenKind::Identifier);
    Ca65Scope        * scope     = nullptr;
    int32_t            size      = 0;
    int32_t            byteCount = 0;



    if (hasName)
    {
        scope  = &m_context.symbols.EnterScope (tokens.Current().text, Ca65ScopeKind::Struct, nullptr, false, position);
        offset = 0;
        tokens.Advance();
    }

    tokens.ConsumeEndOfLine();

    while (!tokens.Is (Ca65Keyword::EndStruct) && !tokens.Is (Ca65Keyword::EndUnion) && !tokens.Is (Ca65TokenKind::EndOfFile))
    {
        if (!tokens.IsExpanding())
        {
            m_context.symbols.SetStatementLine (tokens.Current().position.line);
        }

        if (tokens.TryAccept (Ca65TokenKind::EndOfLine) || (tokens.Is (Ca65TokenKind::Identifier) && TryExpandMacro()))
        {
            continue;
        }

        byteCount = ReadMember (offset);
        size      = isUnion ? std::max (size, byteCount) : size + byteCount;
        offset    = isUnion ? offset : offset + byteCount;

        tokens.ConsumeEndOfLine();
    }

    if (scope != nullptr)
    {
        scope->byteSize = size;
        m_context.symbols.LeaveScope();
    }

    if (tokens.Is (end))
    {
        tokens.Advance();
    }
    else
    {
        m_context.diagnostics.AddError (position, isUnion ? ".union has no .endunion" : ".struct has no .endstruct");
        tokens.Advance();
    }

    return size;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Structs::ReadMember
//
//  An optional name and how much space it has. .org moves `offset`.
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65Structs::ReadMember (int32_t & offset)
{
    constexpr int32_t    kWordSize  = 2;
    constexpr int32_t    kFarSize   = 3;
    constexpr int32_t    kDwordSize = 4;
    Ca65TokenStream    & tokens     = m_context.tokens;
    Ca65Symbol         * symbol     = nullptr;
    Ca65Keyword          keyword    = Ca65Keyword::None;
    int32_t              size       = 0;



    if (tokens.Is (Ca65TokenKind::Identifier))
    {
        symbol = &m_context.symbols.GetOrAdd (m_context.symbols.GetCurrent(), tokens.Current().text);
        m_context.Define (*symbol, Ca65Expr::MakeLiteral (offset), Ca65AddressSize::Unknown, false, false, tokens.Current().position);
        tokens.Advance();
    }

    keyword = tokens.Is (Ca65TokenKind::Keyword) ? tokens.Current().keyword : Ca65Keyword::None;

    switch (keyword)
    {
        case Ca65Keyword::Byte:
        case Ca65Keyword::Res:
            tokens.Advance();

            if (keyword == Ca65Keyword::Res && tokens.IsEndOfLine())
            {
                tokens.ReportExpected ("a byte count");
            }

            size = ReadArray (1);
            break;

        case Ca65Keyword::Addr:
        case Ca65Keyword::Dbyt:
        case Ca65Keyword::Word:
            tokens.Advance();
            size = ReadArray (kWordSize);
            break;

        case Ca65Keyword::FarAddr:
            tokens.Advance();
            size = ReadArray (kFarSize);
            break;

        case Ca65Keyword::Dword:
            tokens.Advance();
            size = ReadArray (kDwordSize);
            break;

        case Ca65Keyword::Org:
            tokens.Advance();
            offset = m_exprs.ParseConstant();
            break;

        case Ca65Keyword::Tag:
            tokens.Advance();
            size = ReadArray (ReadTag());
            break;

        case Ca65Keyword::Struct:
        case Ca65Keyword::Union:
            tokens.Advance();
            size = ReadStruct (offset, keyword == Ca65Keyword::Union);
            break;

        default:
            if (!m_conditionals.TryRun())
            {
                tokens.ReportExpected ("a size, such as .byte or .res");
                tokens.SkipToEndOfLine();
            }

            break;
    }

    if (symbol != nullptr)
    {
        symbol->byteSize = size;
    }

    return size;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Structs::ReadArray
//
//  A size may have an element count after it: .word 4
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65Structs::ReadArray (int32_t elementSize)
{
    int64_t  size  = elementSize;
    int32_t  count = 1;



    if (!m_context.tokens.IsEndOfLine())
    {
        count = m_exprs.ParseConstant();
        size *= count;
    }

    if (count <= 0 || size > kMaxSize)
    {
        m_context.tokens.ReportHere (std::format ("The element count is out of range: {}", count));
        size = elementSize;
    }

    return (int32_t) size;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Structs::ReadTag
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65Structs::ReadTag()
{
    std::string    name     = m_context.tokens.Current().text;
    Ca65Scope    * scope    = m_exprs.FindScope();
    bool           isStruct = scope != nullptr && scope->kind == Ca65ScopeKind::Struct && scope->byteSize.has_value();



    if (!isStruct)
    {
        m_context.tokens.ReportHere ("There is no finished .struct or .union with this name: " + name);
    }

    return isStruct ? *scope->byteSize : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Structs::ReadEnum
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Structs::ReadEnum()
{
    Ca65TokenStream  & tokens   = m_context.tokens;
    Ca65Position       position = tokens.Current().position;
    bool               hasName  = tokens.Is (Ca65TokenKind::Identifier);
    Ca65Expr::Ptr      next     = Ca65Expr::MakeLiteral (0);
    Ca65Symbol       * symbol   = nullptr;
    Ca65Position       symbolAt;



    if (hasName)
    {
        m_context.symbols.EnterScope (tokens.Current().text, Ca65ScopeKind::Enum, nullptr, false, position);
        tokens.Advance();
    }

    tokens.ConsumeEndOfLine();

    while (!tokens.Is (Ca65Keyword::EndEnum) && !tokens.Is (Ca65TokenKind::EndOfFile))
    {
        if (!tokens.IsExpanding())
        {
            m_context.symbols.SetStatementLine (tokens.Current().position.line);
        }

        if (tokens.TryAccept (Ca65TokenKind::EndOfLine) || m_conditionals.TryRun())
        {
            continue;
        }

        if (!tokens.TryExpect (Ca65TokenKind::Identifier, "an identifier"))
        {
            tokens.SkipToEndOfLine();
            continue;
        }

        if (TryExpandMacro())
        {
            continue;
        }

        symbol   = &m_context.symbols.GetOrAdd (m_context.symbols.GetCurrent(), tokens.Current().text);
        symbolAt = tokens.Current().position;
        tokens.Advance();

        if (tokens.TryAccept (Ca65TokenKind::Equal))
        {
            next = m_exprs.Parse();
        }

        m_context.Define (*symbol, next, Ca65AddressSize::Unknown, false, false, symbolAt);
        next = Ca65Expr::MakeBinary (Ca65ExprOp::Add, next, Ca65Expr::MakeLiteral (1));
        tokens.ConsumeEndOfLine();
    }

    if (hasName)
    {
        m_context.symbols.LeaveScope();
    }

    if (!tokens.Is (Ca65Keyword::EndEnum))
    {
        m_context.diagnostics.AddError (position, ".enum has no .endenum");
    }

    tokens.Advance();
}
