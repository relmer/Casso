#include "Pch.h"

#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::Build
//
//  Each computer in the catalog's order, with its drives by position, then
//  the Not attached group, which is always the last row.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiTreeNode> DriveTestTreeModel::Build (
    const DiagnosticCatalogData & catalog,
    const std::set<std::string> & connectedComputerIds,
    const DriveRunsByDrive      & runs)
{
    std::vector<DxuiTreeNode>  roots;
    DxuiTreeNode               notAttached;



    for (const Computer & computer : catalog.computers)
    {
        bool          isConnected = connectedComputerIds.contains (computer.id);
        DxuiTreeNode  node;



        node.id     = MakeComputerNodeId (computer.id);
        node.label  = GetComputerText (computer);
        node.dimmed = !isConnected;

        for (const Drive * drive : GetDrivesOf (catalog, computer.id))
        {
            node.children.push_back (BuildDriveNode (*drive, isConnected, runs));
        }

        roots.push_back (std::move (node));
    }

    notAttached.id    = kNotAttachedId;
    notAttached.label = L"Not attached";

    for (const Drive * drive : GetDrivesOf (catalog, std::string()))
    {
        notAttached.children.push_back (BuildDriveNode (*drive, false, runs));
    }

    roots.push_back (std::move (notAttached));

    return roots;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::BuildDriveNode
//
//  A drive's row and its runs, newest first. A drive that is not detected is
//  dimmed, and the label of a drive of a connected computer includes "not
//  detected".
//
////////////////////////////////////////////////////////////////////////////////

DxuiTreeNode DriveTestTreeModel::BuildDriveNode (const Drive & drive, bool isComputerConnected, const DriveRunsByDrive & runs)
{
    DxuiTreeNode                              node;
    auto                                      found     = runs.find (drive.id);
    const std::vector<DiagnosticRun>        * driveRuns = (found != runs.end()) ? &found->second : nullptr;
    std::vector<const DiagnosticRun *>        ordered;



    node.id       = MakeDriveNodeId (drive.id);
    node.label    = GetDriveText (drive, isComputerConnected);
    node.dimmed   = !drive.isDetected;
    node.expanded = false;
    node.icon     = MakeDot (GetDriveHealth (drive, driveRuns != nullptr ? *driveRuns : std::vector<DiagnosticRun>()));

    if (driveRuns != nullptr)
    {
        for (const DiagnosticRun & run : *driveRuns)
        {
            ordered.push_back (&run);
        }
    }

    std::stable_sort (ordered.begin(), ordered.end(), [] (const DiagnosticRun * a, const DiagnosticRun * b)
    {
        return a->timestamp > b->timestamp;
    });

    for (const DiagnosticRun * run : ordered)
    {
        DxuiTreeNode  child;



        child.id    = MakeRunNodeId (drive.id, run->id);
        child.label = GetRunText (*run);

        node.children.push_back (std::move (child));
    }

    return node;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetDrivesOf
//
//  The drives on a computer by position: built in, external, then each slot
//  and drive number. An empty id lists the drives on no computer, in the
//  catalog's order.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<const Drive *> DriveTestTreeModel::GetDrivesOf (const DiagnosticCatalogData & catalog, const std::string & computerId)
{
    std::vector<const Drive *>  drives;



    for (const Drive & drive : catalog.drives)
    {
        if (drive.computerId == computerId)
        {
            drives.push_back (&drive);
        }
    }

    if (!computerId.empty())
    {
        std::stable_sort (drives.begin(), drives.end(), [] (const Drive * a, const Drive * b)
        {
            return IsPositionBefore (a->position, b->position);
        });
    }

    return drives;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::IsPositionBefore
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeModel::IsPositionBefore (const DrivePosition & a, const DrivePosition & b)
{
    return std::tuple ((int) a.kind, (int) a.slot, (int) a.driveNumber) < std::tuple ((int) b.kind, (int) b.slot, (int) b.driveNumber);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::MakeComputerNodeId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::MakeComputerNodeId (const std::string & computerId)
{
    return std::wstring (kComputerPrefix) + TextEncoding::Utf8ToWide (computerId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::MakeDriveNodeId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::MakeDriveNodeId (const std::string & driveId)
{
    return std::wstring (kDrivePrefix) + TextEncoding::Utf8ToWide (driveId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::MakeRunNodeId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::MakeRunNodeId (const std::string & driveId, const std::string & runId)
{
    return std::wstring (kRunPrefix) + TextEncoding::Utf8ToWide (driveId) + kRunSeparator + TextEncoding::Utf8ToWide (runId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::TryParseNodeId
//
//  False for an id the tree does not make. outSelection is set only when the
//  id is parsed.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestTreeModel::TryParseNodeId (const std::wstring & nodeId, DriveTestSelection & outSelection)
{
    DriveTestSelection  selection;
    std::wstring        computerPrefix = kComputerPrefix;
    std::wstring        drivePrefix    = kDrivePrefix;
    std::wstring        runPrefix      = kRunPrefix;
    std::wstring        rest;
    size_t              separator      = std::wstring::npos;
    bool                isParsed       = false;



    if (nodeId == kNotAttachedId)
    {
        selection.kind = DriveTestNodeKind::NotAttached;
        isParsed       = true;
    }
    else if (nodeId.starts_with (computerPrefix) && nodeId.size() > computerPrefix.size())
    {
        selection.kind       = DriveTestNodeKind::Computer;
        selection.computerId = TextEncoding::WideToUtf8 (nodeId.substr (computerPrefix.size()));
        isParsed             = true;
    }
    else if (nodeId.starts_with (drivePrefix) && nodeId.size() > drivePrefix.size())
    {
        selection.kind    = DriveTestNodeKind::Drive;
        selection.driveId = TextEncoding::WideToUtf8 (nodeId.substr (drivePrefix.size()));
        isParsed          = true;
    }
    else if (nodeId.starts_with (runPrefix))
    {
        rest      = nodeId.substr (runPrefix.size());
        separator = rest.find (kRunSeparator);

        if (separator != std::wstring::npos && separator > 0 && separator + 1 < rest.size())
        {
            selection.kind    = DriveTestNodeKind::Run;
            selection.driveId = TextEncoding::WideToUtf8 (rest.substr (0, separator));
            selection.runId   = TextEncoding::WideToUtf8 (rest.substr (separator + 1));
            isParsed          = true;
        }
    }

    if (isParsed)
    {
        outSelection = std::move (selection);
    }

    return isParsed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetComputerText
//
//  The label, and the model in parentheses when the label is something else.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::GetComputerText (const Computer & computer)
{
    std::wstring  label = TextEncoding::Utf8ToWide (computer.label);
    std::wstring  model = TextEncoding::Utf8ToWide (computer.model);



    if (model.empty() || model == label)
    {
        return label;
    }

    return label + L" (" + model + L")";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetDriveText
//
//  The label and the kind in parentheses, with "not detected" after the kind
//  for a drive that a connected computer did not report.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::GetDriveText (const Drive & drive, bool isComputerConnected)
{
    std::wstring  text    = TextEncoding::Utf8ToWide (drive.label) + L" (" + GetKindName (drive.kind);
    bool          isAway  = isComputerConnected && !drive.isDetected && !drive.computerId.empty();



    if (isAway)
    {
        text += L", not detected";
    }

    return text + L")";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetRunText
//
//  The run's date and time, and "Full suite" after it for a suite.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::GetRunText (const DiagnosticRun & run)
{
    std::wstring  text = FormatTimestamp (run.timestamp);



    if (run.kind == DiagnosticRunKind::Suite)
    {
        text += L" (Full suite)";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetKindName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::GetKindName (DriveKind kind)
{
    std::wstring  name;



    switch (kind)
    {
        case DriveKind::DiskII:     name = L"Disk ][";        break;
        case DriveKind::Apple525:   name = L"Apple 5.25";     break;
        case DriveKind::BuiltIn525: name = L"Built-in 5.25";  break;
        case DriveKind::Unidisk35:  name = L"UniDisk 3.5";    break;
        case DriveKind::Apple35:    name = L"Apple 3.5";      break;
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetHealthText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::GetHealthText (DriveHealth health)
{
    std::wstring  text;



    switch (health)
    {
        case DriveHealth::Untested: text = L"Untested"; break;
        case DriveHealth::Good:     text = L"Good";     break;
        case DriveHealth::Warning:  text = L"Warning";  break;
        case DriveHealth::Bad:      text = L"Bad";      break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetLastTestText
//
//  The date and time of the newest run; empty for no run.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::GetLastTestText (const std::vector<DiagnosticRun> & runs)
{
    std::string  newest;



    for (const DiagnosticRun & run : runs)
    {
        newest = (std::max) (newest, run.timestamp);
    }

    return newest.empty() ? std::wstring() : FormatTimestamp (newest);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::FormatTimestamp
//
//  "2026-12-13T10:20:30Z" as "2026-12-13 10:20". Text that is not that long
//  is returned as it is.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveTestTreeModel::FormatTimestamp (const std::string & timestamp)
{
    std::wstring  text = TextEncoding::Utf8ToWide (timestamp);



    if (text.size() >= kDateTimeChars)
    {
        text = text.substr (0, kDateTimeChars);

        if (text[kDateChars] == L'T')
        {
            text[kDateChars] = L' ';
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetRunSummary
//
////////////////////////////////////////////////////////////////////////////////

DriveRunSummary DriveTestTreeModel::GetRunSummary (const DiagnosticRun & run)
{
    DriveRunSummary  summary;



    summary.date = FormatTimestamp (run.timestamp);
    summary.kind = (run.kind == DiagnosticRunKind::Suite) ? L"Full suite" : L"Single test";

    switch (run.status)
    {
        case DiagnosticStatus::Running:        summary.status = L"Running";         break;
        case DiagnosticStatus::Complete:       summary.status = L"Complete";        break;
        case DiagnosticStatus::Canceled:       summary.status = L"Canceled";        break;
        case DiagnosticStatus::WriteProtected: summary.status = L"Write protected"; break;
        case DiagnosticStatus::NoDisk:         summary.status = L"No disk";         break;
        case DiagnosticStatus::NoDrive:        summary.status = L"No drive";        break;
    }

    return summary;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetDriveHealth
//
//  Every drive is untested until the checks report their results.
//
////////////////////////////////////////////////////////////////////////////////

DriveHealth DriveTestTreeModel::GetDriveHealth (const Drive &, const std::vector<DiagnosticRun> &)
{
    return DriveHealth::Untested;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::GetHealthArgb
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DriveTestTreeModel::GetHealthArgb (DriveHealth health)
{
    uint32_t  argb = kUntestedArgb;



    switch (health)
    {
        case DriveHealth::Untested: argb = kUntestedArgb; break;
        case DriveHealth::Good:     argb = kGoodArgb;     break;
        case DriveHealth::Warning:  argb = kWarningArgb;  break;
        case DriveHealth::Bad:      argb = kBadArgb;      break;
    }

    return argb;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeModel::MakeDot
//
//  A filled circle in the health's color on a transparent square, the edge
//  smoothed by the distance of each pixel's center from the circle.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const DxuiIconImage> DriveTestTreeModel::MakeDot (DriveHealth health)
{
    constexpr float                 kRadiusFraction = 0.375f;
    constexpr float                 kHalf           = 0.5f;
    constexpr uint32_t              kChannelMask    = 0xFF;
    constexpr uint32_t              kChannelBits    = 8;
    constexpr uint32_t              kRedShift       = 16;
    constexpr float                 kChannelMax     = 255.0f;
    std::shared_ptr<DxuiIconImage>  image           = std::make_shared<DxuiIconImage>();
    uint32_t                        argb            = GetHealthArgb (health);
    float                           center          = (float) kDotSizePx * kHalf;
    float                           radius          = (float) kDotSizePx * kRadiusFraction;
    float                           red             = (float) ((argb >> kRedShift) & kChannelMask);
    float                           green           = (float) ((argb >> kChannelBits) & kChannelMask);
    float                           blue            = (float) (argb & kChannelMask);



    image->width  = kDotSizePx;
    image->height = kDotSizePx;
    image->bgraPremul.assign ((size_t) kDotSizePx * kDotSizePx, 0);

    for (int row = 0; row < kDotSizePx; row++)
    {
        for (int col = 0; col < kDotSizePx; col++)
        {
            float     dx       = (float) col + kHalf - center;
            float     dy       = (float) row + kHalf - center;
            float     distance = std::sqrt (dx * dx + dy * dy);
            float     coverage = (std::clamp) (radius + kHalf - distance, 0.0f, 1.0f);
            uint32_t  alpha    = (uint32_t) std::lround (coverage * kChannelMax);
            uint32_t  b        = (uint32_t) std::lround (blue  * coverage);
            uint32_t  g        = (uint32_t) std::lround (green * coverage);
            uint32_t  r        = (uint32_t) std::lround (red   * coverage);



            image->bgraPremul[(size_t) row * kDotSizePx + col] = (alpha << (kRedShift + kChannelBits)) | (r << kRedShift) | (g << kChannelBits) | b;
        }
    }

    return image;
}





