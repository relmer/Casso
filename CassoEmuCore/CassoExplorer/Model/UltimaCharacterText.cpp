#include "Pch.h"

#include "CassoExplorer/Model/UltimaCharacterText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterText::Capitalize
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaCharacterText::Capitalize (std::wstring text)
{
    if (!text.empty())
    {
        text[0] = (wchar_t) towupper (text[0]);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterText::GetIdentityLine
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaCharacterText::GetIdentityLine (const std::wstring & race, const std::wstring & className, const std::wstring & sex)
{
    std::wstring  line = race;
    std::wstring  kind = className;



    std::ranges::transform (kind, kind.begin(), [] (wchar_t c) { return (wchar_t) towlower (c); });
    line += (line.empty() || kind.empty()) ? kind : L" " + kind;
    line += (line.empty() || sex.empty()) ? sex : L", " + sex;

    return Capitalize (line);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterText::GetListRow
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaCharacterText::GetListRow (const std::wstring & name, const std::wstring & className, std::optional<int> level, size_t & outMutedAt)
{
    std::wstring  row = name + L"  ";



    outMutedAt = row.size();
    row       += Capitalize (className);

    if (level.has_value())
    {
        row += std::format (L" {}", *level);
    }

    return row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterText::GetPartyRow
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaCharacterText::GetPartyRow (int members, size_t & outMutedAt)
{
    std::wstring  row = L"Party  ";



    outMutedAt = row.size();

    return row + std::format (L"{} member{}", members, members == 1 ? L"" : L"s");
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterText::GetAttributeChangeText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaCharacterText::GetAttributeChangeText (const std::wstring & name, int value, int change)
{
    return change == 0 ? std::format (L"{} {}", name, value) : std::format (L"{} {} ({:+})", name, value, change);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterText::JoinLines
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaCharacterText::JoinLines (const std::vector<std::wstring> & lines)
{
    std::vector<std::wstring>  used;
    std::wstring               text;



    for (const std::wstring & line : lines)
    {
        if (line.empty() || std::ranges::contains (used, line))
        {
            continue;
        }

        text += (text.empty() ? L"" : L"\n") + line;
        used.push_back (line);
    }

    return text;
}
