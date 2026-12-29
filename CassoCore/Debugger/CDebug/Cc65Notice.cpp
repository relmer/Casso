#include "Pch.h"

#include "Debugger/CDebug/Cc65Notice.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65Notice::GetText
//
//  `fileName` is the debug file's name without its folders.
//
////////////////////////////////////////////////////////////////////////////////

std::string Cc65Notice::GetText (std::string_view fileName)
{
    return std::format ("{} is a cc65 debug file. "
                        "cc65 debug files have no types and no reliable locations for local variables. "
                        "Source lines, breakpoints, stepping, and the names of functions and globals work. "
                        "For full C debugging, build with llvm-mos.",
                        fileName);
}
