#include "Pch.h"

#include "FileTypes/TitleCase.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TitleCase::FromCapitals
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TitleCase::FromCapitals (const std::wstring & text)
{
    static const std::set<std::wstring>  s_kSmallWords = { L"A", L"AN", L"AND", L"BY", L"FOR", L"FROM", L"IN", L"OF", L"ON", L"OR", L"THE", L"TO", L"WITH" };
    static const std::set<std::wstring>  s_kInitials   = { L"DOS", L"OK" };
    std::wstring                         cased         = text;
    size_t                               at            = 0;



    if (std::ranges::any_of (text, iswlower))
    {
        return cased;
    }

    while (at < text.size())
    {
        size_t        end         = at;
        std::wstring  word;
        bool          isSmall     = false;
        bool          isCapitals  = false;
        bool          isAfterChar = false;

        while (end < text.size() && IsWordCharacter (text[end]))
        {
            end++;
        }

        word        = text.substr (at, end - at);
        isSmall     = at > 1 && text[at - 1] == L' ' && IsWordCharacter (text[at - 2]) && end < text.size() && s_kSmallWords.contains (word);
        isCapitals  = IsRomanNumeral (word) || s_kInitials.contains (word);
        isAfterChar = at > 1 && text[at - 1] == L'-' && iswalpha (text[at - 2]) && (at == 2 || !IsWordCharacter (text[at - 3]));

        for (size_t i = at; i < end && !isCapitals; i++)
        {
            cased[i] = (i > at || isSmall || isAfterChar) ? (wchar_t) towlower (text[i]) : text[i];
        }

        at = end + 1;
    }

    return cased;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TitleCase::IsRomanNumeral
//
//  Up to three Xs, and then IX, IV, or an optional V and up to three Is.
//
////////////////////////////////////////////////////////////////////////////////

bool TitleCase::IsRomanNumeral (std::wstring_view word)
{
    static constexpr size_t  s_kMaxRepeat = 3;
    std::wstring_view        rest         = word;
    size_t                   tens         = 0;



    while (tens < s_kMaxRepeat && rest.starts_with (L'X'))
    {
        rest.remove_prefix (1);
        tens++;
    }

    if (rest == L"IX" || rest == L"IV")
    {
        return true;
    }

    if (rest.starts_with (L'V'))
    {
        rest.remove_prefix (1);
    }

    return !word.empty() && rest.size() <= s_kMaxRepeat && rest.find_first_not_of (L'I') == std::wstring_view::npos;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TitleCase::IsWordCharacter
//
////////////////////////////////////////////////////////////////////////////////

bool TitleCase::IsWordCharacter (wchar_t c)
{
    return iswalnum (c) || c == L'\'';
}
