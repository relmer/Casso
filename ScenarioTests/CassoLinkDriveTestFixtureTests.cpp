#include "Pch.h"

#include "../UnitTest/EhmTestHelper.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"
#include "Devices/Disk/DiskFieldFormat.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/Inspector/FieldLocator.h"
#include "Devices/Disk/Inspector/LatchFramer.h"
#include "Devices/Disk/Inspector/TrackCopy.h"
#include "FixtureProvider.h"
#include "Machines/Apple2/Common/BlankDiskBuilder.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/TrackLayoutWriter.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Machines/Apple2/Common/WozMetadata.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveTestFixtureTests
//
//  The WOZ images in UnitTest/Fixtures/CassoLink/DriveTest: a formatted DOS 3.3
//  disk with 52,243 bits a track, one with 51,024, and one with 51,024 and
//  three faults (a missing sector, a bad address checksum, and a bad data
//  checksum). Two more have the clean 51,024-bit tracks for the quarter-track
//  scan: one with data on whole tracks only and nothing between, and one with
//  track 17 at +0.25 and nothing at its whole position. The first test writes
//  them to the folder in CASSO_FIXTURE_OUT, and fails when it isn't set. The
//  others check that the checked-in files load with those track lengths, have
//  exactly those faults, have the track map each one is built with, and are
//  byte for byte what the first test writes.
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
    static constexpr const char *  kFaultFixture = "CassoLink/DriveTest/dos33-faults.woz";
    static constexpr const char *  kWholeFixture     = "CassoLink/DriveTest/dos33-wholetracks.woz";
    static constexpr const char *  kOffCenterFixture = "CassoLink/DriveTest/dos33-offcenter.woz";

    static constexpr int   kQuartersPerTrack  = 4;
    static constexpr int   kQuarterCount      = 160;
    static constexpr int   kOffCenterTrack    = 17;
    static constexpr int   kOffCenterQuarters = 1;           // +0.25 track
    static constexpr int   kNoShiftedTrack    = -1;

    static constexpr int   kSyncBitOffset  = 7;          // the last bit of a nibble
    static constexpr int   kNibbleBits     = 8;
    static constexpr int   kChecksumPair   = 7;          // the second nibble of the address checksum
    static constexpr int   kTableValues    = 64;
    static constexpr int   kSectorsOnTrack = 16;


    struct Fault
    {
        int           track  = 0;
        int           sector = 0;
        VerifyResult  result = VerifyResult::Pass;
    };


    static std::vector<Fault>  GetFaults()
    {
        return {
            { 5,  3,  VerifyResult::Missing            },
            { 12, 7,  VerifyResult::BadAddressChecksum },
            { 20, 11, VerifyResult::BadDataChecksum    }
        };
    }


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


    //  Whether two WOZ files have the same contents apart from the creator
    //  text, which has Casso's version, and the file checksum over it.
    static bool  IsSameDisk (const std::vector<Byte> & first, const std::vector<Byte> & second)
    {
        static constexpr size_t  kCrcStart     = 8;
        static constexpr size_t  kCrcEnd       = 12;
        static constexpr size_t  kCreatorStart = 25;
        static constexpr size_t  kCreatorEnd   = 57;

        bool  isSame = first.size() == second.size() && first.size() >= kCreatorEnd;



        for (size_t at = 0; isSame && at < first.size(); at++)
        {
            bool  isSkipped = (at >= kCrcStart && at < kCrcEnd) || (at >= kCreatorStart && at < kCreatorEnd);



            isSame = isSkipped || first[at] == second[at];
        }

        return isSame;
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


    //  The quarter track a track is at: 4 times its number, plus the shift for
    //  the one shifted track.
    static int  GetQuarterTrack (int track, int shiftedTrack, int shiftQuarters)
    {
        return track * kQuartersPerTrack + ((track == shiftedTrack) ? shiftQuarters : 0);
    }


    //  Data on whole tracks only: each track at one quarter track and every
    //  other position empty, so a drive reads noise there.
    static void  BuildMappedFixture (int shiftedTrack, int shiftQuarters, std::vector<Byte> & outWoz)
    {
        std::vector<Byte>  clean;
        DiskImage          image;



        BuildFixture (kNibblesShort, kBitsShort, clean);
        AssertSucceeded (WozLoader::Load (clean, image));

        image.SetWozMetadata (WozMetadata {});
        image.ClearQuarterTrackMap();

        for (int track = 0; track < NibbleFormat::kTrackCount; track++)
        {
            image.SetQuarterTrackSlot (GetQuarterTrack (track, shiftedTrack, shiftQuarters), track);
        }

        AssertSucceeded (WozLoader::Serialize (image, outWoz));
    }


    static void  BuildWholeTrackFixture (std::vector<Byte> & outWoz)
    {
        BuildMappedFixture (kNoShiftedTrack, 0, outWoz);
    }


    static void  BuildOffCenterFixture (std::vector<Byte> & outWoz)
    {
        BuildMappedFixture (kOffCenterTrack, kOffCenterQuarters, outWoz);
    }


    //  The slot at each of the 160 quarter tracks: the track at that
    //  position, or -1 for none.
    static void  AssertQuarterMap (const std::vector<Byte> & woz, int shiftedTrack, int shiftQuarters, const wchar_t * what)
    {
        DiskImage  image;
        int        trackAtQuarter = -1;
        int        mapped         = 0;



        AssertSucceeded (WozLoader::Load (woz, image));

        for (int quarter = 0; quarter < kQuarterCount; quarter++)
        {
            trackAtQuarter = -1;

            for (int track = 0; track < NibbleFormat::kTrackCount; track++)
            {
                trackAtQuarter = (GetQuarterTrack (track, shiftedTrack, shiftQuarters) == quarter) ? track : trackAtQuarter;
            }

            mapped += (trackAtQuarter >= 0) ? 1 : 0;

            Assert::AreEqual (trackAtQuarter, image.ResolveQuarterTrack (quarter), what);
        }

        Assert::AreEqual (NibbleFormat::kTrackCount, mapped, L"every track was checked at its position");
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


    static void  Frame (const DiskImage & image, int track, FramedTrack & outFramed, std::vector<LocatedField> & outFields)
    {
        LatchFramer::Frame   (*TrackCopy::MakeFromImage (image, track), outFramed);
        FieldLocator::Locate (outFramed, FieldMarks::MakeStandard(), outFields);
    }


    static void  WriteNibbleBits (DiskImage & image, int track, const FramedTrack & framed, int nibble, Byte value)
    {
        size_t  bitCount = image.GetTrackBitCount (track);
        size_t  start    = framed.nibbles[(size_t) nibble].startCell;



        for (int bit = 0; bit < kNibbleBits; bit++)
        {
            image.WriteBit (track, (start + (size_t) bit) % bitCount, (uint8_t) ((value >> (kNibbleBits - 1 - bit)) & 1));
        }
    }


    static const LocatedField *  FindAddress (const std::vector<LocatedField> & fields, int sector)
    {
        for (const LocatedField & field : fields)
        {
            if (field.role == FieldRole::Address && field.sector == sector)
            {
                return &field;
            }
        }

        return nullptr;
    }


    static void  InjectFault (DiskImage & image, const Fault & fault)
    {
        FramedTrack                framed;
        std::vector<LocatedField>  fields;
        const LocatedField       * address = nullptr;
        const LocatedField       * data    = nullptr;
        Byte                       current = 0;
        Byte                       other   = 0;
        int                        nibble  = 0;



        Frame (image, fault.track, framed, fields);

        address = FindAddress (fields, fault.sector);
        Assert::IsNotNull (address, L"the sector to damage is on the track");

        if (fault.result == VerifyResult::Missing)
        {
            nibble  = address->firstNibble;
            current = framed.nibbles[(size_t) nibble].value;

            WriteNibbleBits (image, fault.track, framed, nibble, (Byte) (current ^ 1));
        }
        else if (fault.result == VerifyResult::BadAddressChecksum)
        {
            nibble  = address->bodyNibble + kChecksumPair;
            current = framed.nibbles[(size_t) nibble].value;

            WriteNibbleBits (image, fault.track, framed, nibble, (Byte) (current ^ 1));
        }
        else
        {
            Assert::IsTrue (address->pairedField >= 0, L"the sector has a data field");

            data    = &fields[(size_t) address->pairedField];
            nibble  = data->bodyNibble + DiskFieldFormat::kBodyLength62;
            current = framed.nibbles[(size_t) nibble].value;

            for (int value = 0; value < kTableValues && other == 0; value++)
            {
                Byte  candidate = DiskFieldFormat::TranslateValue (DiskFieldKind::Sixteen, (Byte) value);

                other = (candidate != current) ? candidate : (Byte) 0;
            }

            WriteNibbleBits (image, fault.track, framed, nibble, other);
        }
    }


    static void  BuildFaultFixture (std::vector<Byte> & outWoz)
    {
        std::vector<Byte>  clean;
        DiskImage          image;



        BuildFixture (kNibblesShort, kBitsShort, clean);
        AssertSucceeded (WozLoader::Load (clean, image));

        for (const Fault & fault : GetFaults())
        {
            InjectFault (image, fault);
        }

        AssertSucceeded (WozLoader::Serialize (image, outWoz));
    }


    //  The faults on every track: one for each sector with no address field,
    //  a bad address checksum, or a bad data checksum. Everything else
    //  irregular is counted apart: another track or volume in an address
    //  field, a repeated sector, an address field without data, a data field
    //  with no address field beyond one per missing sector, or a nonstandard
    //  epilogue.
    static void  FindFaults (const DiskImage & image, std::vector<Fault> & outFaults, int & outAnomalies)
    {
        FramedTrack                framed;
        std::vector<LocatedField>  fields;
        const LocatedField       * address  = nullptr;
        int                        unpaired = 0;
        int                        missing  = 0;
        int                        matches  = 0;



        outFaults.clear();
        outAnomalies = 0;

        for (int track = 0; track < NibbleFormat::kTrackCount; track++)
        {
            Frame (image, track, framed, fields);

            unpaired = 0;
            missing  = 0;

            for (const LocatedField & field : fields)
            {
                unpaired     += (field.role == FieldRole::Data && field.pairedField < 0) ? 1 : 0;
                outAnomalies += (!field.isEpilogueStandard || field.hasNoise) ? 1 : 0;
            }

            for (int sector = 0; sector < kSectorsOnTrack; sector++)
            {
                matches = 0;
                address = nullptr;

                for (const LocatedField & field : fields)
                {
                    if (field.role == FieldRole::Address && field.sector == sector)
                    {
                        matches++;
                        address = &field;
                    }
                }

                outAnomalies += (matches > 1) ? 1 : 0;

                if (address == nullptr)
                {
                    outFaults.push_back ({ track, sector, VerifyResult::Missing });
                    missing++;
                    continue;
                }

                outAnomalies += (address->track != track || address->volume != NibbleFormat::kDefaultVolume) ? 1 : 0;

                if (!address->isAddressChecksumGood)
                {
                    outFaults.push_back ({ track, sector, VerifyResult::BadAddressChecksum });
                }
                else if (address->pairedField < 0)
                {
                    outAnomalies++;
                }
                else if (!fields[(size_t) address->pairedField].data.isChecksumGood)
                {
                    outFaults.push_back ({ track, sector, VerifyResult::BadDataChecksum });
                }
            }

            outAnomalies += std::abs (unpaired - missing);
        }
    }


    static void  AssertFaultsAre (const std::vector<Byte> & woz, const std::vector<Fault> & faults, const wchar_t * what)
    {
        DiskImage           image;
        std::vector<Fault>  found;
        int                 anomalies = -1;



        AssertSucceeded (WozLoader::Load (woz, image));
        FindFaults (image, found, anomalies);

        Assert::AreEqual (0, anomalies, what);
        Assert::AreEqual<size_t> (faults.size(), found.size(), what);

        for (size_t at = 0; at < faults.size(); at++)
        {
            Assert::AreEqual (faults[at].track,  found[at].track,  what);
            Assert::AreEqual (faults[at].sector, found[at].sector, what);
            Assert::IsTrue (faults[at].result == found[at].result, what);
        }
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
        std::vector<Byte>  faultWoz;
        std::vector<Byte>  wholeWoz;
        std::vector<Byte>  offCenterWoz;



        if (folder.empty())
        {
            Assert::Fail (L"CASSO_FIXTURE_OUT isn't set; nowhere to write the fixtures.");
        }

        BuildFixture (kNibblesLong,  kBitsLong,  longWoz);
        BuildFixture (kNibblesShort, kBitsShort, shortWoz);
        BuildFaultFixture (faultWoz);
        BuildWholeTrackFixture (wholeWoz);
        BuildOffCenterFixture  (offCenterWoz);

        WriteFixture (std::filesystem::path (folder) / "dos33-52243.woz",  longWoz);
        WriteFixture (std::filesystem::path (folder) / "dos33-51024.woz",  shortWoz);
        WriteFixture (std::filesystem::path (folder) / "dos33-faults.woz", faultWoz);
        WriteFixture (std::filesystem::path (folder) / "dos33-wholetracks.woz", wholeWoz);
        WriteFixture (std::filesystem::path (folder) / "dos33-offcenter.woz",   offCenterWoz);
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
