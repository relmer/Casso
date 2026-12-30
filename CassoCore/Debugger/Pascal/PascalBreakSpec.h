#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PascalPosition.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalBreakSpec
//
//  What a Pascal breakpoint stops at. Its text is what follows BP PASCAL:
//
//      <segment>.<procedure>[+offset] [IN <hash>]
//      <file>:<line> [AT <segment>.<procedure>+<offset>] [IN <hash>]
//      CHANGE <expression> [AT <segment>.<procedure>] [IN <hash>]
//      ERROR [number]
//
//  The procedure of a change is the one that declares the variable: the program
//  for a global.
//
//  A segment is its number, or its name until the breakpoint is set. The hash
//  is of the segment's code (PascalCodeSegment). With none, the breakpoint
//  stops in any segment with that number.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalBreakSpec
{
    enum class Kind
    {
        Code,
        Line,
        Change,
        Error,
    };

    Kind                kind        = Kind::Code;
    std::string         segmentName;   // empty once position has the number
    PascalPosition      position;
    bool                hasPosition = false;
    std::string         file;
    int                 line        = 0;
    std::string         expression;
    std::optional<int>  error;   // absent for any error

    static bool         TryParse       (const std::string & text, PascalBreakSpec & outSpec, std::string & outError);
    static std::string  FormatPosition (const PascalPosition & position);

    //  The text that sets the same breakpoint again.
    std::string         Format         () const;

    //  A few words for a list: `1.3+14`, `DEMO.TEXT:12`.
    std::string         GetPlace       () const;

    bool  operator== (const PascalBreakSpec & other) const = default;

private:
    static bool  TryParseNumber    (std::string_view text, int & outValue);
    static bool  TryParsePlace     (std::string_view text, PascalBreakSpec & ioSpec);
    static bool  TryTakeWord       (std::string & ioText, const char * word, std::string & outArgument);
};
