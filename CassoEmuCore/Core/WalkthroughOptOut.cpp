#include "Pch.h"

#include "Core/WalkthroughOptOut.h"
#include "Seams/Win32RegistryReader.h"
#include "Seams/Win32UserClasses.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughOptOut::IsSet
//
////////////////////////////////////////////////////////////////////////////////

bool WalkthroughOptOut::IsSet()
{
    Win32RegistryReader  registry;



    return IsSet (registry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughOptOut::IsSet
//
//  Any value but 0 turns the walkthroughs off. They are on when the value is
//  absent, which is the usual case.
//
////////////////////////////////////////////////////////////////////////////////

bool WalkthroughOptOut::IsSet (const IRegistryReader & registry)
{
    DWORD    value = 0;
    HRESULT  hr    = registry.ReadDword (HKEY_CURRENT_USER, Win32UserClasses::kCassoRoot, kpszValue, value);



    return SUCCEEDED (hr) && value != 0;
}
