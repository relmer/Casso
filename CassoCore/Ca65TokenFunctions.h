#pragma once

#include "Ca65Token.h"





struct Ca65Context;
class  Ca65ExprParser;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65TokenFunctions
//
//  The functions whose result is a token or a list of tokens: .concat, .ident,
//  .left, .mid, .right, .sprintf, and .string.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65TokenFunctions
{
public:
    Ca65TokenFunctions (Ca65Context & context, Ca65ExprParser & exprs);

    //  Replaces the current token with the function's result. Other functions
    //  are left for the expression parser.
    void  Run();

private:
    //  The part of a .sprintf conversion before its letter.
    struct Format
    {
        bool                   isLeft      = false;     // -
        bool                   hasPlus     = false;     // +
        bool                   hasSpace    = false;     // a space
        bool                   hasPrefix   = false;     // #
        bool                   isZeroed    = false;     // 0
        size_t                 width       = 0;
        std::optional<size_t>  precision;
    };

    void  RunConcat   ();
    void  RunIdent    ();
    void  RunStringOf ();
    void  RunSprintf  ();
    void  RunSlice    (Ca65Keyword function);

    bool         TryReadString  (std::string & text);
    void         Finish         (Ca65TokenKind kind, const std::string & text);
    Format       TakeFormat     (const std::string & text, size_t & at);
    size_t       TakeNumber     (const std::string & text, size_t & at);
    std::string  FormatArgument (const Format & format, char conversion);
    void         ReportFormat   ();

    static bool         TryTakeFlag   (Format & format, char flag);
    static std::string  FormatInteger (const Format & format, char conversion, int32_t value);
    static std::string  FormatText    (const Format & format, const std::string & text);

    Ca65Context     & m_context;
    Ca65ExprParser  & m_exprs;
};
