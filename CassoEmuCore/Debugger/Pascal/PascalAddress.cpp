#include "Pch.h"

#include "Debugger/Pascal/PascalAddress.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalAddress::GetDebugAddress
//
////////////////////////////////////////////////////////////////////////////////

DebugAddress PascalAddress::GetDebugAddress (PCodeAddress address)
{
    uint32_t  place = GetPlace (address);



    if (GetExtension (address) == 0)
    {
        return DebugAddress ((Word) address);
    }

    return DebugAddress::MakeBank ((Byte) (place / kBankBytes), (Word) (place % kBankBytes + DebugAddress::kFirstBanked));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalAddress::GetPlace
//
////////////////////////////////////////////////////////////////////////////////

uint32_t PascalAddress::GetPlace (PCodeAddress address)
{
    return (GetExtension (address) & kBankMask) * kBankBytes + (Word) address;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalAddress::GetPlace
//
////////////////////////////////////////////////////////////////////////////////

uint32_t PascalAddress::GetPlace (const DebugAddress & mapped)
{
    if (mapped.GetSpace() == DebugAddressSpace::Bank)
    {
        return mapped.GetBank() * kBankBytes + mapped.GetAddress() - DebugAddress::kFirstBanked;
    }

    return (mapped.GetSpace() == DebugAddressSpace::CurrentView) ? mapped.GetAddress() : (kNoPlace | mapped.GetAddress());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalAddress::Format
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalAddress::Format (PCodeAddress address)
{
    return GetDebugAddress (address).FormatListed();
}
