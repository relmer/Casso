#include "Pch.h"

#include "../CassoLink/Diagnostics/DiskRunFixtures.h"
#include "CassoExplorer/Model/DrivePageModel.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"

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
        Assert::AreEqual (std::wstring (L"Format and verify"), model.GetTiles()[2].name);
        Assert::AreEqual (std::wstring (L"Alignment"),         model.GetTiles()[3].name);

        for (const DriveCheckTile & tile : model.GetTiles())
        {
            Assert::IsTrue (DriveHealth::Untested == tile.health);
            Assert::AreEqual (std::wstring (L"Untested"), tile.detailText);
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
        Assert::AreEqual (std::wstring (L"Speed"),             model.GetButtons()[2].label);
        Assert::AreEqual (std::wstring (L"Format and verify"), model.GetButtons()[3].label);
        Assert::AreEqual (std::wstring (L"Stepper test"),      model.GetButtons()[4].label);
        Assert::AreEqual (std::wstring (L"Alignment test"),    model.GetButtons()[5].label);
        Assert::AreEqual (std::wstring (L"Capture a track"),   model.GetButtons()[6].label);
        Assert::AreEqual (std::wstring (L"Read test"),         model.GetButtons()[7].label);
        Assert::AreEqual (std::wstring (L"Recovery scan"),     model.GetButtons()[8].label);
        Assert::AreEqual (std::wstring (L"Surface test"),      model.GetButtons()[9].label);
        Assert::IsTrue (model.GetButtons()[9].isDiskTest);
        Assert::IsFalse (model.GetButtons()[6].isDiskTest);
        Assert::IsTrue (model.GetButtons()[7].isDiskTest);
        Assert::IsTrue (model.GetButtons()[8].isDiskTest);
        Assert::AreEqual (std::wstring (L"Test a disk"),       DrivePageModel::GetDiskTestsHeadingText());
        Assert::IsTrue (IsEnabled (model, DriveAction::Stepper));
        Assert::IsTrue (IsEnabled (model, DriveAction::Alignment));
        Assert::AreEqual (std::wstring (L"Single tests"),      DrivePageModel::GetSingleTestsHeadingText());
        Assert::IsTrue (IsEnabled (model, DriveAction::Speed));
        Assert::IsTrue (IsEnabled (model, DriveAction::FormatAndVerify));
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

        Assert::IsTrue (model.GetDiagnosisText().empty(), L"no runs");

        runs.Add (Runs::kDriveV, Runs::kDiskA, { { 5, 1 } }, FailureCause::Drive);
        model.SetDiagnosis (catalog, runs.Compare());

        Assert::AreEqual (std::wstring (L"Cause not determined.\nClean the head, then run format and verify on a second scratch disk."), model.GetDiagnosisText());

        runs.Add (Runs::kDriveV, Runs::kDiskB, { { 9, 2 } }, FailureCause::Drive);
        model.SetDiagnosis (catalog, runs.Compare());

        Assert::IsTrue (model.GetDiagnosisText().starts_with (L"This drive is likely bad.\nTo confirm, run format and verify on "));

        badDisk.Add (Runs::kDriveV, Runs::kDiskA, { { 17, 4 } });
        badDisk.Add (Runs::kDriveV, Runs::kDiskB);
        badDisk.Add (Runs::kDriveV, Runs::kDiskA, { { 17, 4 } });
        model.SetDiagnosis (catalog, badDisk.Compare());

        Assert::IsTrue (model.GetDiagnosisText().empty(), L"the disk is bad, not the drive");
    }



    TEST_METHOD (SetCheckHealth_ChangesOneTile)
    {
        DrivePageModel  model;
        Computer        computer = MakeComputer();



        model.Set (MakeDrive (DriveKind::DiskII, true), &computer, true, {});
        model.SetCheckHealth (DriveCheck::Stepper, DriveHealth::Good);
        model.SetVerified (true);

        Assert::IsTrue (DriveHealth::Untested == model.GetTiles()[0].health);
        Assert::IsTrue (DriveHealth::Good == model.GetTiles()[1].health);
        Assert::AreEqual (std::wstring (L"Good"), model.GetTiles()[1].detailText);
        Assert::IsTrue (DriveBadgeKind::Success == model.GetHeader().badgeKind);
        Assert::AreEqual (std::wstring (L"Verified"), model.GetVerifiedText());
    }



    TEST_METHOD (IsTestable_IsFalseForADriveTheTestsCannotReach)
    {
        Assert::IsTrue (DrivePageModel::IsTestable (DriveKind::DiskII));
        Assert::IsTrue (DrivePageModel::IsTestable (DriveKind::Apple525));
        Assert::IsTrue (DrivePageModel::IsTestable (DriveKind::BuiltIn525));
        Assert::IsFalse (DrivePageModel::IsTestable (DriveKind::Unidisk35));
        Assert::IsFalse (DrivePageModel::IsTestable (DriveKind::Apple35));
    }



    TEST_METHOD (GetTileDetailText_IsTheHealthWord)
    {
        Assert::AreEqual (std::wstring (L"Good"), DrivePageModel::GetTileDetailText (DriveHealth::Good));
        Assert::AreEqual (std::wstring (L"Bad"),  DrivePageModel::GetTileDetailText (DriveHealth::Bad));
    }
};
