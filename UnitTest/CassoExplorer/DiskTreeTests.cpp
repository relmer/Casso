#include "Pch.h"

#include "../HResultAssert.h"
#include "../CassoLink/Diagnostics/DiskRunFixtures.h"
#include "../UiTests/InMemoryFileSystem.h"
#include "CassoExplorer/Model/DiskAssignment.h"
#include "CassoExplorer/Model/DiskPageModel.h"
#include "CassoExplorer/Model/DiskTreeNodes.h"
#include "CassoExplorer/Model/DriveTestTreeActions.h"
#include "CassoExplorer/Model/RunDrop.h"
#include "CassoExplorer/Model/RunPageModel.h"
#include "CassoExplorer/Window/DiskChooser.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/SurfaceTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskTreeTests
//
//  The Disks group of the drive test window's tree, a disk's history over its
//  drives, the text of its page, and the disk a run is changed to.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskTreeTests)
{
public:

    static constexpr const char  * kA = DiskRunFixtures::kDiskA;
    static constexpr const char  * kB = DiskRunFixtures::kDiskB;
    static constexpr const char  * kC = DiskRunFixtures::kDiskC;

    static constexpr const char  * kWork9  = "99999999999999999999999999999999";
    static constexpr const char  * kWork10 = "10101010101010101010101010101010";
    static constexpr const char  * kOtherC = "C2C2C2C2C2C2C2C2C2C2C2C2C2C2C2C2";

    using Places = std::vector<std::pair<int, int>>;


    //  A computer with two drives, a drive that is not attached, and a disk
    //  with two sides.
    struct World
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store;
        DriveRunsByDrive    runs;
        std::string         computerId;
        std::string         d1;
        std::string         d2;
        std::string         spare;

        World() : store (fs, L"C:/Profile")
        {
            computerId = store.AddComputer ("Den", "Apple //c");
            d1         = store.AddDrive ("Built-in", DriveKind::BuiltIn525, true);
            d2         = store.AddDrive ("External", DriveKind::DiskII,     false);
            spare      = store.AddDrive ("Spare",    DriveKind::DiskII,     false);

            store.FindDrive (d1)->computerId    = computerId;
            store.FindDrive (d1)->position.kind = DrivePositionKind::BuiltIn;
            store.FindDrive (d2)->computerId    = computerId;
            store.FindDrive (d2)->position.kind = DrivePositionKind::External;

            AssertSucceeded (store.AddDiskByName (kA, "Boot disk", DiskSide::A));
            AssertSucceeded (store.AddOtherSide  (kA, kB));
        }

        std::string  Read (const std::string & driveId, const std::string & diskId, const char * time, const Places & unreadable = {}, DiagnosticStatus status = DiagnosticStatus::Complete, const std::string & compared = "")
        {
            ReadTestData  data;



            data.status        = status;
            data.comparedRunId = compared;
            data.classes.fill (ReadClass::Good);

            for (const auto & [track, sector] : unreadable)
            {
                data.classes[ReadTestData::GetIndex (track, sector)] = ReadClass::Unreadable;
            }

            std::vector<Byte>  area;

            data.Encode (area);

            return Add (driveId, diskId, time, ReadTestData::kTestId, area, status);
        }

        std::string  Verify (const std::string & driveId, const std::string & diskId, const char * time)
        {
            return Add (driveId, diskId, time, TrackVerifyTest::kTestId, DiskRunFixtures::MakeArea ({}, FailureCause::None), DiagnosticStatus::Complete);
        }

        std::string  Add (const std::string & driveId, const std::string & diskId, const char * time, Byte testId, const std::vector<Byte> & area, DiagnosticStatus status)
        {
            DiagnosticRun     run;
            DiagnosticReport  report;



            report.testId    = testId;
            report.status    = status;
            report.timestamp = std::format ("2026-12-12T{}:00Z", time);
            report.results   = area;

            run.timestamp  = report.timestamp;
            run.computerId = computerId;
            run.driveId    = driveId;
            run.diskId     = diskId;
            run.status     = status;
            run.reports.push_back (report);

            AssertSucceeded (store.SaveRun (run));
            Reload();

            return run.id;
        }

        void  Reload()
        {
            for (const std::string & id : { d1, d2, spare })
            {
                size_t  unreadable = 0;



                AssertSucceeded (store.ListRuns (id, runs[id], unreadable));
            }
        }

        std::string  GetDiskOf (const std::string & runId)
        {
            return DiskAssignment::FindRun (runs, runId)->diskId;
        }
    };


    static DriveTestSelection  Select (DriveTestNodeKind kind, const std::string & diskId, const std::string & driveId = "", const std::string & computerId = "")
    {
        DriveTestSelection  selection;



        selection.kind       = kind;
        selection.diskId     = diskId;
        selection.driveId    = driveId;
        selection.computerId = computerId;

        return selection;
    }


    //  The tree

    TEST_METHOD (Tree_IsDiskSideComputerDriveRun)
    {
        World                      world;
        std::vector<DxuiTreeNode>  roots;
        std::string                run;



        world.Read (world.d1, kB, "10:00");
        run = world.Read (world.d1, kB, "11:00", { { 5, 5 } });
        world.Read (world.spare, kB, "12:00");

        DiskTreeNodes::Append (world.store.GetCatalog(), world.runs, roots);

        Assert::AreEqual<size_t> (1, roots.size());
        Assert::AreEqual (std::wstring (L"Disks"), roots[0].label);
        Assert::AreEqual<size_t> (1, roots[0].children.size(), L"two sides are one disk");

        const DxuiTreeNode  & disk = roots[0].children[0];

        Assert::AreEqual (std::wstring (L"Boot disk"), disk.label);
        Assert::AreEqual (std::wstring (L"Side A"), disk.children[0].label);
        Assert::AreEqual (std::wstring (L"Side B"), disk.children[1].label);
        Assert::IsTrue (disk.children[0].children.empty(), L"side A has no runs");

        const DxuiTreeNode  & side = disk.children[1];

        Assert::AreEqual<size_t> (2, side.children.size());
        Assert::AreEqual (std::wstring (L"Den"), side.children[0].label);
        Assert::AreEqual (std::wstring (L"Not attached"), side.children[1].label);
        Assert::AreEqual<size_t> (1, side.children[0].children.size(), L"only a drive that tested this side");

        const DxuiTreeNode  & drive = side.children[0].children[0];

        Assert::IsTrue  (roots[0].expanded);
        Assert::IsFalse (disk.expanded, L"the tree starts with only the list of disks");
        Assert::IsTrue  (side.expanded && side.children[0].expanded, L"an open disk has its drives");
        Assert::IsFalse (drive.expanded);
        Assert::AreEqual (DiskTreeNodes::MakeRunId (kB, world.d1, run), drive.children[0].id, L"newest first");
    }


    TEST_METHOD (Tree_WithNoDisks_HasNoGroup)
    {
        std::vector<DxuiTreeNode>  roots;



        DiskTreeNodes::Append (DiagnosticCatalogData(), DriveRunsByDrive(), roots);
        Assert::IsTrue (roots.empty());
    }


    TEST_METHOD (Ids_RoundTrip_AndHaveTheirAncestors)
    {
        World                      world;
        DriveTestSelection         selection;
        std::vector<std::wstring>  ancestors;



        Assert::IsTrue (DriveTestTreeModel::TryParseNodeId (DiskTreeNodes::MakeRunId (kB, world.d2, "r7"), selection));
        Assert::IsTrue (selection.kind == DriveTestNodeKind::Run);
        Assert::AreEqual (std::string (kB), selection.diskId);
        Assert::AreEqual (world.d2, selection.driveId);
        Assert::AreEqual (std::string ("r7"), selection.runId);

        ancestors = DriveTestTreeModel::ListAncestors (world.store.GetCatalog(), selection);
        Assert::AreEqual<size_t> (5, ancestors.size());
        Assert::AreEqual (std::wstring (DiskTreeNodes::kGroupId),                    ancestors[0]);
        Assert::AreEqual (DiskTreeNodes::MakeDiskId     (kA),                        ancestors[1]);
        Assert::AreEqual (DiskTreeNodes::MakeSideId     (kB),                        ancestors[2]);
        Assert::AreEqual (DiskTreeNodes::MakeComputerId (kB, world.computerId),      ancestors[3]);
        Assert::AreEqual (DiskTreeNodes::MakeDriveId    (kB, world.d2),              ancestors[4]);

        Assert::IsTrue (DriveTestTreeModel::TryParseNodeId (DiskTreeNodes::MakeComputerId (kA, ""), selection));
        Assert::IsTrue (selection.kind == DriveTestNodeKind::DiskComputer && selection.computerId.empty());
        Assert::IsTrue (DriveTestTreeModel::TryParseNodeId (DiskTreeNodes::kGroupId, selection));
        Assert::IsTrue (selection.kind == DriveTestNodeKind::Disks);

        for (const wchar_t * bad : { L"disk:", L"side:", L"diskdrive:A", L"diskdrive:A/", L"diskrun:A/B", L"diskrun:A//C", L"diskcomputer:/c1" })
        {
            Assert::IsFalse (DriveTestTreeModel::TryParseNodeId (bad, selection), bad);
        }
    }


    //  The history

    TEST_METHOD (History_ErrorsInTheSamePlaces_AreTheDisks)
    {
        World        world;
        DiskHistory  history;



        world.Read (world.d1, kA, "10:00", { { 5, 5 }, { 5, 6 } });
        history = DiskHistory::Build (world.runs, kA);
        Assert::IsTrue (history.GetFinding() == DiskFinding::Errors);

        world.Read (world.d2, kA, "11:00", { { 5, 5 }, { 5, 6 } });
        history = DiskHistory::Build (world.runs, kA);
        Assert::IsTrue (history.GetFinding() == DiskFinding::Disk);
        Assert::IsTrue (history.GetHealth()  == DriveHealth::Bad);
        Assert::AreEqual<int> (1, history.GetCommonErrors (0)[ReadTestData::GetIndex (5, 5)]);
        Assert::AreEqual (world.d2, history.GetReads()[0].driveId, L"newest first");
    }


    TEST_METHOD (History_TracksWithNoData_AreAWarning)
    {
        World               world;
        DiskHistory         history;
        ReadTestData        data;
        DiagnosticReport    report;
        std::vector<Byte>   area;



        data.status = DiagnosticStatus::Complete;
        data.classes.fill (ReadClass::Good);

        for (int sector = 0; sector < ReadTestData::kSectorsPerTrack; sector++)
        {
            data.classes[ReadTestData::GetIndex (5, sector)] = ReadClass::Unreadable;
            data.noData.set (ReadTestData::GetIndex (5, sector));
        }

        data.Encode (area);

        world.Add (world.d1, kA, "10:00", ReadTestData::kTestId, area, DiagnosticStatus::Complete);
        history = DiskHistory::Build (world.runs, kA);
        Assert::IsTrue (history.GetFinding() == DiskFinding::Errors);
        Assert::IsTrue (history.GetHealth()  == DriveHealth::Untested);

        world.Add (world.d2, kA, "11:00", ReadTestData::kTestId, area, DiagnosticStatus::Complete);
        history = DiskHistory::Build (world.runs, kA);
        Assert::IsTrue (history.GetFinding() == DiskFinding::Protected);
        Assert::IsTrue (history.GetHealth()  == DriveHealth::Untested);

        report.testId  = ReadTestData::kTestId;
        report.status  = DiagnosticStatus::Complete;
        report.results = area;
        Assert::IsTrue (DriveTestTreeModel::GetReportHealth (report) == DriveHealth::Untested);
        Assert::AreEqual (std::wstring (L"No result"), RunPageModel::MakeSection (report).healthText);

        data.classes[ReadTestData::GetIndex (9, 0)] = ReadClass::Weak;
        Assert::IsTrue (DriveTestTreeModel::GetReadHealth (data) == DriveHealth::Warning, L"a weak sector on another track");

        data.classes[ReadTestData::GetIndex (9, 0)] = ReadClass::Unreadable;
        Assert::IsTrue (DriveTestTreeModel::GetReadHealth (data) == DriveHealth::Bad, L"an unreadable sector on another track");

        area.clear();
        data.Encode (area);
        world.Add (world.d2, kA, "12:00", ReadTestData::kTestId, area, DiagnosticStatus::Complete);
        history = DiskHistory::Build (world.runs, kA);
        Assert::IsTrue (history.GetFinding() == DiskFinding::Protected);
        Assert::IsTrue (history.GetHealth()  == DriveHealth::Bad);
    }


    TEST_METHOD (History_ErrorsInOneDrive_AreThatDrives)
    {
        World        world;
        DiskHistory  history;



        world.Read (world.d1, kA, "10:00", { { 5, 5 } });
        world.Read (world.d2, kA, "11:00");
        history = DiskHistory::Build (world.runs, kA);

        Assert::IsTrue (history.GetFinding() == DiskFinding::Drive);
        Assert::AreEqual (world.d1, history.GetSuspectDrive());
        Assert::IsTrue (history.GetHealth() == DriveHealth::Good, L"the disk is good");

        world.Read (world.d1, kA, "12:00");
        history = DiskHistory::Build (world.runs, kA);
        Assert::IsTrue (history.GetFinding() == DiskFinding::Clean, L"each drive's latest read");
        Assert::AreEqual<size_t> (2, history.GetReads().size());
    }


    TEST_METHOD (History_AReadFromBeforeTheLastWrite_IsLeftOut)
    {
        World        world;
        DiskHistory  history;



        world.Read   (world.d1, kA, "10:00", { { 5, 5 } });
        world.Verify (world.d2, kA, "11:00");
        history = DiskHistory::Build (world.runs, kA);

        Assert::IsTrue (history.GetReads().empty());
        Assert::IsTrue (history.HasOlderReads());
        Assert::IsTrue (history.GetFinding() == DiskFinding::None);
        Assert::IsTrue (history.GetHealth()  == DriveHealth::Good, L"the format and verify passed");
        Assert::AreEqual<size_t> (1, history.GetWrites().size());
    }


    //  A format and verify that passed, in a run whose other result is a fault
    //  of the drive.
    static DriveHealth  GetHealthWithReport (const DiagnosticReport & other)
    {
        World             world;
        DiagnosticRun     run;
        DiagnosticReport  verify;



        verify.testId  = TrackVerifyTest::kTestId;
        verify.status  = DiagnosticStatus::Complete;
        verify.results = DiskRunFixtures::MakeArea ({}, FailureCause::None);

        run.driveId   = world.d1;
        run.diskId    = kA;
        run.timestamp = "2026-12-12T10:00:00Z";
        run.reports   = { other, verify };

        world.runs[world.d1] = { run };

        return DiskHistory::Build (world.runs, kA).GetHealth();
    }


    TEST_METHOD (History_AFaultOfTheDrive_IsNotTheDisks)
    {
        DiagnosticReport            speed;
        DiagnosticReport            surface;
        SurfaceData                 data;
        std::deque<SpeedReading>    readings = { SpeedReading { 0, 285.0 }, SpeedReading { 1000, 285.0 } };



        speed.testId = DriveSpeedTest::kTestId;
        speed.status = DiagnosticStatus::Complete;
        DriveSpeedTest::BuildResults (readings, (Byte) speed.status, 6, 1, speed.results);

        Assert::IsTrue (DriveTestTreeModel::GetReportHealth (speed) == DriveHealth::Bad);
        Assert::IsTrue (GetHealthWithReport (speed)                 == DriveHealth::Good, L"every sector passed");

        surface.testId = SurfaceTest::kTestId;
        surface.status = DiagnosticStatus::Failed;
        data.verdict   = SurfaceVerdict::DriveFault;
        SurfaceTest::Encode (data, surface.results);
        Assert::IsTrue (GetHealthWithReport (surface) == DriveHealth::Untested, L"no result for the disk");

        surface.status = DiagnosticStatus::Complete;
        data.verdict   = SurfaceVerdict::BadSpots;
        SurfaceTest::Encode (data, surface.results);
        Assert::IsTrue (GetHealthWithReport (surface) == DriveHealth::Bad, L"the disk has a bad spot");
    }


    TEST_METHOD (History_AStoppedRead_IsShownButNotCompared)
    {
        World        world;
        DiskHistory  history;



        world.Read (world.d1, kA, "10:00");
        world.Read (world.d1, kA, "11:00", { { 5, 5 } }, DiagnosticStatus::Canceled);
        world.Read (world.d2, kA, "12:00", { { 5, 5 } }, DiagnosticStatus::Canceled);
        history = DiskHistory::Build (world.runs, kA);

        Assert::AreEqual<size_t> (2, history.GetReads().size());
        Assert::IsTrue (history.GetReads()[1].data.status == DiagnosticStatus::Complete, L"a finished read is used before a stopped one");
        Assert::IsTrue (history.GetFinding() == DiskFinding::Clean);
    }


    //  The page

    TEST_METHOD (Page_OfADisk_IsForTheSideTestedLast)
    {
        World          world;
        DiskPageModel  model;



        world.Read (world.d1, kA, "10:00");
        world.Read (world.d1, kB, "11:00", { { 5, 5 }, { 6, 6 } });
        world.Read (world.d2, kB, "12:00", { { 5, 5 }, { 6, 6 } });
        model.Set (world.store.GetCatalog(), world.runs, Select (DriveTestNodeKind::Disk, kA));

        Assert::AreEqual (std::string (kB), model.GetDiskId());
        Assert::AreEqual (std::wstring (L"Boot disk"), model.GetHeader().title);
        Assert::AreEqual (std::wstring (L"Side B"), model.GetHeader().parts[0]);
        Assert::AreEqual (std::wstring (L"Read in 2 drives"), model.GetHeader().parts[1]);
        Assert::AreEqual (std::wstring (L"External: 2 unreadable sectors"), model.GetCaptions()[0]);
        Assert::IsTrue (model.GetOtherSideText().starts_with (L"Side A: Good."), model.GetOtherSideText().c_str());

        model.Set (world.store.GetCatalog(), world.runs, Select (DriveTestNodeKind::DiskDrive, kB, world.d1));
        Assert::AreEqual<size_t> (1, model.GetCaptions().size(), L"one drive's page has its read only");
        Assert::AreEqual (std::wstring (L"Built-in"), model.GetHeader().parts[1]);

        model.Set (world.store.GetCatalog(), world.runs, Select (DriveTestNodeKind::DiskSide, kA));
        Assert::AreEqual (std::string (kA), model.GetDiskId());
        Assert::AreEqual (std::wstring (L"This disk reads cleanly"), model.GetHeading());
    }


    TEST_METHOD (Page_ThreeDrives_DoesNotHaveTheWordBoth)
    {
        World          world;
        DiskPageModel  model;



        world.Read (world.d1,    kA, "10:00");
        world.Read (world.d2,    kA, "11:00");
        world.Read (world.spare, kA, "12:00");
        model.Set (world.store.GetCatalog(), world.runs, Select (DriveTestNodeKind::DiskSide, kA));
        Assert::AreEqual (std::wstring (L"Every drive read this disk cleanly"), model.GetHeading());
        Assert::IsTrue (model.GetDetail().find (L"oth") == std::wstring::npos, model.GetDetail().c_str());

        world.Read (world.d1, kA, "13:00", { { 5, 5 } });
        model.Set (world.store.GetCatalog(), world.runs, Select (DriveTestNodeKind::DiskSide, kA));
        Assert::IsTrue (model.GetHeading().find (L"Built-in") != std::wstring::npos, model.GetHeading().c_str());
        Assert::IsTrue (model.GetNextStep().find (L"both") == std::wstring::npos, model.GetNextStep().c_str());

        world.Read (world.d2, kA, "14:00", { { 5, 5 } });
        model.Set (world.store.GetCatalog(), world.runs, Select (DriveTestNodeKind::DiskSide, kA));
        Assert::IsTrue (model.GetHistory().GetFinding() == DiskFinding::Disk);
        Assert::IsTrue (model.GetDetail().find (L"Both") == std::wstring::npos, model.GetDetail().c_str());
        Assert::IsTrue (model.GetNextStep().find (L"both") == std::wstring::npos, model.GetNextStep().c_str());
    }


    TEST_METHOD (Page_WithDrivesOnTwoComputers_HasTheComputers)
    {
        World          world;
        DiskPageModel  model;



        world.Read (world.d1, kA, "10:00");
        world.Read (world.d2, kA, "11:00");
        model.Set (world.store.GetCatalog(), world.runs, Select (DriveTestNodeKind::Disk, kA));
        Assert::AreEqual (std::wstring (L"External: no errors"), model.GetCaptions()[0]);

        world.store.FindDrive (world.d2)->computerId = world.store.AddComputer ("Office", "Apple //c");
        model.Set (world.store.GetCatalog(), world.runs, Select (DriveTestNodeKind::Disk, kA));
        Assert::AreEqual (std::wstring (L"External, Office: no errors"), model.GetCaptions()[0]);
        Assert::AreEqual (std::wstring (L"Built-in, Den: no errors"),    model.GetCaptions()[1]);
    }


    TEST_METHOD (Page_OfADiskThatIsGone_IsEmpty)
    {
        World          world;
        DiskPageModel  model;



        model.Set (world.store.GetCatalog(), world.runs, Select (DriveTestNodeKind::Disk, kC));
        Assert::IsTrue (model.GetDiskId().empty());
    }


    //  The disk of a run

    TEST_METHOD (Assign_ANewDisk_ChangesTheRunAndTheComparedRun)
    {
        World        world;
        std::string  first  = world.Read (world.d1, "", "10:00");
        std::string  second = world.Read (world.d2, "", "11:00", {}, DiagnosticStatus::Complete, first);
        std::string  other  = world.Read (world.d2, "", "12:00");
        std::string  diskId;



        AssertSucceeded (DiskAssignment::Apply (world.store, world.runs, second, DiskChoice { "", "Games", DiskSide::B }, diskId));
        world.Reload();

        Assert::AreEqual (std::string ("Games"), world.store.FindDisk (diskId)->label);
        Assert::IsTrue (world.store.FindDisk (diskId)->side == DiskSide::B);
        Assert::AreEqual (diskId, world.GetDiskOf (first), L"the compared read is of the same disk");
        Assert::AreEqual (diskId, world.GetDiskOf (second));
        Assert::IsTrue (world.GetDiskOf (other).empty());
    }


    TEST_METHOD (Assign_TheOtherSide_AddsItOnce)
    {
        World        world;
        std::string  first  = world.Read (world.d1, "", "10:00");
        std::string  second = world.Read (world.d1, "", "11:00");
        std::string  one;
        std::string  two;



        AssertSucceeded (world.store.AddDiskByName (kC, "Games", DiskSide::A));
        AssertSucceeded (DiskAssignment::Apply (world.store, world.runs, first,  DiskChoice { kC, "", DiskSide::B }, one));
        AssertSucceeded (DiskAssignment::Apply (world.store, world.runs, second, DiskChoice { kC, "", DiskSide::B }, two));

        Assert::AreEqual (one, two);
        Assert::AreEqual (one, world.store.FindDisk (kC)->otherSideId);
    }


    TEST_METHOD (Assign_ARunWithTheDisksId_ChangesEveryRunOfTheDisk)
    {
        World        world;
        std::string  first;
        std::string  second;
        std::string  diskId;



        AssertSucceeded (world.store.AddDisk (kC, "Scratch disk 1", false));
        first  = world.Verify (world.d1, kC, "10:00");
        second = world.Verify (world.d2, kC, "11:00");

        Assert::IsTrue (DiskAssignment::IsForWholeDisk (world.store.GetCatalog(), *DiskAssignment::FindRun (world.runs, first)));
        AssertSucceeded (DiskAssignment::Apply (world.store, world.runs, first, DiskChoice { kA, "", DiskSide::B }, diskId));
        world.Reload();

        Assert::AreEqual (std::string (kB), diskId);
        Assert::AreEqual (std::string (kB), world.GetDiskOf (first));
        Assert::AreEqual (std::string (kB), world.GetDiskOf (second));
        Assert::AreEqual<size_t> (2, world.store.GetCatalog().disks.size());
    }


    TEST_METHOD (Assign_ARunWhoseDiskWasPicked_ChangesOnlyThatRun)
    {
        World        world;
        std::string  first  = world.Read (world.d1, "", "10:00");
        std::string  second = world.Read (world.d1, "", "11:00");
        std::string  diskId;



        AssertSucceeded (DiskAssignment::Apply (world.store, world.runs, first,  DiskChoice { kA, "", DiskSide::A }, diskId));
        AssertSucceeded (DiskAssignment::Apply (world.store, world.runs, second, DiskChoice { kA, "", DiskSide::A }, diskId));
        world.Reload();
        AssertSucceeded (DiskAssignment::Apply (world.store, world.runs, second, DiskChoice { kA, "", DiskSide::B }, diskId));
        world.Reload();

        Assert::AreEqual (std::string (kA), world.GetDiskOf (first));
        Assert::AreEqual (std::string (kB), world.GetDiskOf (second));
    }


    //  The menu

    TEST_METHOD (Menu_OfADisk_HasRenameSwapSidesAndDelete)
    {
        World                            world;
        std::wstring                     selectId;
        std::string                      run     = world.Read (world.d1, kB, "10:00");
        DriveTestSelection               disk    = Select (DriveTestNodeKind::Disk, kA);
        std::vector<DriveTestMenuEntry>  entries = DriveTestTreeActions::GetMenu (world.store.GetCatalog(), disk, {});



        Assert::AreEqual<size_t> (3, entries.size());
        Assert::IsTrue (entries[0].action == DriveTestTreeAction::Rename);
        Assert::IsTrue (entries[1].action == DriveTestTreeAction::SwapSides && entries[1].label == L"&Swap sides");
        Assert::IsTrue (entries[2].action == DriveTestTreeAction::Delete && entries[2].isEnabled);

        AssertSucceeded (DriveTestTreeActions::Rename (world.store, disk, L" Old boot disk ", selectId));
        Assert::AreEqual (std::string ("Old boot disk"), world.store.FindDisk (kB)->label);
        Assert::AreEqual (DiskTreeNodes::MakeDiskId (kA), selectId);
        Assert::AreEqual (std::wstring (L"Delete the disk \"Old\u00A0boot\u00A0disk\"? Its saved run stays under its drive. This can't be undone."), DriveTestTreeActions::GetDeleteText (world.store.GetCatalog(), world.runs, disk));

        AssertSucceeded (DriveTestTreeActions::Delete (world.store, disk, {}, selectId));
        Assert::IsTrue (world.store.GetCatalog().disks.empty());
        world.Reload();
        Assert::IsNotNull (DiskAssignment::FindRun (world.runs, run), L"the run is saved under its drive");
    }


    TEST_METHOD (Rename_OfASide_ChangesOnlyThatSide)
    {
        World                            world;
        std::vector<DxuiTreeNode>        roots;
        std::wstring                     selectId;
        DiskPageModel                    model;
        DriveTestSelection               disk    = Select (DriveTestNodeKind::Disk,     kA);
        DriveTestSelection               side    = Select (DriveTestNodeKind::DiskSide, kB);
        std::vector<DriveTestMenuEntry>  entries = DriveTestTreeActions::GetMenu (world.store.GetCatalog(), side, {});



        Assert::AreEqual<size_t> (2, entries.size());
        Assert::IsTrue (entries[0].action == DriveTestTreeAction::Rename && entries[0].isEnabled);
        Assert::IsTrue (entries[1].action == DriveTestTreeAction::SwapSides);
        Assert::AreEqual (std::wstring (L"Boot disk"), DriveTestTreeActions::GetLabel (world.store.GetCatalog(), side));

        AssertSucceeded (DriveTestTreeActions::Rename (world.store, side, L"Games", selectId));
        world.Read (world.d1, kA, "10:00");
        world.Read (world.d1, kB, "11:00");

        Assert::AreEqual (DiskTreeNodes::MakeSideId (kB), selectId);
        Assert::AreEqual (std::string ("Boot disk"), world.store.FindDisk (kA)->label);
        Assert::AreEqual (std::string ("Games"),     world.store.FindDisk (kB)->label);

        DiskTreeNodes::Append (world.store.GetCatalog(), world.runs, roots);
        Assert::AreEqual (std::wstring (L"Boot disk / Games"),  roots[0].children[0].label);
        Assert::AreEqual (std::wstring (L"Boot disk (side A)"), roots[0].children[0].children[0].label);
        Assert::AreEqual (std::wstring (L"Games (side B)"),     roots[0].children[0].children[1].label);

        model.Set (world.store.GetCatalog(), world.runs, side);
        Assert::AreEqual (std::wstring (L"Games"), model.GetHeader().title);
        Assert::IsTrue (model.GetOtherSideText().starts_with (L"Boot disk (side A): Good."), model.GetOtherSideText().c_str());

        Assert::IsFalse (DriveTestTreeActions::CanRename (world.store.GetCatalog(), disk), L"a disk with two labels has no single one to change");
        Assert::IsFalse (DriveTestTreeActions::GetMenu (world.store.GetCatalog(), disk, {})[0].isEnabled);
    }




    ////////////////////////////////////////////////////////////////////////////
    //
    //  The order of the disks, and their sides
    //
    ////////////////////////////////////////////////////////////////////////////

    static std::wstring  GetDiskLabels (const World & world)
    {
        std::vector<DxuiTreeNode>  roots;
        std::wstring               text;



        DiskTreeNodes::Append (world.store.GetCatalog(), world.runs, roots);

        for (const DxuiTreeNode & disk : roots[0].children)
        {
            text += text.empty() ? disk.label : L", " + disk.label;
        }

        return text;
    }





    TEST_METHOD (Order_IsByLatestTestUntilByNameIsChosen)
    {
        World                            world;
        DiagnosticStore                  loaded  (world.fs, L"C:/Profile");
        DriveTestSelection               group   = Select (DriveTestNodeKind::Disks, "");
        std::vector<DriveTestMenuEntry>  entries;



        AssertSucceeded (world.store.AddDiskByName (kC, "Archive", DiskSide::A));
        AssertSucceeded (world.store.AddDiskByName (kWork10, "Work 10", DiskSide::A));
        AssertSucceeded (world.store.AddDiskByName (kWork9, "Work 9",  DiskSide::A));

        world.Read (world.d1, kC,   "10:00");
        world.Read (world.d1, kWork9, "11:00");
        world.Read (world.d2, kB,   "12:00");

        Assert::AreEqual (std::wstring (L"Boot disk, Work 9, Archive, Work 10"), GetDiskLabels (world), L"side B's test counts, and a disk with none is last");

        entries = DriveTestTreeActions::GetMenu (world.store.GetCatalog(), group, {});
        Assert::AreEqual<size_t> (2, entries.size());
        Assert::IsTrue (entries[0].action == DriveTestTreeAction::SortByLatest && *entries[0].isChosen && !*entries[1].isChosen);

        AssertSucceeded (DriveTestTreeActions::SetDiskOrder (world.store, DiskOrder::Name));
        Assert::AreEqual (std::wstring (L"Archive, Boot disk, Work 9, Work 10"), GetDiskLabels (world));

        AssertSucceeded (loaded.Load());
        Assert::IsTrue (loaded.GetCatalog().diskOrder == DiskOrder::Name, L"the order is saved");
    }





    TEST_METHOD (SwapSides_MovesTheRunsToTheOtherSide)
    {
        World               world;
        std::wstring        selectId;
        std::string         run  = world.Read (world.d1, kA, "10:00");
        DriveTestSelection  disk = Select (DriveTestNodeKind::Disk, kA);
        DriveTestSelection  one  = Select (DriveTestNodeKind::Disk, kC);



        AssertSucceeded  (DriveTestTreeActions::SwapSides (world.store, disk, selectId));
        Assert::IsTrue   (world.store.FindDisk (world.GetDiskOf (run))->side == DiskSide::B);
        Assert::IsTrue   (world.store.FindDisk (kB)->side == DiskSide::A);
        Assert::AreEqual (DiskTreeNodes::MakeDiskId (kB), selectId, L"the disk's row has its side A's ID");

        AssertSucceeded  (world.store.AddDiskByName (kC, "One side", DiskSide::A));
        Assert::AreEqual (std::wstring (L"Change to &side B"), DriveTestTreeActions::GetMenu (world.store.GetCatalog(), one, {})[1].label);
        AssertSucceeded  (DriveTestTreeActions::SwapSides (world.store, one, selectId));
        Assert::IsTrue   (world.store.FindDisk (kC)->side == DiskSide::B);
        Assert::AreEqual (DiskTreeNodes::MakeDiskId (kC), selectId);
    }





    TEST_METHOD (Running_TestForADisk_IsAboveTheRunsOfItsDrive)
    {
        World                      world;
        std::vector<DxuiTreeNode>  roots;
        std::vector<RunningTest>   running = { { world.d1, kB, L"read test" }, { world.d2, "", L"speed" } };



        DiskTreeNodes::Append (world.store.GetCatalog(), world.runs, roots, running);

        const DxuiTreeNode  & side = roots[0].children[0].children[1];

        Assert::IsTrue   (roots[0].children[0].children[0].children.empty(), L"side A isn't being read");
        Assert::AreEqual<size_t> (1, side.children[0].children.size(), L"only the drive that reads this side");
        Assert::AreEqual (DiskTreeNodes::MakeRunningId (kB, world.d1), side.children[0].children[0].children[0].id);
        Assert::AreEqual (std::wstring (L"Running: read test"),        side.children[0].children[0].children[0].label);

        world.Read (world.d1, kB, "10:00");
        roots.clear();
        DiskTreeNodes::Append (world.store.GetCatalog(), world.runs, roots, running);
        Assert::AreEqual<size_t> (2, roots[0].children[0].children[1].children[0].children[0].children.size());
        Assert::IsTrue (roots[0].children[0].children[1].children[0].children[0].children[0].iconActivity, L"above the saved run");
    }





    ////////////////////////////////////////////////////////////////////////////
    //
    //  Runs that are dropped
    //
    ////////////////////////////////////////////////////////////////////////////

    static DriveTestSelection  SelectRun (const std::string & driveId, const std::string & runId)
    {
        DriveTestSelection  selection = Select (DriveTestNodeKind::Run, "", driveId);



        selection.runId = runId;

        return selection;
    }





    TEST_METHOD (Assign_ARunToTheOtherSideOfItsDisk_ChangesOnlyThatRun)
    {
        World        world;
        std::string  first  = world.Read (world.d1, kA, "10:00");
        std::string  second = world.Read (world.d1, kA, "11:00");
        std::string  diskId;



        AssertSucceeded (DiskAssignment::ApplyAll (world.store, world.runs, { first }, DiskChoice { kA, "", DiskSide::B }, diskId));
        world.Reload();

        Assert::AreEqual (std::string (kB), world.GetDiskOf (first));
        Assert::AreEqual (std::string (kA), world.GetDiskOf (second));
        Assert::IsNotNull (world.store.FindDisk (kA), L"both sides are in the catalog");
    }





    TEST_METHOD (Assign_SeveralRuns_AddsANewDiskOnceAndMergesADiskOnce)
    {
        World        world;
        std::string  loose  = world.Read (world.d1, "", "09:00");
        std::string  first  = world.Read (world.d1, kC, "10:00");
        std::string  second = world.Read (world.d2, kC, "11:00");
        std::string  diskId;



        AssertSucceeded (world.store.AddDisk (kC, "Scratch disk 1", false));
        AssertSucceeded (DiskAssignment::ApplyAll (world.store, world.runs, { loose, first, second }, DiskChoice { "", "Games", DiskSide::B }, diskId));
        world.Reload();

        Assert::AreEqual (std::string ("Games"), world.store.FindDisk (diskId)->label);
        Assert::AreEqual<size_t> (3, world.store.GetCatalog().disks.size(), L"the boot disk's two sides, and Games");
        Assert::AreEqual (diskId, world.GetDiskOf (loose));
        Assert::AreEqual (diskId, world.GetDiskOf (first));
        Assert::AreEqual (diskId, world.GetDiskOf (second));
        Assert::IsFalse  (DiskAssignment::FindRun (world.runs, second)->isDiskPicked, L"the ID on the disk is known to be this disk's");
    }





    TEST_METHOD (Drop_OnADisk_IsForTheSideTheRunsAreOnNow)
    {
        World                            world;
        RunDropTarget                    target;
        std::string                      a     = world.Read (world.d1, kA, "10:00");
        std::string                      b     = world.Read (world.d1, kB, "11:00");
        std::vector<DriveTestSelection>  runA  = { SelectRun (world.d1, a) };
        std::vector<DriveTestSelection>  runB  = { SelectRun (world.d1, b) };
        const DiagnosticCatalogData    & all   = world.store.GetCatalog();



        AssertSucceeded (world.store.AddDiskByName (kC, "Games", DiskSide::A));
        AssertSucceeded (world.store.AddOtherSide  (kC, kOtherC));

        Assert::IsTrue   (RunDrop::TryGetTarget (all, world.runs, runB, Select (DriveTestNodeKind::Disk, kC), target));
        Assert::AreEqual (std::string (kOtherC), target.disk.diskId);
        Assert::AreEqual (DiskTreeNodes::MakeDiskId (kC), target.nodeId);

        Assert::IsTrue   (RunDrop::TryGetTarget (all, world.runs, runA, Select (DriveTestNodeKind::DiskSide, kB), target));
        Assert::AreEqual (std::string (kB), target.disk.diskId);
        Assert::AreEqual (DiskTreeNodes::MakeSideId (kB), target.nodeId);

        Assert::IsTrue   (RunDrop::TryGetTarget (all, world.runs, runA, Select (DriveTestNodeKind::DiskDrive, kB, world.d2), target), L"a row under a side is the side");
        Assert::IsFalse  (RunDrop::TryGetTarget (all, world.runs, runA, Select (DriveTestNodeKind::DiskSide, kA), target), L"it is on that side");
        Assert::IsFalse  (RunDrop::TryGetTarget (all, world.runs, runA, Select (DriveTestNodeKind::Disks, ""), target));
        Assert::IsFalse  (RunDrop::TryGetTarget (all, world.runs, { Select (DriveTestNodeKind::Drive, "", world.d2) }, Select (DriveTestNodeKind::Disk, kC), target), L"a drive isn't on a disk");
    }





    TEST_METHOD (Drop_OnADrive_NeedsEveryRunToFit)
    {
        World                            world;
        RunDropTarget                    target;
        std::string                      onBuiltIn = world.Read (world.d1,    kA, "10:00");
        std::string                      onSecond  = world.Read (world.d2,    kA, "11:00");
        std::string                      onSpare   = world.Read (world.spare, kA, "12:00");
        DriveTestSelection               spare     = Select (DriveTestNodeKind::Drive, "", world.spare);
        const DiagnosticCatalogData    & all       = world.store.GetCatalog();



        Assert::IsTrue   (RunDrop::TryGetTarget (all, world.runs, { SelectRun (world.d2, onSecond), SelectRun (world.spare, onSpare) }, spare, target));
        Assert::AreEqual (world.spare, target.driveId);
        Assert::AreEqual (DriveTestTreeModel::MakeDriveNodeId (world.spare), target.nodeId);
        Assert::IsTrue   (RunDrop::GetPrompt (all, world.runs, { SelectRun (world.d2, onSecond) }, target).empty());

        Assert::IsFalse  (RunDrop::TryGetTarget (all, world.runs, { SelectRun (world.spare, onSpare) }, spare, target), L"it is there");
        Assert::IsFalse  (RunDrop::TryGetTarget (all, world.runs, { SelectRun (world.d2, onSecond), SelectRun (world.d1, onBuiltIn) }, spare, target), L"a built-in drive's run can't move to it");
    }





    TEST_METHOD (Drop_OfARunWithTheDisksId_PromptsForTheOtherRuns)
    {
        World                            world;
        RunDropTarget                    target;
        std::string                      first  = world.Read (world.d1, kC, "10:00");
        std::string                      second = world.Read (world.d2, kC, "11:00");
        std::vector<DriveTestSelection>  one    = { SelectRun (world.d1, first) };
        std::vector<DriveTestSelection>  both   = { SelectRun (world.d1, first), SelectRun (world.d2, second) };



        AssertSucceeded (world.store.AddDisk (kC, "Scratch", false));

        Assert::IsTrue   (RunDrop::TryGetTarget (world.store.GetCatalog(), world.runs, one, Select (DriveTestNodeKind::DiskSide, kA), target));
        Assert::AreEqual (std::wstring (L"Casso Drive Test recognizes \"Scratch\", so its other run also moves to \"Boot disk\"."), RunDrop::GetPrompt (world.store.GetCatalog(), world.runs, one, target));
        Assert::IsTrue   (RunDrop::GetPrompt (world.store.GetCatalog(), world.runs, both, target).empty(), L"no other run moves");
    }





    //  The note is about the disk that is picked, and not every disk it could be.
    TEST_METHOD (Note_OfARunWithTheDisksId_IsForThePickedDisk)
    {
        World                            world;
        std::string                      first  = world.Read (world.d1, kC, "10:00");
        std::string                      second = world.Read (world.d2, kC, "11:00");
        std::string                      other  = world.Read (world.d1, kA, "12:00");
        const DiagnosticCatalogData    & all    = world.store.GetCatalog();



        AssertSucceeded (world.store.AddDisk (kC, "Scratch", false));

        for (DiagnosticRun & run : world.runs[world.d1])
        {
            run.isDiskPicked = run.id == other;
        }

        Assert::AreEqual (std::wstring (L"Every run of \"Scratch\" will move."), DiskChooser::GetNote (all, world.runs, { first }, { "", "",  DiskSide::A }), L"a new disk");
        Assert::AreEqual (std::wstring (L"Every run of \"Scratch\" will move."), DiskChooser::GetNote (all, world.runs, { first }, { kA, "",  DiskSide::A }));
        Assert::AreEqual (std::wstring (L"Only this run will move."),          DiskChooser::GetNote (all, world.runs, { first }, { kC, "",  DiskSide::B }));
        Assert::AreEqual (std::wstring (L"Only the selected runs will move."), DiskChooser::GetNote (all, world.runs, { first, second }, { kC, "", DiskSide::B }));
        Assert::IsTrue   (DiskChooser::GetNote (all, world.runs, { first }, { kC, "", DiskSide::A }).empty(), L"the same disk");
        Assert::IsTrue   (DiskChooser::GetNote (all, world.runs, { other }, { kC, "", DiskSide::A }).empty(), L"a run whose disk was picked");
    }
};
