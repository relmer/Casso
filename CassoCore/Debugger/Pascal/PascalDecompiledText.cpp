#include "Pch.h"

#include "Debugger/Pascal/PascalDecompiledText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDecompiledText::Find
//
////////////////////////////////////////////////////////////////////////////////

const DecompiledProcedure * PascalDecompiledText::Find (int segment, int procedure) const
{
    auto  found = std::ranges::find_if (procedures, [=] (const DecompiledProcedure & one) { return one.segment == segment && one.procedure == procedure; });



    return (found != procedures.end()) ? &*found : nullptr;
}
