#include "Pch.h"

#include "Ca65Conditionals.h"
#include "Ca65Context.h"
#include "Ca65ExprParser.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Conditionals::Ca65Conditionals
//
////////////////////////////////////////////////////////////////////////////////

Ca65Conditionals::Ca65Conditionals (Ca65Context & context, Ca65ExprParser & exprs) :
    m_context (context),
    m_exprs   (exprs)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Conditionals::IsConditional
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Conditionals::IsConditional (Ca65Keyword keyword)
{
    bool  isConditional = false;



    switch (keyword)
    {
        case Ca65Keyword::Else:
        case Ca65Keyword::ElseIf:
        case Ca65Keyword::EndIf:
        case Ca65Keyword::If:
        case Ca65Keyword::IfBlank:
        case Ca65Keyword::IfConst:
        case Ca65Keyword::IfDef:
        case Ca65Keyword::IfNotBlank:
        case Ca65Keyword::IfNotConst:
        case Ca65Keyword::IfNotDef:
        case Ca65Keyword::IfNotRef:
        case Ca65Keyword::IfOtherCpu:
        case Ca65Keyword::IfP02:
        case Ca65Keyword::IfP02X:
        case Ca65Keyword::IfPc02:
        case Ca65Keyword::IfPsc02:
        case Ca65Keyword::IfRef:
            isConditional = true;
            break;

        default:
            break;
    }

    return isConditional;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Conditionals::TryRun
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Conditionals::TryRun()
{
    Ca65TokenStream  & tokens = m_context.tokens;
    bool               isOurs = tokens.Is (Ca65TokenKind::Keyword) && IsConditional (tokens.Current().keyword);



    if (isOurs)
    {
        do
        {
            RunOne();
        }
        while (!m_context.conditions.IsActive() && !tokens.Is (Ca65TokenKind::EndOfFile));
    }

    return isOurs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Conditionals::RunOne
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Conditionals::RunOne()
{
    Ca65TokenStream  & tokens  = m_context.tokens;
    Ca65Keyword        keyword = tokens.Is (Ca65TokenKind::Keyword) ? tokens.Current().keyword : Ca65Keyword::None;



    if (!IsConditional (keyword))
    {
        tokens.Advance();
    }
    else if (keyword == Ca65Keyword::Else)
    {
        RunElse();
    }
    else if (keyword == Ca65Keyword::ElseIf)
    {
        RunElseIf();
    }
    else if (keyword == Ca65Keyword::EndIf)
    {
        RunEndIf();
    }
    else
    {
        RunIf();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Conditionals::RunElse
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Conditionals::RunElse()
{
    if (m_context.conditions.TryReverse())
    {
        m_context.tokens.Advance();
        ExpectEndOfLine();
    }
    else
    {
        m_context.tokens.ReportHere (".else has no .if, or its .if already has an .else");
        m_context.tokens.SkipToEndOfLine();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Conditionals::RunElseIf
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Conditionals::RunElseIf()
{
    Ca65Position  position = m_context.tokens.Current().position;
    bool          isActive = false;
    bool          isTrue   = false;



    if (!m_context.conditions.TryReverse())
    {
        m_context.tokens.ReportHere (".elseif has no .if, or it follows .else");
        m_context.tokens.SkipToEndOfLine();
        return;
    }

    isActive = m_context.conditions.IsActive();
    m_context.tokens.Advance();

    if (isActive)
    {
        isTrue = m_exprs.ParseConstant() != 0;
        ExpectEndOfLine();
    }

    m_context.conditions.Open (position, m_context.tokens.GetFileDepth(), true);
    m_context.conditions.SetCondition (isTrue);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Conditionals::RunEndIf
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Conditionals::RunEndIf()
{
    if (!m_context.conditions.TryClose())
    {
        m_context.tokens.ReportHere (".endif has no .if");
    }

    m_context.tokens.Advance();
    ExpectEndOfLine();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Conditionals::RunIf
//
//  Inside a block that is skipped, the condition is not read: its symbols may
//  not exist.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Conditionals::RunIf()
{
    Ca65Position  position = m_context.tokens.Current().position;
    Ca65Keyword   keyword  = m_context.tokens.Current().keyword;
    bool          isTrue   = false;



    m_context.tokens.Advance();

    if (m_context.conditions.IsActive())
    {
        isTrue = Evaluate (keyword);
        ExpectEndOfLine();
    }

    m_context.conditions.Open (position, m_context.tokens.GetFileDepth(), false);
    m_context.conditions.SetCondition (isTrue);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Conditionals::Evaluate
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Conditionals::Evaluate (Ca65Keyword keyword)
{
    Ca65Processor::Model  model  = m_context.processor.GetModel();
    bool                  isTrue = false;



    switch (keyword)
    {
        case Ca65Keyword::If:
            isTrue = m_exprs.ParseConstant() != 0;
            break;

        case Ca65Keyword::IfBlank:
            isTrue = TestBlank();
            break;

        case Ca65Keyword::IfNotBlank:
            isTrue = !TestBlank();
            break;

        case Ca65Keyword::IfConst:
            isTrue = TestConstant();
            break;

        case Ca65Keyword::IfNotConst:
            isTrue = !TestConstant();
            break;

        case Ca65Keyword::IfDef:
            isTrue = TestSymbol (true);
            break;

        case Ca65Keyword::IfNotDef:
            isTrue = !TestSymbol (true);
            break;

        case Ca65Keyword::IfRef:
            isTrue = TestSymbol (false);
            break;

        case Ca65Keyword::IfNotRef:
            isTrue = !TestSymbol (false);
            break;

        case Ca65Keyword::IfP02:
            isTrue = model == Ca65Processor::Model::Mos6502;
            break;

        case Ca65Keyword::IfP02X:
            isTrue = model == Ca65Processor::Model::Nmos6502X;
            break;

        case Ca65Keyword::IfPsc02:
            isTrue = model == Ca65Processor::Model::Cmos65SC02;
            break;

        case Ca65Keyword::IfPc02:
            isTrue = model == Ca65Processor::Model::Cmos65C02;
            break;

        default:
            break;
    }

    return isTrue;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Conditionals::TestSymbol
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Conditionals::TestSymbol (bool isDefinition)
{
    Ca65Symbol  * symbol = m_exprs.FindSymbol();



    return symbol != nullptr && (isDefinition ? symbol->isDefined : symbol->isReferenced);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Conditionals::TestConstant
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Conditionals::TestConstant()
{
    return m_context.analyzer.Analyze (*m_exprs.Parse()).IsConstant();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Conditionals::TestBlank
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Conditionals::TestBlank()
{
    bool  isBlank = m_context.tokens.IsEndOfLine();



    m_context.tokens.SkipToEndOfLine();

    return isBlank;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Conditionals::ExpectEndOfLine
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Conditionals::ExpectEndOfLine()
{
    if (!m_context.tokens.IsEndOfLine())
    {
        m_context.tokens.ReportExpected ("the end of the line");
        m_context.tokens.SkipToEndOfLine();
    }
}
