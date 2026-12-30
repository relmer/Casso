#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AppleKeyText
//
//  The open and closed Apple keys in UI text, as the symbols on their keycaps.
//  Without the embedded symbol font the text has the words.
//
//  Text for the clipboard or the console has the words, since no other
//  program has the symbols.
//
////////////////////////////////////////////////////////////////////////////////

class AppleKeyText
{
public:
    static std::wstring  GetOpen   ();
    static std::wstring  GetClosed ();

    static std::wstring  GetOpen   (bool hasSymbolFont);
    static std::wstring  GetClosed (bool hasSymbolFont);

    //  The words in a text replaced with the symbols, and the symbols with
    //  the words.
    static std::wstring  ToSymbols (std::wstring text);
    static std::wstring  ToSymbols (std::wstring text, bool hasSymbolFont);
    static std::wstring  ToWords   (std::wstring text);

private:
    static void  ReplaceAll (std::wstring & ioText, std::wstring_view from, std::wstring_view to);

    static constexpr const wchar_t *  s_kpszOpenWords   = L"Open Apple";
    static constexpr const wchar_t *  s_kpszClosedWords = L"Closed Apple";
};
