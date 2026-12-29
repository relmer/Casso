#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "CassoLink/Diagnostics/DiskRecoveryScan.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanData
//
//  The result of a recovery scan: how it ended, the class of each sector, and
//  where the sectors are around the disk.
//
////////////////////////////////////////////////////////////////////////////////

struct RecoveryScanData
{
    DiagnosticStatus             status  = DiagnosticStatus::Running;
    DiskRecoveryScan::ClassList  classes = {};
    SectorPitch                  pitch;
    TrackAngles::AngleList       angles  = {};

    RecoveryCounts  GetCounts () const;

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

    static constexpr const wchar_t  * kSavedText = L"Nothing was written to the disk. The recovered data is saved only with Save disk image.";

    static std::wstring      GetHeading    (const RecoveryScanData & data);
    static std::wstring      GetDetail     (const RecoveryScanData & data);
    static std::vector<Row>  GetRows       (const RecoveryScanData & data);

    //  A sector's line: its track, sector, and class.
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
