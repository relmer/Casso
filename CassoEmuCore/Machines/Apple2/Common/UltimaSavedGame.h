#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaSavedGame
//
//  The saved game on a disk of any Ultima, for an editor: which game it is,
//  the characters, the party, and the place of each of their bytes in the
//  disk's sectors.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaSavedGame
{
public:
    enum class Game { Ultima1981, Ultima1, Ultima2, Ultima3, Ultima4, Ultima5 };

    struct Character
    {
        std::wstring         name;
        int                  slot           = 0;  // in the game's list, from 0
        bool                 isInParty      = false;
        std::vector<size_t>  places;              // of each byte of the record, in the sectors
        wchar_t              race           = 0;  // as a letter, in a game with rules for it
        wchar_t              characterClass = 0;
        std::wstring         raceName;            // each empty in a game without it
        std::wstring         className;
        std::wstring         sexName;
    };

    HRESULT                         Open            (std::span<const Byte> sectors);

    Game                            GetGame         () const { return m_game; }
    const std::vector<Byte>       & GetSectors      () const { return m_sectors; }
    const std::vector<Character>  & GetCharacters   () const { return m_characters; }

    //  The members, in party order, as positions in GetCharacters. Empty in
    //  the games with one character.
    const std::vector<size_t>     & GetMembers      () const { return m_members; }

    //  False when a member's record can't be read, or a byte of the files has
    //  no place on the disk. SetMembers moves the record of every character, so
    //  one that isn't in GetMembers would be lost or moved.
    bool                            CanChangeMembers() const { return m_canChangeMembers; }

    //  The place of each byte of the party's data. In Ultima IV and V, that is
    //  the roster's file, which has the stores, and then the party's file.
    const std::vector<size_t>     & GetPartyPlaces  () const { return m_partyPlaces; }

    bool                            HasParty        () const { return m_game == Game::Ultima3 || m_game == Game::Ultima4 || m_game == Game::Ultima5; }

    //  The bytes at each place, with 0 for UltimaFields::kNoPlace.
    static std::vector<Byte>        ReadBytes       (std::span<const Byte> sectors, std::span<const size_t> places);

private:
    bool                            TryOpenUltima1981 ();
    bool                            TryOpenUltima1    ();
    bool                            TryOpenUltima2    ();
    bool                            TryOpenUltima3    ();
    bool                            TryOpenUltima4    ();
    bool                            TryOpenUltima5    ();
    void                            AddCharacter      (const std::wstring & name, int slot, bool isInParty, std::vector<size_t> places);

    static std::vector<size_t>      MakeRun           (size_t at, size_t bytes);

    Game                    m_game             = Game::Ultima1981;
    std::vector<Byte>       m_sectors;
    std::vector<Character>  m_characters;
    std::vector<size_t>     m_members;
    std::vector<size_t>     m_partyPlaces;
    bool                    m_canChangeMembers = true;
};
