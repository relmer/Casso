#pragma once

#include "Pch.h"
#include "Debugger/DebugCommand.h"
#include "Debugger/IDebugTarget.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BankList
//
//  The list of memory spaces a memory window or a disassembly view can be
//  put in, on a machine with banks. A space is its command word, as BANK2,
//  and the current view is the empty word.
//
////////////////////////////////////////////////////////////////////////////////

class BankList
{
public:
    using GetChosenFn = std::function<std::string()>;
    using ChooseFn    = std::function<void (const std::string & word)>;

    static std::wstring                    GetLabel       (const std::string & word);

    //  The current view, then each space once, in the machine's order.
    static std::vector<std::string>        GetWords       (const std::vector<DebugMemorySpace> & spaces);

    //  The list's rows, with the chosen one checked as the list opens.
    static std::vector<DxuiPopupMenuItem>  BuildItems     (const std::vector<DebugMemorySpace> & spaces, const GetChosenFn & getChosen, const ChooseFn & choose);

    //  The address itself where the space has it, and else the start of the
    //  space's last range.
    static Word                            GetAddressIn   (const std::vector<DebugMemorySpace> & spaces, const std::string & word, Word address);

    //  An address in a space as a Go to box takes it, as BANK2:3000.
    static std::string                     GetAddressText (const std::string & word, Word address);

    //  The character after a space word in a mode's commands.
    static char                            GetSeparator   (CommandMode mode);
};
