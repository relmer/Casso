#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PCodeDialect.h"

struct PCodeLine;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeComments
//
//  What a p-code instruction does, in words, for the comment column of the P-code
//  pane. Identifiers are those the caller has for its variables and procedures.
//
////////////////////////////////////////////////////////////////////////////////

class PCodeComments
{
public:
    enum class Scope
    {
        Local,
        Outer,       // of a procedure around this one
        Global,
    };

    //  Each can be empty, and can return empty text for what has no identifier.
    struct Identifiers
    {
        std::function<std::string (Scope scope, int level, int number)>  findVariable;
        std::function<std::string (int segment, int procedure)>          findProcedure;
    };

    //  `segment` is the one the lines are in. Empty for a line that isn't an
    //  instruction.
    static std::string  Describe (const std::vector<PCodeLine> & lines, size_t at, int segment, const Identifiers & identifiers);

    //  Whether a constant of two words is a real number. A set's is followed by its
    //  count.
    static bool         IsRealConstant (const std::vector<PCodeLine> & lines, size_t at);

private:
    static std::string  DescribeVariable  (const PCodeLine & line, PCodeOp op, const Identifiers & identifiers);
    static std::string  DescribeCall      (const PCodeLine & line, PCodeOp op, int segment, const Identifiers & identifiers);
    static std::string  DescribeJump      (const PCodeLine & line, PCodeOp op);
    static std::string  DescribeCompare   (const PCodeLine & line, PCodeOp op);
    static std::string  DescribeConstant  (const std::vector<PCodeLine> & lines, size_t at);
    static std::string  DescribeMemory    (const PCodeLine & line, PCodeOp op);
    static std::string  DescribeCase      (const std::vector<PCodeLine> & lines, size_t at);
    static std::string  FormatWords       (int count);
    static const char * FindText          (PCodeOp op);
    static const char * FindStandardText  (int procedure);
};
