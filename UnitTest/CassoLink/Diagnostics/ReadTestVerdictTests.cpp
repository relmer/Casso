#include "Pch.h"

#include "CassoLink/Diagnostics/ReadTestVerdict.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestVerdictTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ReadTestVerdictTests)
{
public:

    static ReadTestData  MakeData (const std::vector<std::pair<int, int>> & unreadable = {}, const std::vector<std::pair<int, int>> & weak = {})
    {
        ReadTestData  data;



        data.status = DiagnosticStatus::Complete;
        data.classes.fill (ReadClass::Good);

        for (const auto & [track, sector] : unreadable)
        {
            data.classes[ReadTestData::GetIndex (track, sector)] = ReadClass::Unreadable;
        }

        for (const auto & [track, sector] : weak)
        {
            data.classes[ReadTestData::GetIndex (track, sector)] = ReadClass::Weak;
        }

        return data;
    }


    //  Every sector of the tracks unreadable, with no data field.
    static ReadTestData  MakeProtected (const std::vector<int> & tracks, const std::vector<std::pair<int, int>> & unreadable = {})
    {
        ReadTestData  data = MakeData (unreadable);



        for (int track : tracks)
        {
            for (int sector = 0; sector < ReadTestData::kSectorsPerTrack; sector++)
            {
                data.classes[ReadTestData::GetIndex (track, sector)] = ReadClass::Unreadable;
                data.noData.set (ReadTestData::GetIndex (track, sector));
            }
        }

        return data;
    }


    static void  AssertCompare (ReadComparison expected, const ReadTestData & first, const ReadTestData & second)
    {
        Assert::AreEqual<int> ((int) expected, (int) ReadTestVerdict::Compare (first, second));
    }


    TEST_METHOD (CleanDisk_ReadsCleanly)
    {
        ReadTestData  data = MakeData();



        Assert::AreEqual<std::wstring> (L"This disk reads cleanly", ReadTestVerdict::GetHeading (data));
        Assert::AreEqual<std::wstring> (L"All 560 sectors were read twice with no retries.", ReadTestVerdict::GetDetail (data));
        Assert::IsTrue (ReadTestVerdict::GetNextStep (data).empty());
    }


    TEST_METHOD (UnreadableSectors_ListTheTracks)
    {
        ReadTestData  data = MakeData ({ { 28, 1 }, { 29, 4 }, { 30, 9 } }, { { 12, 3 } });



        Assert::AreEqual<std::wstring> (L"Tracks 28 to 30 don't read fully", ReadTestVerdict::GetHeading (data));
        Assert::IsTrue (ReadTestVerdict::GetDetail (data).starts_with (L"3 sectors are unreadable and 1 is weak."));
        Assert::IsFalse (ReadTestVerdict::GetNextStep (data).empty());
        Assert::AreEqual<std::wstring> (L"Track 7 doesn't read fully", ReadTestVerdict::GetHeading (MakeData ({ { 7, 0 } })));
    }


    TEST_METHOD (WeakSectorsAlone_AreCountedApart)
    {
        ReadTestData  data = MakeData ({}, { { 12, 3 } });



        Assert::AreEqual<std::wstring> (L"This disk reads but has a weak sector", ReadTestVerdict::GetHeading (data));
        Assert::IsTrue (ReadTestVerdict::GetDetail (data).starts_with (L"1 sector was read only after a retry."));
    }


    TEST_METHOD (WholeTracksWithNoData_MayBeProtected)
    {
        ReadTestData  data   = MakeProtected ({ 3, 4, 6 });
        ReadTestData  mixed  = MakeProtected ({ 3 }, { { 20, 5 } });
        ReadTestData  oneOff = MakeProtected ({ 3 });
        ReadTestData  noAddr = MakeProtected ({ 3 });



        Assert::IsTrue (data.IsOnlyProtected());
        Assert::AreEqual<std::wstring> (L"This disk may be copy-protected", ReadTestVerdict::GetHeading (data));
        Assert::AreEqual<std::wstring> (L"These results may not be valid, because copy protection is often designed to cause read errors. Tracks 3 to 4 and 6 have no standard data. The other tracks have no errors.", ReadTestVerdict::GetDetail (data));
        Assert::IsTrue (ReadTestVerdict::GetNextStep (data).starts_with (L"These tracks aren't a sign of a bad disk or drive."));

        Assert::IsFalse (mixed.IsOnlyProtected());
        Assert::AreEqual<std::wstring> (L"This disk may be copy-protected", ReadTestVerdict::GetHeading (mixed));
        Assert::AreEqual<std::wstring> (L"These results may not be valid, because copy protection is often designed to cause read errors. Track 3 has no standard data. On the other tracks, 1 sector is unreadable.", ReadTestVerdict::GetDetail (mixed));
        Assert::IsTrue (ReadTestVerdict::GetNextStep (mixed).starts_with (L"Next, read this disk in another drive"));

        //  One sector of the track reads
        oneOff.classes[ReadTestData::GetIndex (3, 8)] = ReadClass::Good;
        Assert::IsTrue (oneOff.GetProtectedTracks().empty());
        Assert::AreEqual<std::wstring> (L"Track 3 doesn't read fully", ReadTestVerdict::GetHeading (oneOff));

        //  One sector's address field doesn't read
        noAddr.noData.reset (ReadTestData::GetIndex (3, 8));
        Assert::IsTrue (noAddr.GetProtectedTracks().empty());

        AssertCompare (ReadComparison::Protected,  data, mixed);
        AssertCompare (ReadComparison::FirstDrive, data, MakeData());
    }


    TEST_METHOD (GetCountsText_HasUnitsForEachKind)
    {
        Assert::AreEqual<std::wstring> (L"3 unreadable sectors, 1 weak sector", ReadTestVerdict::GetCountsText (MakeData ({ { 28, 1 }, { 29, 4 }, { 30, 9 } }, { { 12, 3 } }).GetCounts()));
        Assert::AreEqual<std::wstring> (L"2 weak sectors",                      ReadTestVerdict::GetCountsText (MakeData ({}, { { 1, 1 }, { 2, 2 } }).GetCounts()));
        Assert::AreEqual<std::wstring> (L"1 unreadable sector",                 ReadTestVerdict::GetCountsText (MakeData ({ { 1, 1 } }).GetCounts()));
        Assert::IsTrue                 (ReadTestVerdict::GetCountsText (MakeData().GetCounts()).empty());
    }





    //  The heading has the number of tracks, so the detail has the list.
    TEST_METHOD (ManyTracks_AreListedInTheDetail)
    {
        ReadTestData  errors = MakeData ({ { 1, 0 }, { 5, 9 }, { 12, 3 }, { 20, 7 }, { 31, 2 } });



        Assert::AreEqual<std::wstring> (L"5 tracks don't read fully", ReadTestVerdict::GetHeading (errors));
        Assert::IsTrue (ReadTestVerdict::GetDetail (errors).find (L"The errors are on tracks 1, 5, 12, 20, and 31.") != std::wstring::npos);
        Assert::IsTrue (ReadTestVerdict::GetDetail (MakeProtected ({ 1, 3, 5, 7, 9 })).find (L"5 tracks have no standard data: every other track from 1 to 9.") != std::wstring::npos);
    }





    //  The errors have no cause in any text.
    TEST_METHOD (GetRows_ErrorsInAFileAndInFreeSpace_ListsBoth)
    {
        ReadTestData  data = MakeData ({ { 28, 1 }, { 29, 4 }, { 30, 9 } });



        data.owners.isKnown = true;
        data.owners.files   = { "HELLO" };
        data.owners.owners.fill (SectorOwners::kFree);
        Assert::AreEqual<std::wstring> (L"None, all in free space", ReadTestVerdict::GetRows (data)[0].value);

        data.owners.owners[ReadTestData::GetIndex (28, 1)] = 0;

        auto  rows = ReadTestVerdict::GetRows (data);

        Assert::AreEqual<size_t> (2, rows.size());
        Assert::AreEqual<std::wstring> (L"HELLO",                 rows[0].name);
        Assert::AreEqual<std::wstring> (L"1 unreadable",          rows[0].value);
        Assert::AreEqual<std::wstring> (L"Free space",            rows[1].name);
        Assert::AreEqual<std::wstring> (L"2 sectors with errors", rows[1].value);
    }


    TEST_METHOD (GetDetail_StoppedInTheSecondRead_HasNoRetries)
    {
        ReadTestData  data = MakeData();



        data.status = DiagnosticStatus::Canceled;

        Assert::AreEqual<std::wstring> (L"The test didn't finish", ReadTestVerdict::GetHeading (data));
        Assert::AreEqual<std::wstring> (L"All 560 sectors were read with no retries, but some were read only once.", ReadTestVerdict::GetDetail (data));
    }


    TEST_METHOD (GetRows_StoppedTest_HasWhatWasReadOfEachFile)
    {
        ReadTestData                       data = MakeData();
        std::vector<ReadTestVerdict::Row>  rows;



        data.status         = DiagnosticStatus::Canceled;
        data.owners.isKnown = true;
        data.owners.files   = { "WHOLE", "PART", "INDEX" };
        data.owners.owners.fill (SectorOwners::kFree);

        data.owners.owners[ReadTestData::GetIndex (3, 0)] = 0;
        data.owners.owners[ReadTestData::GetIndex (3, 1)] = 0;
        data.owners.owners[ReadTestData::GetIndex (3, 2)] = 1;
        data.owners.owners[ReadTestData::GetIndex (9, 2)] = 1;
        data.classes[ReadTestData::GetIndex (9, 2)]       = ReadClass::NotRead;

        rows = ReadTestVerdict::GetRows (data);

        Assert::AreEqual<size_t> (3, rows.size());
        Assert::AreEqual<std::wstring> (L"2 sectors",           rows[0].value);
        Assert::AreEqual<std::wstring> (L"1 of 2 sectors read", rows[1].value);
        Assert::AreEqual<std::wstring> (L"Not read",            rows[2].value);
    }


    static void  AssertNoClaimOfDamage (const ReadTestData & data)
    {
        std::wstring  text = ReadTestVerdict::GetHeading (data) + ReadTestVerdict::GetDetail (data) + ReadTestVerdict::GetNextStep (data);



        Assert::IsTrue (text.find (L"damage") == std::wstring::npos && text.find (L"scratch") == std::wstring::npos);
    }


    TEST_METHOD (Text_HasNoClaimOfDamage)
    {
        AssertNoClaimOfDamage (MakeData ({ { 28, 1 }, { 29, 4 } }));
        AssertNoClaimOfDamage (MakeData ({}, { { 3, 3 } }));
        AssertNoClaimOfDamage (MakeData());
    }


    TEST_METHOD (GetTracksText_ListsRanges)
    {
        Assert::AreEqual<std::wstring> (L"Track 3",                    ReadTestVerdict::GetTracksText ({ 3 }));
        Assert::AreEqual<std::wstring> (L"Tracks 3 and 9",             ReadTestVerdict::GetTracksText ({ 3, 9 }));
        Assert::AreEqual<std::wstring> (L"Tracks 3, 17, and 28 to 30", ReadTestVerdict::GetTracksText ({ 3, 17, 28, 29, 30 }));
        Assert::AreEqual<std::wstring> (L"5 tracks",                   ReadTestVerdict::GetTracksText ({ 1, 3, 5, 7, 9 }));

        Assert::AreEqual<std::wstring> (L"every other track from 1 to 9", ReadTestVerdict::GetTrackListText ({ 1, 3, 5, 7, 9 }));
        Assert::AreEqual<std::wstring> (L"tracks 1, 3, 5, 7, and 10",     ReadTestVerdict::GetTrackListText ({ 1, 3, 5, 7, 10 }));
        Assert::AreEqual<std::wstring> (L"Errors on track 7",             ReadTestVerdict::GetErrorAreaText ({ 7 }));
    }


    //  On the heap, since a test with several of them is over the stack limit.
    static std::unique_ptr<ReadTestData>  NewData (const std::vector<std::pair<int, int>> & unreadable = {}, const std::vector<std::pair<int, int>> & weak = {})
    {
        return std::make_unique<ReadTestData> (MakeData (unreadable, weak));
    }


    TEST_METHOD (Compare_EachVerdict)
    {
        std::unique_ptr<ReadTestData>  clean    = NewData();
        std::unique_ptr<ReadTestData>  errors   = NewData ({ { 28, 1 }, { 29, 4 }, { 30, 9 }, { 31, 2 } });
        std::unique_ptr<ReadTestData>  beside   = NewData ({ { 28, 2 }, { 29, 4 }, { 30, 8 } }, { { 31, 2 } });
        std::unique_ptr<ReadTestData>  others   = NewData ({ { 2, 1 }, { 5, 4 }, { 9, 9 } });
        std::unique_ptr<ReadTestData>  canceled = NewData();



        canceled->status = DiagnosticStatus::Canceled;

        AssertCompare (ReadComparison::BothClean,    *clean,  *clean);
        AssertCompare (ReadComparison::Disk,         *errors, *beside);
        AssertCompare (ReadComparison::Disk,         *beside, *errors);
        AssertCompare (ReadComparison::FirstDrive,   *errors, *clean);
        AssertCompare (ReadComparison::SecondDrive,  *clean,  *errors);
        AssertCompare (ReadComparison::Undetermined, *errors, *others);
        AssertCompare (ReadComparison::Undetermined, *errors, *canceled);
    }


    TEST_METHOD (GetCommonErrors_HasBothSectorsOfAPair)
    {
        ReadTestData       first  = MakeData ({ { 28, 0 }, { 5, 5 } });
        ReadTestData       second = MakeData ({ { 28, 15 } });
        std::vector<Byte>  common = ReadTestVerdict::GetCommonErrors (first, second);



        Assert::AreEqual<int> (1, common[ReadTestData::GetIndex (28, 0)]);
        Assert::AreEqual<int> (1, common[ReadTestData::GetIndex (28, 15)]);
        Assert::AreEqual<int> (0, common[ReadTestData::GetIndex (5, 5)]);
        Assert::AreEqual<ptrdiff_t> (2, std::count (common.begin(), common.end(), (Byte) 1));
    }


    TEST_METHOD (GetSectorText_HasTheClassReadsAndFile)
    {
        ReadTestData  data = MakeData ({}, { { 2, 3 } });
        size_t        at   = ReadTestData::GetIndex (2, 3);



        data.failures[at]      = 2;
        data.owners.isKnown    = true;
        data.owners.files      = { "HELLO" };
        data.owners.owners[at] = 0;

        Assert::AreEqual<std::wstring> (L"Track 2, sector 3\nWeak, read after a retry\n2 failed reads\nHELLO", ReadTestVerdict::GetSectorText (data, 2, 3));
    }
};





