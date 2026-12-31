#include "Pch.h"

#include "../CassoLink/Diagnostics/DiskRunFixtures.h"
#include "CassoExplorer/Model/DrivePageModel.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/Diagnostics/DiskDiagnosisText.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePageModelTests
//
//  A drive's page as data: the tile of each check, the commands each kind of
//  drive has, and when the commands are enabled.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DrivePageModelTests)
{
public:

    static Drive  MakeDrive (DriveKind kind, bool isDetected)
    {
        Drive  drive;



        drive.id         = "d1";
        drive.label      = "Doug";
        drive.kind       = kind;
        drive.computerId = "c1";
        drive.position.kind        = DrivePositionKind::Slot;
        drive.position.slot        = 6;
        drive.position.driveNumber = 1;
        drive.isDetected = isDetected;

        return drive;
    }



    static Computer  MakeComputer()
    {
        Computer  computer;



        computer.id    = "c1";
        computer.label = "Den";
        computer.model = "Apple //e";

        return computer;
    }



    static bool  IsEnabled (const DrivePageModel & model, DriveAction action)
    {
        for (const DriveActionButton & button : model.GetButtons())
        {
            if (button.action == action)
            {
                return button.isEnabled;
            }
        }

        return false;
    }



    TEST_METHOD (Set_A525Drive_HasFourTilesInOrderAllUntested)
    {
        DrivePageModel  model;
        Computer        computer = MakeComputer();



        model.Set (MakeDrive (DriveKind::DiskII, true), &computer, true, {});

        Assert::AreEqual<size_t> (4, model.GetTiles().size());
        Assert::AreEqual (std::wstring (L"Speed"),             model.GetTiles()[0].name);
        Assert::AreEqual (std::wstring (L"Stepper"),           model.GetTiles()[1].name);
        Assert::AreEqual (std::wstring (L"Read/write"),      model.GetTiles()[2].name);
        Assert::AreEqual (std::wstring (L"Alignment"),         model.GetTiles()[3].name);

        for (const DriveCheckTile & tile : model.GetTiles())
        {
            Assert::IsTrue (DriveHealth::Untested == tile.health);
            Assert::AreEqual (std::wstring (L"Untested"), tile.statusText);
        }

        Assert::AreEqual (std::wstring (L"Not verified"), model.GetVerifiedText());
    }



    TEST_METHOD (Set_A525Drive_HasTheFullSuiteButtonBeforeTheSingleTests)
    {
        DrivePageModel  model;
        Computer        computer = MakeComputer();



        model.Set (MakeDrive (DriveKind::Apple525, true), &computer, true, {});

        Assert::IsFalse (model.GetButtons().empty());
        Assert::IsTrue (model.GetButtons()[0].action == DriveAction::FullSuite);
        Assert::AreEqual (std::wstring (L"Run full suite"), model.GetButtons()[0].label);
        Assert::IsTrue (IsEnabled (model, DriveAction::FullSuite));
    }



    TEST_METHOD (Set_WhileTheSuiteRunsOnTheDrive_HasAButtonBackToIt)
    {
        DrivePageModel  model;
        Computer        computer = MakeComputer();



        model.Set (MakeDrive (DriveKind::Apple525, true), &computer, true, {}, DriveRunState::SuiteHere);

        Assert::AreEqual (std::wstring (L"Show running suite"), model.GetButtons()[0].label);
        Assert::IsTrue (IsEnabled (model, DriveAction::FullSuite));

        for (size_t index = 1; index < model.GetButtons().size(); index++)
        {
            Assert::IsFalse (model.GetButtons()[index].isEnabled, model.GetButtons()[index].label.c_str());
        }
    }



    TEST_METHOD (Set_WhileTheQuickSuiteRunsHere_ItsButtonReturnsToIt)
    {
        DrivePageModel  model;
        Computer        computer = MakeComputer();



        model.Set (MakeDrive (DriveKind::Apple525, true), &computer, true, {});

        Assert::IsTrue (model.GetButtons()[1].action == DriveAction::QuickSuite);
        Assert::AreEqual (std::wstring (L"Run quick suite"), model.GetButtons()[1].label);
        Assert::IsTrue (IsEnabled (model, DriveAction::QuickSuite));

        model.Set (MakeDrive (DriveKind::Apple525, true), &computer, true, {}, DriveRunState::QuickHere);

        for (const DriveActionButton & button : model.GetButtons())
        {
            Assert::AreEqual (button.action == DriveAction::QuickSuite, button.isEnabled, button.label.c_str());
        }

        Assert::AreEqual (std::wstring (L"Run full suite"),     model.GetButtons()[0].label);
        Assert::AreEqual (std::wstring (L"Show running suite"), model.GetButtons()[1].label);
    }



    TEST_METHOD (Set_WhileTheSurfaceTestRunsHere_EnablesOnlyIt)
    {
        DrivePageModel  model;
        Computer        computer = MakeComputer();



        model.Set (MakeDrive (DriveKind::Apple525, true), &computer, true, {}, DriveRunState::SurfaceHere);

        for (const DriveActionButton & button : model.GetButtons())
        {
            Assert::AreEqual (button.action == DriveAction::SurfaceTest, button.isEnabled, button.label.c_str());
        }

        Assert::AreEqual (std::wstring (L"Run full suite"), model.GetButtons()[0].label);
    }



    TEST_METHOD (Set_WhileAnotherDriveIsTested_DisablesTheFullSuite)
    {
        DrivePageModel  model;
        Computer        computer = MakeComputer();



        model.Set (MakeDrive (DriveKind::Apple525, true), &computer, true, {}, DriveRunState::Busy);

        Assert::AreEqual (std::wstring (L"Run full suite"), model.GetButtons()[0].label);
        Assert::IsFalse (IsEnabled (model, DriveAction::FullSuite));
    }



    TEST_METHOD (Set_DriveNotDetected_DisablesTheFullSuite)
    {
        DrivePageModel  model;
        Computer        computer = MakeComputer();



        model.Set (MakeDrive (DriveKind::Apple525, false), &computer, true, {});

        Assert::IsFalse (IsEnabled (model, DriveAction::FullSuite));
    }



    TEST_METHOD (Set_A525Drive_HasTheSingleTestButtons)
    {
        DrivePageModel  model;
        Computer        computer = MakeComputer();



        model.Set (MakeDrive (DriveKind::Apple525, true), &computer, true, {});

        Assert::AreEqual<size_t> (10, model.GetButtons().size());
        Assert::AreEqual (std::wstring (L"Speed test"),        model.GetButtons()[2].label);
        Assert::AreEqual (std::wstring (L"Read/write test"), model.GetButtons()[3].label);
        Assert::AreEqual (std::wstring (L"Stepper test"),      model.GetButtons()[4].label);
        Assert::AreEqual (std::wstring (L"Alignment test"),    model.GetButtons()[5].label);
        Assert::AreEqual (std::wstring (L"Read test"),         model.GetButtons()[6].label);
        Assert::AreEqual (std::wstring (L"Recovery scan"),     model.GetButtons()[7].label);
        Assert::AreEqual (std::wstring (L"Surface test"),      model.GetButtons()[8].label);
        Assert::AreEqual (std::wstring (L"Track capture"),     model.GetButtons()[9].label);
        Assert::IsTrue (model.GetButtons()[5].group == DriveButtonGroup::DriveTests);
        Assert::IsTrue (model.GetButtons()[6].group == DriveButtonGroup::DiskTests);
        Assert::IsTrue (model.GetButtons()[7].group == DriveButtonGroup::DiskTests);
        Assert::IsTrue (model.GetButtons()[8].group == DriveButtonGroup::DiskTests);
        Assert::IsTrue (model.GetButtons()[9].group == DriveButtonGroup::Tools);
        Assert::AreEqual (std::wstring (L"Other tools"), DrivePageModel::GetToolsHeadingText());
        Assert::AreEqual (std::wstring (L"Test the disk in this drive"),       DrivePageModel::GetDiskTestsHeadingText());
        Assert::IsTrue (IsEnabled (model, DriveAction::Stepper));
        Assert::IsTrue (IsEnabled (model, DriveAction::Alignment));
        Assert::AreEqual (std::wstring (L"Test this drive"),      DrivePageModel::GetSingleTestsHeadingText());
        Assert::IsTrue (IsEnabled (model, DriveAction::Speed));
        Assert::IsTrue (IsEnabled (model, DriveAction::ReadWrite));
        Assert::IsTrue (IsEnabled (model, DriveAction::CaptureTrack));
    }



    TEST_METHOD (Set_DriveNotDetectedOrComputerNotConnected_DisablesTheTests)
    {
        DrivePageModel  model;
        Computer        computer = MakeComputer();



        model.Set (MakeDrive (DriveKind::Apple525, false), &computer, true, {});

        Assert::IsFalse (model.CanRun());
        Assert::IsFalse (IsEnabled (model, DriveAction::Speed));

        model.Set (MakeDrive (DriveKind::Apple525, true), &computer, false, {});

        Assert::IsFalse (model.CanRun());
        Assert::IsFalse (IsEnabled (model, DriveAction::CaptureTrack));
    }



    TEST_METHOD (Set_A35InchDrive_HasNoTestsTilesOrButtons)
    {
        DrivePageModel  model;
        Computer        computer = MakeComputer();



        for (DriveKind kind : { DriveKind::Unidisk35, DriveKind::Apple35 })
        {
            model.Set (MakeDrive (kind, true), &computer, true, {});

            Assert::IsFalse (model.HasTests());
            Assert::IsTrue (model.GetTiles().empty());
            Assert::IsTrue (model.GetButtons().empty());
            Assert::AreEqual (std::wstring (L"No tests are available for this drive yet."), model.GetNoTestsText());
        }

        Assert::AreEqual (std::wstring (L"Apple 3.5"), model.GetKindText());
    }



    TEST_METHOD (Set_ShowsLabelWhereAndLastTest)
    {
        DrivePageModel              model;
        Computer                    computer = MakeComputer();
        std::vector<DiagnosticRun>  runs (2);
        std::wstring                lastTest = DriveTestTreeModel::GetShortDate (DriveTestTreeModel::GetLocalTimestamp ("2026-12-12T09:15:00Z"));



        runs[0].timestamp = "2026-12-10T08:00:00Z";
        runs[1].timestamp = "2026-12-12T09:15:00Z";

        model.Set (MakeDrive (DriveKind::DiskII, true), &computer, true, runs);

        Assert::AreEqual (std::string ("Doug"), model.GetLabel());
        Assert::AreEqual (std::wstring (L"Disk ]["), model.GetKindText());
        Assert::AreEqual (std::wstring (L"Slot 6, drive 1 on Den"), model.GetWhereText());
        Assert::AreEqual (L"Last tested " + lastTest, model.GetLastTestedText());
        Assert::AreEqual (std::wstring (L"Disk ][ \u00B7 Slot 6, drive 1 on Den \u00B7 Last tested ") + lastTest, model.GetHeader().GetSubtitleText());
        Assert::IsTrue (DriveBadgeKind::Warning == model.GetHeader().badgeKind);
        Assert::AreEqual (std::wstring (L"Not verified"), model.GetHeader().badgeText);

        model.Set (MakeDrive (DriveKind::DiskII, false), nullptr, false, {});

        Assert::AreEqual (std::wstring (L"Not attached"), model.GetWhereText());
        Assert::AreEqual (std::wstring (L"Never tested"), model.GetLastTestedText());
    }



    //  One failure requests a second disk, the second disk's failure makes the
    //  drive likely bad, and a drive whose disk is bad has no verdict.
    TEST_METHOD (SetDiagnosis_HasTheDrivesVerdictAndTheNextRun)
    {
        using Runs = DiskRunFixtures;

        DrivePageModel         model;
        Runs                   runs;
        Runs                   badDisk;
        Drive                  drive    = MakeDrive (DriveKind::DiskII, true);
        Computer               computer = MakeComputer();
        DiagnosticCatalogData  catalog;



        catalog.disks.push_back ({ Runs::kDiskA, "Scratch disk 1", false });
        catalog.disks.push_back ({ Runs::kDiskB, "Scratch disk 2", false });

        drive.id = Runs::kDriveV;
        model.Set (drive, &computer, true, {});
        model.SetDiagnosis (catalog, runs.Compare());

        Assert::AreEqual (std::wstring (L"Not tested yet"), model.GetVerdict().heading, L"no runs");
        Assert::IsTrue (model.GetVerdict().health == DriveHealth::Untested);
        Assert::IsTrue (model.GetVerdict().adviceText.empty());

        runs.Add (Runs::kDriveV, Runs::kDiskA, { { 5, 1 } }, FailureCause::Drive);
        model.Set (drive, &computer, true, runs.runs[Runs::kDriveV]);
        model.SetDiagnosis (catalog, runs.Compare());

        //  The cause isn't determined, so the heading is the check's, and the
        //  one next step is the diagnosis's.
        Assert::AreEqual (std::wstring (L"Read/write test has a warning"), model.GetVerdict().heading);
        Assert::IsTrue (model.GetVerdict().health == DriveHealth::Warning);
        Assert::AreEqual (std::wstring (L"1 of 560 sectors failed, on track 5."), model.GetVerdict().findingText);
        Assert::AreEqual (std::wstring (L"Clean the head, then run the read/write test on a second scratch disk."), model.GetVerdict().adviceText);
        Assert::IsTrue (model.GetTiles()[2].nextText.find (DriveCheckReasons::kOtherDisk) == std::wstring::npos, L"the tile doesn't have a second next step");

        runs.Add (Runs::kDriveV, Runs::kDiskB, { { 9, 2 } }, FailureCause::Drive);
        model.Set (drive, &computer, true, runs.runs[Runs::kDriveV]);
        model.SetDiagnosis (catalog, runs.Compare());

        Assert::AreEqual (std::wstring (L"This drive is probably bad"), model.GetVerdict().heading);
        Assert::IsTrue (model.GetVerdict().health == DriveHealth::Bad);
        Assert::IsTrue (model.GetVerdict().adviceText.starts_with (L"To confirm, run the read/write test on "));

        runs.Add (Runs::kDriveW, Runs::kDiskA);
        runs.Add (Runs::kDriveW, Runs::kDiskB);
        model.Set (drive, &computer, true, runs.runs[Runs::kDriveV]);
        model.SetDiagnosis (catalog, runs.Compare());

        Assert::AreEqual (std::wstring (L"This drive is bad"), model.GetVerdict().heading);
        Assert::IsTrue (model.GetVerdict().findingText.starts_with (L"2 disks failed in this drive and passed in another drive.\n"));
        Assert::AreEqual (TextEncoding::Utf8ToWide (DiskDiagnosisText::kRepairText), model.GetVerdict().adviceText, L"no other disk or drive is suggested");
        Assert::IsTrue (model.GetTiles()[2].nextText.find (DriveCheckReasons::kOtherDisk) == std::wstring::npos);

        badDisk.Add (Runs::kDriveV, Runs::kDiskA, { { 17, 4 } });
        badDisk.Add (Runs::kDriveV, Runs::kDiskB);
        badDisk.Add (Runs::kDriveV, Runs::kDiskA, { { 17, 4 } });
        model.Set (drive, &computer, true, {});
        model.SetDiagnosis (catalog, badDisk.Compare());

        Assert::AreEqual (std::wstring (L"Not tested yet"), model.GetVerdict().heading, L"the disk is bad, not the drive");
        Assert::IsTrue (model.GetVerdict().adviceText.empty());
    }


    TEST_METHOD (Verdict_OfADriveWithNoRuns_HasBothStepsAndTheSuiteIsPrimary)
    {
        DrivePageModel  model;
        Drive           drive    = MakeDrive (DriveKind::DiskII, true);
        Computer        computer = MakeComputer();



        model.Set (drive, &computer, true, {});

        Assert::AreEqual ((size_t) 2, model.GetVerdict().steps.size());
        Assert::AreEqual (std::wstring (L"Full suite: not run yet"), model.GetVerdict().steps[0].text);
        Assert::AreEqual (std::wstring (L"Run full suite"), model.GetVerdict().steps[0].buttonText);
        Assert::IsTrue  (model.GetVerdict().steps[0].action == DriveAction::FullSuite);
        Assert::IsTrue  (model.GetVerdict().steps[0].isPrimary);
        Assert::IsTrue  (model.GetVerdict().steps[0].isEnabled);
        Assert::AreEqual (std::wstring (L"Alignment or cross-check: not run yet"), model.GetVerdict().steps[1].text);
        Assert::AreEqual (std::wstring (L"Run alignment test"), model.GetVerdict().steps[1].buttonText);
        Assert::IsTrue  (model.GetVerdict().steps[1].action == DriveAction::Alignment);
        Assert::IsFalse (model.GetVerdict().steps[1].isPrimary);
        Assert::AreEqual (std::wstring (L"To verify this drive, pass the full suite and either the alignment test or a cross-check. The full suite ends with the alignment test."),
                          model.GetVerdict().verifyText);

        model.Set (drive, &computer, true, {}, DriveRunState::SuiteHere);

        Assert::AreEqual (std::wstring (L"Show running suite"), model.GetVerdict().steps[0].buttonText);
        Assert::IsTrue  (model.GetVerdict().steps[0].isEnabled);
        Assert::IsFalse (model.GetVerdict().steps[1].isEnabled, L"no test starts during the suite");

        model.Set (drive, &computer, false, {});

        Assert::IsFalse (model.GetVerdict().steps[0].isEnabled, L"the computer isn't connected");

        drive.kind = DriveKind::Unidisk35;
        model.Set (drive, &computer, true, {});

        Assert::IsTrue (model.GetVerdict().heading.empty(), L"a drive with no tests has no verdict");
        Assert::IsTrue (model.GetVerdict().steps.empty());
    }


    TEST_METHOD (Tiles_OfChecksWithNoResult_HaveARunButtonAndTheDiskTheyNeed)
    {
        DrivePageModel  model;
        Drive           drive    = MakeDrive (DriveKind::DiskII, true);
        Computer        computer = MakeComputer();



        model.Set (drive, &computer, true, {});

        for (const DriveCheckTile & tile : model.GetTiles())
        {
            Assert::IsTrue  (tile.hasRun);
            Assert::IsFalse (tile.hasRetest);
            Assert::IsTrue  (tile.canRetest);
            Assert::AreEqual (DrivePageModel::IsErasing (tile.check), !tile.noteText.empty(), L"a test that erases has the note");
            Assert::IsFalse (model.HasResult (tile.check));
        }

        Assert::AreEqual (std::wstring (L"Not run yet. Use any formatted disk."), model.GetTiles()[0].reasonText);
        Assert::AreEqual (std::wstring (L"Not run yet."),                           model.GetTiles()[1].reasonText);
        Assert::AreEqual (std::wstring (L"Not run yet. Use a commercial disk."),  model.GetTiles()[3].reasonText);
        Assert::AreEqual (std::wstring (L"Alignment test"),  DrivePageModel::GetRunTitle (DriveCheck::Alignment));
        Assert::AreEqual (std::wstring (L"Read/write test"), DrivePageModel::GetRunTitle (DriveCheck::ReadWrite));

        model.Set (drive, &computer, false, {});

        Assert::IsFalse (model.GetTiles()[3].canRetest, L"the computer isn't connected");
    }



    TEST_METHOD (IsTestable_IsFalseForADriveTheTestsCannotReach)
    {
        Assert::IsTrue (DrivePageModel::IsTestable (DriveKind::DiskII));
        Assert::IsTrue (DrivePageModel::IsTestable (DriveKind::Apple525));
        Assert::IsTrue (DrivePageModel::IsTestable (DriveKind::BuiltIn525));
        Assert::IsFalse (DrivePageModel::IsTestable (DriveKind::Unidisk35));
        Assert::IsFalse (DrivePageModel::IsTestable (DriveKind::Apple35));
    }



    //  A result that isn't good has a Retest button, which is disabled while the
    //  drive can't be tested, and a note when the test erases the disk.
    TEST_METHOD (Set_AFailedVerify_HasTheReasonAndARetestOnItsTile)
    {
        using Runs = DiskRunFixtures;

        DrivePageModel  model;
        Runs            runs;
        Drive           drive    = MakeDrive (DriveKind::DiskII, true);
        Computer        computer = MakeComputer();



        drive.id = Runs::kDriveV;
        runs.Add (Runs::kDriveV, Runs::kDiskA, { { 5, 1 }, { 6, 2 } });
        model.Set (drive, &computer, true, runs.runs[Runs::kDriveV]);

        Assert::AreEqual (L"Warning, " + DriveTestTreeModel::GetLastTestText (runs.runs[Runs::kDriveV]), model.GetTiles()[2].statusText);
        Assert::AreEqual (std::wstring (L"2 of 560 sectors failed, on tracks 5 to 6."), model.GetTiles()[2].reasonText);

        //  Every finding is on the tile, so it has no tip.
        Assert::IsTrue   (model.GetTiles()[2].tipText.empty());
        //  The check's next step is in the verdict, with its finding.
        Assert::IsTrue   (model.GetTiles()[2].nextText.find (DriveCheckReasons::kOtherDisk) == std::wstring::npos);
        Assert::AreEqual (std::wstring (DriveCheckReasons::kOtherDisk), model.GetVerdict().adviceText);
        Assert::AreEqual (std::wstring (L"2 of 560 sectors failed, on tracks 5 to 6."), model.GetVerdict().findingText);
        Assert::AreEqual (std::wstring (L"Read/write test has a warning"), model.GetVerdict().heading);
        Assert::AreEqual (std::wstring (L"Erases the disk in the drive"), model.GetTiles()[2].noteText);
        Assert::IsTrue  (model.GetTiles()[2].hasHistory);
        Assert::IsTrue  (model.GetTiles()[2].hasRetest);
        Assert::IsTrue  (model.GetTiles()[2].canRetest);
        Assert::IsFalse (model.GetTiles()[0].hasRetest, L"an untested check");
        Assert::IsTrue  (model.GetTiles()[0].hasRun);
        Assert::IsFalse (model.GetTiles()[0].hasHistory);

        for (DriveRunState state : { DriveRunState::Busy, DriveRunState::TestHere, DriveRunState::SuiteHere })
        {
            model.Set (drive, &computer, true, runs.runs[Runs::kDriveV], state);

            Assert::IsTrue  (model.GetTiles()[2].hasRetest);
            Assert::IsFalse (model.GetTiles()[2].canRetest);
        }

        model.Set (drive, &computer, false, runs.runs[Runs::kDriveV]);

        Assert::IsFalse (model.GetTiles()[2].canRetest, L"the computer isn't connected");
    }



    TEST_METHOD (Set_AGoodVerify_HasItsTracksAndNoTip)
    {
        using Runs = DiskRunFixtures;

        DrivePageModel  model;
        Runs            runs;
        Drive           drive    = MakeDrive (DriveKind::DiskII, true);
        Computer        computer = MakeComputer();



        drive.id = Runs::kDriveV;
        runs.Add (Runs::kDriveV, Runs::kDiskA);
        model.Set (drive, &computer, true, runs.runs[Runs::kDriveV]);

        Assert::AreEqual (L"Good, " + DriveTestTreeModel::GetLastTestText (runs.runs[Runs::kDriveV]), model.GetTiles()[2].statusText);
        Assert::IsTrue   (model.GetTiles()[2].graph.kind == DriveGraphKind::Tracks);
        Assert::AreEqual (std::wstring (L"All 560 sectors passed."), model.GetTiles()[2].reasonText);
        Assert::IsTrue   (model.GetTiles()[2].tipText.empty(), L"the finding is on the tile");
        Assert::IsTrue   (model.GetTiles()[2].nextText.empty());
        Assert::IsTrue   (model.GetTiles()[2].noteText.empty());
        Assert::IsFalse  (model.GetTiles()[2].hasRetest);
    }



    TEST_METHOD (GetRetestText_HasTheDiskThatTheCheckNeeds)
    {
        Assert::AreEqual (std::wstring (L"Put an original commercial disk in the \"Apple 5.25\" drive, then choose Start.\n\nThe test only reads the disk."),
                          DrivePageModel::GetRetestText (DriveCheck::Alignment, L"Apple 5.25"));
        Assert::AreEqual (std::wstring (L"Put any formatted disk in the \"Apple 5.25\" drive, then choose Start.\n\nThe test only reads the disk."),
                          DrivePageModel::GetRetestText (DriveCheck::Speed, L"Apple 5.25"));

        for (DriveCheck check : { DriveCheck::Stepper, DriveCheck::ReadWrite })
        {
            Assert::AreEqual (std::wstring (L"Put a scratch disk in the \"Apple 5.25\" drive, then choose Start.\n\nThe test erases the disk."),
                              DrivePageModel::GetRetestText (check, L"Apple 5.25"));
        }
    }



    TEST_METHOD (Set_MarksTheTestsThatEraseTheDisk)
    {
        DrivePageModel         model;
        Computer               computer = MakeComputer();
        std::set<DriveAction>  erasing  = { DriveAction::FullSuite, DriveAction::QuickSuite, DriveAction::ReadWrite, DriveAction::Stepper, DriveAction::SurfaceTest };



        model.Set (MakeDrive (DriveKind::DiskII, true), &computer, true, {});

        for (const DriveActionButton & each : model.GetButtons())
        {
            Assert::AreEqual (erasing.contains (each.action), each.isErasing, each.label.c_str());
        }
    }
};
