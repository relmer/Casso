#pragma once

#include "Z80/Z80Registers.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80RegisterText
//
//  The console's lines for the Z80's registers, the same in every mode, since
//  none of the debuggers the modes come from has a form for them.
//
////////////////////////////////////////////////////////////////////////////////

class Z80RegisterText
{
public:
    //  With a register in only, a line with that one.
    static std::vector<std::string>  GetLines (const Z80Registers & registers, const std::string & only = {});
};
