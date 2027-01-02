#include "Pch.h"

#include "../EhmTestHelper.h"
#include "TestMachine.h"
#include "HResultAssert.h"
#include "FakeDiskFileIo.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/DriveStatus.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Machines/Apple3/Apple3DiskController.h"
#include "Shell/DriveStatusPublisher.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;


static constexpr int     s_kStatusSlot     = 6;
static constexpr int     s_kStatusDrive    = 0;
static constexpr Word    s_kMotorOn        = 0xC0E9;
static constexpr size_t  s_kStatusBitIndex = 120;
static constexpr int     s_kFloppy35Slot   = 5;
static constexpr int     s_kFloppy35Track  = 12;

static constexpr const char *  s_kFloppy35Path = "C:\\work\\status.po";
static constexpr const char *  s_kHardDiskPath = "C:\\work\\status.hdv";
static constexpr int           s_kHardDiskSlot = 7;

//  A reader on another thread cannot change a published status: Take returns
//  it as const, and the bays and the activity are const even through a
//  DriveStatus that is not.
static_assert (std::is_same_v<decltype (std::declval<const DriveStatusPublisher &>().Take()), std::shared_ptr<const DriveStatus>>,
               "Take returns a const status");
static_assert (std::is_same_v<decltype (std::declval<DriveStatus &>().GetBay (0, 0)), const BayStatus &>,
               "the shared bay table is reachable only as const");
static_assert (std::is_same_v<decltype (std::declval<DriveStatus &>().GetActivity (0, 0)), const DriveActivity &>,
               "a drive's activity is reachable only as const");
static_assert (std::is_same_v<decltype (std::declval<DriveStatus &>().GetFloppy35 (0, 0)), const Floppy35Status &>,
               "the shared table of 3.5-inch drives is reachable only as const");
static_assert (std::is_same_v<decltype (std::declval<DriveStatus &>().GetHardDisk (0, 0)), const HardDiskStatus &>,
               "the shared table of hard disks is reachable only as const");





////////////////////////////////////////////////////////////////////////////////
//
//  DriveStatusPublisherTests
//
//  The drive status published for the window: built on the thread that has
//  the disk store's token, published whole, and rebuilt only when the store's
//  status generation moves.
//
//  Every read and write of an image file goes through the store's seams, into
//  the rig's own file table.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveStatusPublisherTests)
{
public:

    //  A machine whose store reads, writes and stats files in memory. Each
    //  write moves the written file's modified time, as a real write does.
    struct Rig
    {
        TestMachine                                     machine { "Apple2e" };
        DiskImageStore                                & store   = machine.GetDiskStore();
        FakeDiskFileIo                                  fileIo;
        std::map<std::string, std::vector<Byte>>        files;
        std::map<std::string, int64_t>                  modified;
        DriveStatusPublisher                            publisher;

        Rig()
        {
            store.SetFileIo         (&fileIo);
            store.SetImageReader    ([this] (const std::string & path, std::vector<Byte> & bytes) { bytes = files[path]; return S_OK; });
            store.SetIdentityReader ([this] (const std::string & path) { return Identity (path); });
            store.SetFlushSink      ([this] (const std::string & path, const std::vector<Byte> & bytes) { Write (path, bytes); return S_OK; });
        }

        void  Write (const std::string & path, const std::vector<Byte> & bytes)
        {
            files[path]          = bytes;
            fileIo.files[path]   = bytes;
            modified[path]++;
        }

        ImageIdentity  Identity (const std::string & path)
        {
            ImageIdentity  identity;

            identity.recorded           = files.count (path) != 0;
            identity.stamp.sizeBytes    = files[path].size();
            identity.stamp.modifiedUnix = modified[path];
            return identity;
        }

        DriveStatusChange  Publish (bool isActivityDue = true)
        {
            return publisher.Publish (store, machine.GetRefs().diskController, isActivityDue);
        }
    };


    //  One drive, the second on its card, with a disk in.
    static HardDiskSample  MakeHardDiskSample()
    {
        HardDiskSample  sample;



        sample.drives.push_back   ({ .slot = s_kHardDiskSlot, .drive = 1, .hasImage = true, .path = s_kHardDiskPath, .imageBlocks = 4096 });
        sample.activity.push_back ({});

        return sample;
    }


    static Floppy35Sample  Make35InchSample()
    {
        Floppy35Sample  sample;



        sample.drives.push_back   ({ .slot = s_kFloppy35Slot, .drive = 1, .hasDisk = true, .path = s_kFloppy35Path, .sides = 2 });
        sample.activity.push_back ({ .isMotorOn = false, .track = 0 });
        return sample;
    }


    TEST_METHOD (TakeBeforeAnyPublishIsAnEmptyMachine)
    {
        DriveStatusPublisher                publisher;
        std::shared_ptr<const DriveStatus>  status       = publisher.Take();
        bool                                isAnyMounted = false;
        int                                 slot         = 0;
        int                                 drive        = 0;



        Assert::IsTrue (status != nullptr, L"Take is never null");

        for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
        {
            for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
            {
                isAnyMounted = isAnyMounted || status->GetBay (slot, drive).isMounted;
            }
        }

        Assert::IsFalse (isAnyMounted,                             L"every bay is empty");
        Assert::IsFalse (status->HasController(),                  L"there is no controller");
        Assert::AreEqual (-1, status->GetActivity (s_kStatusSlot, 0).headQuarterTrack, L"and no head position");
    }


    TEST_METHOD (PublishWithNothingChangedPublishesNothing)
    {
        Rig                                 rig;
        std::shared_ptr<const DriveStatus>  first;



        Assert::IsTrue (rig.Publish() == DriveStatusChange::Bays, L"the first publish builds the bays");
        first = rig.publisher.Take();

        Assert::IsTrue (rig.Publish() == DriveStatusChange::None, L"nothing changed");
        Assert::IsTrue (rig.publisher.Take() == first,             L"so the same status is still published");
    }


    //  An Apple ///'s external drives take turns on one line, so a motor on
    //  that line is the connected drive's.
    TEST_METHOD (AnAppleThreePublishesEachDrivesActivity)
    {
        Rig                                 rig;
        auto                                apple3 = std::make_unique<Apple3DiskController>();
        std::shared_ptr<const DriveStatus>  status;



        apple3->SetExternalDriveCount (3);
        apple3->Read (0xC0D3);
        apple3->Read (0xC0D0);
        apple3->Read (0xC0EB);
        apple3->Read (s_kMotorOn);

        (void) rig.publisher.Publish (rig.store, &apple3->GetDiskII(), true, {}, {}, {}, apple3.get());
        status = rig.publisher.Take();

        Assert::IsFalse (status->GetActivity (s_kStatusSlot, 0).isMotorOn, L"the built-in drive");
        Assert::IsFalse (status->GetActivity (s_kStatusSlot, 1).isMotorOn);
        Assert::IsTrue  (status->GetActivity (s_kStatusSlot, 2).isMotorOn, L"the connected drive");
        Assert::IsFalse (status->GetActivity (s_kStatusSlot, 3).isMotorOn);
    }


    TEST_METHOD (AnActivityChangeRepublishesAndSharesTheBays)
    {
        Rig                                 rig;
        std::shared_ptr<const DriveStatus>  before;
        std::shared_ptr<const DriveStatus>  after;



        (void) rig.Publish();
        before = rig.publisher.Take();

        (void) rig.machine.GetRefs().diskController->Read (s_kMotorOn);

        Assert::IsTrue (rig.Publish() == DriveStatusChange::Activity, L"only activity changed");
        after = rig.publisher.Take();

        Assert::AreNotEqual (before->GetSequence(), after->GetSequence(), L"a new status");
        Assert::IsTrue (after->GetActivity (s_kStatusSlot, s_kStatusDrive).isMotorOn,  L"with the motor on");
        Assert::IsTrue (&before->GetBay (s_kStatusSlot, s_kStatusDrive) == &after->GetBay (s_kStatusSlot, s_kStatusDrive),
                        L"sharing the bay table it had");
    }


    //  A second card's motor is in the activity of its slot, and the main
    //  card's is in slot 6's.
    TEST_METHOD (ASecondCardsActivityIsInItsSlot)
    {
        static constexpr int  kSecondSlot    = 5;
        static constexpr int  kMotorOnOffset = 9;

        Rig                                  rig;
        std::unique_ptr<Disk2Controller>     heap   = std::make_unique<Disk2Controller> (kSecondSlot);
        Disk2Controller                    & second = *heap;
        std::vector<Disk2Controller *>       cards  = { rig.machine.GetRefs().diskController, &second };
        std::shared_ptr<const DriveStatus>   status;



        (void) rig.publisher.Publish (rig.store, cards[0], true, cards);
        (void) second.Read (static_cast<Word> (0xC080 + kSecondSlot * 16 + kMotorOnOffset));

        Assert::IsTrue (rig.publisher.Publish (rig.store, cards[0], true, cards) == DriveStatusChange::Activity, L"only activity changed");
        status = rig.publisher.Take();

        Assert::IsTrue   (status->GetActivity (kSecondSlot, 0).isMotorOn,                L"the second card's drive 1 is on");
        Assert::IsFalse  (status->GetActivity (s_kStatusSlot, 0).isMotorOn,              L"the main card's is off");
        Assert::AreEqual (-1, status->GetActivity (kSecondSlot - 1, 0).headQuarterTrack, L"and a slot with no card has no head position");
    }


    //  A 3.5-inch drive's disk is published at once, as a bay's is.
    TEST_METHOD (AChangeOfA35InchDiskReportsBays)
    {
        Rig                                 rig;
        Floppy35Sample                      sample = Make35InchSample();
        std::shared_ptr<const DriveStatus>  first;
        std::shared_ptr<const DriveStatus>  second;



        (void) rig.Publish();

        Assert::IsTrue (rig.publisher.Publish (rig.store, nullptr, false, {}, sample) == DriveStatusChange::Bays, L"the drive and its disk are new");
        first = rig.publisher.Take();

        Assert::AreEqual (std::string (s_kFloppy35Path), first->GetFloppy35 (s_kFloppy35Slot, 1).path);
        Assert::IsFalse  (first->GetFloppy35 (s_kFloppy35Slot, 0).hasDisk,    L"a slot and drive with no drive has no disk");
        Assert::IsTrue   (rig.publisher.Publish (rig.store, nullptr, true, {}, sample) == DriveStatusChange::None, L"nothing changed");

        sample.drives[0] = { .slot = s_kFloppy35Slot, .drive = 1 };

        Assert::IsTrue (rig.publisher.Publish (rig.store, nullptr, false, {}, sample) == DriveStatusChange::Bays, L"the eject");
        second = rig.publisher.Take();

        Assert::IsFalse (second->GetFloppy35 (s_kFloppy35Slot, 1).hasDisk, L"the newest status has the drive empty");
        Assert::IsTrue  (first->GetFloppy35 (s_kFloppy35Slot, 1).hasDisk,  L"and the one taken before has the disk");
    }


    //  A 3.5-inch drive's motor and head are activity, and wait until it is
    //  due.
    TEST_METHOD (A35InchDrivesMotorAndHeadAreActivity)
    {
        Rig                                 rig;
        Floppy35Sample                      sample = Make35InchSample();
        std::shared_ptr<const DriveStatus>  before;
        std::shared_ptr<const DriveStatus>  after;



        (void) rig.Publish();
        (void) rig.publisher.Publish (rig.store, nullptr, true, {}, sample);
        before = rig.publisher.Take();

        sample.activity[0] = { .isMotorOn = true, .track = s_kFloppy35Track };

        Assert::IsTrue (rig.publisher.Publish (rig.store, nullptr, false, {}, sample) == DriveStatusChange::None,    L"not due");
        Assert::IsTrue (rig.publisher.Take() == before,                                                             L"so nothing is published");
        Assert::IsTrue (rig.publisher.Publish (rig.store, nullptr, true, {}, sample) == DriveStatusChange::Activity, L"due");
        after = rig.publisher.Take();

        Assert::IsTrue   (after->GetFloppy35Activity (s_kFloppy35Slot, 1).isMotorOn);
        Assert::AreEqual (s_kFloppy35Track, after->GetFloppy35Activity (s_kFloppy35Slot, 1).track);
        Assert::AreEqual (-1, after->GetFloppy35Activity (s_kFloppy35Slot, 0).track, L"a slot and drive with no drive has no track");
        Assert::IsTrue   (&before->GetFloppy35 (s_kFloppy35Slot, 1) == &after->GetFloppy35 (s_kFloppy35Slot, 1), L"the table of disks is shared");
    }


    //  A hard disk's new image is published at once, as a bay's disk is.
    TEST_METHOD (AChangeOfAHardDiskReportsBays)
    {
        Rig                                 rig;
        HardDiskSample                      sample = MakeHardDiskSample();
        std::shared_ptr<const DriveStatus>  first;
        std::shared_ptr<const DriveStatus>  second;



        (void) rig.Publish();

        Assert::IsTrue (rig.publisher.Publish (rig.store, nullptr, false, {}, {}, sample) == DriveStatusChange::Bays, L"the drive and its image are new");
        first = rig.publisher.Take();

        Assert::AreEqual (std::string (s_kHardDiskPath), first->GetHardDisk (s_kHardDiskSlot, 1).path);
        Assert::IsFalse  (first->GetHardDisk (s_kHardDiskSlot, 0).hasImage, L"a slot and drive with no drive has no image");
        Assert::IsTrue   (rig.publisher.Publish (rig.store, nullptr, true, {}, {}, sample) == DriveStatusChange::None, L"nothing changed");

        sample.drives[0].isWriteProtected = true;

        Assert::IsTrue (rig.publisher.Publish (rig.store, nullptr, false, {}, {}, sample) == DriveStatusChange::Bays, L"the write protection");
        second = rig.publisher.Take();

        Assert::IsTrue  (second->GetHardDisk (s_kHardDiskSlot, 1).isWriteProtected, L"the newest status has it");
        Assert::IsFalse (first->GetHardDisk (s_kHardDiskSlot, 1).isWriteProtected,  L"and the one taken before doesn't");
    }


    //  A hard disk's lamp is activity, and waits until it is due.
    TEST_METHOD (AHardDisksLampIsActivity)
    {
        Rig                                 rig;
        HardDiskSample                      sample = MakeHardDiskSample();
        std::shared_ptr<const DriveStatus>  before;
        std::shared_ptr<const DriveStatus>  after;



        (void) rig.Publish();
        (void) rig.publisher.Publish (rig.store, nullptr, true, {}, {}, sample);
        before = rig.publisher.Take();

        sample.activity[0].isBusy = true;

        Assert::IsTrue (rig.publisher.Publish (rig.store, nullptr, false, {}, {}, sample) == DriveStatusChange::None,    L"not due");
        Assert::IsTrue (rig.publisher.Take() == before,                                                                 L"so nothing is published");
        Assert::IsTrue (rig.publisher.Publish (rig.store, nullptr, true, {}, {}, sample) == DriveStatusChange::Activity, L"due");
        after = rig.publisher.Take();

        Assert::IsTrue  (after->GetHardDiskActivity (s_kHardDiskSlot, 1).isBusy);
        Assert::IsFalse (after->GetHardDiskActivity (s_kHardDiskSlot, 0).isBusy, L"a slot and drive with no drive has a dark lamp");
        Assert::IsTrue  (&before->GetHardDisk (s_kHardDiskSlot, 1) == &after->GetHardDisk (s_kHardDiskSlot, 1), L"the table of hard disks is shared");
    }


    TEST_METHOD (AnActivityChangeNotDueWaitsForABayChangeToBringIt)
    {
        Rig                                 rig;
        std::shared_ptr<const DriveStatus>  before;
        std::vector<Byte>                   raw (NibbleFormat::kImageByteSize, 0);
        HRESULT                             hr = S_OK;



        (void) rig.Publish();
        before = rig.publisher.Take();

        (void) rig.machine.GetRefs().diskController->Read (s_kMotorOn);

        Assert::IsTrue (rig.Publish (false) == DriveStatusChange::None, L"activity alone waits when it is not due");
        Assert::IsTrue (rig.publisher.Take() == before,                  L"so nothing new is published");

        hr = rig.store.MountFromBytes (s_kStatusSlot, s_kStatusDrive, "status.dsk", DiskFormat::Dsk, raw);
        AssertSucceeded (hr, L"MountFromBytes");

        Assert::IsTrue (rig.Publish (false) == DriveStatusChange::Bays,                    L"a bay change publishes");
        Assert::IsTrue (rig.publisher.Take()->GetActivity (s_kStatusSlot, s_kStatusDrive).isMotorOn,      L"with the activity as it is now");
    }


    TEST_METHOD (ABayChangeReportsBaysAndShowsTheDisk)
    {
        Rig                 rig;
        std::vector<Byte>   raw (NibbleFormat::kImageByteSize, 0);
        HRESULT             hr = S_OK;



        (void) rig.Publish();

        hr = rig.store.MountFromBytes (s_kStatusSlot, s_kStatusDrive, "status.dsk", DiskFormat::Dsk, raw);
        AssertSucceeded (hr, L"MountFromBytes");

        Assert::IsTrue (rig.Publish() == DriveStatusChange::Bays, L"the mount is a bay change");

        const BayStatus &  bay = rig.publisher.Take()->GetBay (s_kStatusSlot, s_kStatusDrive);

        Assert::IsTrue  (bay.isMounted,                    L"the bay has the disk");
        Assert::AreEqual (std::string ("status.dsk"),      bay.path);
        Assert::IsTrue  (bay.format == DiskFormat::Dsk,    L"in its format");
    }


    //  A status the window took before an eject has its own copy of the bay,
    //  so it has the old disk's path and causes after the image is gone.
    TEST_METHOD (AHeldStatusOutlivesTheEjectAndTheNextPublish)
    {
        Rig                                 rig;
        std::vector<Byte>                   raw (NibbleFormat::kImageByteSize, 0);
        std::shared_ptr<const DriveStatus>  taken;
        HRESULT                             hr = S_OK;



        hr = rig.store.MountFromBytes (s_kStatusSlot, s_kStatusDrive, "status.dsk", DiskFormat::Dsk, raw);
        AssertSucceeded (hr, L"MountFromBytes");

        rig.store.SetUserWriteProtectFlag (s_kStatusSlot, s_kStatusDrive, true);
        (void) rig.Publish();
        taken = rig.publisher.Take();

        rig.store.Eject (s_kStatusSlot, s_kStatusDrive);
        (void) rig.Publish();

        Assert::AreEqual (std::string ("status.dsk"), taken->GetBay (s_kStatusSlot, s_kStatusDrive).path, L"the taken status keeps its path");
        Assert::IsTrue  (taken->GetBay (s_kStatusSlot, s_kStatusDrive).writeProtect.userSetting,          L"and its causes");
        Assert::IsFalse (rig.publisher.Take()->GetBay (s_kStatusSlot, s_kStatusDrive).isMounted,         L"while the newest status has the bay empty");
    }


    //  Every write to a bay moves the generation, and the next publish has the
    //  bay as the store has it.
    TEST_METHOD (EveryBayWriterMovesTheGeneration)
    {
        Rig                 rig;
        std::vector<Byte>   raw (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>   saved;
        uint64_t            mediaId = 0;
        bool                changed = false;
        HRESULT             hr      = S_OK;



        rig.Write ("C:\\work\\a.dsk",   raw);
        rig.Write ("C:\\work\\a.woz",   MakeWoz());

        Step (rig, L"MountFromBytes", [&] { hr = rig.store.MountFromBytes (s_kStatusSlot, s_kStatusDrive, "bytes.dsk", DiskFormat::Dsk, raw); AssertSucceeded (hr, L"MountFromBytes"); });
        Step (rig, L"Mount", [&] { hr = rig.store.Mount (s_kStatusSlot, s_kStatusDrive, "C:\\work\\a.dsk"); AssertSucceeded (hr, L"Mount"); });
        Step (rig, L"Eject", [&] { rig.store.Eject (s_kStatusSlot, s_kStatusDrive); });

        rig.store.SetMediaRetention (true);
        hr = rig.store.Mount (s_kStatusSlot, s_kStatusDrive, "C:\\work\\a.dsk");
        AssertSucceeded (hr, L"Mount for retention");
        mediaId = rig.store.GetMediaId (s_kStatusSlot, s_kStatusDrive);
        rig.store.Eject (s_kStatusSlot, s_kStatusDrive);

        Step (rig, L"SeatMedia, a retained disk", [&] { hr = rig.store.SeatMedia (s_kStatusSlot, s_kStatusDrive, mediaId, changed); AssertSucceeded (hr, L"SeatMedia"); });
        Step (rig, L"SeatMedia (0)", [&] { hr = rig.store.SeatMedia (s_kStatusSlot, s_kStatusDrive, 0, changed); AssertSucceeded (hr, L"SeatMedia (0)"); });
        rig.store.SetMediaRetention (false);

        hr = rig.store.Mount (s_kStatusSlot, s_kStatusDrive, "C:\\work\\a.woz");
        AssertSucceeded (hr, L"Mount the WOZ");

        Step (rig, L"SetImageWriteProtect", [&] { hr = rig.store.GetFlusher().SetImageWriteProtect (s_kStatusSlot, s_kStatusDrive, true); AssertSucceeded (hr, L"SetImageWriteProtect"); });

        hr = rig.store.GetFlusher().SetImageWriteProtect (s_kStatusSlot, s_kStatusDrive, false);
        AssertSucceeded (hr, L"SetImageWriteProtect off");

        Step (rig, L"a flush, which clears the CRC mismatch", [&] { Dirty (rig.store); hr = rig.store.GetFlusher().Flush (s_kStatusSlot, s_kStatusDrive); AssertSucceeded (hr, L"Flush"); });

        Step (rig, L"a conflict flush, which moves the bay to the copy", [&]
        {
            Dirty (rig.store);
            rig.modified["C:\\work\\a.woz"]++;
            hr = rig.store.GetFlusher().Flush (s_kStatusSlot, s_kStatusDrive);
            AssertSucceeded (hr, L"Flush over a changed file");
        });

        Assert::AreNotEqual (std::string ("C:\\work\\a.woz"), rig.store.GetSourcePath (s_kStatusSlot, s_kStatusDrive), L"the conflict moved the bay");

        Step (rig, L"DiscardHeldWrites", [&]
        {
            Dirty (rig.store);
            rig.store.SetFlushHold (true);
            hr = rig.store.DiscardHeldWrites();
            AssertSucceeded (hr, L"DiscardHeldWrites");
            rig.store.SetFlushHold (false);
        });

        Step (rig, L"SetUserWriteProtectFlag", [&] { rig.store.SetUserWriteProtectFlag (s_kStatusSlot, s_kStatusDrive, true); });
        Step (rig, L"SetFileWriteProtect",     [&] { rig.store.SetFileWriteProtect (s_kStatusSlot, s_kStatusDrive, true, false); });

        saved = Save (rig.machine);
        rig.store.SetUserWriteProtectFlag (s_kStatusSlot, s_kStatusDrive, false);
        (void) rig.Publish();

        Step (rig, L"MachineHost::LoadState", [&] { hr = Load (rig.machine, saved); AssertSucceeded (hr, L"LoadState"); });
    }


    //  The Debug verifier: an image flag written past the store does not move
    //  the generation, and the next publish asserts.
    TEST_METHOD (AWriteThatSkipsTheGenerationAssertsInDebug)
    {
#if defined(_DEBUG)
        Rig                 rig;
        std::vector<Byte>   raw (NibbleFormat::kImageByteSize, 0);
        HRESULT             hr = S_OK;



        hr = rig.store.MountFromBytes (s_kStatusSlot, s_kStatusDrive, "status.dsk", DiskFormat::Dsk, raw);
        AssertSucceeded (hr, L"MountFromBytes");

        (void) rig.Publish();

        rig.store.GetImage (s_kStatusSlot, s_kStatusDrive)->SetUserWriteProtected (true);

        {
            UnitTestHelpers::ExpectedEhmAssert  expect;

            (void) rig.Publish();
        }
#endif
    }


    TEST_METHOD (MountedSourcesMatchTheStore)
    {
        Rig                                          rig;
        std::vector<Byte>                            raw (NibbleFormat::kImageByteSize, 0);
        std::vector<DiskImageStore::MountedSource>   expected;
        std::vector<DiskImageStore::MountedSource>   actual;
        size_t                                       i  = 0;
        HRESULT                                      hr = S_OK;



        hr = rig.store.MountFromBytes (s_kStatusSlot, 0, "one.dsk", DiskFormat::Dsk, raw);
        AssertSucceeded (hr, L"MountFromBytes one");
        hr = rig.store.MountFromBytes (s_kStatusSlot, 1, "", DiskFormat::Dsk, raw);
        AssertSucceeded (hr, L"MountFromBytes with no path");
        hr = rig.store.MountFromBytes (5, 0, "two.dsk", DiskFormat::Dsk, raw);
        AssertSucceeded (hr, L"MountFromBytes two");

        (void) rig.Publish();

        expected = rig.store.GetMountedSourcePaths();
        actual   = rig.publisher.Take()->GetMountedSources();

        Assert::AreEqual (expected.size(), actual.size(), L"the same mounted sources");

        for (i = 0; i < expected.size(); i++)
        {
            Assert::AreEqual (expected[i].path,  actual[i].path);
            Assert::AreEqual (expected[i].slot,  actual[i].slot);
            Assert::AreEqual (expected[i].drive, actual[i].drive);
        }
    }


private:

    //  One writer, then a publish: the generation moved, the publish reports
    //  a bay change, and the published bay equals the store's.
    static void Step (Rig & rig, const wchar_t * name, const std::function<void()> & write)
    {
        uint64_t           before = 0;
        DriveStatusChange  change = DriveStatusChange::None;



        (void) rig.Publish();
        before = rig.store.GetStatusGeneration();

        write();

        change = rig.Publish();

        Assert::AreNotEqual (before, rig.store.GetStatusGeneration(),                                            (std::wstring (name) + L": the generation moved").c_str());
        Assert::IsTrue (change == DriveStatusChange::Bays,                                                       (std::wstring (name) + L": the publish reports a bay change").c_str());
        Assert::IsTrue (rig.publisher.Take()->GetBay (s_kStatusSlot, s_kStatusDrive) == rig.store.GetBayStatus (s_kStatusSlot, s_kStatusDrive),
                        (std::wstring (name) + L": the published bay is the store's").c_str());
    }


    static void Dirty (DiskImageStore & store)
    {
        DiskImage  * image = store.GetImage (s_kStatusSlot, s_kStatusDrive);



        Assert::IsNotNull (image, L"a disk is mounted");

        image->WriteBit (0, s_kStatusBitIndex, image->ReadBit (0, s_kStatusBitIndex) ^ 1);
    }


    static std::vector<Byte> MakeWoz()
    {
        DiskImage          src;
        std::vector<Byte>  sectors (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>  woz;



        AssertSucceeded (Nibblizer::NibblizeDsk (sectors, src));
        src.SetSourceFormat (DiskFormat::Woz);
        AssertSucceeded (WozLoader::Serialize (src, woz));

        return woz;
    }


    static std::vector<Byte> Save (const MachineHost & machine)
    {
        StateWriter  writer;
        HRESULT      hr = S_OK;



        hr = machine.GetStateStream().SaveState (writer);
        AssertSucceeded (hr, L"SaveState");

        return writer.GetBytes();
    }


    static HRESULT Load (MachineHost & machine, const std::vector<Byte> & bytes)
    {
        StateReader  reader (bytes);



        return machine.GetStateStream().LoadState (reader);
    }
};
