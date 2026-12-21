#pragma once

#include "Pch.h"

#include "FileTypes/WizardryCharacter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpell
//
//  One spell of a game: its bit in a character's spells known, its name and
//  meaning, mage or priest, its spell level, the roll of its effect, the
//  effect, whom it affects, and where it can be cast.
//
////////////////////////////////////////////////////////////////////////////////

struct WizardrySpell
{
    int              index   = 0;
    const wchar_t  * name    = L"";
    const wchar_t  * meaning = L"";
    bool             isMage  = false;
    int              level   = 0;
    const wchar_t  * roll    = L"";
    const wchar_t  * effect  = L"";
    const wchar_t  * target  = L"";
    const wchar_t  * where   = L"";
};





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpells
//
//  The spell table of each game. Wizardry I, II and III share Wizardry I's
//  spells; Wizardry V's table isn't known, so its table is empty.
//
////////////////////////////////////////////////////////////////////////////////

class WizardrySpells
{
public:
    static constexpr int  kFirstSpell = 1;
    static constexpr int  kLastSpell  = 50;

    static std::span<const WizardrySpell>  GetSpells     (WizardryCharacter::Game game);
    static const WizardrySpell           * FindSpell     (WizardryCharacter::Game game, int index);

    //  The first and last spell of a mage or priest spell level, 1 to 7.
    static void                            GetLevelRange (bool isMage, int level, int & outFirst, int & outLast);

    static const wchar_t                 * GetKindName   (bool isMage) { return isMage ? L"Mage" : L"Priest"; }
};
