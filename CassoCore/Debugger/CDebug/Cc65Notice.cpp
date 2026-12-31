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
                        "cc65 debug files have no types and no reliable locations for local variables, so C values aren't shown. "
                        "You can step and set breakpoints by source line, and use functions and globals by name. "
                        "For full C debugging, build with llvm-mos.",
                        fileName);
}
