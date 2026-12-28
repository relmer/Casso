#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "CassoLink/Diagnostics/ReadTest.h"
#include "CassoLink/Diagnostics/ReadTestVerdict.h"
#include "Devices/Disk/IDiskImage.h"
#include "FakeRecoveryLink.h"
#include "Machines/Apple2/Common/SectorInterleave.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestTests
//
//  The read test on a fake Apple: the reads it requests, each sector's class,
//  a stopped test, the saved image, and the saved results.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ReadTestTests)
{
public:
    static constexpr int  kFirst = 3;
    static constexpr int  kLast  = 5;

    static ReadTest::Options  MakeOptions()
    {
        ReadTest::Options  options;



        options.drive      = 2;
        options.slot       = 6;
        options.firstTrack = kFirst;
        options.lastTrack  = kLast;

        return options;
    }


    static void  AssertClass (ReadClass expected, const ReadTestData & data, int track, int sector)
    {
        Assert::AreEqual<int> ((int) expected, (int) data.GetClass (track, sector), std::format (L"track {}, sector {}", track, sector).c_str());
    }


    TEST_METHOD (GoodTracks_AreReadTwice_WithRetriesOnlyInTheFirstRead)
    {
        FakeRecoveryLink   link;
        ReadTest           test;
        ReadTestData       data;
        std::vector<Byte>  first  { 2, kFirst, kLast, ReadTest::kRetries };
        std::vector<Byte>  second { 2, kFirst, kLast, 0 };



        AssertSucceeded (test.Run (link, MakeOptions()));
        data = test.GetData();

        Assert::AreEqual<size_t> (2, link.requests.size());
        Assert::IsTrue (link.requests[0] == first);
        Assert::IsTrue (link.requests[1] == second);
        Assert::IsTrue (link.captures.empty(), L"no raw track is captured");
        Assert::AreEqual<int> ((int) DiagnosticStatus::Complete, (int) data.status);
        Assert::AreEqual (48,  data.GetCounts().good);
        Assert::AreEqual (512, data.GetCounts().notRead);
        Assert::AreEqual (6,   test.GetProgress().tracksRead);
    }


    TEST_METHOD (SectorsThatFail_AreWeakOrUnreadable)
    {
        FakeRecoveryLink  link;
        ReadTest          test;
        ReadTestData      data;



        link.failures[{ kFirst, 2 }] = 1;
        link.failures[{ 4, 7 }]      = ReadTest::kRetries + 1;
        link.failures[{ kLast, 9 }]  = FakeRecoveryLink::kNeverReads;

        AssertSucceeded (test.Run (link, MakeOptions()));
        data = test.GetData();

        AssertClass (ReadClass::Weak,       data, kFirst, 2);
        AssertClass (ReadClass::Weak,       data, 4,      7);
        AssertClass (ReadClass::Unreadable, data, kLast,  9);

        Assert::AreEqual (2,  data.GetCounts().weak);
        Assert::AreEqual (1,  data.GetCounts().unreadable);
        Assert::AreEqual (45, data.GetCounts().good);

        Assert::AreEqual<int> (1,                      data.failures[ReadTestData::GetIndex (kFirst, 2)]);
        Assert::AreEqual<int> (ReadTest::kRetries + 1, data.failures[ReadTestData::GetIndex (4, 7)]);
        Assert::AreEqual<int> (ReadTest::kRetries + 2, data.failures[ReadTestData::GetIndex (kLast, 9)], L"each retry, and the second read");
    }


    TEST_METHOD (SectorsWithNoData_AreSaved_AndTheirTrackIsProtected)
    {
        FakeRecoveryLink   link;
        ReadTest           test;
        ReadTestData       data;
        std::vector<Byte>  results;



        link.failResult = DiskSectorReader::kResultNoData;

        for (int sector = 0; sector < ReadTestData::kSectorsPerTrack; sector++)
        {
            link.failures[{ 4, sector }] = FakeRecoveryLink::kNeverReads;
        }

        AssertSucceeded (test.Run (link, MakeOptions()));
        test.GetData().Encode (results);
        AssertSucceeded (ReadTestData::Decode (results, data));

        Assert::IsTrue (data.GetProtectedTracks() == std::vector<int> { 4 });
        Assert::AreEqual<size_t> (16, data.noData.count());
        Assert::IsTrue (data.IsOnlyProtected());
    }


    //  A track with no address field has no standard data. With one sector
    //  that reads, it is damaged.
    TEST_METHOD (TrackWithNoAddressFields_IsProtected)
    {
        FakeRecoveryLink  link;
        ReadTest          test;
        ReadTest          damaged;



        link.failResult = DiskSectorReader::kResultNoAddress;

        for (int sector = 0; sector < ReadTestData::kSectorsPerTrack; sector++)
        {
            link.failures[{ 4, sector }] = FakeRecoveryLink::kNeverReads;
        }

        AssertSucceeded (test.Run (link, MakeOptions()));
        Assert::IsTrue (test.GetData().GetProtectedTracks() == std::vector<int> { 4 });
        Assert::IsTrue (test.GetData().IsOnlyProtected());

        link.failures.erase ({ 4, 9 });

        AssertSucceeded (damaged.Run (link, MakeOptions()));
        Assert::IsTrue  (damaged.GetData().GetProtectedTracks().empty());
        Assert::IsFalse (damaged.GetData().IsOnlyProtected());
    }


    //  A disk with a catalog has a format on every track.
    TEST_METHOD (TrackWithNoAddressFields_OnADiskWithACatalog_IsAnError)
    {
        ReadTestData             protectedDisk;
        ReadTestData             damagedMark;
        ReadTestData             withCatalog;
        ReadTestData::SectorSet  hasMarks;



        protectedDisk.classes.fill (ReadClass::Good);
        std::fill_n (protectedDisk.classes.begin() + (ptrdiff_t) ReadTestData::GetIndex (4, 0), ReadTestData::kSectorsPerTrack, ReadClass::Unreadable);

        damagedMark                = protectedDisk;
        withCatalog                = protectedDisk;
        withCatalog.owners.isKnown = true;

        protectedDisk.FindTracksWithNoData (hasMarks);
        withCatalog.FindTracksWithNoData   (hasMarks);

        hasMarks.set (ReadTestData::GetIndex (4, 9));
        damagedMark.FindTracksWithNoData   (hasMarks);

        Assert::IsTrue (protectedDisk.GetProtectedTracks() == std::vector<int> { 4 });
        Assert::IsTrue (withCatalog.GetProtectedTracks().empty());
        Assert::IsTrue (damagedMark.GetProtectedTracks().empty());
    }


    //  A page the link damaged isn't a failure of the disk, and the second
    //  read has the data.
    TEST_METHOD (LostPage_IsNotAFailedRead)
    {
        FakeRecoveryLink     link;
        ReadTest             test;
        std::vector<Byte>    image;
        std::vector<size_t>  missing;



        link.badCrc = { 4, 6 };

        AssertSucceeded (test.Run (link, MakeOptions()));
        AssertClass (ReadClass::Good, test.GetData(), 4, 6);

        AssertSucceeded (test.BuildImage (DiskFormat::Dsk, image, missing));
        Assert::IsTrue (std::find (missing.begin(), missing.end(), ReadTestData::GetIndex (4, 6)) != missing.end(), L"both pages were lost, so it is listed");
    }


    TEST_METHOD (SectorsFillInAsTheyArrive)
    {
        FakeRecoveryLink  link;
        ReadTest          test;
        std::vector<int>  counts;



        AssertSucceeded (test.Run (link, MakeOptions(), [&]() { counts.push_back (test.GetData().GetCounts().GetRead()); }));

        Assert::IsTrue (counts.size() > 48);
        Assert::AreEqual (1,  counts[0]);
        Assert::AreEqual (2,  counts[1]);
        Assert::AreEqual (48, counts.back());
    }


    TEST_METHOD (Stop_KeepsWhatWasRead)
    {
        FakeRecoveryLink     link;
        ReadTest             test;
        std::vector<Byte>    image;
        std::vector<size_t>  missing;



        AssertSucceeded (test.Run (link, MakeOptions(), [&]()
        {
            if (test.GetProgress().tracksRead == 1)
            {
                test.RequestStop();
            }
        }));

        Assert::AreEqual<int> ((int) DiagnosticStatus::Canceled, (int) test.GetData().status);
        Assert::AreEqual<size_t> (1, link.requests.size());
        Assert::IsTrue (test.CanSave());
        AssertSucceeded (test.BuildImage (DiskFormat::Dsk, image, missing));
        Assert::IsTrue (missing.size() < ReadTestData::kSectorCount);
        Assert::IsTrue (ReadTestVerdict::GetHeading (test.GetData()) == L"The test didn't finish");
    }


    TEST_METHOD (NoDisk_EndsWithNoDisk_AndNothingToSave)
    {
        FakeRecoveryLink     link;
        ReadTest             test;
        std::vector<Byte>    image;
        std::vector<size_t>  missing;



        link.error = CassoLinkHost::kErrorNotFound;

        AssertSucceeded (test.Run (link, MakeOptions()));

        Assert::AreEqual<int> ((int) DiagnosticStatus::NoDisk, (int) test.GetData().status);
        Assert::IsFalse (test.CanSave());
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_READY), test.BuildImage (DiskFormat::Dsk, image, missing));
    }


    //  An empty drive returns noise, so the Apple reads every track before it
    //  finds that there is no disk.
    TEST_METHOD (NoDisk_AfterEveryTrackFailed_HasNoUnreadableSectors)
    {
        FakeRecoveryLink  link;
        ReadTest          test;
        ReadTestData      data;



        for (int sector = 0; sector < ReadTestData::kSectorsPerTrack; sector++)
        {
            for (int track = 0; track < ReadTestData::kTrackCount; track++)
            {
                link.failures[{ track, sector }] = FakeRecoveryLink::kNeverReads;
            }
        }

        link.error               = CassoLinkHost::kErrorNotFound;
        link.isErrorAfterTheRead = true;

        AssertSucceeded (test.Run (link, MakeOptions()));

        data = test.GetData();

        Assert::AreEqual<int> ((int) DiagnosticStatus::NoDisk, (int) data.status);
        Assert::AreEqual ((int) ReadTestData::kSectorCount, data.GetCounts().notRead);
        Assert::AreEqual<std::wstring> (L"There's no disk to read", ReadTestVerdict::GetHeading (data));
        Assert::AreEqual<std::wstring> (L"Check the disk and the drive door, then run the test again.", ReadTestVerdict::GetNextStep (data));
    }


    TEST_METHOD (Image_HasZerosInTheUnreadableSector_InBothOrders)
    {
        FakeRecoveryLink     link;
        ReadTest             test;
        std::vector<Byte>    image;
        std::vector<size_t>  missing;



        link.failures[{ 4, 9 }] = FakeRecoveryLink::kNeverReads;

        AssertSucceeded (test.Run (link, MakeOptions()));

        for (DiskFormat format : { DiskFormat::Dsk, DiskFormat::Po })
        {
            const int  * order = format == DiskFormat::Po ? SectorInterleave::kPo_PhysicalToFile : SectorInterleave::kDsk_PhysicalToFile;

            AssertSucceeded (test.BuildImage (format, image, missing));
            Assert::AreEqual<size_t> (NibbleFormat::kImageByteSize, image.size());
            Assert::AreEqual<size_t> (ReadTestData::kSectorCount - 47, missing.size());

            for (int sector = 0; sector < 16; sector++)
            {
                const auto  & data  = FakeRecoveryLink::GetTrack (4).GetData (sector);
                auto          place = image.begin() + (4 * 16 + order[sector]) * 256;

                Assert::AreEqual (sector != 9, std::equal (data.begin(), data.end(), place), std::format (L"sector {}", sector).c_str());
                Assert::IsTrue (sector != 9 || std::all_of (place, place + 256, [] (Byte each) { return each == 0; }), L"zeros");
            }
        }
    }


    TEST_METHOD (Results_EncodeThenDecode_AreTheSame)
    {
        FakeRecoveryLink   link;
        ReadTest           test;
        ReadTestData       data;
        ReadTestData       found;
        DiagnosticReport   report;
        std::vector<Byte>  results;
        HRESULT            hrDecode = S_OK;



        link.failures[{ 4, 9 }] = FakeRecoveryLink::kNeverReads;
        link.angles[4]          = { 3, 8, 400 };

        AssertSucceeded (test.Run (link, MakeOptions()));

        data                   = test.GetData();
        data.owners.isKnown    = true;
        data.owners.files      = { "HELLO", "STARTUP" };
        data.owners.volumeName = "/DISK";
        data.owners.owners[5]  = 1;
        data.comparedRunId     = "r12";
        data.comparedLabel     = "Built-in";

        data.Encode (results);
        AssertSucceeded (ReadTestData::Decode (results, found));

        Assert::IsTrue (data.classes  == found.classes);
        Assert::IsTrue (data.failures == found.failures);
        Assert::IsTrue (data.owners.owners == found.owners.owners);
        Assert::IsTrue (data.owners.files  == found.owners.files);
        Assert::AreEqual<std::string> ("/DISK", found.owners.volumeName);
        Assert::IsTrue (found.owners.isKnown);
        Assert::AreEqual<int> (400, found.angles[4].nibbles);
        Assert::AreEqual<std::string> ("r12",      found.comparedRunId);
        Assert::AreEqual<std::string> ("Built-in", found.comparedLabel);

        AssertSucceeded (test.Decode (results, report));
        Assert::AreEqual<int> (2, report.drive.drive);
        Assert::AreEqual<std::string> ("Sectors: 47 good, 0 weak, 1 unreadable, 512 not read", report.summary);

        for (size_t size : { (size_t) 0, (size_t) 8, results.size() / 2, results.size() - 1 })
        {
            hrDecode = ReadTestData::Decode (std::span<const Byte> (results).first (size), found);

            Assert::IsTrue (FAILED (hrDecode), std::format (L"{} bytes", size).c_str());
        }

        results[0] = 7;
        hrDecode   = ReadTestData::Decode (results, found);

        Assert::IsTrue (FAILED (hrDecode), L"another test's results");
    }
};





