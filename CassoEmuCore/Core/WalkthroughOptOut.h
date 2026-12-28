#pragma once

#include "Pch.h"

class IRegistryReader;





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughOptOut
//
//  NoWalkthroughs, a DWORD in HKEY_CURRENT_USER\Software\Casso that stops the
//  walkthroughs in Casso Explorer, the debugger, and the disk inspector from
//  opening by themselves. Each checkout has a separate data folder, so the
//  preferences in one checkout don't apply to a build from another. The
//  registry value applies to every build the user runs.
//
////////////////////////////////////////////////////////////////////////////////

class WalkthroughOptOut
{
public:
    static constexpr const wchar_t * kpszValue = L"NoWalkthroughs";

    static bool  IsSet ();
    static bool  IsSet (const IRegistryReader & registry);
};
