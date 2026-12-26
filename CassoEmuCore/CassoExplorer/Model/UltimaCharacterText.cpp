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



    line += (line.empty() || className.empty()) ? className : L" " + className;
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
//  UltimaCharacterText::GetItemGroups
//
////////////////////////////////////////////////////////////////////////////////

std::vector<UltimaCharacterText::ItemGroup> UltimaCharacterText::GetItemGroups (std::span<const UltimaField> fields)
{
    using Id = UltimaField::Id;

    struct Kind
    {
        const wchar_t    * heading;
        std::vector<Id>    ids;
    };

    const Kind              kinds[] = { { L"Weapons", { Id::Weapon } },
                                        { L"Armor",   { Id::Armor } },
                                        { L"Spells",  { Id::Spell } },
                                        { L"Items",   { Id::Torch, Id::Gem, Id::Key, Id::Powder, Id::Tool, Id::Item } } };
    std::vector<ItemGroup>  groups;



    for (const Kind & kind : kinds)
    {
        ItemGroup  group { kind.heading, {} };

        for (const UltimaField & field : fields)
        {
            if (std::ranges::contains (kind.ids, field.id))
            {
                group.fields.push_back (field);
            }
        }

        if (!group.fields.empty())
        {
            groups.push_back (std::move (group));
        }
    }

    return groups;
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
