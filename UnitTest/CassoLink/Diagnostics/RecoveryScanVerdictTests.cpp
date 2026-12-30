#include "Pch.h"

#include "../../HResultAssert.h"
#include "CassoLink/Diagnostics/RecoveryScanVerdict.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RecoveryScanVerdictTests
//
//  The text of a recovery scan: its heading, the count of each class, the
//  sectors listed by track, and the text while it runs.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RecoveryScanVerdictTests)
{
public:

    static RecoveryScanData  MakeData (DiagnosticStatus status = DiagnosticStatus::Complete)
    {
        RecoveryScanData  data;



        data.status = status;
        data.classes.fill (SectorClass::Good);

        return data;
    }


    TEST_METHOD (GoodDisk_HasEverySectorRead_AndNoRows)
    {
        RecoveryScanData  data = MakeData();



        Assert::AreEqual<std::wstring> (L"Every sector was read",          RecoveryScanVerdict::GetHeading (data));
        Assert::AreEqual<std::wstring> (L"560 of 560 sectors are good.",   RecoveryScanVerdict::GetDetail (data));
        Assert::AreEqual<std::wstring> (L"No unreadable sectors so far",   RecoveryScanVerdict::GetErrorsText (data));
        Assert::IsTrue (RecoveryScanVerdict::GetRows (data).empty());
    }


    TEST_METHOD (GetErrorsText_HasTheRecoveredShareOfTheFailedSectors)
    {
        RecoveryScanData  data = MakeData();



        data.classes[RecoveryScanData::GetIndex (5, 0)] = SectorClass::Unreadable;
        Assert::AreEqual<std::wstring> (L"0 of 1 sector recovered so far", RecoveryScanVerdict::GetErrorsText (data));

        data.classes[RecoveryScanData::GetIndex (5, 1)] = SectorClass::Recovered;
        data.classes[RecoveryScanData::GetIndex (5, 2)] = SectorClass::Reconstructed;
        Assert::AreEqual<std::wstring> (L"2 of 3 sectors recovered so far", RecoveryScanVerdict::GetErrorsText (data));
    }


    TEST_METHOD (RecoveredSectors_AreCountedApartFromReconstructed)
    {
        RecoveryScanData  data = MakeData();



        data.classes[RecoveryScanData::GetIndex (3, 1)] = SectorClass::Recovered;
        data.classes[RecoveryScanData::GetIndex (3, 2)] = SectorClass::Recovered;
        data.classes[RecoveryScanData::GetIndex (4, 7)] = SectorClass::Reconstructed;

        Assert::AreEqual<std::wstring> (L"Every sector was recovered", RecoveryScanVerdict::GetHeading (data));
        Assert::AreEqual<std::wstring> (L"557 of 560 sectors are good. 2 sectors were recovered from several reads that match. 1 sector was reconstructed, and may have errors.",
                                        RecoveryScanVerdict::GetDetail (data));
        Assert::AreEqual<size_t> (1, RecoveryScanVerdict::GetRows (data).size());
        Assert::AreEqual<std::wstring> (L"Track 4, reconstructed", RecoveryScanVerdict::GetRows (data)[0].name);
        Assert::AreEqual<std::wstring> (L"Sector 7",               RecoveryScanVerdict::GetRows (data)[0].value);
    }


    TEST_METHOD (Effort_HasTheRetriesAndTheTurns)
    {
        RecoveryScanData  data = MakeData();



        Assert::AreEqual<std::wstring> (L"", RecoveryScanVerdict::GetEffortText (data));

        data.classes[RecoveryScanData::GetIndex (29, 4)]        = SectorClass::Unreadable;
        data.effort.retries[RecoveryScanData::GetIndex (29, 4)] = 3;
        data.effort.turns[29]                                   = 50;

        Assert::AreEqual<std::wstring> (L"Failed sectors were retried up to 3 times. 1 track was then read for 50 revolutions.", RecoveryScanVerdict::GetEffortText (data));
        Assert::AreEqual<std::wstring> (L"Track 29, sector 4\nUnreadable\nRetried 3 times\nTrack read for 50 revolutions", RecoveryScanVerdict::GetSectorText (data, 29, 4));
        Assert::AreEqual<std::wstring> (L"Track 29, sector 5\nGood", RecoveryScanVerdict::GetSectorText (data, 29, 5));

        data.effort.turns[30] = 8;

        Assert::AreEqual<std::wstring> (L"Failed sectors were retried up to 3 times. 2 tracks were then read for up to 50 revolutions each.", RecoveryScanVerdict::GetEffortText (data));
        Assert::IsTrue (RecoveryScanVerdict::GetDetail (data).ends_with (RecoveryScanVerdict::GetEffortText (data)));
    }


    TEST_METHOD (UnreadableSectors_AreListedByTrack)
    {
        RecoveryScanData                       data = MakeData();
        std::vector<RecoveryScanVerdict::Row>  rows;



        for (int sector : { 0, 1, 2, 5, 9 })
        {
            data.classes[RecoveryScanData::GetIndex (28, sector)] = SectorClass::Unreadable;
        }

        for (int sector = 0; sector < DiskRecoveryScan::kSectorsPerTrack; sector++)
        {
            data.classes[RecoveryScanData::GetIndex (30, sector)] = SectorClass::Unreadable;
        }

        rows = RecoveryScanVerdict::GetRows (data);

        Assert::AreEqual<std::wstring> (L"21 sectors couldn't be recovered", RecoveryScanVerdict::GetHeading (data));
        Assert::AreEqual<size_t> (2, rows.size());
        Assert::AreEqual<std::wstring> (L"Track 28, unreadable",       rows[0].name);
        Assert::AreEqual<std::wstring> (L"Sectors 0 to 2, 5, and 9",   rows[0].value);
        Assert::AreEqual<std::wstring> (L"Track 30, unreadable",       rows[1].name);
        Assert::AreEqual<std::wstring> (L"All sectors",                rows[1].value);
        Assert::AreEqual<std::wstring> (L"Track 28, sector 5\nUnreadable", RecoveryScanVerdict::GetSectorText (data, 28, 5));
    }


    TEST_METHOD (StoppedScan_HasTheCountNotRead)
    {
        RecoveryScanData  data = MakeData (DiagnosticStatus::Canceled);



        std::fill (data.classes.begin() + 100, data.classes.end(), SectorClass::NotRead);
        std::fill (data.classes.begin(), data.classes.begin() + 100, SectorClass::ReadOnce);

        Assert::AreEqual<std::wstring> (L"The scan didn't finish", RecoveryScanVerdict::GetHeading (data));
        Assert::AreEqual<std::wstring> (L"100 sectors were read only once. 460 sectors weren't read.", RecoveryScanVerdict::GetDetail (data));
        Assert::AreEqual<std::wstring> (L"100 of 560 sectors read", RecoveryScanVerdict::GetCountText (data));

        data.classes.fill (SectorClass::NotRead);
        Assert::AreEqual<std::wstring> (L"Nothing was read", RecoveryScanVerdict::GetHeading (data));

        data.status = DiagnosticStatus::NoDisk;
        Assert::AreEqual<std::wstring> (L"There's no disk to read", RecoveryScanVerdict::GetHeading (data));
    }


    TEST_METHOD (PhaseText_EachPhase)
    {
        RecoveryProgress  progress { RecoveryPhase::ReadingOnce, 7, 0, 12, 50 };



        Assert::AreEqual<std::wstring> (L"Reading track 7 of 34", RecoveryScanVerdict::GetPhaseText (progress));

        progress.phase = RecoveryPhase::Rereading;
        Assert::AreEqual<std::wstring> (L"Retrying track 7", RecoveryScanVerdict::GetPhaseText (progress));

        progress.phase = RecoveryPhase::Confirming;
        Assert::AreEqual<std::wstring> (L"Reading track 7 of 34 a second time", RecoveryScanVerdict::GetPhaseText (progress));

        progress.phase = RecoveryPhase::Capturing;
        Assert::AreEqual<std::wstring> (L"Recovering track 7, turn 12 of 50", RecoveryScanVerdict::GetPhaseText (progress));
    }
};
