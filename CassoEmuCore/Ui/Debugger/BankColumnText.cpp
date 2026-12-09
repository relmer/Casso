#include "Pch.h"

#include "Ui/Debugger/BankColumnText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BankColumnText::Format
//
//  The space's word, as in BANK2, SYSTEM or ROM, for an address in a fixed
//  space. In the current view, "All banks" for a range that reaches into
//  the switched region, which applies whatever bank is switched in, and
//  empty for one outside it.
//
////////////////////////////////////////////////////////////////////////////////

std::string BankColumnText::Format (const DebugAddress & space, Word first, Word last)
{
    bool  isInBankedRegion = first <= DebugAddress::kLastBanked && last >= DebugAddress::kFirstBanked;



    switch (space.GetSpace())
    {
    case DebugAddressSpace::Bank:   return std::format ("{}{:X}", DebugAddress::kBankWord, space.GetBank());
    case DebugAddressSpace::System: return std::string (DebugAddress::kSystemWord);
    case DebugAddressSpace::Rom:    return std::string (DebugAddress::kRomWord);
    case DebugAddressSpace::CurrentView:
        break;
    }

    return isInBankedRegion ? std::string (kpszAllBanks) : std::string();
}
