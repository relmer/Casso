#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "CassoLink/Diagnostics/DiskRecoveryScan.h"
#include "CassoLink/Diagnostics/ReadTestData.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanData
//
//  The result of a recovery scan: how it ended, the class of each sector, how
//  many times it was read, and where the sectors are around the disk. A saved
//  scan also has the recovered data.
//
////////////////////////////////////////////////////////////////////////////////

struct RecoveryScanData
{
    DiagnosticStatus             status  = DiagnosticStatus::Running;
    DiskRecoveryScan::ClassList  classes = {};
    SectorPitch                  pitch;
    TrackAngles::AngleList       angles  = {};
    DiskRecoveryScan::Effort     effort;
    std::vector<Byte>            sectors;

    RecoveryCounts  GetCounts () const;

    //  The sectors that have zeros in a disk image.
    ReadCounts      GetMissing () const;

    //  The data of a saved run.
    static HRESULT  Decode (const DiagnosticReport & report, RecoveryScanData & outData);

    static size_t   GetIndex (int track, int sector) { return (size_t) track * DiskRecoveryScan::kSectorsPerTrack + (size_t) sector; }
};





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanVerdict
//
//  The text of a recovery scan, while it runs and after it ends. The result
//  lists the sectors that couldn't be read and the reconstructed ones, by track.
//
////////////////////////////////////////////////////////////////////////////////

class RecoveryScanVerdict
{
public:
    struct Row
    {
        std::wstring  name;
        std::wstring  value;
    };

    static constexpr const wchar_t  * kSavedText = L"Nothing was written to the disk. The recovered data is saved with the results, so you can save a disk image now or later.";

    static std::wstring      GetHeading    (const RecoveryScanData & data);
    static std::wstring      GetDetail     (const RecoveryScanData & data);
    static std::vector<Row>  GetRows       (const RecoveryScanData & data);

    //  How many times the failed sectors were read, or empty with none.
    static std::wstring      GetEffortText (const RecoveryScanData & data);

    //  A sector's lines: its track and sector, its class, and how many times it
    //  was read when it failed.
    static std::wstring      GetSectorText (const RecoveryScanData & data, int track, int sector);
    static std::wstring      GetClassText  (SectorClass sectorClass);

    //  The text while the scan runs.
    static std::wstring      GetPhaseText  (const RecoveryProgress & progress);
    static std::wstring      GetCountText  (const RecoveryScanData & data);
    static std::wstring      GetErrorsText (const RecoveryScanData & data);

private:
    static void          AddRow   (const RecoveryScanData & data, int track, SectorClass sectorClass, const wchar_t * kind, std::vector<Row> & ioRows);
    static std::wstring  GetCount (int count, const wchar_t * one, const wchar_t * many);
};
