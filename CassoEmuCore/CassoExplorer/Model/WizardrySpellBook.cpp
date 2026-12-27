#include "Pch.h"

#include "CassoExplorer/Model/WizardrySpellBook.h"
#include "CassoExplorer/Model/RosterEditSession.h"
#include "CassoExplorer/Model/WizardryCharacterText.h"
#include "CassoExplorer/Model/WizardrySlotSession.h"
#include "FileTypes/WizardryLevelRules.h"
#include "FileTypes/WizardrySpells.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBook::WizardrySpellBook
//
////////////////////////////////////////////////////////////////////////////////

WizardrySpellBook::WizardrySpellBook (const RosterEditSession & session, size_t edit)
    : m_game      (session.GetGame())
    , m_character (session.GetEdit (edit).edited)
    , m_owner     (m_character.name)
    , m_known     (m_character.spellsKnown)
    , m_before    (m_character.spellsKnown)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBook::WizardrySpellBook
//
//  The names are from the game's messages, on the same disk.
//
////////////////////////////////////////////////////////////////////////////////

WizardrySpellBook::WizardrySpellBook (const WizardrySlotSession & session, int slot)
    : m_game      (Game::Wizardry4)
    , m_character (session.GetEdit (slot).edited.werdna)
    , m_owner     (session.GetTitle (slot))
    , m_known     (m_character.spellsKnown)
    , m_before    (m_character.spellsKnown)
{
    for (const WizardrySpell & spell : WizardrySpells::GetSpells (m_game))
    {
        m_names[spell.index] = session.GetSpellName (spell.index);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBook::CountSpells
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpellBook::CountSpells (bool isMage, int & outKnown, int & outTotal) const
{
    outKnown = 0;
    outTotal = 0;

    for (const WizardrySpell & spell : WizardrySpells::GetSpells (m_game))
    {
        if (spell.isMage == isMage)
        {
            outKnown += IsKnown (spell.index) ? 1 : 0;
            outTotal++;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBook::GetTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySpellBook::GetTitle() const
{
    return std::format (L"{}'s spell book", m_owner);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBook::GetSpellName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySpellBook::GetSpellName (int spell) const
{
    const WizardrySpell  * found = WizardrySpells::FindSpell (m_game, spell);
    auto                   entry = m_names.find (spell);



    if (entry != m_names.end())
    {
        return entry->second;
    }

    return (found == nullptr) ? std::wstring() : std::wstring (found->name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBook::GetLevelHeading
//
//  The casts are what OK writes: the record's while no spell has changed, and
//  the game's formula once one has. Wizardry IV's record has the casts left
//  and no most, and a changed spell doesn't change them.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySpellBook::GetLevelHeading (bool isMage, int level) const
{
    WizardryLevelRules::SpellPoints  mage    = {};
    WizardryLevelRules::SpellPoints  priest  = {};
    size_t                           at      = (size_t) level - 1;
    int                              current = isMage ? m_character.mageSp[at] : m_character.priestSp[at];
    int                              most    = 0;



    if (m_game == Game::Wizardry4)
    {
        return WizardryCharacterText::GetLevelLeftText (level, current);
    }

    WizardryLevelRules::GetSpellPoints (m_game, m_character.kind, m_character.level, m_known, mage, priest);
    most = isMage ? mage[at] : priest[at];

    return WizardryCharacterText::GetLevelHeadingText (level, (m_known == m_before) ? current : most, most);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBook::GetChanged
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> WizardrySpellBook::GetChanged() const
{
    std::vector<int>  changed;



    for (const WizardrySpell & spell : WizardrySpells::GetSpells (m_game))
    {
        if ((((m_known ^ m_before) >> spell.index) & 1) != 0)
        {
            changed.push_back (spell.index);
        }
    }

    return changed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBook::ApplyTo
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySpellBook::ApplyTo (RosterEditSession & session, size_t edit) const
{
    std::vector<int>  changed = GetChanged();



    for (int spell : changed)
    {
        session.SetSpellKnown (edit, spell, IsKnown (spell));
    }

    return !changed.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBook::ApplyTo
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySpellBook::ApplyTo (WizardrySlotSession & session, int slot) const
{
    std::vector<int>  changed = GetChanged();



    for (int spell : changed)
    {
        session.SetSpellKnown (slot, spell, IsKnown (spell));
    }

    return !changed.empty();
}





