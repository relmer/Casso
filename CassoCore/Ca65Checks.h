#pragma once

#include "Ca65Segments.h"





struct Ca65Context;
struct Ca65ExprSummary;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Checks
//
//  The checks at the end of an assembly that work without segment addresses.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65Checks
{
public:
    explicit Ca65Checks (Ca65Context & context);

    void  CheckSymbols ();
    void  CheckGuesses ();

    //  Sets the address size of a symbol that was not known where it is
    //  defined, and reports the symbols that nothing uses.
    void  ResolveSizes ();
    void  CheckUses    ();

    //  The range of a fragment's value. When the expression is not constant,
    //  only its address size is checked and `value` is not read.
    void  CheckValue   (const Ca65Fragment & fragment, const Ca65ExprSummary & summary, int32_t value);

private:
    static constexpr int  kBitsPerByte = 8;

    Ca65Context  & m_context;
};
