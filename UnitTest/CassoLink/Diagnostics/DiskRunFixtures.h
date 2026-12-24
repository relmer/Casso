#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiskDiagnosis.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskRunFixtures
//
//  Saved format and verify runs on disks with IDs, built in memory, each a
//  minute after the last one.
//
////////////////////////////////////////////////////////////////////////////////

class DiskRunFixtures
{
public:
    using Place = std::pair<int, int>;    // track, sector

    static constexpr const char  * kDriveV = "drive-1";
    static constexpr const char  * kDriveW = "drive-2";
    static constexpr const char  * kDiskA  = "A1B2C3D4E5F60718293A4B5C6D7E8F90";
    static constexpr const char  * kDiskB  = "0102030405060708090A0B0C0D0E0F10";
    static constexpr const char  * kDiskC  = "C0C0C0C0C0C0C0C0C0C0C0C0C0C0C0C0";
    static constexpr const char  * kDiskD  = "D0D0D0D0D0D0D0D0D0D0D0D0D0D0D0D0";


    DiskDiagnosis::RunsByDrive  runs;


    //  A run in which only the sectors at `places` failed, with the cause.
    //  Returns its id.
    std::string  Add (const std::string & driveId, const std::string & diskId, const std::vector<Place> & places = {}, FailureCause cause = FailureCause::Undetermined)
    {
        DiagnosticRun     run;
        DiagnosticReport  report;



        m_count++;

        run.id        = std::format ("run-{}", m_count);
        run.timestamp = std::format ("2026-12-12T{:02}:{:02}:00Z", m_count / kMinutes, m_count % kMinutes);
        run.driveId   = driveId;
        run.diskId    = diskId;
        run.status    = DiagnosticStatus::Complete;

        report.testId    = TrackVerifyTest::kTestId;
        report.status    = DiagnosticStatus::Complete;
        report.timestamp = run.timestamp;
        report.results   = MakeArea (places, places.empty() ? FailureCause::None : cause);

        run.reports.push_back (report);
        runs[driveId].push_back (run);

        return run.id;
    }


    static std::vector<Byte>  MakeArea (const std::vector<Place> & places, FailureCause cause)
    {
        std::vector<VerifySector>  sectors;
        std::vector<Byte>          area;
        VerifyFindings             findings;



        for (int track = 0; track < TrackVerifyTest::kTrackCount; track++)
        {
            for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
            {
                bool  isFailed = std::find (places.begin(), places.end(), Place { track, sector }) != places.end();

                sectors.push_back ({ track, sector, isFailed ? VerifyResult::BadDataChecksum : VerifyResult::Pass, isFailed ? 1 : 0 });
            }
        }

        findings.cause = cause;

        TrackVerifyTest::BuildSavedResults (sectors, {}, false, findings, 0, 6, 1, 0, area);

        return area;
    }


    DiskDiagnosis  Compare() const
    {
        return DiskDiagnosis::Build (runs);
    }

private:
    static constexpr int  kMinutes = 60;

    int  m_count = 0;
};
