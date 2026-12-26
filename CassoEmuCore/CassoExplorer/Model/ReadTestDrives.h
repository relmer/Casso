#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/ReadTestRun.h"



class DriveTestConnections;
struct DiagnosticCatalogData;





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestDrives
//
//  The drives a read test can run on now: 5.25-inch drives that are detected, on
//  a computer that is connected.
//
////////////////////////////////////////////////////////////////////////////////

class ReadTestDrives
{
public:
    //  A drive with its catalog id and its computer's link.
    struct DriveRef
    {
        std::string         id;
        std::string         link;
        ReadTestRun::Drive  drive;
    };

    static bool  TryFind (const DiagnosticCatalogData & catalog, const DriveTestConnections & connections, const std::string & driveId, DriveRef & outDrive);

    //  Every drive a read test can run on now, in the catalog's order.
    static std::vector<DriveRef>  ListAll (const DiagnosticCatalogData & catalog, const DriveTestConnections & connections);

    //  The other drives that can read the disk again, those of the same
    //  computer first.
    static std::vector<DriveRef>  ListOthers (const DiagnosticCatalogData & catalog, const DriveTestConnections & connections, const std::string & driveId);
};

