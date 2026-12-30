#include "Pch.h"

#include "Debugger/ConditionContext.h"
#include "Debugger/DebugExpressionEvaluator.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ConditionContext::ConditionContext
//
////////////////////////////////////////////////////////////////////////////////

ConditionContext::ConditionContext (
    const IDebugExpressionContext  & inner,
    std::optional<Word>              access,
    std::optional<Byte>              value) :
    m_inner  (inner),
    m_access (access),
    m_value  (value)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConditionContext::IsMet
//
////////////////////////////////////////////////////////////////////////////////

bool ConditionContext::IsMet (
    const Expression                & condition,
    const IDebugExpressionContext   & inner,
    std::optional<Word>               access,
    std::optional<Byte>               value,
    std::optional<int32_t>          & result)
{
    std::string  error;



    return IsMet (condition, inner, access, value, result, error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConditionContext::IsMet
//
//  A condition with a C variable in it is evaluated as C. One that fails
//  is met, so the program stops with the reason in error. One whose variable
//  isn't in scope is not met, or a breakpoint would stop at every hit outside
//  the variable's function, and error has the reason. A condition that
//  only C's grammar accepts, with no C variable of the loaded program in it,
//  cannot be evaluated: the C debug information it was written for is not
//  loaded, or was turned off when the program changed. It is met too, with
//  the reason in error, since a breakpoint that never stops reports nothing.
//
//  An error is a reason only. The text it goes in has the condition already.
//
////////////////////////////////////////////////////////////////////////////////

bool ConditionContext::IsMet (
    const Expression                & condition,
    const IDebugExpressionContext   & inner,
    std::optional<Word>               access,
    std::optional<Byte>               value,
    std::optional<int32_t>          & result,
    std::string                     & error)
{
    ConditionContext  context   (inner, access, value);
    int32_t           evaluated = 0;
    HRESULT           hr        = S_OK;
    bool              isC       = false;
    bool              isTrue    = false;



    result.reset();
    error.clear();

    if (condition.IsEmpty())
    {
        return true;
    }

    if (condition.isPascal || inner.IsPascalExpression (condition.text))
    {
        hr = inner.TestPascal (condition.text, isTrue, error);
        return isTrue || FAILED (hr);
    }

    isC = inner.IsCExpression (condition.text);

    if (condition.isC && !isC)
    {
        error = "It is a C expression, and no C debug information for it is loaded.";
        return true;
    }

    if (isC)
    {
        hr = inner.EvaluateC (condition.text, evaluated, error);

        if (FAILED (hr))
        {
            return hr != kNotInScope;
        }

        result = evaluated;
        return evaluated != 0;
    }

    hr = DebugExpressionEvaluator::Evaluate (condition, context, evaluated, error);

    if (FAILED (hr))
    {
        error.clear();
        return false;
    }

    result = evaluated;
    return evaluated != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConditionContext::Validate
//
//  Evaluated against the machine as it is now, with ACCESS and VALUE 0, to
//  find an unknown name or an I/O read. A division by zero is not an error
//  here: the divisor is whatever the machine holds when the condition is
//  tested. A C or Pascal expression is not evaluated, since its variables are
//  in scope only where the breakpoint stops. One that only Pascal's grammar reads
//  needs a variable of a Pascal program.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ConditionContext::Validate (
    const Expression                & condition,
    const IDebugExpressionContext   & inner,
    bool                              hasAccess,
    bool                              hasValue,
    std::string                     & error)
{
    HRESULT              hr       = S_OK;
    std::optional<Word>  access   = hasAccess ? std::optional<Word> (0) : std::nullopt;
    std::optional<Byte>  value    = hasValue  ? std::optional<Byte> (0) : std::nullopt;
    ConditionContext     context  (inner, access, value);
    int32_t              result   = 0;
    bool                 isIoRead = false;
    bool                 isPascal = inner.IsPascalExpression (condition.text);
    bool                 isOther  = condition.isC || isPascal || inner.IsCExpression (condition.text);



    BAIL_OUT_IF (isOther, S_OK);
    CBRFEx (!condition.isPascal, E_INVALIDARG, error = condition.otherError);

    hr       = DebugExpressionEvaluator::Evaluate (condition, context, result, error, EvaluationMode::Check);
    isIoRead = context.m_ioRead.has_value();

    CBRFEx (!isIoRead, E_INVALIDARG,
            error = std::format ("The condition reads ${:04X}, an I/O address. Reading it would change the machine.", *context.m_ioRead));
    CHR    (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConditionContext::TryGetRegister
//
////////////////////////////////////////////////////////////////////////////////

bool ConditionContext::TryGetRegister (const std::string & name, Word & value) const
{
    return m_inner.TryGetRegister (name, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConditionContext::TryPeek
//
////////////////////////////////////////////////////////////////////////////////

bool ConditionContext::TryPeek (Word address, Byte & value) const
{
    if (address >= kIoFirst && address <= kIoLast)
    {
        if (!m_ioRead.has_value())
        {
            m_ioRead = address;
        }

        return false;
    }

    return m_inner.TryPeek (address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConditionContext::TryResolveSymbol
//
//  ACCESS and VALUE come first, where the hit provides them, so a program
//  symbol of either name cannot hide them. A register letter is always the
//  register: a C global called `x` is a symbol too.
//
////////////////////////////////////////////////////////////////////////////////

bool ConditionContext::TryResolveSymbol (const std::string & name, Word & address) const
{
    if (m_access.has_value() && _stricmp (name.c_str(), "ACCESS") == 0)
    {
        address = *m_access;
        return true;
    }

    if (m_value.has_value() && _stricmp (name.c_str(), "VALUE") == 0)
    {
        address = *m_value;
        return true;
    }

    return !DebugExpressionEvaluator::IsRegisterLetter (name) && m_inner.TryResolveSymbol (name, address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConditionContext::GetSymbolRevision
//
//  ACCESS and VALUE change at every hit.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t ConditionContext::GetSymbolRevision (const std::string & name) const
{
    if (_stricmp (name.c_str(), "ACCESS") == 0 || _stricmp (name.c_str(), "VALUE") == 0)
    {
        return 0;
    }

    return m_inner.GetSymbolRevision (name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConditionContext::IsCExpression
//
////////////////////////////////////////////////////////////////////////////////

bool ConditionContext::IsCExpression (const std::string & text) const
{
    return m_inner.IsCExpression (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConditionContext::EvaluateC
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ConditionContext::EvaluateC (const std::string & text, int32_t & value, std::string & error) const
{
    return m_inner.EvaluateC (text, value, error);
}
