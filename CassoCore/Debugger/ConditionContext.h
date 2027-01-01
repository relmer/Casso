#pragma once

#include "Debugger/IDebugExpressionContext.h"

struct Expression;
class DebugExpressionEvaluator;





////////////////////////////////////////////////////////////////////////////////
//
//  ConditionContext
//
//  What a breakpoint's IF expression is evaluated in: the session's
//  registers, memory and symbols, plus the pseudo-symbols ACCESS and VALUE
//  on a watch hit, which give the accessed address and the byte read or
//  written. A read of an I/O address is never made, because reading one
//  changes the machine; the first one attempted is recorded instead.
//
////////////////////////////////////////////////////////////////////////////////

class ConditionContext : public IDebugExpressionContext
{
public:
    ConditionContext (const IDebugExpressionContext & inner, std::optional<Word> access, std::optional<Byte> value);

    //  True when the condition is empty, or evaluates to nonzero; result
    //  receives the value when there is one. A condition that cannot be
    //  evaluated is not met, unless it is a C expression: that one is met,
    //  so the program stops, and error receives the reason. A C variable
    //  that isn't in scope is a condition not met, also with the reason. A
    //  Pascal expression that can't be evaluated is met for any reason.
    static bool     IsMet    (const Expression                & condition,
                              const IDebugExpressionContext   & inner,
                              std::optional<Word>               access,
                              std::optional<Byte>               value,
                              std::optional<int32_t>          & result);
    static bool     IsMet    (const Expression                & condition,
                              const IDebugExpressionContext   & inner,
                              std::optional<Word>               access,
                              std::optional<Byte>               value,
                              std::optional<int32_t>          & result,
                              std::string                     & error);

    //  Evaluates the condition once as it is set, with ACCESS and VALUE
    //  present as zero where the breakpoint provides them. Fails on an
    //  unknown symbol or any other error, and on a read of an I/O address.
    static HRESULT  Validate (const Expression                & condition,
                              const IDebugExpressionContext   & inner,
                              bool                              hasAccess,
                              bool                              hasValue,
                              std::string                     & error);

    bool      TryGetRegister    (const std::string & name, Word & value) const override;
    bool      TryPeek           (Word address, Byte & value) const override;
    bool      TryResolveSymbol  (const std::string & name, Word & address) const override;
    bool      IsZ80             () const override { return m_inner.IsZ80(); }
    uint64_t  GetSymbolRevision (const std::string & name) const override;
    bool      IsCExpression     (const std::string & text) const override;
    HRESULT   EvaluateC         (const std::string & text, int32_t & value, std::string & error) const override;

    bool      IsPascalExpression (const std::string & text) const override                                      { return m_inner.IsPascalExpression (text); }
    HRESULT   TestPascal         (const std::string & text, bool & isTrue, std::string & error) const override  { return m_inner.TestPascal (text, isTrue, error); }

private:
    static constexpr Word  kIoFirst = 0xC000;
    static constexpr Word  kIoLast  = 0xC0FF;

    const IDebugExpressionContext  & m_inner;
    std::optional<Word>              m_access;
    std::optional<Byte>              m_value;
    mutable std::optional<Word>      m_ioRead;
};
