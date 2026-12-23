#include "Pch.h"

#include "FileTypes/WizardryItemLists.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryItemLists::GetText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryItemLists::GetText() const
{
    std::wstring  others = Join (carried, L"\n");



    return hasEquipped ? std::format (L"{}:\n{}\n\n{}:\n{}", s_kpszEquipped, Join (equipped, L"\n"), s_kpszCarried, others) : others;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryItemLists::Join
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryItemLists::Join (const std::vector<std::wstring> & items)
{
    return Join (items, L", ");
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryItemLists::Join
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardryItemLists::Join (const std::vector<std::wstring> & items, const wchar_t * separator)
{
    std::wstring  text;



    if (items.empty())
    {
        return s_kpszNone;
    }

    for (const std::wstring & item : items)
    {
        text += (text.empty() ? L"" : separator) + item;
    }

    return text;
}





