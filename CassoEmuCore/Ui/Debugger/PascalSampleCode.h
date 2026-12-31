#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSampleCode
//
//  The program of the Pascal walkthrough: the segment Apple Pascal 1.3 compiled it
//  to, and the compiler's listing. They are those of the test fixture `tour`, and a
//  scenario test compares them.
//
////////////////////////////////////////////////////////////////////////////////

class PascalSampleCode
{
public:
    static std::span<const Byte>  GetSegment ();
    static std::string            GetListing ();
};
