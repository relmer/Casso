#include "Pch.h"

#include "CassoExplorer/Model/WizardryCharacterText.h"
#include "Core/NumberFormat.h"
#include "Core/UnicodeSymbols.h"
#include "FileTypes/WizardryCharacter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterText::GetIdentityLine
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryCharacterText::GetIdentityLine (const std::wstring & alignment, const std::wstring & race, const std::wstring & className)
{
    std::wstring  line;



    for (const std::wstring * part : { &alignment, &race, &className })
    {
        if (part->empty())
        {
            continue;
        }

        line += (line.empty() ? L"" : L" ") + *part;
    }

    std::transform (line.begin(), line.end(), line.begin(), [] (wchar_t ch) { return (wchar_t) towlower (ch); });

    if (!line.empty())
    {
        line[0] = (wchar_t) towupper (line[0]);
    }

    return line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterText::GetStatusHint
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryCharacterText::GetStatusHint (int status)
{
    switch (status)
    {
        case WizardryCharacter::kStatusAfraid:
        case WizardryCharacter::kStatusAsleep:    return L"Wears off in the game.";
        case WizardryCharacter::kStatusParalyzed:
        case WizardryCharacter::kStatusStoned:    return L"Cured at the Temple or by a spell.";
        case WizardryCharacter::kStatusDead:      return L"The Temple can raise the dead. A failed attempt leaves ashes.";
        case WizardryCharacter::kStatusAshes:     return L"The Temple has one more attempt. If it fails, the character is lost.";
        case WizardryCharacter::kStatusLost:      return L"Gone for good in the game. Restore brings the character back.";
        default:                                  return std::wstring();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterText::GetSpellCell
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryCharacterText::GetSpellCell (int current, int most)
{
    return (most == 0) ? std::wstring (L"-") : std::format (L"{}/{}", current, most);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterText::GetLevelChangeText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryCharacterText::GetLevelChangeText (int start, int level)
{
    return (start == level) ? NumberFormat::FormatInteger (level) : std::format (L"{} {} {}", NumberFormat::FormatInteger (start), s_kpszRightArrow, NumberFormat::FormatInteger (level));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterText::GetKnownSpellsLine
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryCharacterText::GetKnownSpellsLine (const std::vector<std::wstring> & names)
{
    std::wstring  list;



    if (names.empty())
    {
        return L"Knows no spells";
    }

    for (const std::wstring & name : names)
    {
        list += (list.empty() ? L"" : L", ") + name;
    }

    return std::format (L"Knows {} {}: {}", names.size(), (names.size() == 1) ? L"spell" : L"spells", list);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterText::GetLevelSpellsLine
//
//  The spells known in a spell level, with the casts in the grid's cell in
//  words when the character has any.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryCharacterText::GetLevelSpellsLine (bool isMage, int level, int current, int most, const std::vector<std::wstring> & names)
{
    std::wstring  list;
    std::wstring  casts = (most == 0) ? std::wstring() : std::format (L", {} of {} casts left", current, most);



    for (const std::wstring & name : names)
    {
        list += (list.empty() ? L"" : L", ") + name;
    }

    return std::format (L"{} level {}{}: {}", isMage ? L"Mage" : L"Priest", level, casts, list.empty() ? std::wstring (L"none known") : list);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterText::GetKnowsCountText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryCharacterText::GetKnowsCountText (int known, int total)
{
    return std::format (L"\u00B7 knows {} of {}", known, total);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterText::GetCastsText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryCharacterText::GetCastsText (int current, int most)
{
    return (most == 0) ? std::wstring (L"no casts") : std::format (L"{}/{} casts", current, most);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterText::GetLevelHeadingText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryCharacterText::GetLevelHeadingText (int level, int current, int most)
{
    return std::format (L"Level {} {} {}", level, s_kpszMiddleDot, GetCastsText (current, most));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterText::GetLevelLeftText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryCharacterText::GetLevelLeftText (int level, int left)
{
    std::wstring  casts = (left == 0) ? std::wstring (L"no casts left") : std::format (L"{} {} left", left, (left == 1) ? L"cast" : L"casts");



    return std::format (L"Level {} {} {}", level, s_kpszMiddleDot, casts);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterText::GetSpellRowText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryCharacterText::GetSpellRowText (const std::wstring & spell, const std::wstring & meaning, const std::wstring & effect, size_t & outMutedAt)
{
    std::wstring  muted = meaning;



    if (!effect.empty())
    {
        muted += (muted.empty() ? L"" : L" \u00B7 ") + effect;
    }

    outMutedAt = spell.size() + 2;

    return spell + L"  " + muted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterText::GetSpellTitleLine
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryCharacterText::GetSpellTitleLine (const std::wstring & spell, const std::wstring & meaning)
{
    return meaning.empty() ? spell : spell + L" \u00B7 " + meaning;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterText::GetSpellFactsLine
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryCharacterText::GetSpellFactsLine (bool isMage, int level, const std::wstring & where, const std::wstring & target, const std::wstring & roll)
{
    std::wstring  line = std::format (L"{} level {}", isMage ? L"Mage" : L"Priest", level);



    for (const std::wstring * part : { &where, &target, &roll })
    {
        if (!part->empty())
        {
            line += L" \u00B7 " + *part;
        }
    }

    return line;
}





