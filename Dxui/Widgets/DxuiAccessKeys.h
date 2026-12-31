#pragma once

#include "Pch.h"
#include "Widgets/DxuiPopupMenu.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiAccessKeys
//
//  A different access key for each row of a menu, where the rows come from
//  several places or have text such as a file name in their labels.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiAccessKeys
{
public:
    //  A row whose label marks a letter or digit that no earlier row marks has
    //  that key. Every other row gets the first free letter that starts a word
    //  of its label, or else the first free letter in it, or else a digit.
    //  Rows that are hidden, and rows that take no highlight, get none.
    static void  MakeUnique (std::vector<DxuiPopupMenuItem> & rows);

    //  `label` with its mark moved to the first `key` that starts a word, or
    //  else the first one in it, or with no mark if `key` isn't in it.
    static std::wstring  MoveMark (const std::wstring & label, wchar_t key);

private:
    static bool     TakesKey    (const DxuiPopupMenuItem & row);
    static bool     IsKey       (wchar_t ch);
    static wchar_t  FindFreeKey (const std::wstring & text, const std::set<wchar_t> & taken);
};
