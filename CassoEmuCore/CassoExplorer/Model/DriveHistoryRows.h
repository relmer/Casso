#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveCheckHistory.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryRow
//
//
//  A run of a check as text: its date, what ran, the disk, and the reason for
//  its result, after a note for the run the check's health is from and for one
//  that isn't counted.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveHistoryRow
{
    std::string   runId;
    DriveHealth   health = DriveHealth {};
    std::wstring  resultText;
    std::wstring  dateText;
    std::wstring  kindText;
    std::wstring  diskText;
    std::wstring  reasonText;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryRows
//
////////////////////////////////////////////////////////////////////////////////

class DriveHistoryRows
{
public:
    static constexpr const wchar_t  * kCurrentText   = L"Current result.";
    static constexpr const wchar_t  * kDiskFaultText = L"Not counted, because the disk was the cause.";
    static constexpr const wchar_t  * kNoResultText  = L"No result";
    static constexpr const wchar_t  * kNoDiskText    = L"Unknown disk";

    static std::vector<DriveHistoryRow>  Build (const DriveCheckHistory & history, const DiagnosticCatalogData & catalog);
};
