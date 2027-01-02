#include "Pch.h"

#include "Machines/Apple2/Common/UltimaParty.h"
#include "Machines/Apple2/Common/Ultima3Save.h"
#include "Machines/Apple2/Common/Ultima4Save.h"
#include "Machines/Apple2/Common/Ultima5Save.h"





constexpr UltimaParty::Home  UltimaParty::s_kHomes[] =
{
    { "Mariah",   30, 19 },
    { "Geoffrey", 24, 12 },
    { "Jaana",     4, 21 },
    { "Julia",    31, 16 },
    { "Dupre",    26,  4 },
    { "Katrina",   8,  7 },
    { "Sentri",   26,  5 },
    { "Gwenno",    2,  8 },
    { "Johne",    25,  1 },
    { "Gorn",     18, 16 },
    { "Maxwell",  32, 19 },
    { "Toshi",    31, 15 },
    { "Saduj",    17, 26 },
};





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaParty::GetSafePlace
//
////////////////////////////////////////////////////////////////////////////////

std::vector<UltimaParty::PlaceValue> UltimaParty::GetSafePlace (Game game)
{
    using Id = UltimaField::Id;



    switch (game)
    {
        case Game::Ultima1981: return { { Id::Map, 0, 0 }, { Id::Column, 0, 40 }, { Id::Row, 0, 40 }, { Id::Transport, 0, 0 } };
        case Game::Ultima1:    return { { Id::Map, 0, 0 }, { Id::Map, 1, 0 }, { Id::Column, 0, 39 }, { Id::Row, 0, 33 }, { Id::Transport, 0, 0 } };
        case Game::Ultima2:    return { { Id::Map, 0, 2 }, { Id::Column, 0, 18 }, { Id::Row, 0, 20 } };
        case Game::Ultima3:    return { { Id::Map, 0, 0 }, { Id::Column, 0, 44 }, { Id::Row, 0, 20 }, { Id::Transport, 0, Ultima3Save::kOnFoot } };
        case Game::Ultima4:    return { { Id::Map, 0, 0 }, { Id::Column, 0, 86 }, { Id::Row, 0, 108 }, { Id::Transport, 0, Ultima4Save::kOnFoot } };
        case Game::Ultima5:    return { { Id::Map, 0, 0 }, { Id::Column, 0, 86 }, { Id::Row, 0, 108 }, { Id::Transport, 0, Ultima5Save::kOnFoot } };
        default:               return {};
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaParty::GetMostMembers
//
////////////////////////////////////////////////////////////////////////////////

int UltimaParty::GetMostMembers (Game game)
{
    switch (game)
    {
        case Game::Ultima3: return Ultima3Save::kMaxParty;
        case Game::Ultima4: return Ultima4Save::kCharacters;
        case Game::Ultima5: return Ultima5Save::kMaxParty;
        default:            return 1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaParty::IsFirstPermanent
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaParty::IsFirstPermanent (Game game)
{
    return game == Game::Ultima4 || game == Game::Ultima5;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaParty::GetOldSlots
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> UltimaParty::GetOldSlots (const UltimaSavedGame & save)
{
    std::vector<int>  slots;



    for (size_t member : save.GetMembers())
    {
        slots.push_back (save.GetCharacters()[member].slot);
    }

    return slots;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaParty::SetMembers
//
//  The same members in the same order write nothing.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UltimaParty::SetMembers (const UltimaSavedGame & save, std::span<const int> slots, std::span<Byte> ioSectors)
{
    HRESULT  hr      = S_OK;
    bool     isValid = !slots.empty() && (int) slots.size() <= GetMostMembers (save.GetGame()) && ioSectors.size() == save.GetSectors().size()
                       && save.CanChangeMembers();
    bool     isSame  = std::ranges::equal (slots, GetOldSlots (save));



    if (isSame)
    {
        return S_OK;
    }

    CBR (isValid);

    switch (save.GetGame())
    {
        case Game::Ultima3: hr = SetUltima3Members (save, slots, ioSectors); break;
        case Game::Ultima4: hr = SetUltima4Members (save, slots, ioSectors); break;
        case Game::Ultima5: hr = SetUltima5Members (save, slots, ioSectors); break;
        default:            hr = E_FAIL;                                     break;
    }

    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaParty::SetUltima3Members
//
//  A member's record is in the members' sector, and a copy from when the
//  party was formed is in the roster. A member who leaves is copied to the
//  roster, as when the party is dispersed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UltimaParty::SetUltima3Members (const UltimaSavedGame & save, std::span<const int> slots, std::span<Byte> ioSectors)
{
    HRESULT                 hr      = S_OK;
    Ultima3Save::Layout     layout;
    std::vector<int>        old     = GetOldSlots (save);
    std::vector<Byte>       members ((size_t) Ultima3Save::kMaxParty * Ultima3Save::kRecordBytes, 0);
    std::span<Byte>         former;
    bool                    isFound = Ultima3Save::TryFindLayout (save.GetSectors(), layout);



    CBR (isFound);

    former = ioSectors.subspan (layout.membersAt, members.size());

    for (size_t i = 0; i < old.size(); i++)
    {
        std::span<Byte>  inRoster = ioSectors.subspan (layout.rosterAt + (size_t) old[i] * Ultima3Save::kRecordBytes, Ultima3Save::kRecordBytes);

        if (!std::ranges::contains (slots, old[i]))
        {
            std::ranges::copy (former.subspan (i * Ultima3Save::kRecordBytes, Ultima3Save::kRecordBytes), inRoster.begin());
            inRoster[Ultima3Save::kInPartyAt] = 0;
        }
    }

    for (size_t i = 0; i < slots.size(); i++)
    {
        std::span<Byte>  inRoster = ioSectors.subspan (layout.rosterAt + (size_t) slots[i] * Ultima3Save::kRecordBytes, Ultima3Save::kRecordBytes);
        auto             was      = std::ranges::find (old, slots[i]);
        std::span<Byte>  record   = was == old.end() ? inRoster : former.subspan ((size_t) (was - old.begin()) * Ultima3Save::kRecordBytes, Ultima3Save::kRecordBytes);

        record[Ultima3Save::kInPartyAt] = Ultima3Save::kInParty;
        std::ranges::copy (record, members.begin() + (ptrdiff_t) (i * Ultima3Save::kRecordBytes));
    }

    std::ranges::copy (members, former.begin());
    ioSectors[layout.partyAt + Ultima3Save::kSizeAt] = (Byte) slots.size();

    for (size_t i = 0; i < (size_t) Ultima3Save::kMaxParty; i++)
    {
        ioSectors[layout.partyAt + Ultima3Save::kSlotsAt + i] = i < slots.size() ? (Byte) (slots[i] + 1) : (Byte) 0;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaParty::SetUltima4Members
//
//  The first records are the members. The game swaps the record of a
//  companion who joins with the one after the last member. The same swaps
//  move one who leaves to the place after the last member.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UltimaParty::SetUltima4Members (const UltimaSavedGame & save, std::span<const int> slots, std::span<Byte> ioSectors)
{
    HRESULT              hr      = S_OK;
    std::vector<size_t>  roster;
    std::vector<size_t>  party;
    std::vector<int>     order ((size_t) Ultima4Save::kCharacters);
    std::vector<Byte>    records;
    bool                 isFound = Ultima4Save::TryFindFiles (save.GetSectors(), roster, party);



    CBR (isFound);

    std::iota (order.begin(), order.end(), 0);

    for (size_t i = 0; i < slots.size(); i++)
    {
        std::swap (order[i], *std::ranges::find (order, slots[i]));
    }

    records = UltimaSavedGame::ReadBytes (ioSectors, std::span (roster).first (order.size() * Ultima4Save::kRecordBytes));

    for (size_t i = 0; i < records.size(); i++)
    {
        ioSectors[roster[i]] = records[(size_t) order[i / Ultima4Save::kRecordBytes] * Ultima4Save::kRecordBytes + i % Ultima4Save::kRecordBytes];
    }

    ioSectors[party[Ultima4Save::kSizeAt]] = (Byte) slots.size();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaParty::SetUltima5Members
//
//  The first characters are the members, and the others move down for one
//  who joins. One who leaves is moved to the last slot, at the inn in
//  Britain, as when the game leaves a companion at an inn.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UltimaParty::SetUltima5Members (const UltimaSavedGame & save, std::span<const int> slots, std::span<Byte> ioSectors)
{
    HRESULT           hr        = S_OK;
    constexpr size_t  kWhereAt  = Ultima5Save::kNameBytes;
    constexpr size_t  kMonthsAt = Ultima5Save::kNameBytes + Ultima5Save::kRecordBytes - 1;
    std::vector<int>  old       = GetOldSlots (save);
    std::vector<int>                order (slots.begin(), slots.end());
    std::vector<size_t>             roster;
    std::vector<size_t>             party;
    std::vector<std::vector<Byte>>  characters;
    bool                            isFound  = Ultima5Save::TryFindFiles (save.GetSectors(), roster, party);
    auto                            places   = [&roster] (int slot) { std::vector<size_t> at; for (size_t offset : Ultima5Save::GetCharacterOffsets (slot)) { at.push_back (roster[offset]); } return at; };



    CBR (isFound);

    for (int slot = 0; slot < Ultima5Save::kCharacters; slot++)
    {
        characters.push_back (UltimaSavedGame::ReadBytes (ioSectors, places (slot)));

        if (!std::ranges::contains (slots, slot) && !std::ranges::contains (old, slot))
        {
            order.push_back (slot);
        }
    }

    for (int slot : old)
    {
        if (!std::ranges::contains (slots, slot))
        {
            order.push_back (slot);
            characters[(size_t) slot][kWhereAt]  = Ultima5Save::kInnOfBritain;
            characters[(size_t) slot][kMonthsAt] = 1;
        }
    }

    for (int slot : slots)
    {
        Byte  & where = characters[(size_t) slot][kWhereAt];

        if (where == Ultima5Save::kNotMet)
        {
            MarkHomeLeft (characters[(size_t) slot], roster, ioSectors);
        }

        where = 0;
    }

    for (int slot = 0; slot < Ultima5Save::kCharacters; slot++)
    {
        std::vector<size_t>        at        = places (slot);
        const std::vector<Byte>  & character = characters[(size_t) order[(size_t) slot]];

        for (size_t i = 0; i < at.size(); i++)
        {
            ioSectors[at[i]] = character[i];
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaParty::MarkHomeLeft
//
//  A person who joins has a bit set for the place, and isn't there again.
//  The game finds the roster's character by the first three letters of the
//  name. Read from the conversations and the people of each place on the
//  game's disks.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaParty::MarkHomeLeft (std::span<const Byte> character, std::span<const size_t> roster, std::span<Byte> ioSectors)
{
    constexpr size_t  kLetters     = 3;
    constexpr size_t  kPlaceBytes  = 4;
    constexpr int     kBits        = 8;
    constexpr Byte    kLetterBits  = 0x7F;



    for (const Home & home : s_kHomes)
    {
        bool    isHome = true;
        size_t  at     = Ultima5Save::kLeftPlaceAt + (size_t) (home.location - 1) * kPlaceBytes + (size_t) (home.person / kBits);

        for (size_t i = 0; i < kLetters; i++)
        {
            isHome = isHome && (character[i] & kLetterBits) == home.pszName[i];
        }

        if (isHome)
        {
            ioSectors[roster[at]] |= (Byte) (1 << (home.person % kBits));
        }
    }
}
