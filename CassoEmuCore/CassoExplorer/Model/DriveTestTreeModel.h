#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHealth
//
//  The health of a drive or of one check. Untested is drawn gray.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveHealth : Byte
{
    Untested,
    Good,
    Warning,
    Bad
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestNodeKind
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveTestNodeKind : Byte
{
    None,
    Computer,
    Drive,
    Run,
    NotAttached
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestSelection
//
//  What a tree node id refers to. computerId is set for a computer, driveId
//  for a drive and a run, and runId for a run.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveTestSelection
{
    DriveTestNodeKind  kind = DriveTestNodeKind::None;
    std::string        computerId;
    std::string        driveId;
    std::string        runId;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveRunSummary
//
//  The date, kind, and status of one saved run, as text.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveRunSummary
{
    std::wstring  date;
    std::wstring  kind;
    std::wstring  status;
};





using DriveRunsByDrive = std::map<std::string, std::vector<DiagnosticRun>>;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel
//
//  The drive test window's tree as data: each computer with its drives and
//  each drive with its saved runs, newest first, then a Not attached group
//  of the drives on no computer. A computer that is not connected and a
//  drive that is not detected are dimmed, and every node can be selected.
//  A drive row has a health dot.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestTreeModel
{
public:
    static constexpr int                kDotSizePx      = 32;
    static constexpr const wchar_t  *   kNotAttachedId  = L"notattached";

    static std::vector<DxuiTreeNode>  Build (const DiagnosticCatalogData       & catalog,
                                             const std::set<std::string>       & connectedComputerIds,
                                             const DriveRunsByDrive            & runs);

    static std::wstring  MakeComputerNodeId (const std::string & computerId);
    static std::wstring  MakeDriveNodeId    (const std::string & driveId);
    static std::wstring  MakeRunNodeId      (const std::string & driveId, const std::string & runId);
    static bool          TryParseNodeId     (const std::wstring & nodeId, DriveTestSelection & outSelection);

    static std::wstring  GetComputerText  (const Computer & computer);
    static std::wstring  GetDriveText     (const Drive & drive, bool isComputerConnected);
    static std::wstring  GetRunText       (const DiagnosticRun & run);
    static std::wstring  GetKindName      (DriveKind kind);
    static std::wstring  GetHealthText    (DriveHealth health);
    static std::wstring  GetLastTestText  (const std::vector<DiagnosticRun> & runs);
    static std::wstring  FormatTimestamp  (const std::string & timestamp);

    static DriveRunSummary  GetRunSummary (const DiagnosticRun & run);

    //  Every drive is untested until the checks report their results.
    static DriveHealth  GetDriveHealth (const Drive & drive, const std::vector<DiagnosticRun> & runs);

    static bool      IsPositionBefore (const DrivePosition & a, const DrivePosition & b);
    static uint32_t  GetHealthArgb    (DriveHealth health);

    static std::shared_ptr<const DxuiIconImage>  MakeDot (DriveHealth health);

private:
    static constexpr const wchar_t  * kComputerPrefix = L"computer:";
    static constexpr const wchar_t  * kDrivePrefix    = L"drive:";
    static constexpr const wchar_t  * kRunPrefix      = L"run:";
    static constexpr wchar_t          kRunSeparator   = L'/';
    static constexpr size_t           kDateTimeChars  = 16;
    static constexpr size_t           kDateChars      = 10;

    static constexpr uint32_t  kUntestedArgb = 0xFF8C8C8C;
    static constexpr uint32_t  kGoodArgb     = 0xFF3FA34D;
    static constexpr uint32_t  kWarningArgb  = 0xFFE0B01E;
    static constexpr uint32_t  kBadArgb      = 0xFFD04040;

    static DxuiTreeNode  BuildDriveNode (const Drive & drive, bool isComputerConnected, const DriveRunsByDrive & runs);

    static std::vector<const Drive *>  GetDrivesOf (const DiagnosticCatalogData & catalog, const std::string & computerId);
};
