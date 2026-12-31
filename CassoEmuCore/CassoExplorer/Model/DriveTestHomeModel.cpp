#include "Pch.h"

#include "CassoExplorer/Model/DriveTestHomeModel.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomeModel::Build
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DriveTestHomeRow> DriveTestHomeModel::Build (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs)
{
    const DiskDiagnosis            diagnosis = DiskDiagnosis::Build (runs, catalog);
    std::vector<DriveTestHomeRow>  rows;



    for (const Computer & computer : catalog.computers)
    {
        Append (catalog, runs, computer.id, TextEncoding::Utf8ToWide (computer.label), diagnosis, rows);
    }

    Append (catalog, runs, std::string(), kNotAttachedText, diagnosis, rows);

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomeModel::Append
//
//  A computer's row and its drives' rows. A computer with no tested drive has
//  none.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestHomeModel::Append (
    const DiagnosticCatalogData    & catalog,
    const DriveRunsByDrive         & runs,
    const std::string              & computerId,
    const std::wstring             & label,
    const DiskDiagnosis            & diagnosis,
    std::vector<DriveTestHomeRow>  & rows)
{
    bool  hasComputer = false;



    for (const Drive * drive : DriveTestTreeModel::GetDrivesOf (catalog, computerId))
    {
        auto              found = runs.find (drive->id);
        DriveTestHomeRow  row;



        if (found == runs.end() || found->second.empty())
        {
            continue;
        }

        if (!hasComputer)
        {
            DriveTestHomeRow  computer;



            computer.label = label;

            rows.push_back (std::move (computer));
            hasComputer = true;
        }

        row.driveId  = drive->id;
        row.label    = TextEncoding::Utf8ToWide (drive->label);
        row.kind     = DriveTestTreeModel::GetKindName (drive->kind);
        row.lastTest = DriveTestTreeModel::GetLastTestText (found->second);
        row.health   = DriveTestTreeModel::GetDriveHealth (*drive, found->second, diagnosis);

        if (row.kind == row.label)
        {
            row.kind.clear();
        }

        rows.push_back (std::move (row));
    }
}





