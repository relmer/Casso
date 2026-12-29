#include "Pch.h"

#include "../../UiTests/InMemoryFileSystem.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStoreTests
//
//  The catalog and the saved runs, through an in-memory file system.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiagnosticStoreTests)
{
public:

    static constexpr const wchar_t *  kRoot      = L"C:/Profile";
    static constexpr const wchar_t *  kCatalog   = L"C:/Profile/Diagnostics/Catalog.json";
    static constexpr const char *     kDiskIdA   = "00112233445566778899aabbccddeeff";
    static constexpr const char *     kDiskIdB   = "FFEEDDCCBBAA99887766554433221100";



    static DiagnosticReport  MakeReport (Byte testId, const char * timestamp)
    {
        DiagnosticReport  report;



        report.testId           = testId;
        report.timestamp        = timestamp;
        report.drive.slot       = 6;
        report.drive.drive      = 1;
        report.drive.controller = DriveController::DiskII;
        report.status           = DiagnosticStatus::Complete;
        report.summary          = "35 tracks";
        report.results          = { 0x00, 0x7F, 0xFF };

        return report;
    }



    static DiagnosticRun  MakeRun (const std::string & driveId, const char * timestamp)
    {
        DiagnosticRun  run;



        run.kind       = DiagnosticRunKind::Suite;
        run.timestamp  = timestamp;
        run.computerId = "c1";
        run.driveId    = driveId;
        run.diskId     = kDiskIdA;
        run.status     = DiagnosticStatus::Complete;

        run.reports.push_back (MakeReport (2, timestamp));
        run.reports.push_back (MakeReport (4, timestamp));

        return run;
    }



    static std::wstring  GetRunFolder (const std::string & driveId)
    {
        return std::wstring (L"C:/Profile/Diagnostics/Runs/") + TextEncoding::Utf8ToWide (driveId);
    }



    static size_t  CountRunFiles (InMemoryFileSystem & fs, const std::string & driveId)
    {
        std::vector<std::wstring>  fileNames;



        Assert::AreEqual (S_OK, fs.EnumerateFiles (GetRunFolder (driveId), fileNames));

        return fileNames.size();
    }



    TEST_METHOD (SaveThenLoad_ReloadedStoreHasEveryComputerDriveDiskAndLabel)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     saved  (fs, kRoot);
        DiagnosticStore     loaded (fs, kRoot);
        std::string         c1     = saved.AddComputer ("Den //c", "Apple //c");
        std::string         c2     = saved.AddComputer ("Lab //e", "Apple //e");
        std::string         d1     = saved.AddDrive ("Built-in", DriveKind::BuiltIn525, true);
        std::string         d2     = saved.AddDrive ("Slot 6, drive 1", DriveKind::DiskII, false);
        std::string         d3     = saved.AddDrive ("Spare 3.5", DriveKind::Unidisk35, false);



        saved.FindComputer (c1)->lastConnection = "2026-12-11T09:30:15Z";
        saved.FindComputer (c1)->lastSeen       = "2026-12-12T10:00:00Z";

        saved.FindDrive (d1)->computerId = c1;
        saved.FindDrive (d1)->position.kind = DrivePositionKind::BuiltIn;
        saved.FindDrive (d1)->position.controller = DriveController::Iwm;

        saved.FindDrive (d2)->computerId = c2;
        saved.FindDrive (d2)->position.kind        = DrivePositionKind::Slot;
        saved.FindDrive (d2)->position.slot        = 6;
        saved.FindDrive (d2)->position.driveNumber = 1;

        Assert::AreEqual (S_OK, saved.AddDisk (kDiskIdA, "Scratch", false));
        Assert::AreEqual (S_OK, saved.AddDisk (kDiskIdB, "Reference", true));
        Assert::AreEqual (S_OK, saved.Save());

        Assert::AreEqual (S_OK, loaded.Load());

        const DiagnosticCatalogData  & data = loaded.GetCatalog();

        Assert::AreEqual<size_t> (2, data.computers.size());
        Assert::AreEqual<size_t> (3, data.drives.size());
        Assert::AreEqual<size_t> (2, data.disks.size());

        Assert::AreEqual (std::string ("Den //c"), loaded.FindComputer (c1)->label);
        Assert::AreEqual (std::string ("Apple //c"), loaded.FindComputer (c1)->model);
        Assert::AreEqual (std::string ("2026-12-11T09:30:15Z"), loaded.FindComputer (c1)->lastConnection);
        Assert::AreEqual (std::string ("2026-12-12T10:00:00Z"), loaded.FindComputer (c1)->lastSeen);
        Assert::AreEqual (std::string ("Lab //e"), loaded.FindComputer (c2)->label);

        Assert::AreEqual (std::string ("Built-in"), loaded.FindDrive (d1)->label);
        Assert::IsTrue (loaded.FindDrive (d1)->kind == DriveKind::BuiltIn525);
        Assert::IsTrue (loaded.FindDrive (d1)->isBuiltIn);
        Assert::AreEqual (c1, loaded.FindDrive (d1)->computerId);
        Assert::IsTrue (loaded.FindDrive (d1)->position.kind == DrivePositionKind::BuiltIn);
        Assert::IsTrue (loaded.FindDrive (d1)->position.controller == DriveController::Iwm);

        Assert::AreEqual (c2, loaded.FindDrive (d2)->computerId);
        Assert::IsTrue (loaded.FindDrive (d2)->position.kind == DrivePositionKind::Slot);
        Assert::AreEqual<int> (6, loaded.FindDrive (d2)->position.slot);
        Assert::AreEqual<int> (1, loaded.FindDrive (d2)->position.driveNumber);
        Assert::IsFalse (loaded.FindDrive (d2)->isBuiltIn);

        Assert::IsTrue (loaded.FindDrive (d3)->computerId.empty(), L"not attached stays not attached");
        Assert::IsTrue (loaded.FindDrive (d3)->kind == DriveKind::Unidisk35);

        Assert::AreEqual (std::string ("Scratch"), loaded.FindDisk (kDiskIdA)->label);
        Assert::IsFalse (loaded.FindDisk (kDiskIdA)->isReference);
        Assert::AreEqual (std::string ("Reference"), loaded.FindDisk (kDiskIdB)->label);
        Assert::IsTrue (loaded.FindDisk (kDiskIdB)->isReference);
    }



    TEST_METHOD (RoundTrip_EveryDriveKindAndPositionKind)
    {
        constexpr DriveKind          kKinds[]     = { DriveKind::DiskII, DriveKind::Apple525, DriveKind::BuiltIn525, DriveKind::Unidisk35, DriveKind::Apple35 };
        constexpr DrivePositionKind  kPositions[] = { DrivePositionKind::BuiltIn, DrivePositionKind::External, DrivePositionKind::Slot };

        size_t  checked = 0;



        for (DriveKind kind : kKinds)
        {
            for (DrivePositionKind positionKind : kPositions)
            {
                InMemoryFileSystem  fs;
                DiagnosticStore     saved  (fs, kRoot);
                DiagnosticStore     loaded (fs, kRoot);
                std::string         c1     = saved.AddComputer ("C", "Model");
                std::string         d1     = saved.AddDrive ("D", kind, false);



                saved.FindDrive (d1)->computerId    = c1;
                saved.FindDrive (d1)->position.kind = positionKind;

                Assert::AreEqual (S_OK, saved.Save());
                Assert::AreEqual (S_OK, loaded.Load());

                Assert::IsTrue (loaded.FindDrive (d1)->kind == kind);
                Assert::IsTrue (loaded.FindDrive (d1)->position.kind == positionKind);

                checked++;
            }
        }

        Assert::AreEqual<size_t> (15, checked, L"every combination was visited");
    }



    TEST_METHOD (Load_NoCatalogFile_IsAnEmptyCatalog)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);



        Assert::AreEqual (S_OK, store.Load());
        Assert::IsTrue (store.GetCatalog().computers.empty());
        Assert::IsTrue (store.GetCatalog().drives.empty());
        Assert::IsTrue (store.GetCatalog().disks.empty());
    }



    TEST_METHOD (Load_CorruptCatalog_FailsAndKeepsTheCatalogInMemory)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);



        store.AddComputer ("Den", "Apple //c");

        Assert::AreEqual (S_OK, fs.WriteAllText (kCatalog, "{ not json"));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), store.Load());
        Assert::AreEqual<size_t> (1, store.GetCatalog().computers.size(), L"the catalog in memory was not replaced");
    }



    TEST_METHOD (Load_AttachedDriveWithNoPosition_Fails)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         text  = R"({"version":1,"nextId":3,"computers":[{"id":"c1","label":"A","model":"M"}],)"
                                    R"("drives":[{"id":"d2","label":"X","kind":"diskII","builtIn":false,"computerId":"c1"}],"disks":[]})";



        Assert::AreEqual (S_OK, fs.WriteAllText (kCatalog, text));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), store.Load());
    }



    TEST_METHOD (Load_UnknownDriveKind_Fails)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         text  = R"({"version":1,"nextId":3,"computers":[],)"
                                    R"("drives":[{"id":"d2","label":"X","kind":"floppy","builtIn":false,"computerId":""}],"disks":[]})";



        Assert::AreEqual (S_OK, fs.WriteAllText (kCatalog, text));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), store.Load());
    }



    TEST_METHOD (Load_WrongVersion_Fails)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);



        Assert::AreEqual (S_OK, fs.WriteAllText (kCatalog, R"({"version":99,"nextId":1,"computers":[],"drives":[],"disks":[]})"));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), store.Load());
    }



    TEST_METHOD (Save_DoesNotSaveWhetherADriveIsDetected)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     saved  (fs, kRoot);
        DiagnosticStore     loaded (fs, kRoot);
        std::string         d1     = saved.AddDrive ("D", DriveKind::Apple525, false);



        saved.FindDrive (d1)->isDetected = true;

        Assert::AreEqual (S_OK, saved.Save());
        Assert::AreEqual (S_OK, loaded.Load());
        Assert::IsFalse (loaded.FindDrive (d1)->isDetected);
    }



    TEST_METHOD (Ids_AreUnique_AndContinueAfterReload)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     saved  (fs, kRoot);
        DiagnosticStore     loaded (fs, kRoot);
        std::string         c1     = saved.AddComputer ("A", "M");
        std::string         d1     = saved.AddDrive ("B", DriveKind::Apple525, false);
        std::string         c2;
        std::string         d2;



        Assert::AreEqual (S_OK, saved.Save());
        Assert::AreEqual (S_OK, loaded.Load());

        c2 = loaded.AddComputer ("C", "M");
        d2 = loaded.AddDrive ("D", DriveKind::Apple525, false);

        Assert::AreNotEqual (c1, c2);
        Assert::AreNotEqual (d1, d2);
        Assert::AreNotEqual (c2, d2);
        Assert::IsNull (loaded.FindComputer (d2), L"a drive id is not a computer id");
    }



    TEST_METHOD (RenameComputerDriveAndDisk_ChangeTheLabel_AndRejectUnknownIds)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         c1    = store.AddComputer ("A", "M");
        std::string         d1    = store.AddDrive ("B", DriveKind::Apple525, false);



        Assert::AreEqual (S_OK, store.AddDisk (kDiskIdA, "C", false));

        Assert::AreEqual (S_OK, store.RenameComputer (c1, "Den"));
        Assert::AreEqual (S_OK, store.RenameDrive (d1, "Left drive"));
        Assert::AreEqual (S_OK, store.RenameDisk (kDiskIdA, "Blank"));

        Assert::AreEqual (std::string ("Den"), store.FindComputer (c1)->label);
        Assert::AreEqual (std::string ("Left drive"), store.FindDrive (d1)->label);
        Assert::AreEqual (std::string ("Blank"), store.FindDisk (kDiskIdA)->label);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), store.RenameComputer ("nope", "x"));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), store.RenameDrive ("nope", "x"));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), store.RenameDisk (kDiskIdB, "x"));
    }



    TEST_METHOD (SetReferenceDisk_MarksOneDisk_AndIsSaved)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store  (fs, kRoot);
        DiagnosticStore     loaded (fs, kRoot);



        Assert::AreEqual (S_OK, store.AddDisk (kDiskIdA, "A", false));
        Assert::AreEqual (S_OK, store.AddDisk (kDiskIdB, "B", false));

        Assert::AreEqual (S_OK, store.SetReferenceDisk (kDiskIdA, true));
        Assert::AreEqual (S_OK, store.SetReferenceDisk (kDiskIdB, true));
        Assert::IsFalse  (store.FindDisk (kDiskIdA)->isReference, L"the earlier reference disk");
        Assert::IsTrue   (store.FindDisk (kDiskIdB)->isReference, L"the reference disk");

        Assert::AreEqual (S_OK, store.SetReferenceDisk (kDiskIdA, false));
        Assert::IsTrue   (store.FindDisk (kDiskIdB)->isReference, L"after the mark is removed from another disk");

        Assert::AreEqual (S_OK, store.Save());
        Assert::AreEqual (S_OK, loaded.Load());
        Assert::IsTrue   (loaded.FindDisk (kDiskIdB)->isReference, L"after loading");

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), store.SetReferenceDisk ("nope", true));
    }



    //  Files from before a run had its disk ID: the catalog's list of disks is
    //  empty, and a run has an empty disk ID or none. Both load, and a run
    //  saved after them has its disk.
    TEST_METHOD (Load_FilesSavedBeforeRunsHadADisk_StillWork)
    {
        InMemoryFileSystem          fs;
        DiagnosticStore             store (fs, kRoot);
        std::vector<DiagnosticRun>  runs;
        DiagnosticRun               added      = MakeRun ("d2", "2026-12-20T09:30:15Z");
        size_t                      unreadable = 0;



        Assert::AreEqual (S_OK, fs.WriteAllText (kCatalog,
            R"({"version":1,"nextId":5,"computers":[{"id":"c1","label":"Den","model":"Apple //e","lastConnection":"Home","lastSeen":"2026-12-10T10:00:00Z"}],)"
            R"("drives":[{"id":"d2","label":"Left","kind":"diskII","builtIn":false,"computerId":"c1","position":{"kind":"slot","slot":6,"drive":1,"controller":"diskII"}}],"disks":[]})"));

        Assert::AreEqual (S_OK, fs.WriteAllText (GetRunFolder ("d2") + L"/r3.cassodiag",
            R"({"version":1,"id":"r3","kind":"test","timestamp":"2026-12-10T10:00:00Z","computerId":"c1","driveId":"d2","diskId":"","status":1,"reports":[]})"));

        Assert::AreEqual (S_OK, fs.WriteAllText (GetRunFolder ("d2") + L"/r4.cassodiag",
            R"({"version":1,"id":"r4","kind":"test","timestamp":"2026-12-11T10:00:00Z","computerId":"c1","driveId":"d2","status":1,"reports":[]})"));

        Assert::AreEqual (S_OK, store.Load());
        Assert::IsNotNull (store.FindDrive ("d2"), L"the drive");
        Assert::AreEqual (S_OK, store.ListRuns ("d2", runs, unreadable));
        Assert::AreEqual<size_t> (2, runs.size(), L"both runs");
        Assert::AreEqual<size_t> (0, unreadable);
        Assert::IsTrue (runs[0].diskId.empty() && runs[1].diskId.empty(), L"with no disk");

        Assert::AreEqual (S_OK, store.AddDisk (kDiskIdA, "Blank", false));
        Assert::AreEqual (S_OK, store.SaveRun (added));
        Assert::AreEqual (S_OK, store.ListRuns ("d2", runs, unreadable));
        Assert::AreEqual<size_t> (3, runs.size(), L"with the new run");
    }



    TEST_METHOD (AddDisk_RejectsABadIdAndADuplicate)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);



        Assert::AreEqual (E_INVALIDARG, store.AddDisk ("abc", "Short", false));
        Assert::AreEqual (E_INVALIDARG, store.AddDisk ("zz112233445566778899aabbccddeeff", "Not hex", false));

        Assert::AreEqual (S_OK, store.AddDisk (kDiskIdA, "First", false));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_ALREADY_EXISTS), store.AddDisk (kDiskIdA, "Again", false));
        Assert::AreEqual<size_t> (1, store.GetCatalog().disks.size());
    }



    TEST_METHOD (DeleteDisk_RemovesTheDisk_AndLeavesSavedRuns)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         d1    = store.AddDrive ("D", DriveKind::Apple525, false);
        DiagnosticRun       run   = MakeRun (d1, "2026-12-11T09:30:15Z");



        Assert::AreEqual (S_OK, store.AddDisk (kDiskIdA, "Blank", false));
        Assert::AreEqual (S_OK, store.SaveRun (run));
        Assert::AreEqual (S_OK, store.DeleteDisk (kDiskIdA));

        Assert::IsNull (store.FindDisk (kDiskIdA));
        Assert::AreEqual<size_t> (1, CountRunFiles (fs, d1));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), store.DeleteDisk (kDiskIdA));
    }



    TEST_METHOD (SaveRun_WritesOneFileUnderTheDrivesFolder)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         d1    = store.AddDrive ("D", DriveKind::Apple525, false);
        DiagnosticRun       run   = MakeRun (d1, "2026-12-11T09:30:15Z");
        std::wstring        path;



        Assert::AreEqual (S_OK, store.SaveRun (run));
        Assert::IsFalse (run.id.empty(), L"the run was given an id");

        path = GetRunFolder (d1) + L"/20261211093015-" + TextEncoding::Utf8ToWide (run.id) + L".cassodiag";

        Assert::IsTrue (fs.Exists (path), path.c_str());
        Assert::AreEqual<size_t> (1, CountRunFiles (fs, d1));
    }



    TEST_METHOD (SaveRun_Again_HasTheImagesPath)
    {
        InMemoryFileSystem          fs;
        DiagnosticStore             store      (fs, kRoot);
        std::string                 d1         = store.AddDrive ("D", DriveKind::Apple525, false);
        DiagnosticRun               run        = MakeRun (d1, "2026-12-11T09:30:15Z");
        std::vector<DiagnosticRun>  runs;
        size_t                      unreadable = 0;



        Assert::AreEqual (S_OK, store.SaveRun (run));

        run.imagePath = "C:\\Images\\Disk 1.dsk";

        Assert::AreEqual (S_OK, store.SaveRun (run));
        Assert::AreEqual (S_OK, store.ListRuns (d1, runs, unreadable));
        Assert::AreEqual<size_t> (1, runs.size());
        Assert::AreEqual<std::string> ("C:\\Images\\Disk 1.dsk", runs[0].imagePath);
    }



    TEST_METHOD (SaveRun_UnknownDrive_FailsAndWritesNothing)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        DiagnosticRun       run   = MakeRun ("d99", "2026-12-11T09:30:15Z");



        Assert::AreEqual (E_INVALIDARG, store.SaveRun (run));
        Assert::AreEqual<size_t> (0, fs.FileCount());
    }



    TEST_METHOD (SaveRun_BadTimestamp_FailsAndWritesNothing)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         d1    = store.AddDrive ("D", DriveKind::Apple525, false);
        DiagnosticRun       run   = MakeRun (d1, "yesterday");



        Assert::AreEqual (E_INVALIDARG, store.SaveRun (run));
        Assert::AreEqual<size_t> (0, fs.FileCount());
    }



    TEST_METHOD (ListRuns_ReturnsEveryRunAsSaved_NewestFirst)
    {
        InMemoryFileSystem          fs;
        DiagnosticStore             store (fs, kRoot);
        std::string                 d1    = store.AddDrive ("D", DriveKind::Apple525, false);
        DiagnosticRun               older = MakeRun (d1, "2026-12-10T08:00:00Z");
        DiagnosticRun               newer = MakeRun (d1, "2026-12-12T18:45:30Z");
        DiagnosticRun               mid   = MakeRun (d1, "2026-12-11T09:30:15Z");
        std::vector<DiagnosticRun>  runs;
        size_t                      unreadable = 99;



        mid.kind    = DiagnosticRunKind::Test;
        mid.status  = DiagnosticStatus::Canceled;
        mid.diskId.clear();
        mid.reports.resize (1);

        older.kind = DiagnosticRunKind::Quick;

        Assert::AreEqual (S_OK, store.SaveRun (older));
        Assert::AreEqual (S_OK, store.SaveRun (newer));
        Assert::AreEqual (S_OK, store.SaveRun (mid));

        Assert::AreEqual (S_OK, store.ListRuns (d1, runs, unreadable));

        Assert::AreEqual<size_t> (0, unreadable);
        Assert::AreEqual<size_t> (3, runs.size());
        Assert::AreEqual (newer.id, runs[0].id);
        Assert::AreEqual (mid.id,   runs[1].id);
        Assert::AreEqual (older.id, runs[2].id);

        Assert::AreEqual (std::string ("2026-12-11T09:30:15Z"), runs[1].timestamp);
        Assert::IsTrue (runs[1].kind == DiagnosticRunKind::Test);
        Assert::IsTrue (runs[1].status == DiagnosticStatus::Canceled);
        Assert::IsTrue (runs[1].diskId.empty());
        Assert::AreEqual<size_t> (1, runs[1].reports.size());

        Assert::IsTrue (runs[2].kind == DiagnosticRunKind::Quick);
        Assert::IsTrue (runs[0].kind == DiagnosticRunKind::Suite);
        Assert::AreEqual (std::string ("c1"), runs[0].computerId);
        Assert::AreEqual (d1, runs[0].driveId);
        Assert::AreEqual (std::string (kDiskIdA), runs[0].diskId);
        Assert::AreEqual<size_t> (2, runs[0].reports.size());
        Assert::AreEqual<int> (2, runs[0].reports[0].testId);
        Assert::AreEqual<int> (4, runs[0].reports[1].testId);
        Assert::AreEqual (std::string ("35 tracks"), runs[0].reports[0].summary);
        Assert::IsTrue (runs[0].reports[1].results == newer.reports[1].results, L"the results bytes");
    }



    TEST_METHOD (ListRuns_OnlyTheDrivesOwnRuns)
    {
        InMemoryFileSystem          fs;
        DiagnosticStore             store (fs, kRoot);
        std::string                 d1    = store.AddDrive ("D1", DriveKind::Apple525, false);
        std::string                 d2    = store.AddDrive ("D2", DriveKind::Apple525, false);
        DiagnosticRun               run1  = MakeRun (d1, "2026-12-10T08:00:00Z");
        DiagnosticRun               run2  = MakeRun (d2, "2026-12-11T08:00:00Z");
        std::vector<DiagnosticRun>  runs;
        size_t                      unreadable = 0;



        Assert::AreEqual (S_OK, store.SaveRun (run1));
        Assert::AreEqual (S_OK, store.SaveRun (run2));
        Assert::AreEqual (S_OK, store.ListRuns (d1, runs, unreadable));

        Assert::AreEqual<size_t> (1, runs.size());
        Assert::AreEqual (run1.id, runs[0].id);
    }



    TEST_METHOD (ListRuns_DriveWithNoRuns_IsEmpty)
    {
        InMemoryFileSystem          fs;
        DiagnosticStore             store (fs, kRoot);
        std::string                 d1    = store.AddDrive ("D", DriveKind::Apple525, false);
        std::vector<DiagnosticRun>  runs;
        size_t                      unreadable = 99;



        Assert::AreEqual (S_OK, store.ListRuns (d1, runs, unreadable));
        Assert::IsTrue (runs.empty());
        Assert::AreEqual<size_t> (0, unreadable);
    }



    TEST_METHOD (ListRuns_DamagedFile_IsCountedAndTheRestAreListed)
    {
        InMemoryFileSystem          fs;
        DiagnosticStore             store (fs, kRoot);
        std::string                 d1    = store.AddDrive ("D", DriveKind::Apple525, false);
        DiagnosticRun               run   = MakeRun (d1, "2026-12-11T09:30:15Z");
        std::vector<DiagnosticRun>  runs;
        size_t                      unreadable = 0;



        Assert::AreEqual (S_OK, store.SaveRun (run));
        Assert::AreEqual (S_OK, fs.WriteAllText (GetRunFolder (d1) + L"/20261212000000-r77.cassodiag", "garbage"));

        Assert::AreEqual (S_OK, store.ListRuns (d1, runs, unreadable));
        Assert::AreEqual<size_t> (1, unreadable);
        Assert::AreEqual<size_t> (1, runs.size());
    }



    TEST_METHOD (DeleteRun_DeletesOnlyThatRunsFile)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         d1    = store.AddDrive ("D1", DriveKind::Apple525, false);
        DiagnosticRun       run1  = MakeRun (d1, "2026-12-10T08:00:00Z");
        DiagnosticRun       run2  = MakeRun (d1, "2026-12-11T08:00:00Z");
        std::vector<DiagnosticRun>  runs;
        size_t                      unreadable = 0;



        Assert::AreEqual (S_OK, store.SaveRun (run1));
        Assert::AreEqual (S_OK, store.SaveRun (run2));
        Assert::AreEqual (S_OK, store.DeleteRun (d1, run1.id));

        Assert::AreEqual<size_t> (1, CountRunFiles (fs, d1));
        Assert::AreEqual (S_OK, store.ListRuns (d1, runs, unreadable));
        Assert::AreEqual<size_t> (1, runs.size());
        Assert::AreEqual (run2.id, runs[0].id);
    }



    TEST_METHOD (DeleteRun_UnknownRunOrDrive_FailsAndKeepsTheFiles)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         d1    = store.AddDrive ("D1", DriveKind::Apple525, false);
        DiagnosticRun       run   = MakeRun (d1, "2026-12-11T09:30:15Z");



        Assert::AreEqual (S_OK, store.SaveRun (run));

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), store.DeleteRun (d1, "r999"));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), store.DeleteRun ("d999", run.id));
        Assert::AreEqual<size_t> (1, CountRunFiles (fs, d1));
    }



    TEST_METHOD (MoveRun_FilesTheRunUnderTheOtherDrive)
    {
        InMemoryFileSystem          fs;
        DiagnosticStore             store (fs, kRoot);
        std::string                 d1         = store.AddDrive ("D1", DriveKind::Apple525, false);
        std::string                 d2         = store.AddDrive ("D2", DriveKind::Apple525, false);
        DiagnosticRun               run1       = MakeRun (d1, "2026-12-10T08:00:00Z");
        DiagnosticRun               run2       = MakeRun (d1, "2026-12-11T08:00:00Z");
        std::vector<DiagnosticRun>  runs;
        size_t                      unreadable = 0;



        Assert::AreEqual (S_OK, store.SaveRun (run1));
        Assert::AreEqual (S_OK, store.SaveRun (run2));
        Assert::AreEqual (S_OK, store.MoveRun (d1, run1.id, d2));

        Assert::AreEqual<size_t> (1, CountRunFiles (fs, d1));
        Assert::AreEqual<size_t> (1, CountRunFiles (fs, d2));
        Assert::AreEqual (S_OK, store.ListRuns (d2, runs, unreadable));
        Assert::AreEqual<size_t> (1, runs.size());
        Assert::AreEqual (run1.id, runs[0].id);
        Assert::AreEqual (d2, runs[0].driveId);
        Assert::AreEqual (run1.timestamp, runs[0].timestamp);
        Assert::AreEqual (run1.computerId, runs[0].computerId);
        Assert::IsTrue (run1.reports[0].results == runs[0].reports[0].results);
    }



    TEST_METHOD (MoveRun_UnknownRunOrDriveOrTheSameDrive_FailsAndKeepsTheFile)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         d1  = store.AddDrive ("D1", DriveKind::Apple525, false);
        std::string         d2  = store.AddDrive ("D2", DriveKind::Apple525, false);
        DiagnosticRun       run = MakeRun (d1, "2026-12-11T09:30:15Z");



        Assert::AreEqual (S_OK, store.SaveRun (run));

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), store.MoveRun (d1, "r999", d2));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), store.MoveRun (d1, run.id, "d999"));
        Assert::AreEqual (E_INVALIDARG, store.MoveRun (d1, run.id, d1));
        Assert::AreEqual<size_t> (1, CountRunFiles (fs, d1));
        Assert::AreEqual<size_t> (0, CountRunFiles (fs, d2));
    }



    TEST_METHOD (DeleteDrive_DeletesItsRunFilesAndLeavesOtherDrivesRuns)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         d1    = store.AddDrive ("D1", DriveKind::Apple525, false);
        std::string         d2    = store.AddDrive ("D2", DriveKind::Apple525, false);
        DiagnosticRun       run1  = MakeRun (d1, "2026-12-10T08:00:00Z");
        DiagnosticRun       run2  = MakeRun (d1, "2026-12-11T08:00:00Z");
        DiagnosticRun       run3  = MakeRun (d2, "2026-12-11T08:00:00Z");



        Assert::AreEqual (S_OK, store.SaveRun (run1));
        Assert::AreEqual (S_OK, store.SaveRun (run2));
        Assert::AreEqual (S_OK, store.SaveRun (run3));
        Assert::AreEqual (S_OK, store.DeleteDrive (d1));

        Assert::IsNull (store.FindDrive (d1));
        Assert::AreEqual<size_t> (0, CountRunFiles (fs, d1));
        Assert::AreEqual<size_t> (1, CountRunFiles (fs, d2));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), store.DeleteDrive (d1));
    }



    TEST_METHOD (DeleteComputer_DetachesItsDrives_AndDeletesItsBuiltInDriveWithRuns)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store    (fs, kRoot);
        std::string         c1       = store.AddComputer ("Den", "Apple //c");
        std::string         builtIn  = store.AddDrive ("Built-in", DriveKind::BuiltIn525, true);
        std::string         external = store.AddDrive ("External", DriveKind::Apple525, false);
        DiagnosticRun       builtRun = MakeRun (builtIn, "2026-12-10T08:00:00Z");
        DiagnosticRun       extRun   = MakeRun (external, "2026-12-11T08:00:00Z");



        store.FindDrive (builtIn)->computerId     = c1;
        store.FindDrive (builtIn)->position.kind  = DrivePositionKind::BuiltIn;
        store.FindDrive (external)->computerId    = c1;
        store.FindDrive (external)->position.kind = DrivePositionKind::External;
        store.FindDrive (external)->isDetected    = true;

        Assert::AreEqual (S_OK, store.SaveRun (builtRun));
        Assert::AreEqual (S_OK, store.SaveRun (extRun));
        Assert::AreEqual (S_OK, store.DeleteComputer (c1));

        Assert::IsNull (store.FindComputer (c1));
        Assert::IsNull (store.FindDrive (builtIn));
        Assert::AreEqual<size_t> (0, CountRunFiles (fs, builtIn));

        Assert::IsNotNull (store.FindDrive (external));
        Assert::IsTrue (store.FindDrive (external)->computerId.empty());
        Assert::IsFalse (store.FindDrive (external)->isDetected);
        Assert::AreEqual<size_t> (1, CountRunFiles (fs, external), L"the run of a drive that moved to not attached is listed with it");
    }



    TEST_METHOD (ReloadedStore_HasEveryRunAsSaved)
    {
        InMemoryFileSystem          fs;
        DiagnosticStore             saved  (fs, kRoot);
        DiagnosticStore             loaded (fs, kRoot);
        std::string                 d1     = saved.AddDrive ("D1", DriveKind::Apple525, false);
        std::string                 d2     = saved.AddDrive ("D2", DriveKind::DiskII, false);
        std::vector<DiagnosticRun>  runs;
        size_t                      unreadable = 0;
        size_t                      total      = 0;



        for (int day = 10; day <= 12; day++)
        {
            char           timestamp[32] = {};
            DiagnosticRun  run;



            snprintf (timestamp, sizeof (timestamp), "2026-12-%02dT08:00:00Z", day);

            run = MakeRun (day == 11 ? d2 : d1, timestamp);

            Assert::AreEqual (S_OK, saved.SaveRun (run));
        }

        Assert::AreEqual (S_OK, saved.Save());
        Assert::AreEqual (S_OK, loaded.Load());

        Assert::AreEqual (S_OK, loaded.ListRuns (d1, runs, unreadable));
        total += runs.size();
        Assert::AreEqual (S_OK, loaded.ListRuns (d2, runs, unreadable));
        total += runs.size();

        Assert::AreEqual<size_t> (3, total, L"every saved run was listed");
    }
};
