#include "Pch.h"

#include "Ca65DataDirectives.h"
#include "Ca65Context.h"
#include "Ca65ExprParser.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65DataDirectives::Ca65DataDirectives
//
////////////////////////////////////////////////////////////////////////////////

Ca65DataDirectives::Ca65DataDirectives (Ca65Context & context, Ca65ExprParser & exprs) :
    m_context (context),
    m_exprs   (exprs)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65DataDirectives::IsData
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65DataDirectives::IsData (Ca65Keyword directive)
{
    bool  isData = false;



    switch (directive)
    {
        case Ca65Keyword::Addr:
        case Ca65Keyword::Align:
        case Ca65Keyword::Asciiz:
        case Ca65Keyword::BankBytes:
        case Ca65Keyword::Byte:
        case Ca65Keyword::CharMap:
        case Ca65Keyword::Dbyt:
        case Ca65Keyword::Dword:
        case Ca65Keyword::FarAddr:
        case Ca65Keyword::HiBytes:
        case Ca65Keyword::Literal:
        case Ca65Keyword::LoBytes:
        case Ca65Keyword::PopCharMap:
        case Ca65Keyword::PushCharMap:
        case Ca65Keyword::Res:
        case Ca65Keyword::Tag:
        case Ca65Keyword::Word:
            isData = true;
            break;

        default:
            break;
    }

    return isData;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65DataDirectives::GetDataKind
//
////////////////////////////////////////////////////////////////////////////////

Ca65DataKind Ca65DataDirectives::GetDataKind (Ca65Keyword directive)
{
    Ca65DataKind  kind = Ca65DataKind::None;



    switch (directive)
    {
        case Ca65Keyword::Byte:
        case Ca65Keyword::Literal:
            kind = Ca65DataKind::Byte;
            break;

        case Ca65Keyword::Word:
            kind = Ca65DataKind::Word;
            break;

        case Ca65Keyword::Addr:
            kind = Ca65DataKind::Address;
            break;

        case Ca65Keyword::Dbyt:
            kind = Ca65DataKind::SwappedWord;
            break;

        case Ca65Keyword::FarAddr:
            kind = Ca65DataKind::FarAddress;
            break;

        default:
            break;
    }

    return kind;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65DataDirectives::Run
//
////////////////////////////////////////////////////////////////////////////////

void Ca65DataDirectives::Run (Ca65Keyword directive)
{
    constexpr uint32_t        kWordSize  = 2;
    constexpr uint32_t        kFarSize   = 3;
    constexpr uint32_t        kDwordSize = 4;
    Ca65LineInfos::TypedSpan  typed;



    typed.kind         = GetDataKind (directive);
    typed.span.segment = m_context.segments.GetActiveIndex();
    typed.span.offset  = m_context.segments.GetActive().size;

    switch (directive)
    {
        case Ca65Keyword::Byte:
            EmitBytes (true);
            break;

        case Ca65Keyword::Literal:
            EmitBytes (false);
            break;

        case Ca65Keyword::Asciiz:
            EmitStrings();
            break;

        case Ca65Keyword::Addr:
        case Ca65Keyword::Word:
            EmitValues (kWordSize, Ca65ExprOp::Word0, false);
            break;

        case Ca65Keyword::Dbyt:
            EmitValues (kWordSize, Ca65ExprOp::Word0, true);
            break;

        case Ca65Keyword::FarAddr:
            EmitValues (kFarSize, Ca65ExprOp::Literal, false);
            break;

        case Ca65Keyword::Dword:
            EmitValues (kDwordSize, Ca65ExprOp::Literal, false);
            break;

        case Ca65Keyword::LoBytes:
            EmitParts (Ca65ExprOp::Byte0);
            break;

        case Ca65Keyword::HiBytes:
            EmitParts (Ca65ExprOp::Byte1);
            break;

        case Ca65Keyword::BankBytes:
            EmitParts (Ca65ExprOp::Byte2);
            break;

        case Ca65Keyword::Res:
            Reserve();
            break;

        case Ca65Keyword::Align:
            Align();
            break;

        case Ca65Keyword::Tag:
            EmitTag();
            break;

        case Ca65Keyword::CharMap:
            MapCharacter();
            break;

        case Ca65Keyword::PushCharMap:
            m_savedCharMaps.push_back (m_context.characters);
            break;

        case Ca65Keyword::PopCharMap:
            RestoreCharMap();
            break;

        default:
            break;
    }

    typed.span.size = m_context.segments.GetActive().size - typed.span.offset;

    if (typed.kind != Ca65DataKind::None && typed.span.size != 0)
    {
        m_context.lineInfos.AddTypedSpan (typed);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65DataDirectives::EmitBytes
//
////////////////////////////////////////////////////////////////////////////////

void Ca65DataDirectives::EmitBytes (bool isTranslated)
{
    Ca65TokenStream  & tokens = m_context.tokens;
    Ca65Expr::Ptr      expr;



    do
    {
        if (tokens.Is (Ca65TokenKind::String))
        {
            for (char c : tokens.Current().text)
            {
                m_context.segments.EmitByte (isTranslated ? m_context.Translate (c) : (Byte) c);
            }

            tokens.Advance();
        }
        else
        {
            expr = m_exprs.Parse();

            if (m_context.features.forceRange)
            {
                expr = Ca65Expr::MakeUnary (Ca65ExprOp::Byte0, expr);
            }

            m_context.segments.EmitExpr (expr, 1, false);
        }
    }
    while (tokens.TryAccept (Ca65TokenKind::Comma));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65DataDirectives::EmitStrings
//
//  .asciiz has one zero after the last string.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65DataDirectives::EmitStrings()
{
    Ca65TokenStream  & tokens = m_context.tokens;



    do
    {
        if (!tokens.TryExpect (Ca65TokenKind::String, "a string"))
        {
            tokens.SkipToEndOfLine();
            return;
        }

        for (char c : tokens.Current().text)
        {
            m_context.segments.EmitByte (m_context.Translate (c));
        }

        tokens.Advance();
    }
    while (tokens.TryAccept (Ca65TokenKind::Comma));

    m_context.segments.EmitByte (0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65DataDirectives::EmitValues
//
//  `mask` is what the force_range feature applies to each value, or Literal for
//  nothing.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65DataDirectives::EmitValues (uint32_t size, Ca65ExprOp mask, bool isSwapped)
{
    Ca65Expr::Ptr  expr;



    do
    {
        expr = m_exprs.Parse();

        if (m_context.features.forceRange && mask != Ca65ExprOp::Literal)
        {
            expr = Ca65Expr::MakeUnary (mask, expr);
        }

        if (isSwapped)
        {
            expr = Ca65Expr::MakeUnary (Ca65ExprOp::Swap, expr);
        }

        m_context.segments.EmitExpr (expr, size, false);
    }
    while (m_context.tokens.TryAccept (Ca65TokenKind::Comma));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65DataDirectives::EmitParts
//
////////////////////////////////////////////////////////////////////////////////

void Ca65DataDirectives::EmitParts (Ca65ExprOp part)
{
    do
    {
        m_context.segments.EmitExpr (Ca65Expr::MakeUnary (part, m_exprs.Parse()), 1, false);
    }
    while (m_context.tokens.TryAccept (Ca65TokenKind::Comma));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65DataDirectives::TryParseByte
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65DataDirectives::TryParseByte (Byte & value)
{
    constexpr int32_t  kMaxByte = 0xFF;
    int32_t            parsed   = m_exprs.ParseConstant();
    bool               isByte   = parsed >= 0 && parsed <= kMaxByte;



    if (isByte)
    {
        value = (Byte) parsed;
    }
    else
    {
        m_context.tokens.ReportHere (std::format ("The value does not fit in a byte: {}", parsed));
        m_context.tokens.SkipToEndOfLine();
    }

    return isByte;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65DataDirectives::Reserve
//
////////////////////////////////////////////////////////////////////////////////

void Ca65DataDirectives::Reserve()
{
    constexpr int32_t  kMaxCount = 0xFFFF;
    int32_t            count     = m_exprs.ParseConstant();
    Byte               fill      = 0;
    bool               hasFill   = false;



    if (count < 0 || count > kMaxCount)
    {
        m_context.tokens.ReportHere (std::format ("The byte count must be from 0 to {}, not {}", kMaxCount, count));
        m_context.tokens.SkipToEndOfLine();
        return;
    }

    hasFill = m_context.tokens.TryAccept (Ca65TokenKind::Comma);

    if (!hasFill || TryParseByte (fill))
    {
        m_context.segments.EmitFill ((uint32_t) count, hasFill ? std::optional<Byte> (fill) : std::nullopt);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65DataDirectives::Align
//
////////////////////////////////////////////////////////////////////////////////

void Ca65DataDirectives::Align()
{
    constexpr int32_t  kMaxAlignment = 0x10000;
    Ca65Position       position      = m_context.tokens.Current().position;
    int32_t            alignment     = m_exprs.ParseConstant();
    int64_t            combined      = 0;
    uint32_t           added         = 0;
    Byte               fill          = 0;
    bool               hasFill       = false;



    if (alignment <= 0 || alignment > kMaxAlignment)
    {
        m_context.tokens.ReportHere (std::format ("The alignment must be from 1 to {}, not {}", kMaxAlignment, alignment));
        m_context.tokens.SkipToEndOfLine();
        return;
    }

    hasFill = m_context.tokens.TryAccept (Ca65TokenKind::Comma);

    if (!hasFill || TryParseByte (fill))
    {
        combined = std::lcm ((int64_t) m_context.segments.GetActive().alignment, (int64_t) alignment);

        if (combined > kMaxAlignment)
        {
            m_context.diagnostics.AddError (position, std::format ("The alignments in this segment combine to {}, and the limit is {}", combined, kMaxAlignment));
        }
        else
        {
            added = m_context.segments.Align ((uint32_t) alignment, hasFill ? std::optional<Byte> (fill) : std::nullopt);
        }
    }

    if (added != 0 && m_context.options.ca65.warnAlignWaste)
    {
        m_context.diagnostics.AddWarning (position, std::format ("The alignment adds {} {}", added, added == 1 ? "byte" : "bytes"), 0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65DataDirectives::EmitTag
//
//  Reserves the size of a struct, or of an array of them.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65DataDirectives::EmitTag()
{
    constexpr int32_t    kMaxSize = 0xFFFF;
    Ca65TokenStream    & tokens   = m_context.tokens;
    std::string          name     = tokens.Current().text;
    Ca65Scope          * scope    = m_exprs.FindScope();
    bool                 isStruct = scope != nullptr && scope->kind == Ca65ScopeKind::Struct && scope->byteSize.has_value();
    int64_t              size     = isStruct ? *scope->byteSize : 0;



    if (!isStruct)
    {
        tokens.ReportHere ("There is no finished .struct or .union with this name: " + name);
        tokens.SkipToEndOfLine();
        return;
    }

    if (tokens.TryAccept (Ca65TokenKind::Comma))
    {
        size *= m_exprs.ParseConstant();
    }

    if (size < 0 || size > kMaxSize)
    {
        tokens.ReportHere (std::format ("The byte count must be from 0 to {}, not {}", kMaxSize, size));
        size = 0;
    }

    m_context.segments.EmitFill ((uint32_t) size, std::nullopt);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65DataDirectives::MapCharacter
//
////////////////////////////////////////////////////////////////////////////////

void Ca65DataDirectives::MapCharacter()
{
    Byte  from = 0;
    Byte  to   = 0;



    if (TryParseByte (from) && m_context.tokens.TryConsume (Ca65TokenKind::Comma, "a comma") && TryParseByte (to))
    {
        m_context.characters[from] = to;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65DataDirectives::RestoreCharMap
//
////////////////////////////////////////////////////////////////////////////////

void Ca65DataDirectives::RestoreCharMap()
{
    if (m_savedCharMaps.empty())
    {
        m_context.tokens.ReportHere (".popcharmap has no .pushcharmap");
    }
    else
    {
        m_context.characters = m_savedCharMaps.back();
        m_savedCharMaps.pop_back();
    }
}
