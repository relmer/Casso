#include "Pch.h"

#include "../HResultAssert.h"
#include "../CassoLink/Diagnostics/FakeRecoveryLink.h"
#include "DriveTestPagesFixture.h"
#include "DriveTestWalkAsserts.h"
#include "ExplorerWindowPartsRig.h"
#include "FakeDriveTestHost.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoExplorer/Window/DiskImageSaver.h"
#include "CassoExplorer/Window/RecoveryScanPage.h"
#include "CassoExplorer/Window/RunPage.h"
#include "Devices/Disk/IDiskImage.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanPageTests
//
//  The recovery scan's page with no window: its walk in each state, the picture
//  of the classes, the note for a drive that isn't verified, the image, and the
//  saved run's page.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RecoveryScanPageTests)
{
public:

    static constexpr RECT  kContent = { 0, 0, 900, 700 };


    static RecoveryScanPage::DriveRef  MakeDrive()
    {
        RecoveryScanPage::DriveRef  drive;



        drive.id           = "d1";
        drive.link         = "Home";
        drive.drive.number = 1;
        drive.drive.slot   = 6;
        drive.drive.label  = L"Built-in";

        return drive;
    }


    //  A disk with one sector that a retry reads, and one whose captures are
    //  combined.
    static void  RunScan (RecoveryScanPage & page, FakeRecoveryLink & link)
    {
        page.GetRun().Start();
        AssertSucceeded (page.GetRun().RunScan (link));
        page.Refresh();
        page.ApplyPending();
        page.Layout (kContent);
    }


    static void  PressStop (RunPage & page, const std::wstring & label)
    {
        DxuiButton    * button = nullptr;
        DxuiKeyEvent    tab;



        tab.kind = DxuiKeyEventKind::Down;
        tab.vk   = VK_TAB;

        page.ClearFocus();
        page.HandleFocusEntered (true);

        for (int step = 0; step < 20 && button == nullptr; step++)
        {
            button = dynamic_cast<DxuiButton *> (page.GetFocusedControl());
            button = button != nullptr && button->GetAccessibleName() == label ? button : nullptr;

            if (button == nullptr && !page.HandleTabKey (tab))
            {
                break;
            }
        }

        Assert::IsNotNull (button, (L"no button " + label).c_str());
        button->Click();
    }


    TEST_METHOD (Walk_EachState_VisitsEveryControl)
    {
        ExplorerWindowPartsRig                rig;
        FakeDriveTestHost                     host;
        std::unique_ptr<RecoveryScanPage>     owner = std::make_unique<RecoveryScanPage> (rig.parts->context, host);
        RecoveryScanPage                    & page  = *owner;
        FakeRecoveryLink                      link;
        int                                   ended = 0;



        page.SetOnRunEnded ([&ended] (const std::string &, RecoveryScanRun &) { ended++; return std::string ("r1"); });
        page.Create();
        page.Open   (MakeDrive());
        page.Layout (kContent);
        DriveTestWalkAsserts::AssertPageWalk   (page, L"Recovery scan setup");
        DriveTestWalkAsserts::AssertWindowWalk (page, true, false, L"Recovery scan setup");

        page.GetRun().Start();
        page.Refresh();
        page.ApplyPending();
        page.Layout (kContent);
        Assert::IsTrue (page.IsRunning());
        DriveTestWalkAsserts::AssertPageWalk (page, L"Recovery scan running");

        AssertSucceeded (page.GetRun().RunScan (link));
        page.Refresh();
        page.Refresh();
        page.ApplyPending();
        page.Layout (kContent);
        Assert::AreEqual (1, ended);
        DriveTestWalkAsserts::AssertPageWalk   (page, L"Recovery scan ended");
        DriveTestWalkAsserts::AssertWindowWalk (page, true, false, L"Recovery scan ended");
    }


    TEST_METHOD (BadSector_IsMarked_AndTheImageCanBeSaved)
    {
        ExplorerWindowPartsRig                rig;
        FakeDriveTestHost                     host;
        std::unique_ptr<RecoveryScanPage>     owner = std::make_unique<RecoveryScanPage> (rig.parts->context, host);
        RecoveryScanPage                    & page  = *owner;
        FakeRecoveryLink                      link;
        std::vector<Byte>                     image;



        link.isSameEdit          = true;
        link.failures[{ 28, 3 }] = FakeRecoveryLink::kNeverReads;

        page.Create();
        page.Open (MakeDrive());
        RunScan (page, link);

        Assert::AreEqual (1, page.GetRun().GetData().GetCounts().unreadable);
        Assert::IsTrue (page.GetView().GetPicture (0)->GetCells()[28 * 16 + 3].mark == DiskPictureMark::Bad);
        Assert::IsTrue (page.GetView().GetPicture (0)->GetCells()[28 * 16 + 4].mark == DiskPictureMark::Good);
        Assert::IsNotNull (page.GetView().GetFiles(), L"the unreadable sector is listed");
        Assert::IsTrue (page.GetRun().CanSave());
        AssertSucceeded (page.GetRun().BuildImage (DiskFormat::Dsk, image));
        Assert::AreEqual<size_t> (143360, image.size());
    }


    TEST_METHOD (MakeScanCells_EachClass_HasItsMark)
    {
        RecoveryScanData       data;
        RecoveryProgress       progress { RecoveryPhase::Capturing, 0, 0, 2, 50 };
        DiskPicture::CellList  cells;



        data.classes[1] = SectorClass::ReadOnce;
        data.classes[2] = SectorClass::Good;
        data.classes[3] = SectorClass::Recovered;
        data.classes[4] = SectorClass::Reconstructed;
        data.classes[5] = SectorClass::Unreadable;

        cells = ReadTestView::MakeScanCells (data, &progress);

        Assert::IsTrue (cells[0].mark == DiskPictureMark::Empty);
        Assert::IsTrue (cells[1].mark == DiskPictureMark::Good);
        Assert::IsTrue (cells[2].mark == DiskPictureMark::Good && cells[2].isFresh);
        Assert::IsTrue (cells[3].mark == DiskPictureMark::Recovered);
        Assert::IsTrue (cells[4].mark == DiskPictureMark::Weak);
        Assert::IsTrue (cells[5].mark == DiskPictureMark::Bad && cells[5].isRetried);
    }


    TEST_METHOD (SavedRun_OpensWithThePicture)
    {
        DriveTestPagesFixture     fixture;
        FakeDriveTestHost         host;
        RunPage                   page (host, fixture.services);
        RecoveryScanRun           run;
        FakeRecoveryLink          link;
        DiagnosticRun             saved;
        ReadTestDrives::DriveRef  drive;
        std::string               driveId;
        std::string               shown;
        std::vector<Byte>         image;



        Assert::IsTrue (ReadTestDrives::TryFind (fixture.store.GetCatalog(), fixture.connections, fixture.FindDriveAt (DrivePositionKind::Slot, 1), drive));

        link.isSameEdit          = true;
        link.failures[{ 28, 3 }] = FakeRecoveryLink::kNeverReads;

        run.SetDrive (drive.drive);
        run.Start();
        AssertSucceeded (run.RunScan (link));
        Assert::IsTrue (run.Refresh());
        AssertSucceeded (run.BuildRun (fixture.kNow, saved));
        AssertSucceeded (fixture.recorder.RecordRun (fixture.kLink, 1, saved, driveId));
        fixture.runs[driveId] = { saved };

        page.Create();
        page.Open   (driveId, saved.id);
        page.Layout (kContent);
        DriveTestWalkAsserts::AssertPageWalk (page, L"Saved recovery scan");
        Assert::IsTrue (DriveTestTreeModel::GetRunHealth (saved) == DriveHealth::Bad);
        Assert::IsTrue (RunPageModel::GetTitleText (saved).starts_with (L"Recovery scan, "));

        fixture.services.saveImage = [&] (const std::string & runId, const DriveTestServices::BuildImageFn & build, const ReadCounts & counts)
        {
            Assert::AreEqual (saved.id, runId);
            Assert::AreEqual (1, counts.unreadable);
            AssertSucceeded  (build (DiskFormat::Dsk, image));

            fixture.runs[driveId][0].imagePath = "C:\\Images\\Saved.dsk";
        };
        fixture.services.showImage = [&] (const std::string & path) { shown = path; };

        PressStop (page, DiskImageSaver::kButtonText);
        Assert::AreEqual<size_t> (NibbleFormat::kImageByteSize, image.size());

        page.ApplyPending();
        page.Layout (kContent);
        PressStop (page, L"Show \"Saved.dsk\" in its folder");
        Assert::AreEqual<std::string> ("C:\\Images\\Saved.dsk", shown);
    }
};
