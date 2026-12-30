#pragma once

#include "Debugger/Pascal/PascalTree.h"
#include "Debugger/Pascal/PCodeCalleeTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLibraryRoutine
//
//  A procedure or a function of a unit in Apple's SYSTEM.LIBRARY, by its segment
//  and number. A program calls it with no more about it than those in its code
//  file. The numbers are the same in Apple Pascal 1.0 to 1.3.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalLibraryRoutine
{
    static constexpr size_t  kMaxParameters = 9;

    int                                             segment       = 0;
    int                                             procedure     = 0;
    const char                                    * unit          = nullptr;
    const char                                    * identifier    = nullptr;
    PascalValueClass                                result        = PascalValueClass::None;
    std::array<PascalValueClass, kMaxParameters>    parameters    {};
    bool                                            isByReference = false;   // its string is a VAR parameter

    PCodeCallee                          GetCallee () const;

    static const PascalLibraryRoutine *  Find      (int segment, int procedure);

    //  The unit of a segment, or null.
    static const char *                  FindUnit  (int segment);

    //  TURTLEGRAPHICS' identifier for a color, or null.
    static const char *                  FindColor (int color);
};
