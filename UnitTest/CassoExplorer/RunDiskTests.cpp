#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../CassoLink/Diagnostics/DiskRunFixtures.h"
#include "DriveTestPagesFixture.h"
#include "DriveTestWalkAsserts.h"
#include "FakeDriveTestHost.h"
#include "CassoExplorer/Model/RunDiskModel.h"
#include "CassoExplorer/Window/RunPage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RunDiskTests
//
//  The disk on a saved run's page: its label, the reference mark, the
//  verdicts, and the run to do next, as data and from the keyboard.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RunDiskTests)
{
public:

    using Runs   = DiskRunFixtures;
    using Places = std::vector<DiskRunFixtures::Place>;

    static constexpr const char  * kV       = Runs::kDriveV;
    static constexpr const char  * kW       = Runs::kDriveW;
    static constexpr const char  * kA       = Runs::kDiskA;
    static constexpr const char  * kB       = Runs::kDiskB;
    static constexpr RECT          kContent = { 0, 0, 900, 700 };


    static DiagnosticCatalogData  MakeCatalog()
    {
        DiagnosticCatalogData  catalog;



        catalog.disks.push_back ({ kA, "Scratch disk 1", false });
        catalog.disks.push_back ({ kB, "Scratch disk 2", true });

        return catalog;
    }


    static RunDiskModel  MakeModel (const Runs & runs, const std::string & driveId, size_t index)
    {
        RunDiskModel  model;



        model.Set (MakeCatalog(), runs.runs.at (driveId)[index], runs.Compare());

        return model;
    }


    //  A page of the fixture's drive with runs that failed on disk A at one
    //  place, then passed on disk B.
    struct PageRig
    {
        DriveTestPagesFixture     fixture;
        FakeDriveTestHost         host;
        RunPage                   page { host, fixture.services };
        Runs                      runs;
        std::vector<std::string>  opened;


        PageRig()
        {
            fixture.driveId             = fixture.FindDriveAt (DrivePositionKind::Slot, 1);
            fixture.services.openVerify = [this] (const std::string & driveId) { opened.push_back (driveId); };

            AssertSucceeded (fixture.store.AddDisk (kA, "Scratch disk 1", false));
            AssertSucceeded (fixture.store.AddDisk (kB, "Scratch disk 2", true));

            page.Create();
        }


        void  Open (size_t index)
        {
            fixture.runs = runs.runs;

            page.Open (fixture.driveId, fixture.runs[fixture.driveId][index].id);
            page.Layout (kContent);
        }


        //  Tab until the focus is on a control of type T.
        template <typename T>
        T *  TabTo()
        {
            std::vector<const IDxuiControl *>  stops;
            T                                * found = nullptr;
            DxuiKeyEvent                       tab   = DriveTestWalkAsserts::MakeTab (false);



            page.ClearFocus();
            page.HandleFocusEntered (true);

            for (size_t step = 0; step < DriveTestWalkAsserts::kMaxStops && found == nullptr; step++)
            {
                found = dynamic_cast<T *> (page.GetFocusedControl());

                if (found == nullptr && !page.HandleTabKey (tab))
                {
                    break;
                }
            }

            return found;
        }


        void  Press (WPARAM vk)
        {
            DxuiKeyEvent  key;



            key.vk = vk;

            Assert::IsTrue (page.HandleKey (key), L"the key is used");
        }


        void  Type (const std::wstring & text)
        {
            for (wchar_t ch : text)
            {
                DxuiKeyEvent  key;



                key.kind = DxuiKeyEventKind::Char;
                key.vk   = ch;

                page.HandleKey (key);
            }
        }
    };


    TEST_METHOD (FailedRun_RequestsASecondDisk_WithAButton)
    {
        Runs          runs;
        RunDiskModel  model;



        runs.Add (kV, kA, { { 17, 4 } });

        model = MakeModel (runs, kV, 0);

        Assert::AreEqual (std::wstring (L"Scratch disk 1"), model.GetLabel());
        Assert::IsTrue   (model.GetVerdictText().empty(), L"the cause is in the run's findings");
        Assert::AreEqual (std::wstring (L"Clean the head, then run the read/write test on a second scratch disk."), model.GetRequestText());
        Assert::IsTrue   (model.HasRerun(), L"the button");
        Assert::AreEqual (std::wstring (L"Tested on Scratch disk 1.\nClean the head, then run the read/write test on a second scratch disk."), model.GetSummaryText());
    }


    //  The second disk's run is the evidence, so its page has the verdict on
    //  the first disk, and so has the first run's.
    TEST_METHOD (SecondDisksRun_HasTheVerdict_AndTheConfirmingRun)
    {
        Runs  runs;



        runs.Add (kV, kA, { { 17, 4 } });
        runs.Add (kV, kB);

        for (size_t index = 0; index < 2; index++)
        {
            RunDiskModel  model = MakeModel (runs, kV, index);



            Assert::AreEqual (std::wstring (L"Scratch disk 1 is probably bad."), model.GetVerdictText());
            Assert::AreEqual (std::wstring (L"To confirm, run the read/write test on Scratch disk 1 again."), model.GetRequestText());
            Assert::IsTrue   (model.HasRerun(), L"the button");
        }

        Assert::IsTrue (MakeModel (runs, kV, 1).IsReference(), L"the second disk is the reference disk");

        runs.Add (kV, kA, { { 17, 9 } });

        Assert::AreEqual (std::wstring (L"Scratch disk 1 is bad."), MakeModel (runs, kV, 2).GetVerdictText());
        Assert::IsTrue   (MakeModel (runs, kV, 2).GetRequestText().empty(), L"nothing to confirm");
        Assert::IsFalse  (MakeModel (runs, kV, 2).HasRerun());
    }


    TEST_METHOD (LikelyBadDrive_RequestsAnotherDrive_WithNoButton)
    {
        Runs          runs;
        RunDiskModel  model;



        runs.Add (kV, kA, { { 5, 1 } }, FailureCause::Drive);
        runs.Add (kV, kB, { { 9, 2 } }, FailureCause::Drive);

        model = MakeModel (runs, kV, 1);

        Assert::AreEqual (std::wstring (L"This drive is probably bad."), model.GetVerdictText());
        Assert::AreEqual (std::wstring (L"To confirm, run the read/write test on Scratch disk 2 or Scratch disk 1 in another drive."), model.GetRequestText());
        Assert::IsFalse  (model.HasRerun(), L"this drive can't run it");
    }


    TEST_METHOD (SameDiskPassesNext_IsOffCenter)
    {
        Runs  runs;



        runs.Add (kV, kA, { { 17, 4 } });
        runs.Add (kV, kA);

        Assert::AreEqual (std::wstring (L"Likely cause: the disk sat off center. The errors cleared after it was put back."), MakeModel (runs, kV, 1).GetVerdictText());
        Assert::IsFalse  (MakeModel (runs, kV, 1).HasRerun());
    }


    TEST_METHOD (PassedRun_HasTheDisk_AndNoDiagnosis)
    {
        Runs  runs;



        runs.Add (kV, kA);

        Assert::IsTrue  (MakeModel (runs, kV, 0).HasDisk());
        Assert::IsFalse (MakeModel (runs, kV, 0).HasDiagnosis());
    }


    //  A run from before runs had a disk has the request, and no disk.
    TEST_METHOD (RunWithNoDisk_HasOnlyTheRequest)
    {
        Runs          runs;
        RunDiskModel  model;



        runs.Add (kV, "", { { 17, 4 } });
        runs.Add (kV, "");

        model = MakeModel (runs, kV, 0);

        Assert::IsFalse (model.HasDisk());
        Assert::IsTrue  (model.HasDiagnosis(), L"the request");
        Assert::IsTrue  (model.HasRerun(), L"the request's button");
        Assert::IsTrue  (MakeModel (runs, kV, 1).IsEmpty(), L"a run that passed");
    }


    TEST_METHOD (Page_EveryDiskControl_IsAStop)
    {
        PageRig                            rig;
        std::vector<const IDxuiControl *>  stops;



        rig.runs.Add (rig.fixture.driveId, kA, { { 17, 4 } });
        rig.runs.Add (rig.fixture.driveId, kB);
        rig.Open (1);

        DriveTestWalkAsserts::AssertPageWalk (rig.page, L"Run on a disk");
        DriveTestWalkAsserts::WalkPage (rig.page, DriveTestWalkAsserts::kMaxStops, true, stops);

        Assert::AreEqual<size_t> (6, stops.size(), L"the link, the label, the check box, the choice of the disk, the button, and the sectors");
    }


    TEST_METHOD (Page_TypedLabel_IsSavedWithEnter_AndIsInTheVerdict)
    {
        PageRig          rig;
        DxuiTextInput  * field = nullptr;



        rig.runs.Add (rig.fixture.driveId, kA, { { 17, 4 } });
        rig.runs.Add (rig.fixture.driveId, kB);
        rig.Open (0);

        field = rig.TabTo<DxuiTextInput>();

        Assert::IsNotNull (field, L"the label's field");
        Assert::AreEqual (std::wstring (L"Scratch disk 1"), field->GetText());

        rig.Press (VK_END);
        rig.Type (L" red");
        rig.Press (VK_RETURN);

        Assert::AreEqual (std::string ("Scratch disk 1 red"), rig.fixture.store.FindDisk (kA)->label, L"the saved label");
        Assert::AreEqual (std::wstring (L"Scratch disk 1 red is probably bad."), rig.page.GetDiskModel().GetVerdictText());
        Assert::IsTrue (rig.page.GetFocusedControl() == field, L"the focus stays in the field");
    }


    TEST_METHOD (Page_ReferenceCheckBox_MarksOnlyThisDisk)
    {
        PageRig  rig;



        rig.runs.Add (rig.fixture.driveId, kA, { { 17, 4 } });
        rig.Open (0);

        Assert::IsNotNull (rig.TabTo<DxuiCheckbox>(), L"the check box");

        rig.Press (VK_SPACE);

        Assert::IsTrue  (rig.fixture.store.FindDisk (kA)->isReference, L"this disk");
        Assert::IsFalse (rig.fixture.store.FindDisk (kB)->isReference, L"the earlier reference disk");

        rig.Press (VK_SPACE);

        Assert::IsFalse (rig.fixture.store.FindDisk (kA)->isReference, L"the mark removed");
    }


    TEST_METHOD (Page_TestButton_OpensTheVerifyOfTheDrive_OnlyWhileConnected)
    {
        PageRig                            rig;
        std::vector<const IDxuiControl *>  stops;



        rig.runs.Add (rig.fixture.driveId, "", { { 17, 4 } });
        rig.Open (0);

        rig.page.ClearFocus();
        rig.page.HandleFocusEntered (true);
        rig.page.HandleTabKey (DriveTestWalkAsserts::MakeTab (false));
        rig.page.HandleTabKey (DriveTestWalkAsserts::MakeTab (false));
        rig.Press (VK_RETURN);

        Assert::IsTrue (rig.opened == std::vector<std::string> { rig.fixture.driveId }, L"the drive's test page");

        rig.fixture.Disconnect();
        rig.page.UpdateState();

        DriveTestWalkAsserts::WalkPage (rig.page, DriveTestWalkAsserts::kMaxStops, true, stops);

        Assert::AreEqual<size_t> (3, stops.size(), L"the link, the choice of the disk, and the sectors, with the button disabled");
    }


    TEST_METHOD (TestPage_Diagnosis_IsInTheVerifysSummary_UntilTheNextTest)
    {
        DriveTestPageModel  model = DriveRunFixtures::MakeVerify (DriveRunFixtures::End::Complete);



        model.SetDiagnosisText (L"Tested on Scratch disk 1.", false);

        Assert::IsTrue (model.GetVerifySummaryText().ends_with (L"\nTested on Scratch disk 1."), L"after the findings");

        model.StartVerify();

        Assert::IsTrue (model.GetVerifySummaryText().find (L"Tested on") == std::wstring::npos, L"a new run");
    }
};
