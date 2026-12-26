#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterText
//
//  The text of the Ultima character editor: the line under a character's
//  name, a row of the list, and the lines of its note.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaCharacterText
{
public:
    //  Elf paladin, male. An empty part is left out.
    static std::wstring            GetIdentityLine (const std::wstring & race, const std::wstring & className, const std::wstring & sex);

    //  The name, then the class and the level, as ROB  Paladin 1.
    //  `outMutedAt` is where the class starts.
    static std::wstring            GetListRow      (const std::wstring & name, const std::wstring & className, std::optional<int> level, size_t & outMutedAt);

    //  Strength 24 (+3)
    static std::wstring            GetAttributeChangeText (const std::wstring & name, int value, int change);

    //  Party  4 members
    static std::wstring            GetPartyRow     (int members, size_t & outMutedAt);

    //  Each different line once, in order.
    static std::wstring            JoinLines       (const std::vector<std::wstring> & lines);

private:
    static std::wstring            Capitalize      (std::wstring text);
};
