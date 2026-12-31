#include "Pch.h"

#include "CassoLink/Diagnostics/FailureDiagnosis.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FailureDiagnosisTests
//
//  Each cause from the passes of a format and verify: a failure that moves
//  with the half-sector format, one with the same sector number, one that
//  wanders, one half only, a whole track, and a rerun that is clean.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FailureDiagnosisTests)
{
public:
    using Passes = std::vector<FailureDiagnosis::PassResults>;

    static constexpr int  kPasses   = 4;
    static constexpr int  kMidpoint = 3;


    static Passes  MakePasses (int count)
    {
        return Passes ((size_t) count, FailureDiagnosis::PassResults ((size_t) TrackVerifyTest::kSectorCount, VerifyResult::Pass));
    }


    static void  Fail (Passes & passes, int pass, int track, int sector)
    {
        passes[(size_t) pass - 1][(size_t) (track * TrackVerifyTest::kSectorsPerTrack + sector)] = VerifyResult::BadDataChecksum;
    }


    static void  FailHalves (Passes & passes, int track, int firstSector, int secondSector)
    {
        Fail (passes, 1, track, firstSector);
        Fail (passes, 2, track, firstSector);
        Fail (passes, 3, track, secondSector);
        Fail (passes, 4, track, secondSector);
    }


    static FailureCause  CauseOf (const Passes & passes)
    {
        return FailureDiagnosis::Classify (passes, kMidpoint, false).cause;
    }


    TEST_METHOD (NoFailures_HaveNoCause)
    {
        Assert::IsTrue (FailureCause::None == CauseOf (MakePasses (kPasses)));
    }


    TEST_METHOD (AFailureThatMovesOneSector_IsABadSpot)
    {
        Passes  passes = MakePasses (kPasses);



        FailHalves (passes, 12, 5, 6);

        FailureDiagnosisResult  result = FailureDiagnosis::Classify (passes, kMidpoint, false);

        Assert::IsTrue (FailureCause::BadSpot == result.cause);
        Assert::AreEqual<size_t> (1, result.spots.size());
        Assert::AreEqual (12, result.spots[0].track);
        Assert::AreEqual (5,  result.spots[0].sector);
    }


    TEST_METHOD (AMoveAcrossSector0_IsABadSpot)
    {
        Passes  forward  = MakePasses (kPasses);
        Passes  backward = MakePasses (kPasses);



        FailHalves (forward,  3, 15, 0);
        FailHalves (backward, 3, 0, 15);

        Assert::IsTrue (FailureCause::BadSpot == CauseOf (forward));
        Assert::IsTrue (FailureCause::BadSpot == CauseOf (backward));
    }


    TEST_METHOD (ASpotAcrossTwoSectors_IsABadSpot)
    {
        Passes  passes = MakePasses (kPasses);



        FailHalves (passes, 20, 7, 8);
        Fail (passes, 1, 20, 8);
        Fail (passes, 2, 20, 8);

        FailureDiagnosisResult  result = FailureDiagnosis::Classify (passes, kMidpoint, false);

        Assert::IsTrue (FailureCause::BadSpot == result.cause);
        Assert::AreEqual<size_t> (2, result.spots.size());
    }


    TEST_METHOD (TheSameSectorNumberInBothHalves_IsUndetermined)
    {
        Passes  passes = MakePasses (kPasses);



        FailHalves (passes, 12, 5, 5);

        FailureDiagnosisResult  result = FailureDiagnosis::Classify (passes, kMidpoint, false);

        Assert::IsTrue (FailureCause::Undetermined == result.cause);
        Assert::IsTrue (result.spots.empty());
    }


    TEST_METHOD (FailuresThatWanderOnTwoTracks_AreTheDrive)
    {
        Passes  passes = MakePasses (kPasses);



        Fail (passes, 1, 9, 2);
        Fail (passes, 4, 30, 11);

        Assert::IsTrue (FailureCause::Drive == CauseOf (passes));
    }


    TEST_METHOD (FailuresThatWanderAcrossATrack_AreTheDrive)
    {
        Passes  passes = MakePasses (kPasses);



        Fail (passes, 1, 9, 2);
        Fail (passes, 4, 9, 11);

        Assert::IsTrue (FailureCause::Drive == CauseOf (passes));
    }


    TEST_METHOD (AFailureThatWandersInOnePlace_IsUndetermined)
    {
        Passes  passes = MakePasses (kPasses);
        Passes  across = MakePasses (kPasses);



        Fail (passes, 1, 9, 2);
        Fail (passes, 3, 9, 3);

        Fail (across, 2, 9, 15);
        Fail (across, 4, 9, 1);

        Assert::IsTrue (FailureCause::Undetermined == CauseOf (passes));
        Assert::IsTrue (FailureCause::Undetermined == CauseOf (across));
    }


    TEST_METHOD (AFailureInOneHalfOnly_IsUndetermined)
    {
        Passes  firstOnly  = MakePasses (kPasses);
        Passes  secondOnly = MakePasses (kPasses);



        Fail (firstOnly,  1, 4, 4);
        Fail (firstOnly,  2, 4, 4);
        Fail (secondOnly, 3, 4, 4);
        Fail (secondOnly, 4, 4, 4);

        Assert::IsTrue (FailureCause::Undetermined == CauseOf (firstOnly));
        Assert::IsTrue (FailureCause::Undetermined == CauseOf (secondOnly));
    }


    TEST_METHOD (AMoveOfTwoSectors_IsUndetermined)
    {
        Passes  passes = MakePasses (kPasses);



        FailHalves (passes, 12, 5, 7);

        Assert::IsTrue (FailureCause::Undetermined == CauseOf (passes));
    }


    TEST_METHOD (AWholeTrack_IsUndetermined)
    {
        Passes  passes = MakePasses (kPasses);



        for (int sector = 0; sector < TrackVerifyTest::kSectorsPerTrack; sector++)
        {
            FailHalves (passes, 17, sector, sector);
        }

        Assert::IsTrue (FailureCause::Undetermined == CauseOf (passes));
    }


    TEST_METHOD (ABadSpotAndTheSameSectorNumber_AreUndetermined)
    {
        Passes  passes = MakePasses (kPasses);



        FailHalves (passes, 12, 5, 6);
        FailHalves (passes, 13, 9, 9);

        Assert::IsTrue (FailureCause::Undetermined == CauseOf (passes));
    }


    TEST_METHOD (ARunWithoutASecondHalf_IsUndetermined)
    {
        Passes  passes = MakePasses (1);



        Fail (passes, 1, 0, 3);

        Assert::IsTrue (FailureCause::Undetermined == FailureDiagnosis::Classify (passes, 0, false).cause);
    }


    TEST_METHOD (APassThatStoppedEarly_IsSkippedWhereItHasNoResults)
    {
        Passes  passes = MakePasses (kPasses);



        FailHalves (passes, 2, 5, 6);

        for (int at = 3 * TrackVerifyTest::kSectorsPerTrack; at < TrackVerifyTest::kSectorCount; at++)
        {
            passes[3][(size_t) at] = VerifyResult::NotTested;
        }

        Assert::IsTrue (FailureCause::BadSpot == CauseOf (passes));
    }


    TEST_METHOD (ACleanRerun_AfterFailures_IsAnOffCenterDisk)
    {
        Assert::IsTrue (FailureCause::OffCenterDisk == FailureDiagnosis::Classify (MakePasses (kPasses), kMidpoint, true).cause);
    }


    TEST_METHOD (EarlierFailures_DoNotChangeARunThatFails)
    {
        Passes  passes = MakePasses (kPasses);



        FailHalves (passes, 12, 5, 6);

        Assert::IsTrue (FailureCause::BadSpot == FailureDiagnosis::Classify (passes, kMidpoint, true).cause);
    }


    TEST_METHOD (CauseBytes_AreValidUpToUndetermined)
    {
        Assert::IsTrue  (FailureDiagnosis::IsCauseValid ((Byte) FailureCause::Undetermined));
        Assert::IsFalse (FailureDiagnosis::IsCauseValid ((Byte) FailureCause::Undetermined + 1));
    }
};
