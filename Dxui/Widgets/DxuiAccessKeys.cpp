#include "Pch.h"

#include "DxuiAccessKeys.h"
#include "Widgets/DxuiMenuBar.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiAccessKeys::MakeUnique
//
//  The marks already in the labels are taken first, so a row placed early
//  doesn't get a letter that a later row marks.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiAccessKeys::MakeUnique (std::vector<DxuiPopupMenuItem> & rows)
{
    std::set<wchar_t>                 taken;
    std::vector<DxuiPopupMenuItem *>  unmarked;



    for (DxuiPopupMenuItem & row : rows)
    {
        std::wstring  text;
        int           index = -1;
        wchar_t       key   = 0;

        if (!TakesKey (row))
        {
            continue;
        }

        DxuiMenuBar::ParseMnemonic (row.command->GetLabelText(), text, index, key);

        if (!IsKey (key) || !taken.insert (key).second)
        {
            unmarked.push_back (&row);
        }
    }

    for (DxuiPopupMenuItem * row : unmarked)
    {
        std::shared_ptr<DxuiCommand>  copy  = std::make_shared<DxuiCommand> (*row->command);
        std::wstring                  text;
        int                           index = -1;
        wchar_t                       key   = 0;

        DxuiMenuBar::ParseMnemonic (row->command->GetLabelText(), text, index, key);

        key = FindFreeKey (text, taken);

        if (key != 0)
        {
            taken.insert (key);
        }

        // The label is read at paint time, so the mark is placed then too.
        copy->labelText = [command = row->command, key] () { return MoveMark (command->GetLabelText(), key); };
        row->command    = std::move (copy);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiAccessKeys::MoveMark
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiAccessKeys::MoveMark (const std::wstring & label, wchar_t key)
{
    std::wstring  text;
    std::wstring  marked;
    int           index  = -1;
    wchar_t       oldKey = 0;
    size_t        first  = std::wstring::npos;
    size_t        start  = std::wstring::npos;



    DxuiMenuBar::ParseMnemonic (label, text, index, oldKey);

    for (size_t i = 0; i < text.size() && key != 0; i++)
    {
        if ((wchar_t) towlower (text[i]) != key)
        {
            continue;
        }

        first = std::min (first, i);

        if (i == 0 || text[i - 1] == L' ')
        {
            start = std::min (start, i);
        }
    }

    start = (start != std::wstring::npos) ? start : first;

    for (size_t i = 0; i < text.size(); i++)
    {
        if (text[i] == L'&' || i == start)
        {
            marked.push_back (L'&');
        }

        marked.push_back (text[i]);
    }

    return marked;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiAccessKeys::TakesKey
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiAccessKeys::TakesKey (const DxuiPopupMenuItem & row)
{
    bool  isKind = row.kind == DxuiPopupMenuItem::Kind::Command || row.kind == DxuiPopupMenuItem::Kind::Submenu;



    return isKind && row.command != nullptr && (!row.command->isVisible || row.command->isVisible());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiAccessKeys::IsKey
//
//  The keys a menu bar passes on to its open menu.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiAccessKeys::IsKey (wchar_t ch)
{
    return (ch >= L'a' && ch <= L'z') || (ch >= L'0' && ch <= L'9');
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiAccessKeys::FindFreeKey
//
////////////////////////////////////////////////////////////////////////////////

wchar_t DxuiAccessKeys::FindFreeKey (const std::wstring & text, const std::set<wchar_t> & taken)
{
    wchar_t  start  = 0;
    wchar_t  letter = 0;
    wchar_t  digit  = 0;



    for (size_t i = 0; i < text.size(); i++)
    {
        wchar_t  key     = (wchar_t) towlower (text[i]);
        bool     isFree  = IsKey (key) && !taken.contains (key);
        bool     isDigit = key >= L'0' && key <= L'9';
        bool     isStart = i == 0 || text[i - 1] == L' ';

        if (isFree && isDigit && digit == 0)
        {
            digit = key;
        }

        if (isFree && !isDigit && letter == 0)
        {
            letter = key;
        }

        if (isFree && !isDigit && isStart && start == 0)
        {
            start = key;
        }
    }

    return (start != 0) ? start : ((letter != 0) ? letter : digit);
}
