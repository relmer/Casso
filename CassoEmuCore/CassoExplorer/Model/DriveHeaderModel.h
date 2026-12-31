#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBadgeKind
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveBadgeKind : Byte
{
    None,
    Success,
    Warning
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHeaderModel
//
//  The header of a computer's page and of a drive's page as text: the title,
//  the parts of the line under it, a link at the end of that line, and a
//  badge at the right edge, which may have a tooltip. The parts are joined with
//  a middle dot between them, and after the last one when the line ends in a
//  link.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveHeaderModel
{
    std::wstring                title;
    std::vector<std::wstring>   parts;
    std::wstring                linkText;
    std::wstring                badgeText;
    std::wstring                badgeTip;
    DriveBadgeKind              badgeKind = DriveBadgeKind::None;

    std::wstring  GetSubtitleText () const;
    bool          HasLink         () const { return !linkText.empty(); }
    bool          HasBadge        () const { return badgeKind != DriveBadgeKind::None; }
};
