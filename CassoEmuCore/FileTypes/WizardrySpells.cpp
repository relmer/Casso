#include "Pch.h"

#include "FileTypes/WizardrySpells.h"





//  Wizardry I's spells, by their bits in the spells known: mage spells 1 to
//  21 and priest spells 22 to 50. The rolls and effects are from the
//  casting code of the game's Pascal source.
static constexpr WizardrySpell  s_kWizardry1Spells[] =
{
    {  1, L"HALITO",   L"Little fire",    true,  1, L"1d8",   L"Fire damage",                              L"One monster",  L"Combat"   },
    {  2, L"MOGREF",   L"Body iron",      true,  1, L"",      L"Armor class 2 better",                     L"Caster",       L"Combat"   },
    {  3, L"KATINO",   L"Bad air",        true,  1, L"",      L"Puts monsters to sleep",                   L"One group",    L"Combat"   },
    {  4, L"DUMAPIC",  L"Clarity",        true,  1, L"",      L"Reveals the party's location",             L"Party",        L"Camp"     },
    {  5, L"DILTO",    L"Darkness",       true,  2, L"",      L"Armor class 2 worse",                      L"One group",    L"Combat"   },
    {  6, L"SOPIC",    L"Glass",          true,  2, L"",      L"Armor class 4 better",                     L"Caster",       L"Combat"   },
    {  7, L"MAHALITO", L"Big fire",       true,  3, L"4d6",   L"Fire damage",                              L"One group",    L"Combat"   },
    {  8, L"MOLITO",   L"Spark storm",    true,  3, L"3d6",   L"Damage",                                   L"One group",    L"Combat"   },
    {  9, L"MORLIS",   L"Fear",           true,  4, L"",      L"Armor class 3 worse",                      L"One group",    L"Combat"   },
    { 10, L"DALTO",    L"Blizzard",       true,  4, L"6d6",   L"Cold damage",                              L"One group",    L"Combat"   },
    { 11, L"LAHALITO", L"Flame storm",    true,  4, L"6d6",   L"Fire damage",                              L"One group",    L"Combat"   },
    { 12, L"MAMORLIS", L"Terror",         true,  5, L"",      L"Armor class 3 worse",                      L"All monsters", L"Combat"   },
    { 13, L"MAKANITO", L"Deadly air",     true,  5, L"",      L"Kills monsters below level 8",             L"All monsters", L"Combat"   },
    { 14, L"MADALTO",  L"Frost",          true,  5, L"8d8",   L"Cold damage",                              L"One group",    L"Combat"   },
    { 15, L"LAKANITO", L"Suffocation",    true,  6, L"",      L"Kills monsters that fail to resist",       L"One group",    L"Combat"   },
    { 16, L"ZILWAN",   L"Dispel",         true,  6, L"10d200", L"Damage to the undead",                    L"One monster",  L"Combat"   },
    { 17, L"MASOPIC",  L"Big glass",      true,  6, L"",      L"Armor class 4 better",                     L"Party",        L"Combat"   },
    { 18, L"HAMAN",    L"Change",         true,  6, L"",      L"A random boon; the caster loses a level",  L"Party",        L"Combat"   },
    { 19, L"MALOR",    L"Apport",         true,  7, L"",      L"Teleports the party",                      L"Party",        L"Any time" },
    { 20, L"MAHAMAN",  L"Great change",   true,  7, L"",      L"A greater boon; the caster loses a level", L"Party",        L"Combat"   },
    { 21, L"TILTOWAI", L"Nuclear blast",  true,  7, L"10d15", L"Damage",                                   L"All monsters", L"Combat"   },
    { 22, L"KALKI",    L"Blessings",      false, 1, L"",      L"Armor class 1 better",                     L"Party",        L"Combat"   },
    { 23, L"DIOS",     L"Heal",           false, 1, L"1d8",   L"Heals hit points",                         L"One person",   L"Any time" },
    { 24, L"BADIOS",   L"Harm",           false, 1, L"1d8",   L"Damage",                                   L"One monster",  L"Combat"   },
    { 25, L"MILWA",    L"Light",          false, 1, L"",      L"Lights the maze for a while",              L"Party",        L"Any time" },
    { 26, L"PORFIC",   L"Shield",         false, 1, L"",      L"Armor class 4 better",                     L"Caster",       L"Combat"   },
    { 27, L"MATU",     L"Blessing",       false, 2, L"",      L"Armor class 2 better",                     L"Party",        L"Combat"   },
    { 28, L"CALFO",    L"X-ray",          false, 2, L"",      L"Identifies a chest's trap",                L"Chest",        L"Chest"    },
    { 29, L"MANIFO",   L"Statue",         false, 2, L"",      L"Paralyzes monsters",                       L"One group",    L"Combat"   },
    { 30, L"MONTINO",  L"Silence",        false, 2, L"",      L"Silences monsters",                        L"One group",    L"Combat"   },
    { 31, L"LOMILWA",  L"More light",     false, 3, L"",      L"Lights the maze for the whole trip",       L"Party",        L"Any time" },
    { 32, L"DIALKO",   L"Softness",       false, 3, L"",      L"Cures sleep and paralysis",                L"One person",   L"Any time" },
    { 33, L"LATUMAPI", L"Identify",       false, 3, L"",      L"Identifies the monsters",                  L"All monsters", L"Combat"   },
    { 34, L"BAMATU",   L"Prayer",         false, 3, L"",      L"Armor class 4 better",                     L"Party",        L"Combat"   },
    { 35, L"DIAL",     L"Heal more",      false, 4, L"2d8",   L"Heals hit points",                         L"One person",   L"Any time" },
    { 36, L"BADIAL",   L"Hurt more",      false, 4, L"2d8",   L"Damage",                                   L"One monster",  L"Combat"   },
    { 37, L"LATUMOFI", L"Cure poison",    false, 4, L"",      L"Cures poison",                             L"One person",   L"Any time" },
    { 38, L"MAPORFIC", L"Big shield",     false, 4, L"",      L"Armor class 2 better for the trip",        L"Party",        L"Any time" },
    { 39, L"DIALMA",   L"Great heal",     false, 5, L"3d8",   L"Heals hit points",                         L"One person",   L"Any time" },
    { 40, L"BADIALMA", L"Great harm",     false, 5, L"3d8",   L"Damage",                                   L"One monster",  L"Combat"   },
    { 41, L"LITOKAN",  L"Flame tower",    false, 5, L"3d8",   L"Fire damage",                              L"One group",    L"Combat"   },
    { 42, L"KANDI",    L"Locate",         false, 5, L"",      L"Finds where a lost character is",          L"One person",   L"Camp"     },
    { 43, L"DI",       L"Life",           false, 5, L"",      L"Raises the dead with 1 hit point",         L"One person",   L"Camp"     },
    { 44, L"BADI",     L"Death",          false, 5, L"",      L"Slays a monster that fails to resist",     L"One monster",  L"Combat"   },
    { 45, L"LORTO",    L"Blades",         false, 6, L"6d6",   L"Damage",                                   L"One group",    L"Combat"   },
    { 46, L"MADI",     L"Healing",        false, 6, L"",      L"Heals every hit point and cures",          L"One person",   L"Any time" },
    { 47, L"MABADI",   L"Harming",        false, 6, L"1d8",   L"Sets the monster's hit points to the roll", L"One monster",  L"Combat"   },
    { 48, L"LOKTOFEI", L"Recall",         false, 6, L"",      L"Returns the party to the castle",          L"Party",        L"Combat"   },
    { 49, L"MALIKTO",  L"Wrath",          false, 7, L"12d6",  L"Damage",                                   L"All monsters", L"Combat"   },
    { 50, L"KADORTO",  L"Resurrection",   false, 7, L"",      L"Raises the dead or ashes with full hit points", L"One person", L"Camp"   },
};

//  The first spell of each spell level, and one past the last.
static constexpr int  s_kMageLevelStarts[]   = { 1, 5, 7, 9, 12, 15, 19, 22 };
static constexpr int  s_kPriestLevelStarts[] = { 22, 27, 31, 35, 39, 45, 49, 51 };





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpells::GetSpells
//
////////////////////////////////////////////////////////////////////////////////

std::span<const WizardrySpell> WizardrySpells::GetSpells (WizardryCharacter::Game game)
{
    if (game == WizardryCharacter::Game::Wizardry5)
    {
        return {};
    }

    return s_kWizardry1Spells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpells::FindSpell
//
////////////////////////////////////////////////////////////////////////////////

const WizardrySpell * WizardrySpells::FindSpell (WizardryCharacter::Game game, int index)
{
    for (const WizardrySpell & spell : GetSpells (game))
    {
        if (spell.index == index)
        {
            return &spell;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpells::GetLevelRange
//
//  An empty range, first past last, for a level outside 1 to 7.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySpells::GetLevelRange (bool isMage, int level, int & outFirst, int & outLast)
{
    const int  * starts = isMage ? s_kMageLevelStarts : s_kPriestLevelStarts;



    outFirst = 1;
    outLast  = 0;

    if (level < 1 || level > WizardryCharacter::kSpellLevels)
    {
        return;
    }

    outFirst = starts[level - 1];
    outLast  = starts[level] - 1;
}
