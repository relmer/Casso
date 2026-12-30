#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalIdentifiers
//
//  Which identifiers a program can declare without a loss of something Pascal has.
//
////////////////////////////////////////////////////////////////////////////////

class PascalIdentifiers
{
public:
    static bool  IsValid       (std::string_view text);

    //  Reserved and predeclared words, by the characters the compiler reads.
    static bool  IsPredeclared (std::string_view identifier);
};
