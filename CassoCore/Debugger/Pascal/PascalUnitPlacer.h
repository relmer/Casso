#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PascalDeclarations.h"

struct PascalCodeSegment;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUnitPlacer
//
//  Where a program has the variables of a unit it was linked with. A unit's listing
//  counts them from 1, and the Linker moves them: the interface's together, to after
//  those of the units before it, and each one after IMPLEMENTATION separately, to
//  after the program's.
//
//  The unit's code file has 0 in the code for each word and the places the Linker
//  changes, so the program's code has the word there. Without that file, the
//  interface's variables are placed by the program's listing, which has them too.
//
////////////////////////////////////////////////////////////////////////////////

class PascalUnitPlacer
{
public:
    //  Whether a unit's code file has the code that was linked into a program.
    static bool                IsSameCode (const PascalCodeSegment & linked, const PascalCodeSegment & unit);

    //  The unit's declarations with its variables at their words in the program.
    //  `unit` is the unlinked code, and `program` the declarations of the program's
    //  listing. Either can be null. A variable with no place is so marked.
    static PascalDeclarations  Place      (const PascalDeclarations & declarations, int segment, const PascalCodeSegment & linked, const PascalCodeSegment * unit, const PascalDeclarations * program);

private:
    //  The word of each variable in the Linker's list, by the characters of the
    //  identifier that the compiler reads.
    using Words = std::map<std::string, int>;

    static Words               ReadWords  (const PascalCodeSegment & linked, const PascalCodeSegment & unit);
    static std::optional<int>  FindShift  (const PascalScope & scope, const Words & words);
    static std::optional<int>  FindShift  (const PascalScope & scope, const PascalDeclarations & program, int segment);
    static int                 ReadWord   (const PascalCodeSegment & segment, size_t at);
};
