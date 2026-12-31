#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestTreeModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomeRow
//
//  A row of the Drive Test page's list: a computer, whose driveId is empty, or
//  a drive under it. kind is empty when it is the same as the label.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveTestHomeRow
{
    std::string   driveId;
    std::wstring  label;
    std::wstring  kind;
    std::wstring  lastTest;
    DriveHealth   health = DriveHealth::Untested;

    bool  IsComputer () const { return driveId.empty(); }
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomeModel
//
//  The drives with saved results, for the page of the Drive Test node: each
//  computer that has one, its drives in the order of the drive test window's
//  tree, and then the drives that aren't attached to a computer.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestHomeModel
{
public:
    static constexpr const wchar_t  * kNotAttachedText = L"Not attached";

    static std::vector<DriveTestHomeRow>  Build (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs);

private:
    static void  Append (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs, const std::string & computerId, const std::wstring & label, const DiskDiagnosis & diagnosis, std::vector<DriveTestHomeRow> & rows);
};





