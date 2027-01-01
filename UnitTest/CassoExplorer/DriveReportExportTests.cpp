#include "Pch.h"

#include "../CaptureTests/FakeHostDialogs.h"
#include "../UiTests/InMemoryFileSystem.h"
#include "CassoExplorer/Model/DriveReportExport.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveReportExportTests
//
//  Export report with a fake Save dialog and the in-memory file system: the
//  file name the dialog is given, what is written, and what ends the export
//  without a file.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveReportExportTests)
{
public:

    static constexpr const wchar_t *  kRoot    = L"C:/Profile";
    static constexpr const wchar_t *  kTarget  = L"C:/Reports/Doug.html";
    static constexpr const char *     kMadeAt  = "2026-12-14T09:30:15Z";
    static constexpr const char *     kVersion = "9.8.7";



    struct World
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store;
        FakeHostDialogs     dialogs;
        std::string         computerId;
        std::string         driveId;


        World() : store (fs, kRoot)
        {
            computerId = store.AddComputer ("Den", "Apple //e");
            driveId    = store.AddDrive ("Doug's Disk ][", DriveKind::DiskII, false);

            store.FindDrive (driveId)->computerId = computerId;

            dialogs.path = kTarget;
        }


        //  A completed speed run of the drive.
        void  SaveSpeedRun (const char * timestamp, double rpm)
        {
            DiagnosticRun             run;
            DiagnosticReport          report;
            std::deque<SpeedReading>  readings = { SpeedReading { 0, rpm }, SpeedReading { 1000, rpm } };



            DriveSpeedTest::BuildResults (readings, (Byte) DiagnosticStatus::Complete, 6, 1, report.results);

            report.testId    = DriveSpeedTest::kTestId;
            report.timestamp = timestamp;
            report.status    = DiagnosticStatus::Complete;

            run.kind       = DiagnosticRunKind::Test;
            run.timestamp  = timestamp;
            run.computerId = computerId;
            run.driveId    = driveId;
            run.status     = DiagnosticStatus::Complete;
            run.reports.push_back (report);

            Assert::AreEqual (S_OK, store.SaveRun (run));
        }


        DriveReportOutcome  Export (std::wstring & outPath, const std::string & runId = std::string())
        {
            return DriveReportExport::Export (store, dialogs, fs, nullptr, driveId, runId, kMadeAt, kVersion, outPath);
        }
    };



    TEST_METHOD (Export_OfARun_HasThatRunAloneAndItsDateAndTime)
    {
        std::string                 local      = DriveTestTreeModel::GetLocalTimestamp ("2026-12-12T10:20:30Z");
        std::string                 when       = local.substr (0, 10) + " " + local.substr (11, 2) + local.substr (14, 2);
        World                       world;
        std::wstring                path;
        std::string                 text;
        std::vector<DiagnosticRun>  runs;
        size_t                      unreadable = 0;
        std::string                 olderId;



        world.SaveSpeedRun ("2026-12-12T10:20:30Z", 296.0);
        world.SaveSpeedRun ("2026-12-13T10:20:30Z", 300.0);

        Assert::AreEqual (S_OK, world.store.ListRuns (world.driveId, runs, unreadable));

        for (const DiagnosticRun & run : runs)
        {
            olderId = run.timestamp.starts_with ("2026-12-12") ? run.id : olderId;
        }

        Assert::IsTrue   (DriveReportOutcome::Saved == world.Export (path, olderId));
        Assert::AreEqual (S_OK, world.fs.ReadAllText (kTarget, text));
        Assert::IsTrue   (text.find ("296.0 RPM") != std::string::npos, L"The file has the run");
        Assert::IsTrue   (text.find ("300.0 RPM") == std::string::npos, L"and not the drive's other run");
        Assert::AreEqual (L"Den - Doug's Disk ][ - Test Report " + TextEncoding::Utf8ToWide (when) + L".html", world.dialogs.lastSpec.defaultFileName);
    }



    TEST_METHOD (Export_WritesTheReportToThePickedFile)
    {
        World         world;
        std::wstring  path;
        std::string   text;



        world.SaveSpeedRun ("2026-12-13T10:20:30Z", 300.0);

        Assert::IsTrue (DriveReportOutcome::Saved == world.Export (path));
        Assert::AreEqual (std::wstring (kTarget), path);
        Assert::AreEqual (S_OK, world.fs.ReadAllText (kTarget, text));

        Assert::IsTrue (text.starts_with ("<!DOCTYPE html>"), L"The file is an HTML document");
        Assert::IsTrue (text.find ("Doug&#39;s Disk ][") != std::string::npos, L"The file has the drive's label, escaped");
        Assert::IsTrue (text.find ("300.0 RPM") != std::string::npos, L"The file has the saved run's result");
        Assert::IsTrue (text.find ("Casso Drive Test 9.8.7") != std::string::npos, L"The file has the version it was made by");
    }



    TEST_METHOD (Export_TheFileNameHasTheMachineTheDriveAndTheDateOfTheExport)
    {
        std::string   date = DriveTestTreeModel::GetLocalTimestamp (kMadeAt).substr (0, 10);
        World         world;
        std::wstring  path;



        world.Export (path);

        Assert::AreEqual (1, world.dialogs.saves, L"One Save dialog");
        Assert::AreEqual (L"Den - Doug's Disk ][ - Summary Report " + TextEncoding::Utf8ToWide (date) + L".html", world.dialogs.lastSpec.defaultFileName);
        Assert::AreEqual (std::wstring (L"html"), world.dialogs.lastSpec.defaultExtension);
        Assert::AreEqual (std::wstring (L"Export report"), world.dialogs.lastSpec.title);
        Assert::AreEqual<size_t> (1, world.dialogs.lastSpec.filters.size());
        Assert::AreEqual (std::wstring (L"*.html"), world.dialogs.lastSpec.filters[0].pattern);
        Assert::IsTrue (IsEqualGUID (DriveReportExport::kPickerGuid, world.dialogs.lastSpec.clientGuid) != FALSE, L"The picker uses the export folder GUID");
    }



    TEST_METHOD (Export_OfARun_TheFileNameHasTheMachineTheRunWasOn)
    {
        World                       world;
        std::wstring                path;
        std::vector<DiagnosticRun>  runs;
        size_t                      unreadable = 0;



        world.SaveSpeedRun ("2026-12-13T10:20:30Z", 300.0);
        world.store.FindDrive (world.driveId)->computerId = world.store.AddComputer ("Attic", "Apple //c");

        Assert::AreEqual (S_OK, world.store.ListRuns (world.driveId, runs, unreadable));

        world.Export (path, runs.front().id);
        Assert::IsTrue (world.dialogs.lastSpec.defaultFileName.starts_with (L"Den - "));

        world.Export (path);
        Assert::IsTrue (world.dialogs.lastSpec.defaultFileName.starts_with (L"Attic - "));
    }



    TEST_METHOD (Export_ADriveWithNoRuns_WritesAReportThatSaysSo)
    {
        World         world;
        std::wstring  path;
        std::string   text;



        Assert::IsTrue (DriveReportOutcome::Saved == world.Export (path));
        Assert::AreEqual (S_OK, world.fs.ReadAllText (kTarget, text));
        Assert::IsTrue (text.find ("No tests have been run on this drive.") != std::string::npos);
    }



    TEST_METHOD (Export_TheUserBacksOut_IsCanceledAndWritesNothing)
    {
        World         world;
        std::wstring  path;



        world.dialogs.picks = false;

        Assert::IsTrue (DriveReportOutcome::Canceled == world.Export (path));
        Assert::IsFalse (world.fs.Exists (kTarget));
        Assert::IsTrue (path.empty());
    }



    TEST_METHOD (Export_ADialogThatFails_FailsAndWritesNothing)
    {
        World         world;
        std::wstring  path;



        world.dialogs.failure = E_FAIL;

        Assert::IsTrue (DriveReportOutcome::Failed == world.Export (path));
        Assert::IsFalse (world.fs.Exists (kTarget));
    }



    TEST_METHOD (Export_AFileThatCannotBeWritten_Fails)
    {
        World         world;
        std::wstring  path;



        Assert::AreEqual (S_OK, world.fs.WriteAllText (kTarget, "old"));
        Assert::AreEqual (S_OK, world.fs.SetReadOnlyAttribute (kTarget, true));

        Assert::IsTrue (DriveReportOutcome::Failed == world.Export (path));
        Assert::IsTrue (path.empty());
    }



    TEST_METHOD (Export_ADriveThatIsNotInTheCatalog_FailsWithNoDialog)
    {
        World         world;
        std::wstring  path;



        world.driveId = "d99";

        Assert::IsTrue (DriveReportOutcome::Failed == world.Export (path));
        Assert::AreEqual (0, world.dialogs.saves);
    }



    TEST_METHOD (Export_ASavedRunThatCannotBeRead_IsStatedInTheReport)
    {
        World         world;
        std::wstring  path;
        std::string   text;



        world.SaveSpeedRun ("2026-12-13T10:20:30Z", 300.0);

        Assert::AreEqual (S_OK, world.fs.WriteAllText (L"C:/Profile/Diagnostics/Runs/" + TextEncoding::Utf8ToWide (world.driveId) + L"/junk.cassodiag", "not json"));
        Assert::IsTrue (DriveReportOutcome::Saved == world.Export (path));
        Assert::AreEqual (S_OK, world.fs.ReadAllText (kTarget, text));
        Assert::IsTrue (text.find ("1 saved run couldn't be read") != std::string::npos);
    }



    TEST_METHOD (CanExport_IsADriveOrARunOnly)
    {
        DriveTestSelection  selection;



        for (DriveTestNodeKind kind : { DriveTestNodeKind::None, DriveTestNodeKind::Computer, DriveTestNodeKind::NotAttached })
        {
            selection.kind = kind;

            Assert::IsFalse (DriveReportExport::CanExport (selection));
            Assert::IsTrue (DriveReportExport::GetDriveId (selection).empty());
        }

        selection.kind    = DriveTestNodeKind::Drive;
        selection.driveId = "d1";

        Assert::IsTrue (DriveReportExport::CanExport (selection));
        Assert::AreEqual (std::string ("d1"), DriveReportExport::GetDriveId (selection));

        selection.kind  = DriveTestNodeKind::Run;
        selection.runId = "r1";

        Assert::IsTrue (DriveReportExport::CanExport (selection));
        Assert::AreEqual (std::string ("d1"), DriveReportExport::GetDriveId (selection));
    }
};
