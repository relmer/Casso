#include "Pch.h"

#include "../../HResultAssert.h"
#include "../../UiTests/InMemoryFileSystem.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "CassoLink/Diagnostics/DiskDiagnosisText.h"
#include "CassoLink/Diagnostics/DiskMatch.h"
#include "CassoLink/Diagnostics/ReadTestData.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskCatalogTests
//
//  The disks of the catalog: a disk's two sides, a disk with only a name, two
//  entries that become one, and the disk whose data a new read matches.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskCatalogTests)
{
public:

    static constexpr const wchar_t  * kRoot = L"C:/Profile";
    static constexpr const char     * kA    = "00112233445566778899AABBCCDDEEFF";
    static constexpr const char     * kB    = "FFEEDDCCBBAA99887766554433221100";
    static constexpr const char     * kC    = "0102030405060708090A0B0C0D0E0F10";


    static DiagnosticRun  MakeRun (const std::string & driveId, const std::string & diskId, const char * timestamp, const ReadTestData & data)
    {
        DiagnosticRun     run;
        DiagnosticReport  report;



        report.testId    = ReadTestData::kTestId;
        report.status    = DiagnosticStatus::Complete;
        report.timestamp = timestamp;
        data.Encode (report.results);

        run.id        = timestamp;
        run.timestamp = timestamp;
        run.driveId   = driveId;
        run.diskId    = diskId;
        run.status    = DiagnosticStatus::Complete;
        run.reports.push_back (report);

        return run;
    }


    //  `count` sectors with checksums that depend on `seed`.
    static ReadTestData  MakeData (int count, Word seed)
    {
        ReadTestData  data;



        data.status = DiagnosticStatus::Complete;
        data.classes.fill (ReadClass::Good);

        for (int at = 0; at < count; at++)
        {
            data.checksums[(size_t) at] = (Word) (seed + at);
        }

        return data;
    }


    TEST_METHOD (TwoSides_EachHaveALabel_AndAreSaved)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store  (fs, kRoot);
        DiagnosticStore     loaded (fs, kRoot);
        HRESULT             hrThird = S_OK;



        AssertSucceeded (store.AddDiskByName (kA, "Boot disk", DiskSide::B));
        AssertSucceeded (store.AddOtherSide  (kA, kB));
        hrThird = store.AddOtherSide (kA, kC);
        Assert::IsTrue (FAILED (hrThird), L"a disk has two sides");
        Assert::AreEqual (std::string ("Boot disk"), store.FindDisk (kB)->label, L"the first side's until it is renamed");
        AssertSucceeded (store.RenameDisk (kB, "Games"));
        AssertSucceeded (store.Save());
        AssertSucceeded (loaded.Load());

        Assert::AreEqual (std::string ("Boot disk"), loaded.FindDisk (kA)->label);
        Assert::AreEqual (std::string ("Games"),     loaded.FindDisk (kB)->label);
        Assert::IsTrue (loaded.FindDisk (kA)->side == DiskSide::B);
        Assert::IsTrue (loaded.FindDisk (kB)->side == DiskSide::A);
        Assert::IsTrue (loaded.FindDisk (kA)->isByName);
        Assert::AreEqual (std::string (kB), loaded.FindDisk (kA)->otherSideId);
        Assert::IsTrue  (loaded.FindDisk (kB)->IsFirstSide());
        Assert::IsFalse (loaded.FindDisk (kA)->IsFirstSide());
        Assert::AreEqual (std::string ("Boot disk, side B"), DiskDiagnosisText::GetDiskLabel (*loaded.FindDisk (kA)));

        AssertSucceeded (loaded.DeleteDisk (kA));
        Assert::IsTrue (loaded.GetCatalog().disks.empty(), L"both sides are deleted");
    }


    TEST_METHOD (OneSide_HasNoSideInItsLabel)
    {
        TestDisk  disk;



        disk.id    = kA;
        disk.label = "Scratch disk 1";

        Assert::AreEqual (std::string ("Scratch disk 1"), DiskDiagnosisText::GetDiskLabel (disk));
        Assert::IsTrue (disk.IsFirstSide());
    }


    TEST_METHOD (MergeDisk_MovesTheRuns_AndTheOtherSide)
    {
        InMemoryFileSystem          fs;
        DiagnosticStore             store  (fs, kRoot);
        DiagnosticStore             loaded (fs, kRoot);
        std::string                 driveId = store.AddDrive ("Drive", DriveKind::DiskII, false);
        DiagnosticRun               run     = MakeRun (driveId, kA, "2026-12-12T10:00:00Z", MakeData (0, 0));
        std::vector<DiagnosticRun>  runs;
        size_t                      unreadable = 0;
        HRESULT                     hrAgain    = S_OK;



        AssertSucceeded (store.AddDisk       (kA, "Scratch disk 1", false));
        AssertSucceeded (store.AddOtherSide  (kA, kB));
        AssertSucceeded (store.AddDiskByName (kC, "Boot disk", DiskSide::A));
        AssertSucceeded (store.SaveRun (run));
        AssertSucceeded (store.MergeDisk (kA, kC));
        AssertSucceeded (store.Save());
        AssertSucceeded (loaded.Load());
        AssertSucceeded (loaded.ListRuns (driveId, runs, unreadable));

        Assert::AreEqual<size_t> (2, loaded.GetCatalog().disks.size());
        Assert::AreEqual (std::string (kC), loaded.FindDisk (kA)->id, L"the ID that is on the disk finds the entry");
        Assert::AreEqual (std::string (kC), runs[0].diskId);
        Assert::AreEqual (std::string (kB), loaded.FindDisk (kC)->otherSideId);
        Assert::AreEqual (std::string ("Boot disk"), loaded.FindDisk (kB)->label);
        Assert::IsFalse (loaded.FindDisk (kC)->isByName, L"an ID was written on it");
        hrAgain = loaded.MergeDisk (kC, kA);
        Assert::IsTrue (FAILED (hrAgain), L"they are one disk");
    }


    TEST_METHOD (MergeDisk_AnOtherSideWithALabel_IsNotRenamed)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);



        AssertSucceeded (store.AddDisk       (kA, "Scratch disk 1", false));
        AssertSucceeded (store.AddOtherSide  (kA, kB));
        AssertSucceeded (store.RenameDisk    (kB, "Games"));
        AssertSucceeded (store.AddDiskByName (kC, "Boot disk", DiskSide::A));
        AssertSucceeded (store.MergeDisk     (kA, kC));

        Assert::AreEqual (std::string (kC), store.FindDisk (kB)->otherSideId);
        Assert::AreEqual (std::string ("Games"), store.FindDisk (kB)->label);
    }


    TEST_METHOD (Checksums_AreSaved_AndAnEmptySectorHasNone)
    {
        ReadTestData           data   = MakeData (100, 500);
        ReadTestData           loaded;
        std::vector<Byte>      area;
        std::array<Byte, 256>  sector = {};



        data.Encode (area);
        AssertSucceeded (ReadTestData::Decode (area, loaded));
        Assert::IsTrue (loaded.checksums == data.checksums);
        Assert::IsTrue (loaded.HasChecksums());

        //  The checksums, and the length of the empty volume name and the bits
        //  of the sectors with no data field after them.
        area.resize (area.size() - ReadTestData::kSectorCount * 2 - 1 - ReadTestData::kSectorCount / 8);
        AssertSucceeded (ReadTestData::Decode (area, loaded), L"a run saved without checksums");
        Assert::IsFalse (loaded.HasChecksums());

        Assert::AreEqual<int> (0, ReadTestData::ComputeChecksum (sector));
        sector[7] = 1;
        Assert::AreNotEqual<int> (0, ReadTestData::ComputeChecksum (sector));
    }


    TEST_METHOD (Match_IsTheDiskWithTheSameSectors)
    {
        InMemoryFileSystem          fs;
        DiagnosticStore             store (fs, kRoot);
        DiskDiagnosis::RunsByDrive  runs;
        ReadTestData                data = MakeData (200, 1000);
        DiskMatch                   match;



        AssertSucceeded (store.AddDiskByName (kA, "One", DiskSide::A));
        AssertSucceeded (store.AddDiskByName (kB, "Two", DiskSide::A));

        data.owners.volumeName = "/TWO";

        runs["d1"] = { MakeRun ("d1", kA, "2026-12-12T10:00:00Z", MakeData (200, 5000)), MakeRun ("d1", kB, "2026-12-12T11:00:00Z", data), MakeRun ("d1", "", "2026-12-12T12:00:00Z", data) };

        for (size_t at = 0; at < 4; at++)
        {
            data.checksums[at] = 9;
        }

        match = DiskMatch::Find (store.GetCatalog(), runs, data, "2026-12-12T12:00:00Z");
        Assert::AreEqual (std::string (kB), match.diskId);
        Assert::AreEqual (196, match.matched);
        Assert::AreEqual (200, match.compared);

        //  A disk in use, with a quarter of its sectors written again.
        for (size_t at = 0; at < 50; at++)
        {
            data.checksums[at] = 9;
        }

        Assert::AreEqual (std::string (kB), DiskMatch::Find (store.GetCatalog(), runs, data, "2026-12-12T12:00:00Z").diskId, L"three quarters match");

        data.checksums[50] = 9;
        Assert::IsFalse (DiskMatch::Find (store.GetCatalog(), runs, data, "2026-12-12T12:00:00Z").IsFound(), L"fewer than three quarters match");

        runs["d1"].push_back (MakeRun ("d1", kB, "2026-12-12T13:00:00Z", MakeData (200, 7000)));
        Assert::IsFalse (DiskMatch::Find (store.GetCatalog(), runs, data, "").IsFound(), L"the newest read of the disk has other data");
        Assert::IsFalse (DiskMatch::Find (store.GetCatalog(), runs, MakeData (DiskMatch::kMinCompared - 1, 7000), "").IsFound(), L"too few sectors to compare");
        Assert::IsFalse (DiskMatch::HasEnoughData (MakeData (DiskMatch::kMinCompared - 1, 7000)));
        Assert::IsTrue  (DiskMatch::HasEnoughData (MakeData (DiskMatch::kMinCompared,     7000)));
    }


    //  A sector that is empty on one disk and has data on the other counts
    //  against a match.
    TEST_METHOD (Match_IsNotAFullDiskWithTheSameSystemFiles)
    {
        InMemoryFileSystem          fs;
        DiagnosticStore             store (fs, kRoot);
        DiskDiagnosis::RunsByDrive  runs;
        ReadTestData                weak = MakeData (200, 1000);



        AssertSucceeded (store.AddDiskByName (kA, "Full", DiskSide::A));

        runs["d1"] = { MakeRun ("d1", kA, "2026-12-12T10:00:00Z", MakeData (200, 1000)) };

        Assert::IsFalse (DiskMatch::Find (store.GetCatalog(), runs, MakeData (120, 1000), "").IsFound(), L"every sector in use on both disks matches");

        for (size_t at = 0; at < 100; at++)
        {
            weak.classes[at]   = ReadClass::Unreadable;
            weak.checksums[at] = 0;
        }

        Assert::AreEqual (std::string (kA), DiskMatch::Find (store.GetCatalog(), runs, weak, "").diskId, L"a sector that didn't read isn't compared");

        for (size_t at = 200; at < 400; at++)
        {
            weak.classes[at] = ReadClass::NotRead;
        }

        Assert::IsFalse (DiskMatch::Find (store.GetCatalog(), runs, weak, "").IsFound(), L"a read that was stopped before half of the disk");
    }


    TEST_METHOD (Match_IsNotADiskWithAnotherVolumeName)
    {
        InMemoryFileSystem          fs;
        DiagnosticStore             store (fs, kRoot);
        DiskDiagnosis::RunsByDrive  runs;
        ReadTestData                data = MakeData (120, 1000);



        AssertSucceeded (store.AddDiskByName (kA, "One", DiskSide::A));

        data.owners.volumeName = "/ONE";
        runs["d1"]             = { MakeRun ("d1", kA, "2026-12-12T10:00:00Z", data) };
        Assert::IsTrue  (DiskMatch::Find (store.GetCatalog(), runs, data, "").IsFound(), L"the same name");
        Assert::IsFalse (DiskMatch::IsAnotherDisk (kA, runs, data));

        data.owners.volumeName = "/TWO";
        Assert::IsFalse (DiskMatch::Find (store.GetCatalog(), runs, data, "").IsFound(), L"another name");
        Assert::IsTrue  (DiskMatch::IsAnotherDisk (kA, runs, data));

        data.owners.volumeName.clear();
        Assert::IsTrue  (DiskMatch::Find (store.GetCatalog(), runs, data, "").IsFound(), L"no name, and every sector matches");

        //  Two disks with the same system files and no name to compare, as read
        //  on a //c.
        for (size_t at = 0; at < 27; at++)
        {
            data.checksums[at] = 9;
        }

        Assert::IsFalse (DiskMatch::Find (store.GetCatalog(), runs, data, "").IsFound(), L"no name, and 78 percent match");
        Assert::IsTrue  (DiskMatch::IsAnotherDisk (kA, runs, MakeData (120, 9000)), L"other data");
        Assert::IsFalse (DiskMatch::IsAnotherDisk (kB, runs, data), L"a disk with no read to compare");
    }


    //  Two new DOS 3.3 disks: the same DOS, volume number, and nothing else.
    TEST_METHOD (Match_DoesNotCompareTheBootArea)
    {
        InMemoryFileSystem          fs;
        DiagnosticStore             store (fs, kRoot);
        DiskDiagnosis::RunsByDrive  runs;
        ReadTestData                data = MakeData (120, 1000);



        AssertSucceeded (store.AddDiskByName (kA, "One", DiskSide::A));

        data.owners.volumeName = "DOS 3.3 volume 254";
        runs["d1"]             = { MakeRun ("d1", kA, "2026-12-12T10:00:00Z", data) };
        Assert::IsTrue (DiskMatch::Find (store.GetCatalog(), runs, data, "").IsFound(), L"files");

        std::fill_n (data.owners.owners.begin(), 100, SectorOwners::kBoot);
        Assert::IsFalse (DiskMatch::Find (store.GetCatalog(), runs, data, "").IsFound(), L"the boot area");
    }


    TEST_METHOD (VolumeName_IsSaved_AndARunWithoutOneLoads)
    {
        ReadTestData       data = MakeData (10, 1000);
        ReadTestData       loaded;
        std::vector<Byte>  saved;



        data.owners.volumeName = "/ONE";
        data.noData.set (3);
        data.Encode (saved);

        AssertSucceeded (ReadTestData::Decode (saved, loaded));
        Assert::AreEqual (std::string ("/ONE"), loaded.owners.volumeName);

        Assert::IsTrue (loaded.noData[3]);

        saved.resize (saved.size() - ReadTestData::kSectorCount / 8);
        AssertSucceeded (ReadTestData::Decode (saved, loaded));
        Assert::AreEqual (std::string ("/ONE"), loaded.owners.volumeName);
        Assert::IsTrue (loaded.noData.none(), L"a run from before sectors with no data field were saved");

        saved.resize (saved.size() - 5);
        AssertSucceeded (ReadTestData::Decode (saved, loaded));
        Assert::IsTrue (loaded.owners.volumeName.empty(), L"a run from before the name was saved");
        Assert::IsTrue (loaded.checksums == data.checksums);
    }
};
