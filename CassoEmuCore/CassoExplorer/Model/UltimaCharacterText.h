#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/UltimaFields.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterText
//
//  The text of the Ultima character editor: the line under a character's
//  name, a row of the list, and the groups of the inventory.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaCharacterText
{
public:
    struct ItemGroup
    {
        std::wstring              heading;
        std::vector<UltimaField>  fields;
    };

    //  Elf paladin, male. An empty part is left out.
    static std::wstring            GetIdentityLine (const std::wstring & race, const std::wstring & className, const std::wstring & sex);

    //  The name, then the class and the level, as ROB  Paladin 1.
    //  `outMutedAt` is where the class starts.
    static std::wstring            GetListRow      (const std::wstring & name, const std::wstring & className, std::optional<int> level, size_t & outMutedAt);

    //  The fields that are counts of items, by kind. A kind with no fields
    //  isn't in the result.
    static std::vector<ItemGroup>  GetItemGroups   (std::span<const UltimaField> fields);

    //  Each different line once, in order.
    static std::wstring            JoinLines       (const std::vector<std::wstring> & lines);

private:
    static std::wstring            Capitalize      (std::wstring text);
};
