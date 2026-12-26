#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryItemLists
//
//  A character's items by name, the equipped ones apart from the others.
//
////////////////////////////////////////////////////////////////////////////////

struct WizardryItemLists
{
    std::vector<std::wstring>  equipped;
    std::vector<std::wstring>  carried;

    bool  IsEmpty () const { return equipped.empty() && carried.empty(); }

    //  Each list under a heading, an item on each line.
    std::wstring  GetText () const;

    //  The items on one line, or None.
    static std::wstring  Join (const std::vector<std::wstring> & items);

    static constexpr const wchar_t *  s_kpszEquipped = L"Equipped";
    static constexpr const wchar_t *  s_kpszCarried  = L"Carried";
    static constexpr const wchar_t *  s_kpszNone     = L"None";

private:
    static std::wstring  Join (const std::vector<std::wstring> & items, const wchar_t * separator);
};
