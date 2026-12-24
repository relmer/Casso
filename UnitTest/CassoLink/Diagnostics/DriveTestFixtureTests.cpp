#include "Pch.h"

#include "DriveTestFixtureImages.h"
#include "../../EmuTests/FixtureProvider.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestFixtureTests
//
//  The checked-in WOZ images in UnitTest/Fixtures/CassoLink/DriveTest load
//  with their track lengths, have exactly their faults, have the track map each
//  one is built with, and are byte for byte what DriveTestFixtureImages builds.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveTestFixtureTests), public DriveTestFixtureImages
{
public:

    TEST_METHOD (CheckedInFixtures_HaveTheirTrackLengths)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  longWoz;
        std::vector<Byte>  shortWoz;



        AssertSucceeded (fixtures.OpenFixture (kLongFixture,  longWoz));
        AssertSucceeded (fixtures.OpenFixture (kShortFixture, shortWoz));

        Assert::IsFalse (longWoz.empty(),  L"the 52,243-bit fixture has bytes");
        Assert::IsFalse (shortWoz.empty(), L"the 51,024-bit fixture has bytes");

        AssertTrackLengths (longWoz,  kBitsLong);
        AssertTrackLengths (shortWoz, kBitsShort);
    }


    TEST_METHOD (CheckedInFixtures_AreWhatTheGeneratorBuilds)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  checkedInLong;
        std::vector<Byte>  checkedInShort;
        std::vector<Byte>  builtLong;
        std::vector<Byte>  builtShort;



        AssertSucceeded (fixtures.OpenFixture (kLongFixture,  checkedInLong));
        AssertSucceeded (fixtures.OpenFixture (kShortFixture, checkedInShort));

        BuildFixture (kNibblesLong,  kBitsLong,  builtLong);
        BuildFixture (kNibblesShort, kBitsShort, builtShort);

        Assert::IsTrue (IsSameDisk (checkedInLong, builtLong),  L"the 52,243-bit fixture matches");
        Assert::IsTrue (IsSameDisk (checkedInShort, builtShort), L"the 51,024-bit fixture matches");
    }


    TEST_METHOD (CleanFixtures_HaveNoFaults)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  longWoz;
        std::vector<Byte>  shortWoz;



        AssertSucceeded (fixtures.OpenFixture (kLongFixture,  longWoz));
        AssertSucceeded (fixtures.OpenFixture (kShortFixture, shortWoz));

        AssertFaultsAre (longWoz,  {}, L"the 52,243-bit fixture is clean");
        AssertFaultsAre (shortWoz, {}, L"the 51,024-bit fixture is clean");
    }


    TEST_METHOD (CheckedInFaultFixture_HasItsThreeFaultsAndNothingElse)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  faultWoz;



        AssertSucceeded (fixtures.OpenFixture (kFaultFixture, faultWoz));
        Assert::IsFalse (faultWoz.empty(), L"the fault fixture has bytes");

        AssertTrackLengths (faultWoz, kBitsShort);
        AssertFaultsAre    (faultWoz, GetFaults(), L"a missing sector, a bad address checksum, and a bad data checksum");
    }


    TEST_METHOD (CheckedInFaultFixture_IsWhatTheGeneratorBuilds)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  checkedIn;
        std::vector<Byte>  built;



        AssertSucceeded (fixtures.OpenFixture (kFaultFixture, checkedIn));

        BuildFaultFixture (built);

        Assert::IsTrue (IsSameDisk (checkedIn, built), L"the fault fixture matches");
    }


    TEST_METHOD (CheckedInWholeTrackFixture_HasDataOnWholeTracksOnly)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  woz;



        AssertSucceeded (fixtures.OpenFixture (kWholeFixture, woz));
        Assert::IsFalse (woz.empty(), L"the whole-track fixture has bytes");

        AssertTrackLengths (woz, kBitsShort);
        AssertQuarterMap   (woz, kNoShiftedTrack, 0, L"each track is at its whole position and nothing is between");
        AssertFaultsAre    (woz, {}, L"the whole-track fixture is clean");
    }


    TEST_METHOD (CheckedInOffCenterFixture_HasTrack17AtAQuarterTrackAbove)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  woz;
        DiskImage          image;



        AssertSucceeded (fixtures.OpenFixture (kOffCenterFixture, woz));
        Assert::IsFalse (woz.empty(), L"the off-center fixture has bytes");

        AssertTrackLengths (woz, kBitsShort);
        AssertQuarterMap   (woz, kOffCenterTrack, kOffCenterQuarters, L"track 17 is at 69 and its whole position is empty");
        AssertFaultsAre    (woz, {}, L"the off-center fixture is clean");

        AssertSucceeded (WozLoader::Load (woz, image));

        Assert::AreEqual (-1, image.ResolveQuarterTrack (kOffCenterTrack * kQuartersPerTrack), L"nothing at track 17's whole position");
        Assert::AreEqual (kOffCenterTrack, image.ResolveQuarterTrack (kOffCenterTrack * kQuartersPerTrack + kOffCenterQuarters));
    }


    TEST_METHOD (CheckedInScanFixtures_AreWhatTheGeneratorBuilds)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  checkedInWhole;
        std::vector<Byte>  checkedInOffCenter;
        std::vector<Byte>  builtWhole;
        std::vector<Byte>  builtOffCenter;



        AssertSucceeded (fixtures.OpenFixture (kWholeFixture,     checkedInWhole));
        AssertSucceeded (fixtures.OpenFixture (kOffCenterFixture, checkedInOffCenter));

        BuildWholeTrackFixture (builtWhole);
        BuildOffCenterFixture  (builtOffCenter);

        Assert::IsTrue (IsSameDisk (checkedInWhole, builtWhole),     L"the whole-track fixture matches");
        Assert::IsTrue (IsSameDisk (checkedInOffCenter, builtOffCenter), L"the off-center fixture matches");
    }


    TEST_METHOD (ScanFixtures_HaveTheTracksOfTheCleanFixture)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  clean;
        std::vector<Byte>  whole;
        std::vector<Byte>  offCenter;
        DiskImage          cleanImage;
        DiskImage          wholeImage;
        DiskImage          offCenterImage;
        size_t             compared = 0;



        AssertSucceeded (fixtures.OpenFixture (kShortFixture,     clean));
        AssertSucceeded (fixtures.OpenFixture (kWholeFixture,     whole));
        AssertSucceeded (fixtures.OpenFixture (kOffCenterFixture, offCenter));
        AssertSucceeded (WozLoader::Load (clean,     cleanImage));
        AssertSucceeded (WozLoader::Load (whole,     wholeImage));
        AssertSucceeded (WozLoader::Load (offCenter, offCenterImage));

        for (int track = 0; track < NibbleFormat::kTrackCount; track++)
        {
            Assert::IsTrue (cleanImage.GetTrackBits (track) == wholeImage.GetTrackBits (track),     L"the whole-track fixture's bits are the clean fixture's");
            Assert::IsTrue (cleanImage.GetTrackBits (track) == offCenterImage.GetTrackBits (track), L"the off-center fixture's bits are the clean fixture's");

            compared++;
        }

        Assert::AreEqual<size_t> ((size_t) NibbleFormat::kTrackCount, compared, L"every track was compared");
    }
};
