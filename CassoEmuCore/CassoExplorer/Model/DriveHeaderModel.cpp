#include "Pch.h"

#include "CassoExplorer/Model/DriveHeaderModel.h"
#include "Core/UnicodeSymbols.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHeaderModel::GetSubtitleText
//
//  The parts with " · " between them, and after the last one when a link
//  follows.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveHeaderModel::GetSubtitleText() const
{
    std::wstring  separator = std::wstring (L" ") + s_kpszMiddleDot + L" ";
    std::wstring  text;



    for (size_t index = 0; index < parts.size(); index++)
    {
        text += (index > 0) ? separator : std::wstring();
        text += parts[index];
    }

    if (HasLink() && !parts.empty())
    {
        text += separator;
    }

    return text;
}
