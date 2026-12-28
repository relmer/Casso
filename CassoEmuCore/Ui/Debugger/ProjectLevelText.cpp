#include "Pch.h"

#include "Ui/Debugger/ProjectLevelText.h"

#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectLevelText::GetChain
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ProjectLevelText::GetChain (const ProjectData & projects)
{
    std::wstring  chain;



    for (const ProjectData::Entry & entry : projects.levels)
    {
        chain += chain.empty() ? std::wstring() : std::format (L" {} ", s_kpszChevronRight);
        chain += TextEncoding::NarrowToWide (entry.label);
    }

    return chain;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectLevelText::GetColumnText
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * ProjectLevelText::GetColumnText (ProjectLevel level)
{
    static constexpr const wchar_t *  s_kTexts[ProjectLevelNames::kCount] = { L"Machine", L"Disk", L"Program" };



    return s_kTexts[(size_t) level];
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectLevelText::GetChoiceText
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * ProjectLevelText::GetChoiceText (ProjectLevel level)
{
    static constexpr const wchar_t *  s_kTexts[ProjectLevelNames::kCount] = { L"This machine", L"This disk", L"This program" };



    return s_kTexts[(size_t) level];
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectLevelText::GetHeadingText
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * ProjectLevelText::GetHeadingText (ProjectLevel level)
{
    static constexpr const wchar_t *  s_kTexts[ProjectLevelNames::kCount] = { L", kept for this machine", L", kept for this disk", L", kept for this program" };



    return s_kTexts[(size_t) level];
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectLevelText::GetMenuLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ProjectLevelText::GetMenuLabel (const ProjectData::Entry & entry)
{
    std::wstring  count = (entry.items == 0) ? std::wstring (L"no items") : (entry.items == 1) ? std::wstring (L"1 item") : std::format (L"{} items", entry.items);



    return std::format (L"{}: {} ({})", GetColumnText (entry.level), TextEncoding::NarrowToWide (entry.label), count);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectLevelText::GetTip
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ProjectLevelText::GetTip (const ProjectData & projects)
{
    std::wstring  tip = L"Debug projects open now:";



    for (const ProjectData::Entry & entry : projects.levels)
    {
        tip += L"\n" + GetMenuLabel (entry);
    }

    return tip + std::format (L"\n\nNew items go to: {}. Click to change.", GetChoiceText (projects.newItems));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProjectLevelText::GetClearQuestion
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ProjectLevelText::GetClearQuestion (const ProjectData::Entry & entry)
{
    std::wstring  label = TextEncoding::NarrowToWide (entry.label);



    return (entry.items == 1) ? std::format (L"Delete the item kept for \"{}\"? You can't undo this.", label)
                              : std::format (L"Delete the {} items kept for \"{}\"? You can't undo this.", entry.items, label);
}
