#include "Pch.h"

#include "CassoLink/Diagnostics/DiskDiagnosisText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosisText::FormatDisk
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskDiagnosisText::FormatDisk (const DiagnosticCatalogData & catalog, const std::string & diskId, DiskVerdict verdict)
{
    std::string  text;



    if (verdict == DiskVerdict::LikelyBad)
    {
        text = GetDiskLabel (catalog, diskId) + " is probably bad.";
    }
    else if (verdict == DiskVerdict::Bad)
    {
        text = GetDiskLabel (catalog, diskId) + " is bad.";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosisText::FormatDrive
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskDiagnosisText::FormatDrive (DiskVerdict verdict)
{
    return (verdict == DiskVerdict::LikelyBad) ? "This drive is probably bad."
         : (verdict == DiskVerdict::Bad)       ? "This drive is bad."
                                               : "";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosisText::FormatPassedElsewhere
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskDiagnosisText::FormatPassedElsewhere (size_t count)
{
    return (count == 0) ? std::string() : std::format ("{} {} failed in this drive and passed in another drive.", count, count == 1 ? "disk" : "disks");
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosisText::FormatRequest
//
//  A likely verdict requests the run that confirms it. An undetermined one
//  requests a run that finds the cause.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskDiagnosisText::FormatRequest (const DiagnosticCatalogData & catalog, const DiagnosisVerdict & verdict)
{
    std::string               purpose = (verdict.verdict == DiskVerdict::LikelyBad) ? "To confirm" : "To find the cause";
    std::vector<std::string>  labels;
    std::string               text;



    for (const std::string & diskId : verdict.request.diskIds)
    {
        labels.push_back (GetDiskLabel (catalog, diskId));
    }

    switch (verdict.request.kind)
    {
        case DiskRequestKind::None:
            break;

        case DiskRequestKind::SecondDisk:
            text = kSecondDiskText;
            break;

        case DiskRequestKind::SameDisk:
            text = std::format ("{}, run the read/write test on {} again.", purpose, Join (labels, "and"));
            break;

        case DiskRequestKind::OneInOtherDrive:
            text = std::format ("{}, run the read/write test on {} in another drive.", purpose, Join (labels, "or"));
            break;

        case DiskRequestKind::AllInOtherDrive:
            text = std::format ("{}, run the read/write test on {} in another drive.", purpose, Join (labels, "and"));
            break;

        case DiskRequestKind::Repair:
            text = labels.empty() ? std::string (kRepairText)
                                  : std::format ("{} passed since the last failure. Run the full suite on a different disk. If it passes too, the drive is good again.", Join (labels, "and"));
            break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosisText::GetVerdictText
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskDiagnosisText::GetVerdictText (DiskVerdict verdict, bool hasFailures, bool isExplained)
{
    std::string  text;



    switch (verdict)
    {
        case DiskVerdict::Bad:          text = "Bad";                                                                         break;
        case DiskVerdict::LikelyBad:    text = "Likely bad";                                                                  break;
        case DiskVerdict::Undetermined: text = "Undetermined";                                                                break;
        case DiskVerdict::None:         text = !hasFailures ? "No failures" : isExplained ? "Not the cause" : "No verdict";   break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosisText::FormatPlaces
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskDiagnosisText::FormatPlaces (const std::vector<Word> & failing)
{
    std::string  text;
    size_t       tracks = 0;



    for (size_t track = 0; track < failing.size(); track++)
    {
        std::vector<std::string>  sectors;



        for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
        {
            if ((failing[track] & (1u << sector)) != 0)
            {
                sectors.push_back (std::format ("{}", sector));
            }
        }

        if (sectors.empty())
        {
            continue;
        }

        tracks++;

        if (tracks <= kMaxTracks)
        {
            text += std::format ("{}track {} ({} {})", text.empty() ? "" : ", ", track, sectors.size() == 1 ? "sector" : "sectors", Join (sectors, "and"));
        }
    }

    if (tracks > kMaxTracks)
    {
        text += std::format (", and {} more {}", tracks - kMaxTracks, tracks == kMaxTracks + 1 ? "track" : "tracks");
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosisText::FormatResult
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskDiagnosisText::FormatResult (const DiagnosticCatalogData & catalog, const DiskRunResult & result)
{
    std::string  outcome = result.isFailure ? "failed at " + FormatPlaces (result.failing) : "passed";



    return std::format ("{} in {} {}", GetDiskLabel (catalog, result.diskId), GetUniqueDriveLabel (catalog, result.driveId), outcome);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosisText::GetDiskLabel
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskDiagnosisText::GetDiskLabel (const DiagnosticCatalogData & catalog, const std::string & diskId)
{
    auto  found = std::find_if (catalog.disks.begin(), catalog.disks.end(), [&diskId] (const TestDisk & disk) { return disk.id == diskId; });



    return (found != catalog.disks.end()) ? GetDiskLabel (*found) : "Deleted disk";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosisText::GetDiskLabel
//
//  The side is in the label of a disk with two sides, and of side B.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskDiagnosisText::GetDiskLabel (const TestDisk & disk)
{
    bool  hasSide = !disk.otherSideId.empty() || disk.side == DiskSide::B;



    return hasSide ? std::format ("{}, side {}", disk.label, (disk.side == DiskSide::A) ? 'A' : 'B') : disk.label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosisText::GetDriveLabel
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskDiagnosisText::GetDriveLabel (const DiagnosticCatalogData & catalog, const std::string & driveId)
{
    auto  found = std::find_if (catalog.drives.begin(), catalog.drives.end(), [&driveId] (const Drive & drive) { return drive.id == driveId; });



    return (found != catalog.drives.end()) ? found->label : "Deleted drive";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosisText::GetUniqueDriveLabel
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskDiagnosisText::GetUniqueDriveLabel (const DiagnosticCatalogData & catalog, const std::string & driveId)
{
    std::string  label      = GetDriveLabel (catalog, driveId);
    std::string  computerId;
    bool         isShared   = false;



    for (const Drive & drive : catalog.drives)
    {
        if (drive.id == driveId)
        {
            computerId = drive.computerId;
        }
        else
        {
            isShared = isShared || drive.label == label;
        }
    }

    for (const Computer & computer : catalog.computers)
    {
        if (isShared && computer.id == computerId)
        {
            label += " on " + computer.label;
        }
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosisText::Join
//
//  "A", "A or B", or "A, B, or C".
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskDiagnosisText::Join (const std::vector<std::string> & items, const char * conjunction)
{
    std::string  text;



    for (size_t index = 0; index < items.size(); index++)
    {
        bool  isLast = index + 1 == items.size();



        if (index > 0)
        {
            text += (items.size() > 2) ? ", " : " ";
            text += isLast ? std::string (conjunction) + " " : std::string();
        }

        text += items[index];
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskDiagnosisText::GetReferenceLabel
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskDiagnosisText::GetReferenceLabel (const DiagnosticCatalogData & catalog)
{
    auto  found = std::find_if (catalog.disks.begin(), catalog.disks.end(), [] (const TestDisk & disk) { return disk.isReference; });



    return (found != catalog.disks.end()) ? GetDiskLabel (catalog, found->id) : std::string();
}
