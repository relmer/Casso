#include "Pch.h"

#include "Machines/Apple2/Common/UltimaSavedGame.h"
#include "Machines/Apple2/Common/Ultima1981Save.h"
#include "Machines/Apple2/Common/Ultima1Save.h"
#include "Machines/Apple2/Common/Ultima2Save.h"
#include "Machines/Apple2/Common/Ultima3Save.h"
#include "Machines/Apple2/Common/Ultima4Save.h"
#include "Machines/Apple2/Common/Ultima5Save.h"
#include "Machines/Apple2/Common/UltimaFields.h"
#include "Machines/Apple2/Common/UltimaRules.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaSavedGame::Open
//
//  The games are tested in the order of the preview's table of saved games.
//  Fails with ERROR_INVALID_DATA for a disk with none of them.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UltimaSavedGame::Open (std::span<const Byte> sectors)
{
    HRESULT  hr      = S_OK;
    bool     isFound = false;



    m_sectors.assign (sectors.begin(), sectors.end());
    m_characters.clear();
    m_members.clear();
    m_partyPlaces.clear();

    isFound = TryOpenUltima3() || TryOpenUltima4() || TryOpenUltima5() || TryOpenUltima1() || TryOpenUltima1981() || TryOpenUltima2();
    CBRFEx (isFound, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), m_sectors.clear());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaSavedGame::ReadBytes
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> UltimaSavedGame::ReadBytes (std::span<const Byte> sectors, std::span<const size_t> places)
{
    std::vector<Byte>  bytes;



    for (size_t place : places)
    {
        bytes.push_back (place < sectors.size() ? sectors[place] : (Byte) 0);
    }

    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaSavedGame::MakeRun
//
////////////////////////////////////////////////////////////////////////////////

std::vector<size_t> UltimaSavedGame::MakeRun (size_t at, size_t bytes)
{
    std::vector<size_t>  places (bytes);



    std::iota (places.begin(), places.end(), at);

    return places;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaSavedGame::AddCharacter
//
//  A member is added after the members before it in the party.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaSavedGame::AddCharacter (const std::wstring & name, int slot, bool isInParty, std::vector<size_t> places)
{
    if (isInParty)
    {
        m_members.push_back (m_characters.size());
    }

    m_characters.push_back ({ name, slot, isInParty, std::move (places) });
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaSavedGame::TryOpenUltima1981
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaSavedGame::TryOpenUltima1981()
{
    Ultima1981Save::Character  character;
    std::vector<size_t>        places;



    if (!Ultima1981Save::TryFindRecord (m_sectors, places) || !Ultima1981Save::TryParse (m_sectors, character))
    {
        return false;
    }

    m_game = Game::Ultima1981;
    AddCharacter (character.name, 0, false, std::move (places));
    m_characters.back().raceName  = Ultima1981Save::GetRaceName  (character.race);
    m_characters.back().className = Ultima1981Save::GetClassName (character.characterClass);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaSavedGame::TryOpenUltima1
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaSavedGame::TryOpenUltima1()
{
    Ultima1Save::Character  character;
    std::vector<size_t>     places;



    if (!Ultima1Save::TryFindRecord (m_sectors, places) || !Ultima1Save::TryParse (ReadBytes (m_sectors, places), character))
    {
        return false;
    }

    m_game = Game::Ultima1;
    AddCharacter (character.name, 0, false, std::move (places));
    m_characters.back().raceName  = Ultima1Save::GetRaceName  (character.race);
    m_characters.back().className = Ultima1Save::GetClassName (character.characterClass);
    m_characters.back().sexName   = character.isFemale ? L"female" : L"male";

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaSavedGame::TryOpenUltima2
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaSavedGame::TryOpenUltima2()
{
    Ultima2Save::Character  character;
    std::vector<size_t>     places     = MakeRun (Ultima2Save::kRecordAt, Ultima2Save::kRecordBytes);



    if (!Ultima2Save::IsFound (m_sectors) || !Ultima2Save::TryParse (ReadBytes (m_sectors, places), character))
    {
        return false;
    }

    m_game = Game::Ultima2;
    AddCharacter (character.name, 0, false, std::move (places));
    m_characters.back().raceName  = Ultima2Save::GetRaceName  (character.race);
    m_characters.back().className = Ultima2Save::GetClassName (character.characterClass);
    m_characters.back().sexName   = character.isFemale ? L"female" : L"male";

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaSavedGame::TryOpenUltima3
//
//  A member's roster slot has the character as it was when the party was
//  formed, so the member is listed with the party's record only.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaSavedGame::TryOpenUltima3()
{
    Ultima3Save::Layout     layout;
    Ultima3Save::Party      party;
    Ultima3Save::Character  character;
    std::vector<size_t>     places;



    if (!Ultima3Save::TryFindLayout (m_sectors, layout) || !Ultima3Save::TryReadParty (m_sectors, layout, party))
    {
        return false;
    }

    m_game        = Game::Ultima3;
    m_partyPlaces = MakeRun (layout.partyAt, Ultima3Save::kPartyBytes);

    for (size_t i = 0; i < party.slots.size(); i++)
    {
        places = MakeRun (layout.membersAt + i * Ultima3Save::kRecordBytes, Ultima3Save::kRecordBytes);

        if (Ultima3Save::TryReadCharacter (ReadBytes (m_sectors, places), character))
        {
            AddCharacter (character.name, party.slots[i], true, std::move (places));
            m_characters.back().race           = character.race;
            m_characters.back().characterClass = character.characterClass;
            m_characters.back().raceName       = Ultima3Save::GetRaceName  (character.race);
            m_characters.back().className      = Ultima3Save::GetClassName (character.characterClass);
            m_characters.back().sexName        = Ultima3Save::GetSexName   (character.sex);
        }
    }

    for (int slot = 0; slot < Ultima3Save::kRosterSlots; slot++)
    {
        bool  isMember = std::find (party.slots.begin(), party.slots.end(), slot) != party.slots.end();

        places = MakeRun (layout.rosterAt + (size_t) slot * Ultima3Save::kRecordBytes, Ultima3Save::kRecordBytes);

        if (!isMember && Ultima3Save::TryReadCharacter (ReadBytes (m_sectors, places), character))
        {
            AddCharacter (character.name, slot, false, std::move (places));
            m_characters.back().race           = character.race;
            m_characters.back().characterClass = character.characterClass;
            m_characters.back().raceName       = Ultima3Save::GetRaceName  (character.race);
            m_characters.back().className      = Ultima3Save::GetClassName (character.characterClass);
            m_characters.back().sexName        = Ultima3Save::GetSexName   (character.sex);
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaSavedGame::TryOpenUltima4
//
//  The first characters of ROST are the party, as many as its size. The
//  others are companions who haven't joined.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaSavedGame::TryOpenUltima4()
{
    Ultima4Save::Character  character;
    std::vector<size_t>     roster;
    std::vector<size_t>     party;
    int                     size      = 0;



    if (!Ultima4Save::IsFound (m_sectors) || !Ultima4Save::TryFindFiles (m_sectors, roster, party))
    {
        return false;
    }

    m_game        = Game::Ultima4;
    m_partyPlaces = roster;
    m_partyPlaces.insert (m_partyPlaces.end(), party.begin(), party.end());

    size = Ultima4Save::GetPartySize (ReadBytes (m_sectors, party));

    for (int slot = 0; slot < Ultima4Save::kCharacters; slot++)
    {
        auto                 first  = roster.begin() + (ptrdiff_t) ((size_t) slot * Ultima4Save::kRecordBytes);
        std::vector<size_t>  places (first, first + (ptrdiff_t) Ultima4Save::kRecordBytes);

        if (Ultima4Save::TryReadCharacter (ReadBytes (m_sectors, places), character))
        {
            AddCharacter (character.name, slot, slot < size, std::move (places));
            m_characters.back().characterClass = UltimaRules::GetUltima4Class (character.classIndex);
            m_characters.back().className      = Ultima4Save::GetClassName (character.classIndex);
            m_characters.back().sexName        = character.isFemale ? L"female" : L"male";
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaSavedGame::TryOpenUltima5
//
//  From slot 8 on, a character's name and record are in different sectors,
//  and a sector that couldn't be read is zeros. The name is then valid, and
//  the zeros could be the numbers of a party member, so a record that is all
//  zeros isn't listed.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaSavedGame::TryOpenUltima5()
{
    Ultima5Save::Character  character;
    std::vector<size_t>     roster;
    std::vector<size_t>     party;
    std::vector<Byte>       rosterBytes;



    if (!Ultima5Save::IsFound (m_sectors) || !Ultima5Save::TryFindFiles (m_sectors, roster, party))
    {
        return false;
    }

    m_game        = Game::Ultima5;
    m_partyPlaces = roster;
    m_partyPlaces.insert (m_partyPlaces.end(), party.begin(), party.end());

    rosterBytes = ReadBytes (m_sectors, roster);

    for (int slot = 0; slot < Ultima5Save::kCharacters; slot++)
    {
        std::vector<size_t>  places;
        std::vector<Byte>    bytes;
        bool                 hasRecord = false;

        for (size_t offset : Ultima5Save::GetCharacterOffsets (slot))
        {
            places.push_back (roster[offset]);
        }

        bytes     = ReadBytes (m_sectors, places);
        hasRecord = std::ranges::any_of (std::span (bytes).subspan (Ultima5Save::kNameBytes, Ultima5Save::kRecordBytes), [] (Byte b) { return b != 0; });

        if (hasRecord && Ultima5Save::TryReadCharacter (rosterBytes, slot, character))
        {
            AddCharacter (character.name, slot, character.inParty, std::move (places));
            m_characters.back().characterClass = character.characterClass;
            m_characters.back().className      = Ultima5Save::GetClassName (character.characterClass);
            m_characters.back().sexName        = character.isFemale ? L"female" : L"male";
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaSavedGame::GetDisplayName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaSavedGame::GetDisplayName (const std::wstring & name)
{
    std::wstring  text        = name;
    bool          isWordStart = true;



    if (std::ranges::any_of (name, iswlower))
    {
        return text;
    }

    for (wchar_t & c : text)
    {
        c           = isWordStart ? c : (wchar_t) towlower (c);
        isWordStart = c == L' ';
    }

    return text;
}
