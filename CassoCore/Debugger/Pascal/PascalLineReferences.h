#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PascalTokenizer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalReference
//
//  A variable in a line of Pascal, or a part of one: `HEAD`, `HEAD^.VALUE`,
//  `GRID[I, 2]`. root is the variable it starts with.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalReference
{
    std::string  text;
    std::string  root;
    bool         isAssigned = false;

    bool  operator== (const PascalReference & other) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLineReferences
//
//  The identifiers of a line that can be variables, with their fields, indexes,
//  and pointers. Nothing here has the declarations, so reserved words, constants,
//  and functions called with no parameters are references too.
//
////////////////////////////////////////////////////////////////////////////////

class PascalLineReferences
{
public:
    //  The value of an index, absent when it can't be worked out.
    using IndexFn = std::function<std::optional<std::string> (const std::string & expression)>;

    //  In the order of the line, those in an index after the one it is in. The
    //  assigned ones are on the left of `:=`, or are read by READ or READLN.
    static std::vector<PascalReference>  Get            (std::string_view line);

    //  A reference with the value of each index in place of its expression.
    static std::string                   ResolveIndexes (const std::string & reference, const IndexFn & getIndex);

    //  Whether a row's path is the reference, or a variable or part that the
    //  reference is in.
    static bool                          IsOnPath       (const std::string & path, const std::string & reference);

private:
    using Tokens = std::span<const PascalToken>;

    static size_t       FindClose (Tokens tokens, size_t open);
    static size_t       FindEnd   (Tokens tokens, size_t from);
    static std::string  Join      (Tokens tokens);
    static void         Scan      (Tokens tokens, size_t from, size_t to, std::vector<PascalReference> & ioReferences);
};
