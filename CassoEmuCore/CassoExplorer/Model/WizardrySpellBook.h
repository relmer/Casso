#pragma once

#include "Pch.h"

#include "FileTypes/WizardryCharacter.h"

class RosterEditSession;
class WizardrySlotSession;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBook
//
//  The spells a character knows, copied from an editing session and changed
//  apart from it, and the text of the spell book dialog. ApplyTo writes the
//  changes into the session. Wizardry IV's book has mage spells only: Werdna
//  can't cast a priest spell.
//
////////////////////////////////////////////////////////////////////////////////

class WizardrySpellBook
{
public:
    using Game = WizardryCharacter::Game;

    WizardrySpellBook (const RosterEditSession & session, size_t edit);
    WizardrySpellBook (const WizardrySlotSession & session, int slot);

    Game          GetGame       () const { return m_game; }
    bool          HasPriestPage () const { return m_game != Game::Wizardry4; }
    bool          IsKnown       (int spell) const { return ((m_known >> spell) & 1) != 0; }
    void          Toggle        (int spell) { m_known ^= 1ull << spell; }

    //  Of the page's spells, how many are known, and how many there are.
    void          CountSpells   (bool isMage, int & outKnown, int & outTotal) const;

    //  The dialog's title, a spell's name in this game, and a spell level's
    //  heading with its casts.
    std::wstring  GetTitle        () const;
    std::wstring  GetSpellName    (int spell) const;
    std::wstring  GetLevelHeading (bool isMage, int level) const;

    //  Writes each changed spell. False with no change.
    bool          ApplyTo (RosterEditSession & session, size_t edit) const;
    bool          ApplyTo (WizardrySlotSession & session, int slot) const;

private:
    std::vector<int>  GetChanged () const;

    Game                         m_game   = Game::Wizardry1;
    WizardryCharacter            m_character;
    std::wstring                 m_owner;
    uint64_t                     m_known  = 0;
    uint64_t                     m_before = 0;
    std::map<int, std::wstring>  m_names;               // Wizardry IV, from the disk
};
