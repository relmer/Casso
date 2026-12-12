#include "Pch.h"

#include "../UnitTest/EhmTestHelper.h"
#include "Devices/Disk/DiskImage.h"
#include "FixtureProvider.h"
#include "Machines/Apple2/Common/BlankDiskBuilder.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/TrackLayoutWriter.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveTestFixtureTests
//
//  The WOZ images in UnitTest/Fixtures/CassoLink/DriveTest: a formatted DOS 3.3
//  disk with 52,243 bits a track and one with 51,024. The first test writes
//  them to the folder in CASSO_FIXTURE_OUT, and fails when it isn't set. The
//  others check that the checked-in files load with those track lengths and
//  are byte for byte what the first test writes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkDriveTestFixtureTests)
{
public:
    static constexpr int    kBitsLong      = 52243;
    static constexpr int    kNibblesLong   = 6404;
    static constexpr int    kBitsShort     = 51024;
    static constexpr int    kNibblesShort  = 6300;

    static constexpr const char *  kLongFixture  = "CassoLink/DriveTest/dos33-52243.woz";
    static constexpr const char *  kShortFixture = "CassoLink/DriveTest/dos33-51024.woz";


    static std::string  GetSetting (const char * name)
    {
        char         * value  = nullptr;
        size_t         length = 0;
        std::string    text;



        if (_dupenv_s (&value, &length, name) == 0 && value != nullptr)
        {
            text = value;
            free (value);
        }

        return text;
    }


    static void  BuildFixture (int nibbles, int bits, std::vector<Byte> & outWoz)
    {
        BlankDiskSpec            spec;
        std::vector<Byte>        sectors;
        std::vector<TrackLayout> layouts (NibbleFormat::kTrackCount);



        spec.format   = DiskFormat::Dsk;
        spec.contents = BlankDiskContents::Dos33;
        AssertSucceeded (BlankDiskBuilder::Build (spec, {}, sectors));

        for (TrackLayout & layout : layouts)
        {
            layout.nibbles = nibbles;
            layout.bits    = bits;
            layout.sector0 = 0;

            Assert::IsTrue (TrackLayoutWriter::IsFeasible (layout), L"the layout has room for 16 sectors and their gaps");
        }

        AssertSucceeded (TrackLayoutWriter::BuildWoz (sectors, layouts, outWoz));
    }


    static void  AssertTrackLengths (const std::vector<Byte> & woz, int bits)
    {
        DiskImage  image;
        size_t     tracks = 0;



        AssertSucceeded (WozLoader::Load (woz, image));

        for (int track = 0; track < NibbleFormat::kTrackCount; track++)
        {
            tracks++;
            Assert::AreEqual<size_t> ((size_t) bits, image.GetTrackBitCount (track), L"every track has the bits it was built with");
        }

        Assert::AreEqual<size_t> ((size_t) NibbleFormat::kTrackCount, tracks, L"every track was checked");
    }


    static void  WriteFixture (const std::filesystem::path & path, const std::vector<Byte> & woz)
    {
        std::ofstream  file (path, std::ios::binary);



        file.write ((const char *) woz.data(), (std::streamsize) woz.size());
        Assert::IsTrue (file.good(), L"the fixture was written");
    }


    TEST_METHOD (OnDemand_WriteTheDriveTestFixtures)
    {
        std::string        folder = GetSetting ("CASSO_FIXTURE_OUT");
        std::vector<Byte>  longWoz;
        std::vector<Byte>  shortWoz;



        if (folder.empty())
        {
            Assert::Fail (L"CASSO_FIXTURE_OUT isn't set; nowhere to write the fixtures.");
        }

        BuildFixture (kNibblesLong,  kBitsLong,  longWoz);
        BuildFixture (kNibblesShort, kBitsShort, shortWoz);

        WriteFixture (std::filesystem::path (folder) / "dos33-52243.woz", longWoz);
        WriteFixture (std::filesystem::path (folder) / "dos33-51024.woz", shortWoz);
    }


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

        Assert::IsTrue (checkedInLong  == builtLong,  L"the 52,243-bit fixture matches");
        Assert::IsTrue (checkedInShort == builtShort, L"the 51,024-bit fixture matches");
    }
};
