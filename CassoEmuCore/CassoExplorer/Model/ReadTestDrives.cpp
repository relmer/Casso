#include "Pch.h"

#include "CassoExplorer/Model/ReadTestDrives.h"

#include "CassoExplorer/Model/DrivePageModel.h"
#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestDrives::TryFind
//
//  A //c's drives have no slot in the catalog. Its firmware has them in
//  slot 6.
//
////////////////////////////////////////////////////////////////////////////////

bool ReadTestDrives::TryFind (const DiagnosticCatalogData & catalog, const DriveTestConnections & connections, const std::string & driveId, DriveRef & outDrive)
{
    bool  isFound = false;



    for (const Drive & drive : catalog.drives)
    {
        std::string  link = drive.id == driveId ? connections.FindLinkOfComputer (drive.computerId) : std::string();

        if (!link.empty() && drive.isDetected && DrivePageModel::IsTestable (drive.kind))
        {
            outDrive.id               = drive.id;
            outDrive.link             = link;
            outDrive.drive.number     = DriveTestConnections::GetDriveNumber (drive.position);
            outDrive.drive.slot       = drive.position.kind == DrivePositionKind::Slot ? drive.position.slot : DriveTestConnections::kDiskSlot;
            outDrive.drive.controller = drive.position.controller;
            outDrive.drive.label      = TextEncoding::Utf8ToWide (drive.label);
            outDrive.computer.clear();

            for (const Computer & computer : catalog.computers)
            {
                if (computer.id == drive.computerId)
                {
                    outDrive.computer = TextEncoding::Utf8ToWide (computer.label);
                }
            }

            isFound = true;
        }
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestDrives::ListAll
//
////////////////////////////////////////////////////////////////////////////////

std::vector<ReadTestDrives::DriveRef> ReadTestDrives::ListAll (const DiagnosticCatalogData & catalog, const DriveTestConnections & connections)
{
    std::vector<DriveRef>  drives;
    DriveRef               found;



    for (const Drive & drive : catalog.drives)
    {
        if (TryFind (catalog, connections, drive.id, found))
        {
            drives.push_back (found);
        }
    }

    return drives;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestDrives::ListOthers
//
////////////////////////////////////////////////////////////////////////////////

std::vector<ReadTestDrives::DriveRef> ReadTestDrives::ListOthers (const DiagnosticCatalogData & catalog, const DriveTestConnections & connections, const std::string & driveId)
{
    std::vector<DriveRef>  others;
    DriveRef               self;
    DriveRef               other;



    if (!TryFind (catalog, connections, driveId, self))
    {
        return others;
    }

    for (const Drive & drive : catalog.drives)
    {
        if (drive.id != driveId && TryFind (catalog, connections, drive.id, other))
        {
            others.push_back (other);
        }
    }

    std::stable_partition (others.begin(), others.end(), [&self] (const DriveRef & each) { return each.link == self.link; });

    return others;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestDrives::GetText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ReadTestDrives::GetText (const DriveRef & drive, const std::vector<DriveRef> & others, const DriveRef & self)
{
    bool  isShared = self.id != drive.id && self.drive.label == drive.drive.label;



    for (const DriveRef & each : others)
    {
        isShared = isShared || (each.id != drive.id && each.drive.label == drive.drive.label);
    }

    return isShared && !drive.computer.empty() ? drive.drive.label + L" on " + drive.computer : drive.drive.label;
}
