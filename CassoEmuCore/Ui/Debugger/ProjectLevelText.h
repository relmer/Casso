#pragma once

#include "Debugger/ProjectLevel.h"
#include "Debugger/Reply.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectLevelText
//
//  The window's text for the debug project's levels: the status bar and title,
//  the levels' menu, the Kept for columns and the Keep for menus.
//
////////////////////////////////////////////////////////////////////////////////

class ProjectLevelText
{
public:
    //  The levels in effect, the machine's first, as "Apple //e › demo.dsk".
    static std::wstring    GetChain      (const ProjectData & projects);

    //  A level in a Kept for column, and in a Keep for menu.
    static const wchar_t * GetColumnText (ProjectLevel level);
    static const wchar_t * GetChoiceText (ProjectLevel level);

    //  A Symbols heading's text after its count.
    static const wchar_t * GetHeadingText (ProjectLevel level);

    //  A level's row in the menu, as "Disk: demo.dsk (3 items)".
    static std::wstring    GetMenuLabel  (const ProjectData::Entry & entry);

    //  The status bar's tip: the levels, a line each, and where new items go.
    static std::wstring    GetTip        (const ProjectData & projects);

    //  The question before a level's items are deleted.
    static std::wstring    GetClearQuestion (const ProjectData::Entry & entry);

    static constexpr const wchar_t *  s_kpszColumn   = L"Kept for";
    static constexpr const wchar_t *  s_kpszKeepFor  = L"Keep for";
    static constexpr const wchar_t *  s_kpszNewItems = L"New items go to";
};
