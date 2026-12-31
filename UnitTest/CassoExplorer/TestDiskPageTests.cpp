#include "Pch.h"

#include "../HResultAssert.h"
#include "../CassoLink/Diagnostics/FakeRecoveryLink.h"
#include "DriveTestPagesFixture.h"
#include "DriveTestWalkAsserts.h"
#include "ExplorerWindowPartsRig.h"
#include "FakeDriveTestHost.h"
#include "CassoExplorer/Model/DiskAssignment.h"
#include "CassoExplorer/Model/DiskTreeNodes.h"
#include "CassoExplorer/Model/ReadTestDrives.h"
#include "CassoExplorer/Window/DiskChooser.h"
#include "CassoExplorer/Window/ReadTestPage.h"
#include "CassoExplorer/Window/RunPage.h"
#include "CassoExplorer/Window/TestDiskPage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskPageTests
//
//  The page of a disk and the choice of a saved run's disk, with no window: the
//  walk, the read test it opens, and the disk that a run is changed to.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (TestDiskPageTests)
{
public:

    static constexpr RECT          kContent = { 0, 0, 900, 700 };
    static constexpr const char  * kDisk    = "0102030405060708090A0B0C0D0E0F10";


    //  A fixture with saved read tests, and the services that change a disk.
    struct Rig
    {
        DriveTestPagesFixture                             fixture;
        FakeDriveTestHost                                 host;
        std::vector<std::pair<std::string, std::string>>  opened;

        Rig()
        {
            fixture.services.setDisk = [this] (const std::vector<std::string> & runIds, const DiskChoice & choice)
            {
                std::string  diskId;
                HRESULT      hr = DiskAssignment::ApplyAll (fixture.store, fixture.runs, runIds, choice, diskId);



                Reload();

                return SUCCEEDED (hr);
            };

            fixture.services.chooseDisk   = [this] (const std::vector<std::string> & runIds) { return fixture.services.setDisk (runIds, DiskChoice { "", "Boot disk", DiskSide::B }); };
            fixture.services.openReadTest = [this] (const std::string & driveId, const std::string & diskId) { opened.push_back ({ driveId, diskId }); };
        }

        void  Reload()
        {
            size_t  unreadable = 0;



            for (const Drive & drive : fixture.store.GetCatalog().drives)
            {
                AssertSucceeded (fixture.store.ListRuns (drive.id, fixture.runs[drive.id], unreadable));
            }
        }

        DiagnosticRun  Read (Byte driveNumber, const std::string & diskId, bool hasErrors)
        {
            ReadTestRun               run;
            FakeRecoveryLink          link;
            DiagnosticRun             saved;
            ReadTestDrives::DriveRef  drive;
            std::string               driveId;



            Assert::IsTrue (ReadTestDrives::TryFind (fixture.store.GetCatalog(), fixture.connections, fixture.FindDriveAt (DrivePositionKind::Slot, driveNumber), drive));

            if (hasErrors)
            {
                link.failures[{ 28, 3 }] = FakeRecoveryLink::kNeverReads;
            }

            run.SetDrive (drive.drive);
            run.Start();
            AssertSucceeded (run.RunTest (link));
            Assert::IsTrue (run.Refresh());
            AssertSucceeded (run.BuildRun (fixture.kNow, saved));

            saved.diskId       = diskId;
            saved.isDiskPicked = !diskId.empty();

            AssertSucceeded (fixture.recorder.RecordRun (fixture.kLink, driveNumber, saved, driveId));
            Reload();

            return saved;
        }
    };


    static DriveTestSelection  SelectDisk (const std::string & diskId)
    {
        DriveTestSelection  selection;



        selection.kind   = DriveTestNodeKind::Disk;
        selection.diskId = diskId;

        return selection;
    }


    TEST_METHOD (DiskPage_WithTwoReads_VisitsEveryControl_AndOpensTheReadTest)
    {
        Rig           rig;
        TestDiskPage  page (rig.host, rig.fixture.services);



        AssertSucceeded (rig.fixture.store.AddDiskByName (kDisk, "Boot disk", DiskSide::A));
        rig.Read (1, kDisk, true);
        rig.Read (2, kDisk, true);

        page.Create();
        page.Open   (SelectDisk (kDisk));
        page.Layout (kContent);
        DriveTestWalkAsserts::AssertPageWalk   (page, L"Disk");
        DriveTestWalkAsserts::AssertWindowWalk (page, true, false, L"Disk");
        Assert::IsTrue (page.GetModel().GetHistory().GetFinding() == DiskFinding::Disk);

        page.GetReadButton()->Click();
        page.ApplyPending();
        Assert::AreEqual<size_t> (1, rig.opened.size());
        Assert::AreEqual (std::string (kDisk), rig.opened[0].second);
    }


    //  The page's bottom edge is in the middle of the button.
    TEST_METHOD (DiskPage_AClickOnAButtonPartlyInView_DoesNotScroll)
    {
        Rig           rig;
        TestDiskPage  page    (rig.host, rig.fixture.services);
        RECT          content = kContent;
        RECT          before  = {};
        RECT          after   = {};



        AssertSucceeded (rig.fixture.store.AddDiskByName (kDisk, "Boot disk", DiskSide::A));
        rig.Read (1, kDisk, true);

        page.Create();
        page.Open   (SelectDisk (kDisk));
        page.Layout (kContent);

        before         = page.GetReadButton()->GetBounds();
        content.bottom = (before.top + before.bottom) / 2;
        page.Layout (content);
        before = page.GetReadButton()->GetBounds();

        page.FocusAtPoint (POINT { before.left + 1, before.top + 1 });
        after = page.GetReadButton()->GetBounds();
        Assert::IsTrue  (page.GetFocusedControl() == page.GetReadButton());
        Assert::AreEqual (before.top, after.top);

        page.ClearFocus();
        page.HandleFocusEntered (false);
        Assert::IsTrue (page.GetReadButton()->GetBounds().top < before.top, L"Tab scrolls to its control");
    }


    static void  RenameOnPage (TestDiskPage & page, const wchar_t * label)
    {
        DxuiKeyEvent  enter;



        enter.kind = DxuiKeyEventKind::Down;
        enter.vk   = VK_RETURN;

        Assert::IsTrue (page.BeginRename());
        dynamic_cast<DxuiTextInput *> (page.GetFocusedControl())->SetText (label);
        Assert::IsTrue (page.HandleKey (enter));
    }


    //  The page of a disk whose sides have one label renames both, and the
    //  page of a side renames that side.
    TEST_METHOD (DiskPage_Rename_ChangesBothSides_AndASidesPageOne)
    {
        static constexpr const char  * kOther = "1112131415161718191A1B1C1D1E1F20";
        Rig                            rig;
        TestDiskPage                   page (rig.host, rig.fixture.services);
        DriveTestSelection             side;



        AssertSucceeded (rig.fixture.store.AddDiskByName (kDisk, "Boot disk", DiskSide::A));
        AssertSucceeded (rig.fixture.store.AddOtherSide  (kDisk, kOther));

        page.Create();
        page.Open    (SelectDisk (kDisk));
        page.Layout  (kContent);
        RenameOnPage (page, L"Tools");
        Assert::AreEqual (std::string ("Tools"), rig.fixture.store.FindDisk (kDisk)->label);
        Assert::AreEqual (std::string ("Tools"), rig.fixture.store.FindDisk (kOther)->label);

        side.kind   = DriveTestNodeKind::DiskSide;
        side.diskId = kOther;

        page.Open    (side);
        page.Layout  (kContent);
        RenameOnPage (page, L"Games");
        Assert::AreEqual (std::string ("Tools"), rig.fixture.store.FindDisk (kDisk)->label);
        Assert::AreEqual (std::string ("Games"), rig.fixture.store.FindDisk (kOther)->label);
    }


    TEST_METHOD (DiskPage_WithNoTests_AndNoComputer_HasTheReadTestDisabled)
    {
        Rig           rig;
        TestDiskPage  page (rig.host, rig.fixture.services);



        AssertSucceeded (rig.fixture.store.AddDiskByName (kDisk, "Boot disk", DiskSide::A));
        rig.fixture.Disconnect();

        page.Create();
        page.Open   (SelectDisk (kDisk));
        page.Layout (kContent);
        Assert::IsFalse (page.GetReadButton()->IsEnabled());
        Assert::AreEqual (std::wstring (L"No read tests"), page.GetModel().GetHeading());

        page.Open   (SelectDisk ("gone"));
        page.Layout (kContent);
    }


    //  The page of one drive's reads of a disk doesn't start a test.
    TEST_METHOD (DiskPage_ForOneDrive_HasNoReadTest)
    {
        Rig                 rig;
        TestDiskPage        page (rig.host, rig.fixture.services);
        DriveTestSelection  selection = SelectDisk (kDisk);
        DiagnosticRun       run;



        AssertSucceeded (rig.fixture.store.AddDiskByName (kDisk, "Boot disk", DiskSide::A));
        run = rig.Read (1, kDisk, true);

        selection.kind       = DriveTestNodeKind::DiskDrive;
        selection.driveId    = run.driveId;
        selection.computerId = run.computerId;

        page.Create();
        page.Open   (selection);
        page.Layout (kContent);
        DriveTestWalkAsserts::AssertPageWalk (page, L"Disk in one drive");
        Assert::IsNull (page.GetReadButton());
    }





    //  No opens the drop-down with the focus on it. A typed name is saved with
    //  Enter, on the side that is picked.
    TEST_METHOD (RunPage_No_OpensTheDropDown_AndANewDiskIsSaved)
    {
        Rig               rig;
        RunPage           page (rig.host, rig.fixture.services);
        DiagnosticRun     second;
        DiskChoiceView  & view   = page.GetDiskView();
        const TestDisk  * disk   = nullptr;



        AssertSucceeded (rig.fixture.store.AddDiskByName (kDisk, "Boot disk", DiskSide::A));
        (void) rig.Read (1, kDisk, true);
        second = rig.Read (2, "", true);

        page.Create();
        page.Open   (second.driveId, second.id);
        page.Layout (kContent);
        Assert::AreEqual (std::wstring (L"Is this disk \"Boot disk\"?"), view.GetTitle()->GetText());

        page.HandleFocusEntered (true);
        view.GetButton (1)->Click();
        page.ApplyPending();
        page.Layout (kContent);
        DriveTestWalkAsserts::AssertPageWalk (page, L"Saved read test with the drop-down");
        Assert::IsTrue (view.GetForm().IsShown());

        view.GetButton (1)->Click();
        page.ApplyPending();
        Assert::IsFalse (view.GetForm().IsShown(), L"Cancel returns to the question");

        page.HandleFocusEntered (true);
        view.GetButton (1)->Click();
        page.ApplyPending();
        Assert::IsTrue  (page.GetFocusedControl() == view.GetForm().GetPick());
        Assert::IsFalse (view.GetButton (0)->IsEnabled());

        (void) page.HandleTabKey (MakeKey (VK_TAB));
        Assert::IsTrue (page.GetFocusedControl() == view.GetForm().GetName());

        view.GetForm().GetName()->SetText (L"Games");
        view.GetForm().GetSide()->SetSelected (1);
        Assert::IsTrue (page.HandleKey (MakeKey (VK_RETURN)));

        disk = rig.fixture.store.FindDisk (DiskAssignment::FindRun (rig.fixture.runs, second.id)->diskId);
        Assert::IsNotNull (disk);
        Assert::AreEqual (std::string ("Games"), disk->label);
        Assert::IsTrue   (disk->side == DiskSide::B);
    }





    //  A run on a disk has the button, and the drop-down starts with its disk.
    TEST_METHOD (RunPage_OnADisk_CanChooseAnother)
    {
        static constexpr const char  * kOther = "1112131415161718191A1B1C1D1E1F20";
        Rig                            rig;
        RunPage                        page (rig.host, rig.fixture.services);
        DiagnosticRun                  run;
        DiskChoiceView               & view   = page.GetDiskView();



        AssertSucceeded (rig.fixture.store.AddDiskByName (kOther, "Games",     DiskSide::B));
        AssertSucceeded (rig.fixture.store.AddDiskByName (kDisk,  "Boot disk", DiskSide::A));
        run = rig.Read (1, kDisk, true);

        page.Create();
        page.Open   (run.driveId, run.id);
        page.Layout (kContent);
        Assert::AreEqual (std::wstring (DiskChoiceView::kChooseText), view.GetButton (0)->GetAccessibleName());

        view.GetButton (0)->Click();
        page.ApplyPending();
        page.Layout (kContent);
        DriveTestWalkAsserts::AssertPageWalk (page, L"Saved read test of a disk with the drop-down");
        Assert::AreEqual (1, view.GetForm().GetPick()->GetSelectedIndex(), L"the names are in order");
        Assert::IsFalse  (view.GetForm().GetName()->IsVisible());

        view.GetForm().GetPick()->SetSelected (2);
        view.GetButton (0)->Click();
        Assert::AreNotEqual (std::string (kDisk), DiskAssignment::FindRun (rig.fixture.runs, run.id)->diskId);
    }





    TEST_METHOD (DiskChooser_ForATest_WithNoDisks_IsANewDisk)
    {
        std::unique_ptr<Rig>      rigOwner = std::make_unique<Rig>();
        Rig                     & rig      = *rigOwner;
        ExplorerWindowPartsRig    parts;
        DiskChooser               chooser (parts.parts->context, rig.host, rig.fixture.services, []() {});
        DiskAnswer                answer;



        answer = chooser.ChooseForTest();

        Assert::IsTrue (answer.isChosen,       L"the test goes ahead with no dialog");
        Assert::IsTrue (answer.diskId.empty(), L"a new disk");
    }





    //  The disk whose page a read test was started from isn't the disk in the
    //  drive: other data has a prompt, and the same data doesn't.
    TEST_METHOD (DiskChooser_AReadOfOtherData_HasAPrompt)
    {
        std::unique_ptr<Rig>      rigOwner = std::make_unique<Rig>();
        Rig                     & rig      = *rigOwner;
        ExplorerWindowPartsRig    parts;
        DiskChooser               chooser (parts.parts->context, rig.host, rig.fixture.services, []() {});
        DiagnosticRun             same;
        DiagnosticRun             other;
        ReadTestData              data;



        AssertSucceeded (rig.fixture.store.AddDiskByName (kDisk, "Boot disk", DiskSide::A));
        (void) rig.Read (1, kDisk, true);
        same  = rig.Read (2, "", true);
        other = same;

        chooser.SetPlannedDisk (same, kDisk);
        Assert::AreEqual<size_t> (0, parts.boxes->captions.size());
        Assert::AreEqual (std::string (kDisk), same.diskId);

        AssertSucceeded (ReadTestData::Decode (other.reports.front().results, data));

        for (auto & each : data.checksums)
        {
            each = (std::remove_reference_t<decltype (each)>) (each + 1);
        }

        data.Encode (other.reports.front().results);
        parts.boxes->answer = IDNO;
        chooser.SetPlannedDisk (other, kDisk);
        Assert::AreEqual<size_t> (1, parts.boxes->captions.size());
        Assert::IsTrue (other.diskId.empty());

        parts.boxes->answer = IDYES;
        chooser.SetPlannedDisk (other, kDisk);
        Assert::AreEqual (std::string (kDisk), other.diskId);
        Assert::IsTrue   (other.isDiskPicked);
    }





    //  An ID on the disk is of another disk than the one the test was for.
    TEST_METHOD (DiskChooser_AnotherDisksId_HasAMessage)
    {
        static constexpr const char  * kOther   = "1112131415161718191A1B1C1D1E1F20";
        std::unique_ptr<Rig>           rigOwner = std::make_unique<Rig>();
        Rig                          & rig      = *rigOwner;
        ExplorerWindowPartsRig         parts;
        DiskChooser                    chooser (parts.parts->context, rig.host, rig.fixture.services, []() {});
        DiagnosticRun                  run;



        AssertSucceeded (rig.fixture.store.AddDiskByName (kDisk,  "Boot disk", DiskSide::A));
        AssertSucceeded (rig.fixture.store.AddDiskByName (kOther, "Games",     DiskSide::A));

        run.diskId = kDisk;
        chooser.SetPlannedDisk  (run, kDisk);
        chooser.ReportOtherDisk (run, kDisk);
        Assert::AreEqual<size_t> (0, parts.boxes->captions.size());

        run.diskId = kOther;
        chooser.SetPlannedDisk  (run, kDisk);
        chooser.ReportOtherDisk (run, kDisk);
        Assert::AreEqual<size_t> (1, parts.boxes->captions.size());
        Assert::AreEqual (std::string (kOther), run.diskId);
    }





    TEST_METHOD (RunPage_WithNoDisk_HasTheQuestion_AndAMatchCanBeAccepted)
    {
        Rig            rig;
        RunPage        page (rig.host, rig.fixture.services);
        DiagnosticRun  first;
        DiagnosticRun  second;



        AssertSucceeded (rig.fixture.store.AddDiskByName (kDisk, "Boot disk", DiskSide::B));
        first  = rig.Read (1, kDisk, true);
        second = rig.Read (2, "",    true);

        page.Create();
        page.Open   (second.driveId, second.id);
        page.Layout (kContent);
        DriveTestWalkAsserts::AssertPageWalk (page, L"Saved read test with a match");
        Assert::AreEqual (std::string (kDisk), page.GetDiskView().GetMatch().diskId);

        dynamic_cast<DxuiButton *> (page.GetDiskView().GetStops().front())->Click();
        Assert::AreEqual (std::string (kDisk), DiskAssignment::FindRun (rig.fixture.runs, second.id)->diskId);

        page.ApplyPending();
        page.Layout (kContent);
        DriveTestWalkAsserts::AssertPageWalk (page, L"Saved read test on a disk");
    }


    TEST_METHOD (ReadTestPage_AfterACleanRead_OffersAnotherDrive_AndMovesTheDiskWithIt)
    {
        std::unique_ptr<Rig>             rigOwner = std::make_unique<Rig>();
        Rig                            & rig      = *rigOwner;
        ExplorerWindowPartsRig           parts;
        std::unique_ptr<ReadTestPage>    owner    = std::make_unique<ReadTestPage> (parts.parts->context, rig.host);
        ReadTestPage                   & page     = *owner;
        DiagnosticRun                     saved  = rig.Read (1, "", false);
        FakeRecoveryLink            link;
        DxuiButton                * other  = nullptr;
        ReadTestDrives::DriveRef    drive;
        ReadTestDrives::DriveRef    second;



        Assert::IsTrue (ReadTestDrives::TryFind (rig.fixture.store.GetCatalog(), rig.fixture.connections, saved.driveId, drive));
        second = ReadTestDrives::ListOthers (rig.fixture.store.GetCatalog(), rig.fixture.connections, drive.id)[0];

        page.SetServices       (rig.fixture.services);
        page.SetOnRunEnded     ([&saved] (const std::string &, ReadTestRun &) { return saved.id; });
        page.SetGetOtherDrives ([&second] (const std::string &) { return std::vector { second }; });
        page.SetOnReadOther    ([&] (const std::string &) { page.Open (second); });
        page.Create();
        page.Open (drive);
        page.GetRun().Start();
        AssertSucceeded (page.GetRun().RunTest (link));
        page.Refresh();
        page.ApplyPending();
        page.Layout (kContent);
        DriveTestWalkAsserts::AssertPageWalk (page, L"Read test with the disk line");
        Assert::IsTrue (page.GetDiskView().IsShown());
        Assert::AreEqual (std::wstring (DiskChoiceView::kWhichText), page.GetDiskView().GetTitle()->GetText());
        Assert::IsFalse  (page.GetDiskView().GetButton (0)->IsEnabled(), L"a new disk needs a name");
        Assert::IsNull   (page.GetDiskView().GetButton (1));

        Assert::IsTrue (rig.fixture.services.chooseDisk ({ saved.id }));

        page.ClearFocus();
        page.HandleFocusEntered (true);

        for (int step = 0; step < 20 && other == nullptr; step++)
        {
            DxuiButton  * button = dynamic_cast<DxuiButton *> (page.GetFocusedControl());

            other = button != nullptr && button->GetAccessibleName() == L"Read in another drive" ? button : nullptr;
            (void) page.HandleTabKey (MakeKey (VK_TAB));
        }

        Assert::IsNotNull (other);
        parts.boxes->answer = IDOK;
        other->Click();
        page.ApplyPending();
        Assert::IsFalse  (page.GetDiskId().empty());
        Assert::AreEqual (DiskAssignment::FindRun (rig.fixture.runs, saved.id)->diskId, page.GetDiskId());
    }


    static DxuiKeyEvent  MakeKey (WORD vk)
    {
        DxuiKeyEvent  ev;



        ev.kind = DxuiKeyEventKind::Down;
        ev.vk   = vk;

        return ev;
    }
};
