#pragma once

#include "Pch.h"

#include "Debugger/RegisterChangeSpec.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterChangeSpecText
//
//  A register change breakpoint as text: the arguments BPREG takes to set it
//  again, which BPSAVE writes and AppleWinParser reads back, and the words
//  the replies and the Breakpoints pane use. Values are hex, with no
//  prefix, as BPSAVE's other lines write them.
//
////////////////////////////////////////////////////////////////////////////////

class RegisterChangeSpecText
{
public:
    static constexpr const char *  kpszSyntax = "BPREG BANK|ENV|ZP [value|BIT n [0|1]] [IF expr]";

    //  BANK, ENV or ZP, or the register's letter B, E or Z, in any case.
    static bool          TryParseRegister (const std::string & word, ChangedRegister & reg);

    //  "BANK 2" or "ENV BIT 3 1", without the command word.
    static std::string   FormatArguments  (const RegisterChangeSpec & spec);

    //  "bank change to $02", "environment bit 3 change to 1".
    static std::string   GetDescription   (const RegisterChangeSpec & spec);

    //  The register's word in the Trigger column and the debugger's
    //  register letter: "Bank change" and "B".
    static const char *  GetTriggerText   (ChangedRegister reg);
    static const char *  GetLetter        (ChangedRegister reg);

    //  True when the register's change from previous to value stops.
    static bool          IsMatch          (const RegisterChangeSpec & spec, Byte previous, Byte value);

    //  One register's words, defined in the .cpp.
    struct Words;
};
