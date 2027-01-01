#include "Pch.h"

#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple3/Apple3DiskController.h"
#include "Shell/InspectorStatusPublisher.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorStatusPublisherTests
//
//  Each drive's published state after a frame matches the controller: the
//  turning drive and its head, what the head is doing, and the guest's write
//  and visit counts, with a generation that steps only when a count does.
//  Nothing is published while no window is shown.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (InspectorStatusPublisherTests)
{
public:

    static constexpr Word    kMotorOn  = 0xC0E9;
    static constexpr Word    kPhase1On = 0xC0E3;
    static constexpr Word    kQ6High   = 0xC0ED;
    static constexpr Word    kQ7High   = 0xC0EF;
    static constexpr size_t  kDskBytes = 143360;

    class FakeSource : public IInspectorDiskSource
    {
    public:
        DiskImage  image;

        const DiskImage * GetImage (int drive, InspectorDiskIdentity & outIdentity) override
        {
            outIdentity.mediaId = (drive == 0) ? 7 : 0;

            return (drive == 0) ? &image : nullptr;
        }
    };



    static void Setup (FakeSource & source, Disk2Controller & ctrl)
    {
        source.image.LoadFromBytes (DiskFormat::Dsk, vector<Byte> (kDskBytes, 0), "blank.dsk");
        ctrl.SetExternalDisk (0, &source.image);
        (void) ctrl.Read (kMotorOn);
        (void) ctrl.Read (kPhase1On);
    }



    //  A second controller's drives are 2 and 3, and its head is theirs.
    TEST_METHOD (TwoControllers_FourDrives)
    {
        auto                      source = std::make_unique<FakeSource>();
        auto                      ctrl   = std::make_unique<Disk2Controller> (6);
        InspectorStatusPublisher  publisher;



        Setup (*source, *ctrl);
        publisher.SetActive (true);
        publisher.Publish ({ nullptr, ctrl.get() }, *source);

        Assert::IsNotNull (publisher.Get (3).get());
        Assert::IsNull    (publisher.Get (4).get());
        Assert::IsFalse   (publisher.Get (0)->hasController);
        Assert::IsTrue    (publisher.Get (2)->isTurning);
        Assert::IsFalse   (publisher.Get (3)->isTurning);
    }



    TEST_METHOD (NothingIsPublishedWhileNoWindowIsShown)
    {
        auto                      source = std::make_unique<FakeSource>();
        auto                      ctrl   = std::make_unique<Disk2Controller> (6);
        InspectorStatusPublisher  publisher;



        Setup (*source, *ctrl);
        publisher.Publish ({ ctrl.get() }, *source);

        Assert::IsNull (publisher.Get (0).get());
    }



    //  The inspector repaints for a new state, so a drive nothing happened on
    //  gets the same one again.
    TEST_METHOD (AnIdleDriveIsPublishedAsTheSameStateUntilItChanges)
    {
        auto                                   source = std::make_unique<FakeSource>();
        auto                                   ctrl   = std::make_unique<Disk2Controller> (6);
        InspectorStatusPublisher               publisher;
        std::shared_ptr<const DriveHeadState>  first;



        source->image.LoadFromBytes (DiskFormat::Dsk, vector<Byte> (kDskBytes, 0), "blank.dsk");
        ctrl->SetExternalDisk (0, &source->image);

        publisher.SetActive (true);
        publisher.Publish ({ ctrl.get() }, *source);
        first = publisher.Get (0);
        publisher.Publish ({ ctrl.get() }, *source);

        Assert::IsNotNull (first.get());
        Assert::IsTrue    (publisher.Get (0) == first, L"nothing changed");

        (void) ctrl->Read (kMotorOn);
        publisher.Publish ({ ctrl.get() }, *source);

        Assert::IsTrue (publisher.Get (0) != first, L"the motor is on");
        Assert::IsTrue (publisher.Get (0)->isTurning);
    }



    TEST_METHOD (TheTurningDriveShowsItsHeadAndWrites)
    {
        auto                      source = std::make_unique<FakeSource>();
        auto                      ctrl   = std::make_unique<Disk2Controller> (6);
        InspectorStatusPublisher  publisher;
        int                       slot   = 0;



        Setup (*source, *ctrl);
        slot = source->image.ResolveQuarterTrack (2);
        (void) ctrl->Read (kQ7High);
        ctrl->Write (kQ6High, 0xFF);
        ctrl->Write (kQ6High, 0xFF);

        publisher.SetActive (true);
        publisher.Publish ({ ctrl.get() }, *source);

        auto  a = publisher.Get (0);
        auto  b = publisher.Get (1);

        Assert::IsNotNull (a.get());
        Assert::IsTrue  (a->hasDisk && a->isTurning && a->isEnabled);
        Assert::AreEqual (7ull, a->mediaId);
        Assert::AreEqual (2, a->headQuarterTrack);
        Assert::AreEqual (slot, a->trackRecord);
        Assert::IsTrue  (a->activity == HeadActivity::Writing);
        Assert::AreEqual (uint64_t (2), a->recordWriteCounts[slot]);
        Assert::AreEqual (1u, a->visitCounts[2]);

        Assert::IsFalse (b->hasDisk || b->isEnabled || b->isTurning);
        Assert::IsTrue  (b->activity == HeadActivity::Idle);
    }



    TEST_METHOD (ADroppedWriteShowsAsBlocked)
    {
        auto                      source = std::make_unique<FakeSource>();
        auto                      ctrl   = std::make_unique<Disk2Controller> (6);
        InspectorStatusPublisher  publisher;



        Setup (*source, *ctrl);
        source->image.SetUserWriteProtected (true);
        (void) ctrl->Read (kQ7High);
        ctrl->Write (kQ6High, 0xFF);

        publisher.SetActive (true);
        publisher.Publish ({ ctrl.get() }, *source);

        Assert::IsTrue (publisher.Get (0)->activity == HeadActivity::WriteBlocked);
        Assert::IsTrue (publisher.Get (0)->writeProtect.userSetting);
    }



    TEST_METHOD (TheCountsGenerationStepsOnlyWhenACountChanges)
    {
        auto                      source = std::make_unique<FakeSource>();
        auto                      ctrl   = std::make_unique<Disk2Controller> (6);
        InspectorStatusPublisher  publisher;
        uint64_t                  first  = 0;



        Setup (*source, *ctrl);
        publisher.SetActive (true);
        publisher.Publish ({ ctrl.get() }, *source);
        first = publisher.Get (0)->countsGeneration;

        publisher.Publish ({ ctrl.get() }, *source);
        Assert::AreEqual (first, publisher.Get (0)->countsGeneration, L"nothing changed");

        (void) ctrl->Read (kQ7High);
        ctrl->Write (kQ6High, 0xFF);
        publisher.Publish ({ ctrl.get() }, *source);
        Assert::AreEqual (first + 1, publisher.Get (0)->countsGeneration, L"a write");
    }



    //  A save and a change to the image's write-protect flag step the
    //  generation too, so the Image tab is rebuilt after either (FR-071).
    TEST_METHOD (ASaveAndAWriteProtectChangeStepTheCountsGeneration)
    {
        auto                      source = std::make_unique<FakeSource>();
        auto                      ctrl   = std::make_unique<Disk2Controller> (6);
        InspectorStatusPublisher  publisher;
        uint64_t                  first  = 0;



        Setup (*source, *ctrl);
        publisher.SetActive (true);
        publisher.Publish ({ ctrl.get() }, *source);
        first = publisher.Get (0)->countsGeneration;

        source->image.NoteSaved();
        publisher.Publish ({ ctrl.get() }, *source);
        Assert::AreEqual (first + 1, publisher.Get (0)->countsGeneration, L"a save");
        Assert::AreEqual (static_cast<uint64_t> (1), publisher.Get (0)->saveCount);

        source->image.SetImageWriteProtected (true);
        publisher.Publish ({ ctrl.get() }, *source);
        Assert::AreEqual (first + 2, publisher.Get (0)->countsGeneration, L"the flag");
    }

    //  The Apple /// has four drives: the built-in drive is on the Disk II
    //  logic's line 0, and the external drive the select lines connect is on
    //  line 1. The others are not on a line.
    TEST_METHOD (TheApple3sDrivesAreOnTheDiskIILogicsLines)
    {
        auto  apple3 = std::make_unique<Apple3DiskController>();



        Assert::AreEqual (4, InspectorStatusPublisher::GetDriveCount (apple3.get()));
        Assert::AreEqual (2, InspectorStatusPublisher::GetDriveCount (nullptr));

        Assert::AreEqual (0,  InspectorStatusPublisher::GetLine (apple3.get(), 0));
        Assert::AreEqual (1,  InspectorStatusPublisher::GetLine (apple3.get(), 1), L"the one plugged-in external drive");

        apple3->SetExternalDriveCount (0);
        Assert::AreEqual (-1, InspectorStatusPublisher::GetLine (apple3.get(), 1), L"no external drive is plugged in");

        apple3->SetExternalDriveCount (3);

        Assert::AreEqual (1,  InspectorStatusPublisher::GetLine (apple3.get(), 1), L".D2 is the connected drive");
        Assert::AreEqual (-1, InspectorStatusPublisher::GetLine (apple3.get(), 2));
        Assert::AreEqual (-1, InspectorStatusPublisher::GetLine (apple3.get(), 3));
        Assert::AreEqual (-1, InspectorStatusPublisher::GetLine (apple3.get(), 4));
    }



    TEST_METHOD (AnApple2DriveIsOnTheLineOfItsNumber)
    {
        Assert::AreEqual (0,  InspectorStatusPublisher::GetLine (nullptr, 0));
        Assert::AreEqual (1,  InspectorStatusPublisher::GetLine (nullptr, 1));
        Assert::AreEqual (-1, InspectorStatusPublisher::GetLine (nullptr, 2));
        Assert::AreEqual (-1, InspectorStatusPublisher::GetLine (nullptr, -1));
    }



    TEST_METHOD (AnApple3PublishesStateForFourDrives)
    {
        auto                      source = std::make_unique<FakeSource>();
        auto                      apple3 = std::make_unique<Apple3DiskController>();
        InspectorStatusPublisher  publisher;



        publisher.SetActive (true);
        publisher.Publish ({ &apple3->GetDiskII() }, *source, apple3.get());

        for (int drive = 0; drive < 4; drive++)
        {
            Assert::IsNotNull (publisher.Get (drive).get(), L"a state for each drive");
        }
    }
};
