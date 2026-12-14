#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "../../UiTests/InMemoryFileSystem.h"
#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticReportTests
//
//  The saved report: JSON through an in-memory file system, the values that
//  are rejected.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiagnosticReportTests)
{
public:

    static DiagnosticReport  MakeReport()
    {
        DiagnosticReport  report;



        report.testId           = 2;
        report.timestamp        = "2026-12-11T09:30:15Z";
        report.drive.slot       = 6;
        report.drive.drive      = 2;
        report.drive.controller = DriveController::Iwm;
        report.drive.medium       = DriveMedium::Disk525;
        report.status           = DiagnosticStatus::Complete;
        report.summary          = "35 tracks, 1 sector failed";
        report.results          = { 0x00, 0x01, 0x7F, 0x80, 0xFF };

        return report;
    }



    TEST_METHOD (SaveThenLoad_RoundTripsEveryField)
    {
        InMemoryFileSystem  fs;
        DiagnosticReport    saved  = MakeReport();
        DiagnosticReport    loaded;
        std::wstring        path   = L"C:/Reports/run.cassodiag";



        Assert::AreEqual (S_OK, saved.Save (fs, path));
        Assert::IsTrue (fs.Exists (path), L"the file is in the file system");

        Assert::AreEqual (S_OK, loaded.Load (fs, path));

        Assert::AreEqual<int> (saved.testId, loaded.testId);
        Assert::AreEqual (saved.timestamp, loaded.timestamp);
        Assert::AreEqual<int> (saved.drive.slot, loaded.drive.slot);
        Assert::AreEqual<int> (saved.drive.drive, loaded.drive.drive);
        Assert::IsTrue (loaded.drive.controller == DriveController::Iwm);
        Assert::IsTrue (loaded.drive.medium == DriveMedium::Disk525);
        Assert::IsTrue (loaded.status == DiagnosticStatus::Complete);
        Assert::AreEqual (saved.summary, loaded.summary);
        Assert::IsTrue (saved.results == loaded.results, L"the results bytes");
    }



    TEST_METHOD (RoundTrip_EveryStatusAndController)
    {
        constexpr DiagnosticStatus  kStatuses[]    = { DiagnosticStatus::Running, DiagnosticStatus::Complete, DiagnosticStatus::Canceled,
                                                       DiagnosticStatus::WriteProtected, DiagnosticStatus::NoDisk, DiagnosticStatus::NoDrive, DiagnosticStatus::Failed };
        constexpr DriveController   kControllers[] = { DriveController::DiskII, DriveController::Iwm };

        size_t  checked = 0;



        for (DiagnosticStatus status : kStatuses)
        {
            for (DriveController controller : kControllers)
            {
                DiagnosticReport  report = MakeReport();
                DiagnosticReport  loaded;
                std::string       text;



                report.status           = status;
                report.drive.controller = controller;
                report.results.clear();

                Assert::AreEqual (S_OK, report.ToText (text));
                Assert::AreEqual (S_OK, loaded.FromText (text));
                Assert::IsTrue (loaded.status == status);
                Assert::IsTrue (loaded.drive.controller == controller);
                Assert::IsTrue (loaded.results.empty());

                checked++;
            }
        }

        Assert::AreEqual<size_t> (14, checked, L"every combination was visited");
    }



    TEST_METHOD (Load_MissingFile_Fails)
    {
        InMemoryFileSystem  fs;
        DiagnosticReport    report;



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND), report.Load (fs, L"C:/none.cassodiag"));
    }



    TEST_METHOD (FromText_NotJson_FailsAndLeavesReportAlone)
    {
        DiagnosticReport  report = MakeReport();



        HRESULT  hr = report.FromText ("this is not json");



        Assert::IsTrue (FAILED (hr));
        Assert::AreEqual<int> (2, report.testId, L"the report keeps its values");
    }



    TEST_METHOD (FromText_RejectsEachBadValue)
    {
        struct Case
        {
            const char *  from;
            const char *  to;
        };

        const Case  kCases[] =
        {
            { "\"version\": 1",              "\"version\": 2" },
            { "\"testId\": 2",               "\"testId\": 0" },
            { "\"testId\": 2",               "\"testId\": 256" },
            { "\"slot\": 6",                 "\"slot\": 0" },
            { "\"slot\": 6",                 "\"slot\": 8" },
            { "\"drive\": 2",                "\"drive\": 3" },
            { "\"drive\": 2",                "\"drive\": 0" },
            { "\"controller\": \"iwm\"",     "\"controller\": \"scsi\"" },
            { "\"medium\": \"5.25\"",        "\"medium\": \"3.5\"" },
            { "\"status\": 1",               "\"status\": 7" },
            { "\"status\": 1",               "\"status\": -1" },
            { "2026-12-11T09:30:15Z",        "2026-12-11 09:30:15" },
            { "\"results\": \"00017f80ff\"", "\"results\": \"0001z\"" },
            { "\"results\": \"00017f80ff\"", "\"results\": \"000\"" },
            { "\"results\": \"00017f80ff\"", "\"results\": 5" },
        };

        DiagnosticReport  source = MakeReport();
        std::string       good;

        Assert::AreEqual (S_OK, source.ToText (good));

        for (const Case & each : kCases)
        {
            std::string       text   = good;
            size_t            at     = text.find (each.from);
            DiagnosticReport  report;



            Assert::AreNotEqual (std::string::npos, at, (std::wstring (L"the text has ") + TextEncoding::Utf8ToWide (each.from)).c_str());

            text.replace (at, std::strlen (each.from), each.to);

            Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), report.FromText (text), TextEncoding::Utf8ToWide (each.to).c_str());
        }
    }



    TEST_METHOD (FromText_MissingKey_Fails)
    {
        constexpr const char *  kKeys[] = { "version", "testId", "timestamp", "drive", "status", "results" };

        DiagnosticReport  source = MakeReport();
        std::string       good;

        Assert::AreEqual (S_OK, source.ToText (good));

        for (const char * key : kKeys)
        {
            std::string       text   = good;
            std::string       quoted = std::string ("\"") + key + "\"";
            DiagnosticReport  report;



            text.replace (text.find (quoted), quoted.size(), "\"other\"");

            HRESULT  hr = report.FromText (text);



            Assert::IsTrue (FAILED (hr), TextEncoding::Utf8ToWide (key).c_str());
        }
    }



    TEST_METHOD (Save_InvalidReport_AssertsAndWritesNothing)
    {
        InMemoryFileSystem  fs;
        DiagnosticReport    report = MakeReport();
        HRESULT             hr     = S_OK;



        report.drive.slot = 9;

        {
            UnitTestHelpers::ExpectedEhmAssert  expect;

            hr = report.Save (fs, L"C:/bad.cassodiag");
        }

        Assert::AreEqual (HRESULT (E_INVALIDARG), hr);
        Assert::IsFalse (fs.Exists (L"C:/bad.cassodiag"), L"a rejected report is not written");
    }



    TEST_METHOD (Validate_RejectsEachBadField)
    {
        DiagnosticReport  noTest   = MakeReport();
        DiagnosticReport  noTime   = MakeReport();
        DiagnosticReport  badStat  = MakeReport();
        DiagnosticReport  badDrive = MakeReport();
        DiagnosticReport  badCtrl  = MakeReport();

        noTest.testId            = 0;
        noTime.timestamp         = "";
        badStat.status           = static_cast<DiagnosticStatus> (7);
        badDrive.drive.drive     = 0;
        badCtrl.drive.controller = static_cast<DriveController> (9);

        Assert::AreEqual (S_OK, MakeReport().Validate());

        {
            UnitTestHelpers::ExpectedEhmAssert  expect;

            Assert::AreEqual (HRESULT (E_INVALIDARG), noTest.Validate());
            Assert::AreEqual (HRESULT (E_INVALIDARG), noTime.Validate());
            Assert::AreEqual (HRESULT (E_INVALIDARG), badStat.Validate());
            Assert::AreEqual (HRESULT (E_INVALIDARG), badDrive.Validate());
            Assert::AreEqual (HRESULT (E_INVALIDARG), badCtrl.Validate());
            expect.RequireCount (5);
        }
    }



    TEST_METHOD (IsValidTimestamp_AcceptsOnlyIso8601Utc)
    {
        Assert::IsTrue (DiagnosticReport::IsValidTimestamp ("2026-12-11T09:30:15Z"));
        Assert::IsFalse (DiagnosticReport::IsValidTimestamp ("2026-12-11T09:30:15"));
        Assert::IsFalse (DiagnosticReport::IsValidTimestamp ("2026-12-11 09:30:15Z"));
        Assert::IsFalse (DiagnosticReport::IsValidTimestamp ("2026-12-1AT09:30:15Z"));
        Assert::IsFalse (DiagnosticReport::IsValidTimestamp (""));
    }
};





