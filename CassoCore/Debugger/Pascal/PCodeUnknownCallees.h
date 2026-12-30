#pragma once

#include "Pch.h"

class  PascalCodeImage;
class  PCodeCalleeTable;
class  PCodeStackTracker;
struct PascalCodeSegment;
struct PCodeCallee;
struct PCodeLine;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeUnknownCallees
//
//  Works out what a procedure with no record of its parameters takes and returns,
//  an assembly procedure or one in a library that isn't on a mounted disk, from the calls
//  to it. What the stack has at a call is at most the caller's other values and
//  the arguments, so the least it has at any call is the arguments. The caller
//  takes a function's result from the stack after the call.
//
////////////////////////////////////////////////////////////////////////////////

class PCodeUnknownCallees
{
public:
    static void  Add (const PascalCodeImage & image, PCodeCalleeTable & ioCallees);

private:
    using Found = std::map<std::pair<int, int>, PCodeCallee>;

    //  A callee's result can be in the arguments of a call to another, so what
    //  one pass finds is used in the next.
    static constexpr int  kPasses = 4;

    static void  Scan            (const PascalCodeSegment & segment, const std::vector<PCodeLine> & lines, const PCodeCalleeTable & callees, const PCodeCalleeTable & guesses, Found & ioFound);
    static bool  IsStatementEnd  (const std::vector<PCodeLine> & lines, size_t at, int words);

    //  The words on the stack after a call, 0 for a procedure.
    static int   FindResult      (const PCodeCalleeTable & callees, int segment, const std::vector<PCodeLine> & lines, size_t call);
};
