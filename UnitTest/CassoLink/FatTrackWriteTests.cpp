#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CassoLink/Session/FatTrackWrite.h"
#include "CassoLink/Session/RawWriteStream.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskFieldFormat.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using UnitTestHelpers::ExpectedEhmAssert;





////////////////////////////////////////////////////////////////////////////////
//
//  FatTrackWriteTests
//
//  The steps of a fat-track write over a WOZ built in memory, the parse of
//  its positions, and the count of verified sectors in a track of nibbles.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FatTrackWriteTests)
{
public:

    static constexpr Byte    kVolume      = 254;
    static constexpr Byte    kSync        = 0xFF;
    static constexpr size_t  kSyncRun     = 5;
    static constexpr int     kRingTrack   = 5;
    static constexpr int     kBadSector   = 7;
    static constexpr int     kTurn        = 51200;
    static constexpr int     kTooShort    = 1000;
    static constexpr int     kOutOfRange  = RawWriteStream::kWritablePositions;
    static constexpr size_t  kWozSectors  = 16;
    static constexpr size_t  kWozSyncs    = 20;
    static constexpr size_t  kWozNibbles  = 340;
    static constexpr int     kLowTrack    = 0;
    static constexpr int     kHalfBelow   = 18;
    static constexpr int     kHalfAbove   = 22;
    static constexpr int     kTrackSix    = 24;

    using Bits = std::vector<uint8_t>;


    ////////////////////////////////////////////////////////////////////////
    //
    //  Nibble tracks
    //
    ////////////////////////////////////////////////////////////////////////

    static void AppendSync (std::vector<Byte> & ioNibbles)
    {
        ioNibbles.insert (ioNibbles.end(), kSyncRun, kSync);
    }


    static void Append44 (Byte value, std::vector<Byte> & ioNibbles)
    {
        Byte  odd  = 0;
        Byte  even = 0;



        DiskFieldFormat::Encode44 (value, odd, even);
        ioNibbles.push_back (odd);
        ioNibbles.push_back (even);
    }


    static void AppendAddressField (Byte track, Byte sector, std::vector<Byte> & ioNibbles)
    {
        AppendSync (ioNibbles);
        ioNibbles.insert (ioNibbles.end(), { NibbleFormat::kProlog0, NibbleFormat::kProlog1, NibbleFormat::kAddressProlog2 });
        Append44 (kVolume, ioNibbles);
        Append44 (track,   ioNibbles);
        Append44 (sector,  ioNibbles);
        Append44 ((Byte) (kVolume ^ track ^ sector), ioNibbles);
        ioNibbles.insert (ioNibbles.end(), { 0xDE, 0xAA, 0xEB });
    }


    static void AppendDataField (Byte seed, bool isSpoiled, std::vector<Byte> & ioNibbles)
    {
        std::vector<Byte>  sector (NibbleFormat::kSectorByteSize, 0);
        std::vector<Byte>  body;
        Byte               checksum = 0;



        for (size_t i = 0; i < sector.size(); i++)
        {
            sector[i] = (Byte) (seed + i * 7);
        }

        DiskFieldFormat::EncodeData (DiskFieldKind::Sixteen, sector, body, checksum);

        if (isSpoiled)
        {
            checksum = DiskFieldFormat::TranslateValue (DiskFieldKind::Sixteen, (Byte) (DiskFieldFormat::TranslateNibble (DiskFieldKind::Sixteen, checksum) + 1));
        }

        AppendSync (ioNibbles);
        ioNibbles.insert (ioNibbles.end(), { NibbleFormat::kProlog0, NibbleFormat::kProlog1, NibbleFormat::kDataProlog2 });
        ioNibbles.insert (ioNibbles.end(), body.begin(), body.end());
        ioNibbles.push_back (checksum);
        ioNibbles.insert (ioNibbles.end(), { 0xDE, 0xAA, 0xEB });
    }


    //  A 16-sector track as the ring's track 6 is numbered: every address
    //  field has track 5. The data field of `badSector` has a bad checksum.
    static std::vector<Byte> MakeNibbleTrack (int badSector, int repeats)
    {
        std::vector<Byte>  nibbles;



        for (int repeat = 0; repeat < repeats; repeat++)
        {
            for (int sector = 0; sector < NibbleFormat::kSectorsPerTrack; sector++)
            {
                AppendAddressField ((Byte) kRingTrack, (Byte) sector, nibbles);
                AppendDataField    ((Byte) sector, sector == badSector, nibbles);
            }
        }

        AppendSync (nibbles);

        return nibbles;
    }


    ////////////////////////////////////////////////////////////////////////
    //
    //  WOZ files
    //
    ////////////////////////////////////////////////////////////////////////

    static void AppendByte (Byte value, size_t zeros, Bits & ioBits)
    {
        for (int bit = 7; bit >= 0; bit--)
        {
            ioBits.push_back ((uint8_t) ((value >> bit) & 1));
        }

        ioBits.insert (ioBits.end(), zeros, 0);
    }


    //  A bit track at one quarter-track position: sync bytes, then nibbles
    //  that differ with the seed, for each of 16 sectors.
    static WozSyntheticTrack MakeWozTrack (uint32_t seed, int quarterTrack)
    {
        Bits               bits;
        std::vector<Byte>  packed;
        WozSyntheticTrack  track;



        for (size_t sector = 0; sector < kWozSectors; sector++)
        {
            for (size_t sync = 0; sync < kWozSyncs; sync++)
            {
                AppendByte (kSync, RawWriteStream::kSyncZeros, bits);
            }

            for (size_t nibble = 0; nibble < kWozNibbles; nibble++)
            {
                seed = seed * 1103515245 + 12345;
                AppendByte ((Byte) (0x96 | (seed >> 16)), 0, bits);
            }
        }

        packed.assign ((bits.size() + 7) / 8, 0);

        for (size_t at = 0; at < bits.size(); at++)
        {
            packed[at / 8] = (Byte) (packed[at / 8] | (bits[at] << (7 - at % 8)));
        }

        track.isFlux        = false;
        track.bitCount      = bits.size();
        track.data          = packed;
        track.quarterTracks = { quarterTrack };

        return track;
    }


    //  The tracks of the fat-track disk: 0, 4, the half tracks 4.5 and 5.5,
    //  5, 6 and 7, each with a distinct seed. Without the ring, track 5 is
    //  left out.
    static std::vector<Byte> MakeFatWoz (bool hasRing)
    {
        HRESULT                         hr   = S_OK;
        std::vector<WozSyntheticTrack>  tracks;
        std::vector<Byte>               file;
        uint32_t                        seed = 1;



        for (int position : { kLowTrack, FatTrackWrite::kBelow, kHalfBelow, FatTrackWrite::kRingTrack, kHalfAbove, kTrackSix, FatTrackWrite::kAbove })
        {
            bool  isRing = position == FatTrackWrite::kRingTrack;

            if (!isRing || hasRing)
            {
                tracks.push_back (MakeWozTrack (seed, position));
            }

            seed++;
        }

        hr = WozLoader::BuildSyntheticV21 (tracks, file);
        Assert::IsTrue (SUCCEEDED (hr));

        return file;
    }


    static std::vector<int> GetPositions (const std::vector<FatTrackStep> & steps, FatTrackStep::Kind kind)
    {
        std::vector<int>  positions;



        for (const FatTrackStep & step : steps)
        {
            if (step.kind == kind)
            {
                positions.push_back (step.position);
            }
        }

        return positions;
    }


    ////////////////////////////////////////////////////////////////////////
    //
    //  TryParsePositions
    //
    ////////////////////////////////////////////////////////////////////////

    TEST_METHOD (TryParsePositions_ReadsOneOrMoreNumbers)
    {
        std::vector<int>  one;
        std::vector<int>  two;



        Assert::IsTrue (FatTrackWrite::TryParsePositions ("22", one));
        Assert::IsTrue (one == std::vector<int> ({ 22 }));

        Assert::IsTrue (FatTrackWrite::TryParsePositions ("19,22", two));
        Assert::IsTrue (two == std::vector<int> ({ 19, 22 }));
    }


    TEST_METHOD (TryParsePositions_RejectsAnEmptyListAndABadEntry)
    {
        std::vector<int>  positions = { 1, 2, 3 };



        for (const char * pszText : { "", "a", "19,,22", "19,a", ",19", "19 22" })
        {
            Assert::IsFalse (FatTrackWrite::TryParsePositions (pszText, positions), std::format (L"'{}' is a bad list", TextEncoding::NarrowToWide (pszText)).c_str());
            Assert::IsTrue  (positions.empty(), L"a bad list has no positions");
        }
    }


    ////////////////////////////////////////////////////////////////////////
    //
    //  CountSectors
    //
    ////////////////////////////////////////////////////////////////////////

    TEST_METHOD (CountSectors_CountsEachVerifiedSector)
    {
        std::vector<Byte>  track = MakeNibbleTrack (-1, 1);



        Assert::AreEqual (NibbleFormat::kSectorsPerTrack, FatTrackWrite::CountSectors (track));
    }


    TEST_METHOD (CountSectors_LeavesOutASectorWhoseDataIsBad)
    {
        std::vector<Byte>  track = MakeNibbleTrack (kBadSector, 1);



        Assert::AreEqual (NibbleFormat::kSectorsPerTrack - 1, FatTrackWrite::CountSectors (track));
    }


    TEST_METHOD (CountSectors_CountsASectorOnceInTwoTurns)
    {
        std::vector<Byte>  track = MakeNibbleTrack (-1, 2);



        Assert::AreEqual (NibbleFormat::kSectorsPerTrack, FatTrackWrite::CountSectors (track));
    }


    TEST_METHOD (CountSectors_OfNoNibbles_IsZero)
    {
        std::vector<Byte>  nothing;
        std::vector<Byte>  noise (NibbleFormat::kSectorByteSize, 0x96);



        Assert::AreEqual (0, FatTrackWrite::CountSectors (nothing));
        Assert::AreEqual (0, FatTrackWrite::CountSectors (noise));
    }


    ////////////////////////////////////////////////////////////////////////
    //
    //  BuildSteps
    //
    ////////////////////////////////////////////////////////////////////////

    //  Erases at 19 to 25, then the ring at each position in the order given,
    //  then the tracks of the image outside the ring: none from 17 to 27.
    TEST_METHOD (BuildSteps_ErasesThenRingsThenTheOtherTracks)
    {
        HRESULT                    hr    = S_OK;
        std::vector<Byte>          file  = MakeFatWoz (true);
        std::vector<int>           rings = { 19, 22 };
        std::vector<FatTrackStep>  steps;
        std::vector<int>           expectedErases;
        size_t                     at    = 0;



        for (int position = FatTrackWrite::kFirstErase; position <= FatTrackWrite::kLastErase; position++)
        {
            expectedErases.push_back (position);
        }

        hr = FatTrackWrite::BuildSteps (file, rings, kTurn, steps);

        Assert::AreEqual (S_OK, hr);

        //  Step by step, in order: erases, rings, tracks.
        for (FatTrackStep::Kind kind : { FatTrackStep::Kind::Erase, FatTrackStep::Kind::Ring, FatTrackStep::Kind::Track })
        {
            while (at < steps.size() && steps[at].kind == kind)
            {
                at++;
            }
        }

        Assert::AreEqual (steps.size(), at, L"the kinds of step come in the order erase, ring, track");
        Assert::IsTrue   (GetPositions (steps, FatTrackStep::Kind::Erase) == expectedErases, L"the erase positions");
        Assert::IsTrue   (GetPositions (steps, FatTrackStep::Kind::Ring)  == rings,          L"the ring positions");
        Assert::IsTrue   (steps[expectedErases.size()].kind == FatTrackStep::Kind::Ring,    L"the first ring follows the erases");
    }


    TEST_METHOD (BuildSteps_LeavesOutTheTracksBetweenFourAndSeven_AndKeepsFourAndSeven)
    {
        std::vector<Byte>          file  = MakeFatWoz (true);
        std::vector<int>           rings = { 19, 22 };
        std::vector<FatTrackStep>  steps;
        std::vector<int>           tracks;



        Assert::AreEqual (S_OK, FatTrackWrite::BuildSteps (file, rings, kTurn, steps));

        tracks = GetPositions (steps, FatTrackStep::Kind::Track);

        Assert::IsTrue (!tracks.empty());

        for (int position : tracks)
        {
            Assert::IsTrue (position <= FatTrackWrite::kBelow || position >= FatTrackWrite::kAbove, L"a track written between track 4 and track 7");
        }

        Assert::IsTrue (std::find (tracks.begin(), tracks.end(), FatTrackWrite::kBelow) != tracks.end(), L"track 4 is written");
        Assert::IsTrue (std::find (tracks.begin(), tracks.end(), FatTrackWrite::kAbove) != tracks.end(), L"track 7 is written");
        Assert::IsTrue (tracks == std::vector<int> ({ kLowTrack, FatTrackWrite::kBelow, FatTrackWrite::kAbove }), L"the tracks, after the rings");
    }


    //  Every erase has no flux, and every ring is the image's track 5 fitted
    //  to the turn, whatever position it is written at.
    TEST_METHOD (BuildSteps_EraseHasNoFlux_AndEachRingIsTrackFiveFittedToTheTurn)
    {
        std::vector<Byte>           file       = MakeFatWoz (true);
        std::vector<int>            rings      = { 19, 22 };
        std::vector<FatTrackStep>   steps;
        std::vector<RawWriteTrack>  image;
        std::vector<RawWriteSkip>   skipped;
        RawWriteStream              fittedRing;
        RawWriteFit                 fit;
        int                         tooLong    = -1;
        bool                        isFound    = false;



        Assert::AreEqual (S_OK, RawWriteStream::GetImageTracks (file, image, skipped, tooLong));

        for (const RawWriteTrack & track : image)
        {
            if (track.position == FatTrackWrite::kRingTrack)
            {
                fittedRing = track.stream;
                isFound    = true;
            }
        }

        Assert::IsTrue (isFound, L"the image has a track 5");
        Assert::IsTrue (fittedRing.FitToTurn (kTurn - FatTrackWrite::kSeamMarginCells, fit));
        Assert::AreEqual (S_OK, FatTrackWrite::BuildSteps (file, rings, kTurn, steps));

        for (const FatTrackStep & step : steps)
        {
            if (step.kind == FatTrackStep::Kind::Erase)
            {
                Assert::IsTrue (std::all_of (step.stream.values.begin(), step.stream.values.end(), [] (Byte value) { return value == 0; }), L"an erase has only $00 bytes");
                Assert::IsTrue (step.stream.GetCellCount() + RawWriteStream::kBitsPerByte >= (size_t) kTurn);
                Assert::IsTrue (step.fit.fits);
            }
            else if (step.kind == FatTrackStep::Kind::Ring)
            {
                Assert::IsTrue   (step.stream.values == fittedRing.values, L"the ring's bytes");
                Assert::IsTrue   (step.stream.zeros  == fittedRing.zeros,  L"the ring's zeros");
                Assert::AreEqual (fit.written, step.fit.written);
                Assert::AreEqual (kTurn - FatTrackWrite::kSeamMarginCells, step.fit.turn);
                Assert::IsTrue   (step.fit.fits);
            }
        }
    }


    TEST_METHOD (BuildSteps_WithNoRing_IsInvalidArg)
    {
        HRESULT                    hr   = S_OK;
        std::vector<Byte>          file = MakeFatWoz (true);
        std::vector<int>           none;
        std::vector<FatTrackStep>  steps;



        {
            ExpectedEhmAssert  scope;

            hr = FatTrackWrite::BuildSteps (file, none, kTurn, steps);
        }

        Assert::AreEqual (E_INVALIDARG, hr);
        Assert::IsTrue   (steps.empty());
    }


    TEST_METHOD (BuildSteps_WithARingPastThePositions_IsInvalidArg)
    {
        HRESULT                    hr    = S_OK;
        std::vector<Byte>          file  = MakeFatWoz (true);
        std::vector<int>           rings = { 22, kOutOfRange };
        std::vector<FatTrackStep>  steps;



        {
            ExpectedEhmAssert  scope;

            hr = FatTrackWrite::BuildSteps (file, rings, kTurn, steps);
        }

        Assert::AreEqual (E_INVALIDARG, hr);
    }


    TEST_METHOD (BuildSteps_WithNoTrackFive_IsInvalidData)
    {
        std::vector<Byte>          file  = MakeFatWoz (false);
        std::vector<int>           rings = { 22 };
        std::vector<FatTrackStep>  steps;



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), FatTrackWrite::BuildSteps (file, rings, kTurn, steps));
    }


    TEST_METHOD (BuildSteps_WithARingThatDoesntFitTheTurn_IsInvalidData)
    {
        std::vector<Byte>          file  = MakeFatWoz (true);
        std::vector<int>           rings = { 22 };
        std::vector<FatTrackStep>  steps;



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), FatTrackWrite::BuildSteps (file, rings, kTooShort, steps));
    }


    ////////////////////////////////////////////////////////////////////////
    //
    //  DescribeStep
    //
    ////////////////////////////////////////////////////////////////////////

    TEST_METHOD (DescribeStep_HasTheKindThePositionAndTheCells)
    {
        std::vector<Byte>          file  = MakeFatWoz (true);
        std::vector<int>           rings = { 22 };
        std::vector<FatTrackStep>  steps;
        std::string                erase;
        std::string                ring;



        Assert::AreEqual (S_OK, FatTrackWrite::BuildSteps (file, rings, kTurn, steps));

        erase = FatTrackWrite::DescribeStep (steps.front());
        ring  = FatTrackWrite::DescribeStep (steps[FatTrackWrite::kLastErase - FatTrackWrite::kFirstErase + 1]);

        Assert::IsTrue (erase.starts_with ("erase with no flux at 4.75: "), TextEncoding::NarrowToWide (erase).c_str());
        Assert::IsTrue (ring.starts_with  ("ring at 5.5: "),               TextEncoding::NarrowToWide (ring).c_str());
        Assert::IsTrue (ring.find (std::format (" for a turn of {}", kTurn - FatTrackWrite::kSeamMarginCells)) != std::string::npos, TextEncoding::NarrowToWide (ring).c_str());
    }
};
