#include "Pch.h"

#include "Debugger/IDiagnosticsProvider.h"
#include "Debugger/DiagnosticsSnapshot.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IDiagnosticsProvider::MakeFlagRow
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticsRow IDiagnosticsProvider::MakeFlagRow (const std::string & label, bool on, const std::string & tip)
{
    return DiagnosticsRow { label, on ? "on" : "off", {}, true, tip };
}





////////////////////////////////////////////////////////////////////////////////
//
//  IDiagnosticsProvider::MakeHexRow
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticsRow IDiagnosticsProvider::MakeHexRow (const std::string & label, uint32_t value, int digits)
{
    return DiagnosticsRow { label, std::format ("${:0{}X}", value, digits), {} };
}





////////////////////////////////////////////////////////////////////////////////
//
//  IDiagnosticsProvider::MakeByteRow
//
//  The decode lists bit 7 first, the order a byte is written in.
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticsRow IDiagnosticsProvider::MakeByteRow (const std::string & label, Byte value, const std::array<const char *, 8> & bitNames)
{
    constexpr int   kTopBit = 7;
    DiagnosticsRow  row     = MakeHexRow (label, value, kByteDigits);



    for (int bit = kTopBit; bit >= 0; bit--)
    {
        const char  * name = bitNames[(size_t) (kTopBit - bit)];

        if (name == nullptr || *name == '\0')
        {
            continue;
        }

        row.bits.push_back ({ name, ((value >> bit) & 1) != 0 });
    }

    return row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IDiagnosticsProvider::MakeTextRow
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticsRow IDiagnosticsProvider::MakeTextRow (const std::string & label, const std::string & value)
{
    return DiagnosticsRow { label, value, {} };
}





////////////////////////////////////////////////////////////////////////////////
//
//  IDiagnosticsProvider::Find
//
////////////////////////////////////////////////////////////////////////////////

const IDiagnosticsProvider * IDiagnosticsProvider::Find (const std::vector<const IDiagnosticsProvider *> & providers, const std::string & name)
{
    auto  isSame = [] (const std::string & a, const std::string & b)
    {
        return a.size() == b.size() &&
               std::equal (a.begin(), a.end(), b.begin(), [] (char x, char y) { return tolower ((unsigned char) x) == tolower ((unsigned char) y); });
    };



    for (const IDiagnosticsProvider * provider : providers)
    {
        if (isSame (provider->GetDiagnosticsId(), name) || isSame (provider->GetDiagnosticsTitle(), name))
        {
            return provider;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IDiagnosticsProvider::GetIdColumnWidth
//
////////////////////////////////////////////////////////////////////////////////

size_t IDiagnosticsProvider::GetIdColumnWidth (const std::vector<const IDiagnosticsProvider *> & providers)
{
    constexpr size_t  kGap  = 2;
    size_t            width = 0;



    for (const IDiagnosticsProvider * provider : providers)
    {
        width = std::max (width, provider->GetDiagnosticsId().size());
    }

    return width + kGap;
}
