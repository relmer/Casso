#pragma once

#include "Pch.h"

struct PascalCodeSegment;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeCallee
//
//  The words a call takes from the evaluation stack and the words it pushes. A
//  function's parameters include the two words the caller pushes for its result.
//
////////////////////////////////////////////////////////////////////////////////

struct PCodeCallee
{
    int  parameterWords = 0;
    int  resultWords    = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeSystemCall
//
//  A procedure the compiler writes calls to without the program declaring it: in
//  the operating system's segment 0, or in the library's units for long integers
//  and reals. The numbers are the same in Apple Pascal 1.0 to 1.3.
//
////////////////////////////////////////////////////////////////////////////////

struct PCodeSystemCall
{
    int           segment    = 0;
    int           procedure  = 0;
    const char  * identifier = nullptr;     // the UCSD system's name for it
    PCodeCallee   callee;

    static const PCodeSystemCall *  Find (int segment, int procedure);
};





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeCalleeTable
//
//  The callees of a program's calls: the procedures of every segment added, and
//  the system calls.
//
////////////////////////////////////////////////////////////////////////////////

class PCodeCalleeTable
{
public:
    void                        AddSegment (const PascalCodeSegment & segment);
    void                        AddCallee  (int segment, int procedure, const PCodeCallee & callee) { m_callees[{ segment, procedure }] = callee; }

    //  Absent for a segment that isn't in the table, and for an assembly
    //  procedure, which has no record of its parameters.
    std::optional<PCodeCallee>  Find       (int segment, int procedure) const;

    //  The long integer unit's segment, whose procedure 4 is every operation.
    //  The caller pushes the operation's number last.
    static constexpr int  kLongIntegerSegment   = 30;
    static constexpr int  kLongIntegerProcedure = 4;

private:
    std::map<std::pair<int, int>, PCodeCallee>  m_callees;
};
