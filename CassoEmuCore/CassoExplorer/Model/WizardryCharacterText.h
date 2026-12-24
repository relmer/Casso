#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryCharacterText
//
//  The text of the character editor and the spell book: the identity line
//  under the name, the line about the status, a spell grid cell, the lines of the spells a character
//  knows, and the spell book's counts, casts, rows and detail lines.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryCharacterText
{
public:
    //  The alignment, race and class in sentence case, as Good human priest.
    static std::wstring  GetIdentityLine      (const std::wstring & alignment, const std::wstring & race, const std::wstring & className);

    //  What a status does in the game and what ends it, or empty for OK.
    //  Every game has the statuses in the same order.
    static std::wstring  GetStatusHint        (int status);

    //  Current over most spell points, as 2/3, or a hyphen when the most is 0.
    static std::wstring  GetSpellCell         (int current, int most);

    //  The level before and after, with a right arrow between them, or just
    //  the level when they are the same.
    static std::wstring  GetLevelChangeText   (int start, int level);

    //  Knows 3 spells: HALITO, MOGREF, KATINO. "Knows no spells" for an empty list.
    static std::wstring  GetKnownSpellsLine   (const std::vector<std::wstring> & names);

    //  Priest level 2: MATU, CALFO, or Priest level 2: none known.
    static std::wstring  GetLevelSpellsLine   (bool isMage, int level, int current, int most, const std::vector<std::wstring> & names);

    //  The count after a spell book page's heading: "knows 3 of 12" after
    //  a middle dot.
    static std::wstring  GetKnowsCountText    (int known, int total);

    //  A spell level's casts, as 2/3 casts, or no casts when the most is 0.
    static std::wstring  GetCastsText         (int current, int most);

    //  A spell book page's level heading: Level 1, then its casts after a
    //  middle dot.
    static std::wstring  GetLevelHeadingText  (int level, int current, int most);

    //  The same heading for a record with no most: Level 1, then 3 casts left.
    static std::wstring  GetLevelLeftText     (int level, int left);

    //  A spell book row: the spell, then its meaning and effect with a
    //  middle dot between them. `outMutedAt` is where the meaning starts,
    //  for the muted part of the row.
    static std::wstring  GetSpellRowText      (const std::wstring & spell, const std::wstring & meaning, const std::wstring & effect, size_t & outMutedAt);

    //  The first line of the selected spell's detail: the spell and its
    //  meaning, with a middle dot between them.
    static std::wstring  GetSpellTitleLine    (const std::wstring & spell, const std::wstring & meaning);

    //  The last line of the selected spell's detail: its kind and level,
    //  where it is cast, its target and its roll, with middle dots between
    //  them. Empty parts are left out.
    static std::wstring  GetSpellFactsLine    (bool isMage, int level, const std::wstring & where, const std::wstring & target, const std::wstring & roll);
};
