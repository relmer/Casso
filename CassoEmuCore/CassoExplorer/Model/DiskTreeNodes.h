#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestTreeModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeNodes
//
//  The Disks group of the drive test window's tree: each disk in the catalog,
//  its sides, the computers and drives that tested a side, and the runs of each
//  drive, newest first, below a test that runs for the disk. The disks are in
//  the order the catalog has, by latest test or by name. The runs are also under
//  their drives. A drive is under
//  the computer it is on now, as its runs move with it, or under Not attached.
//
//  The levels are open down to the drives. The row of a side has a dot for the
//  disk's health, and a disk has the worst of its sides'.
//
////////////////////////////////////////////////////////////////////////////////

class DiskTreeNodes
{
public:
    static constexpr const wchar_t  * kGroupId = L"disks";

    //  Adds the group after the other roots, when the catalog has a disk.
    static void  Append (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs, std::vector<DxuiTreeNode> & roots, const std::vector<RunningTest> & running = {});

    static std::wstring  MakeDiskId     (const std::string & diskId);
    static std::wstring  MakeSideId     (const std::string & diskId);
    static std::wstring  MakeComputerId (const std::string & diskId, const std::string & computerId);
    static std::wstring  MakeDriveId    (const std::string & diskId, const std::string & driveId);
    static std::wstring  MakeRunId      (const std::string & diskId, const std::string & driveId, const std::string & runId);
    static std::wstring  MakeRunningId  (const std::string & diskId, const std::string & driveId);

    static bool  TryParse (const std::wstring & nodeId, DriveTestSelection & outSelection);

    //  The rows above a node of the group, from the top.
    static std::vector<std::wstring>  ListAncestors (const DiagnosticCatalogData & catalog, const DriveTestSelection & selection);

    //  The entries of a disk's sides, A first.
    static std::vector<const TestDisk *>  ListSides (const DiagnosticCatalogData & catalog, const std::string & diskId);

    //  "Side A".
    static std::wstring  GetSideText (DiskSide side);

    //  "Side A", or the side's label first when the sides have two labels:
    //  "Boot disk (side A)".
    static std::wstring  GetSideText (const DiagnosticCatalogData & catalog, const TestDisk & disk);

    //  The label of a whole disk, or both of its sides' when they aren't the
    //  same: "Boot disk / Games".
    static std::wstring  GetDiskText (const DiagnosticCatalogData & catalog, const std::string & diskId);

    static bool  HasTwoLabels (const DiagnosticCatalogData & catalog, const std::string & diskId);

    //  The drives on the page of a disk's row: every drive for a disk
    //  or a side, one computer's, or one drive.
    static std::set<std::string>  ListDrives (const DiagnosticCatalogData & catalog, const DriveTestSelection & selection);

private:
    struct Prefix
    {
        const wchar_t      * text;
        DriveTestNodeKind    kind;
        size_t               parts;
    };

    static constexpr Prefix  kPrefixes[] =
    {
        { L"disk:",         DriveTestNodeKind::Disk,         1 },
        { L"side:",         DriveTestNodeKind::DiskSide,     1 },
        { L"diskcomputer:", DriveTestNodeKind::DiskComputer, 2 },
        { L"diskdrive:",    DriveTestNodeKind::DiskDrive,    2 },
        { L"diskrun:",      DriveTestNodeKind::Run,          3 },
        { L"diskrunning:",  DriveTestNodeKind::Running,      2 },
    };

    //  The first side of each disk, in the catalog's order.
    static std::vector<const TestDisk *>  ListInOrder (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs);

    static DxuiTreeNode  BuildSide     (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs, const TestDisk & disk, const std::vector<RunningTest> & running);
    static DxuiTreeNode  BuildDrive    (const Drive & drive, const std::vector<DiagnosticRun> & runs, const std::string & diskId, const std::vector<RunningTest> & running);
    static std::wstring  MakeId        (DriveTestNodeKind kind, const std::vector<std::string> & parts);
    static const Drive * FindDrive     (const DiagnosticCatalogData & catalog, const std::string & driveId);
};
