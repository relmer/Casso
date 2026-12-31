#pragma once

#include "Pch.h"
#include "Debugger/DebugAddress.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BankColumnText
//
//  The Bank column's text for an address or range in the panes that list
//  them, on a machine with banks.
//
////////////////////////////////////////////////////////////////////////////////

class BankColumnText
{
public:
    static constexpr const char *  kpszAllBanks = "All banks";

    static std::string  Format (const DebugAddress & space, Word first, Word last);
};
