#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TitleCase
//
//  Text a game or a disk has in capitals, in title case: SWORD OF FIRE as
//  Sword of Fire. Used for item, monster and character names and for the
//  titles of disks.
//
////////////////////////////////////////////////////////////////////////////////

class TitleCase
{
public:
    //  Text with a lowercase letter is returned as it is. A Roman numeral, DOS
    //  and OK are in capitals: ULTIMA II as Ultima II. A short word such as OF
    //  is lowercase unless it is the first or the last. A word starts after any
    //  character but a letter, a digit or an apostrophe, except after a single
    //  letter and a hyphen: ANTI-MAGIC as Anti-Magic, and P-LYZE as P-lyze.
    static std::wstring  FromCapitals   (const std::wstring & text);

    //  A numeral from I to XXXIX, in capitals. The larger numerals have
    //  letters that are in too many words, such as MIX.
    static bool          IsRomanNumeral (std::wstring_view word);

private:
    static bool          IsWordCharacter (wchar_t c);
};
