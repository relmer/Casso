#include "Pch.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/Disk2NibbleEngine.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "FluxTestImages.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2NibbleEngineFluxTests
//
//  Playing a flux track by time: the sequencer reads the same nibbles from a
//  nominal flux track as from the bit track it came from, pulses land on the
//  clock their recorded time falls in, nothing drifts over many revolutions,
//  long gaps turn into noise, and the head keeps its place round the disk
//  when it moves between bit and flux tracks.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Disk2NibbleEngineFluxTests)
{
public:

    static constexpr int     kBitBitQt     = 0;
    static constexpr int     kFluxQt       = 4;
    static constexpr double  kUnitsPerTick = 45.0;

    // A run of self-sync FF bytes, an address-style prologue, sixteen data
    // nibbles and an epilogue, repeated until the track is full length.
    static const vector<uint8_t> & GetDataNibbles()
    {
        static const vector<uint8_t>  data =
        {
            0xD5, 0xAA, 0x96, 0x96, 0x97, 0x9A, 0x9B, 0x9D, 0x9E, 0x9F, 0xA6,
            0xA7, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF, 0xB2, 0xB3, 0xDE, 0xAA, 0xEB,
        };

        return data;
    }


    static void AppendByte (vector<uint8_t> & bits, uint8_t value, int width)
    {
        int  i = 0;

        for (i = 0; i < 8; i++)
        {
            bits.push_back (static_cast<uint8_t> ((value >> (7 - i)) & 1));
        }

        for (i = 8; i < width; i++)
        {
            bits.push_back (0);
        }
    }


    static void MakeTrackBits (size_t minBits, vector<Byte> & packed, size_t & bitCount)
    {
        vector<uint8_t>  bits;
        size_t           i = 0;

        while (bits.size() < minBits)
        {
            for (i = 0; i < 40; i++)
            {
                AppendByte (bits, 0xFF, 10);
            }

            for (i = 0; i < GetDataNibbles().size(); i++)
            {
                AppendByte (bits, GetDataNibbles()[i], 8);
            }
        }

        bitCount = bits.size();
        packed.assign ((bitCount + 7) / 8, 0);

        for (i = 0; i < bitCount; i++)
        {
            packed[i >> 3] = static_cast<Byte> (packed[i >> 3] | (bits[i] << (7 - (i & 7))));
        }
    }


    // Slot 0 is a bit track at quarter track 0; slot 1 is a flux track at
    // quarter track 4.
    static void MakeDisk (DiskImage & disk, const vector<Byte> & packed, size_t bitCount, const vector<Byte> & flux)
    {
        disk.EnsureTrackSlots (2);
        disk.ClearQuarterTrackMap();

        disk.ResizeTrack (0, bitCount);
        memcpy (disk.GetTrackBitsForWrite (0).data(), packed.data(),
                min (packed.size(), disk.GetTrackBitsForWrite (0).size()));
        disk.SetQuarterTrackSlot (kBitBitQt, 0);

        disk.SetFluxTrack (1, flux);
        disk.SetQuarterTrackSlot (kFluxQt, 1);
    }


    static vector<uint8_t> ReadNibbles (Disk2NibbleEngine & eng, uint32_t cycles)
    {
        vector<uint8_t>  nibbles;
        uint8_t          nib = 0;
        uint32_t         c   = 0;

        for (c = 0; c < cycles; c++)
        {
            eng.Tick (1);

            if (eng.ConsumeFreshNibble (nib))
            {
                nibbles.push_back (nib);
            }
        }

        return nibbles;
    }


    static bool Contains (const vector<uint8_t> & haystack, const vector<uint8_t> & needle)
    {
        return search (haystack.begin(), haystack.end(), needle.begin(), needle.end()) != haystack.end();
    }


    static void StartOn (Disk2NibbleEngine & eng, DiskImage & disk, int quarterTrack)
    {
        eng.SetDiskImage    (&disk);
        eng.SetCurrentTrack (quarterTrack);
        eng.SetMotorOn      (true);
    }


    TEST_METHOD (NominalFluxReadsTheSameNibblesAsItsBitTrack)
    {
        DiskImage          disk;
        Disk2NibbleEngine  bitEng;
        Disk2NibbleEngine  fluxEng;
        vector<Byte>       packed;
        size_t             bitCount = 0;

        MakeTrackBits (51200, packed, bitCount);
        MakeDisk (disk, packed, bitCount, FluxTestImages::BitsToNominalFlux (packed, bitCount));

        StartOn (bitEng,  disk, kBitBitQt);
        StartOn (fluxEng, disk, kFluxQt);

        Assert::IsTrue (fluxEng.IsOnFluxTrack());
        Assert::IsTrue (Contains (ReadNibbles (bitEng,  40000), GetDataNibbles()));
        Assert::IsTrue (Contains (ReadNibbles (fluxEng, 40000), GetDataNibbles()),
                        L"a nominal flux track must read the nibbles it was made from");
    }


    TEST_METHOD (OffNominalStretchesStillDecode)
    {
        DiskImage          disk;
        Disk2NibbleEngine  eng;
        vector<Byte>       packed;
        size_t             bitCount = 0;
        vector<Byte>       flux;

        MakeTrackBits (51200, packed, bitCount);
        flux = FluxTestImages::BitsToFlux (packed, bitCount,
                   FluxTestImages::MakeAlternating (bitCount, 3000,
                                                    FluxTestImages::kNominalCellTicks * 1.03,
                                                    FluxTestImages::kNominalCellTicks * 0.97));
        MakeDisk (disk, packed, bitCount, flux);

        StartOn (eng, disk, kFluxQt);

        Assert::IsTrue (Contains (ReadNibbles (eng, 60000), GetDataNibbles()));
    }


    //  Every pulse is handed to the sequencer on the clock its recorded time
    //  falls in, so the spacing the sequencer sees is the recorded spacing to
    //  within one clock -- for 3.7 us cells as much as for 4.1 us ones.
    TEST_METHOD (PulsesLandWithinOneClockOfTheirRecordedTime)
    {
        constexpr size_t   kStretch = 1000;

        DiskImage          disk;
        Disk2NibbleEngine  eng;
        vector<Byte>       packed;
        size_t             bitCount  = 4 * kStretch;
        vector<Byte>       flux;
        vector<uint64_t>   clocks;
        uint64_t           lastCount = 0;
        uint32_t           c         = 0;
        size_t             s         = 0;
        size_t             j         = 0;
        const double       kStep     = Disk2NibbleEngine::kFluxUnitsPerLssClock / kUnitsPerTick;

        // Every cell a 1, alternating 3.7 us and 4.1 us stretches.
        packed.assign (bitCount / 8, 0xFF);
        flux = FluxTestImages::BitsToFlux (packed, bitCount,
                   FluxTestImages::MakeAlternating (bitCount, kStretch,
                                                    FluxTestImages::kFastCellTicks,
                                                    FluxTestImages::kSlowCellTicks));
        MakeDisk (disk, packed, 8, flux);

        StartOn (eng, disk, kFluxQt);

        for (c = 0; c < 20000 && clocks.size() < 3 * kStretch; c++)
        {
            eng.Tick (1);

            if (eng.GetFluxPulseCount() != lastCount)
            {
                clocks.push_back (eng.GetLastFluxPulseClock());
                lastCount = eng.GetFluxPulseCount();
            }
        }

        Assert::AreEqual (3 * kStretch, clocks.size());

        // Pulse j is transition j, which is cell j of stretch j / 1000.
        for (s = 0; s < 3; s++)
        {
            double  cell = (s % 2 == 0) ? FluxTestImages::kFastCellTicks : FluxTestImages::kSlowCellTicks;
            double  sum  = 0;
            size_t  n    = 0;

            for (j = s * kStretch + 2; j < (s + 1) * kStretch - 2; j++)
            {
                double  spacing = (clocks[j] - clocks[j - 1]) / kUnitsPerTick;

                Assert::IsTrue (fabs (spacing - cell) <= kStep,
                                L"a pulse reached the sequencer more than one clock from its recorded time");
                sum += spacing;
                n++;
            }

            Assert::AreEqual (cell, sum / n, 0.05,
                              L"a stretch's cells must reach the sequencer at the length the image holds");
        }
    }


    TEST_METHOD (FluxTimeDoesNotDriftOverManyRevolutions)
    {
        DiskImage          disk;
        Disk2NibbleEngine  eng;
        vector<Byte>       flux (1000, 32);
        vector<Byte>       packed (1, 0);
        uint64_t           revUnits = 32000 * 45;
        uint64_t           start    = 0;
        uint64_t           cycles   = 0;
        uint64_t           pulse    = 0;

        MakeDisk (disk, packed, 8, flux);
        StartOn (eng, disk, kFluxQt);

        start  = eng.GetFluxTime();
        cycles = 1000 * revUnits / (2 * Disk2NibbleEngine::kFluxUnitsPerLssClock);

        eng.Tick (static_cast<uint32_t> (cycles));

        Assert::AreEqual (start + cycles * 2 * Disk2NibbleEngine::kFluxUnitsPerLssClock, eng.GetFluxTime());

        // A thousand transitions a revolution, a thousand revolutions.
        Assert::IsTrue (eng.GetFluxPulseCount() >= 999999 && eng.GetFluxPulseCount() <= 1000000,
                        L"transitions were lost or doubled over many revolutions");

        // The last pulse still sits on the 32-tick grid the track was
        // written on, a thousand revolutions later.
        pulse = eng.GetLastFluxPulseClock();
        Assert::IsTrue ((pulse % (32 * 45)) < Disk2NibbleEngine::kFluxUnitsPerLssClock,
                        L"pulses drifted off the recorded grid");
    }


    //  Flux time stops for a read lag's extra clock. 800 clocks of 10-cell
    //  groups make nine extra clocks.
    TEST_METHOD (ReadLagHoldsFluxTimeForItsExtraClock)
    {
        constexpr int       kLagCells    = 10;
        constexpr uint32_t  kCycles      = 400;
        constexpr uint64_t  kClocks      = 2 * kCycles;
        constexpr uint64_t  kExtraClocks = 9;

        DiskImage          disk;
        Disk2NibbleEngine  eng;
        vector<Byte>       flux (1000, 32);
        vector<Byte>       packed (1, 0);
        uint64_t           start = 0;

        MakeDisk (disk, packed, 8, flux);
        StartOn (eng, disk, kFluxQt);
        eng.SetReadLagCells (kLagCells);

        start = eng.GetFluxTime();
        eng.Tick (kCycles);

        Assert::AreEqual (start + (kClocks - kExtraClocks) * Disk2NibbleEngine::kFluxUnitsPerLssClock, eng.GetFluxTime());
    }


    TEST_METHOD (LongGapReadsAsNoiseThatChangesEachRevolution)
    {
        DiskImage          disk;
        Disk2NibbleEngine  eng;
        vector<Byte>       flux (200, 32);
        vector<Byte>       packed (1, 0);
        uint64_t           revCycles = 0;
        uint64_t           first     = 0;
        uint64_t           second    = 0;
        uint64_t           before    = 0;

        // 200 cells of flux, then a gap of about 200 cells with nothing in it.
        flux.insert (flux.end(), 24, 255);
        flux.push_back (120);

        MakeDisk (disk, packed, 8, flux);
        StartOn (eng, disk, kFluxQt);

        revCycles = disk.GetFluxTrack (1).GetTotalTicks() * 45 / (2 * Disk2NibbleEngine::kFluxUnitsPerLssClock);

        before = eng.GetFluxPulseCount();
        eng.Tick (static_cast<uint32_t> (revCycles));
        first  = eng.GetFluxPulseCount() - before;

        before = eng.GetFluxPulseCount();
        eng.Tick (static_cast<uint32_t> (revCycles));
        second = eng.GetFluxPulseCount() - before;

        // 201 real transitions a revolution; the gap adds random ones.
        Assert::IsTrue (first  > 205, L"the gap must produce weak-bit pulses");
        Assert::IsTrue (second > 205, L"the gap must produce weak-bit pulses");
        Assert::AreNotEqual (first, second, L"weak bits must differ from one revolution to the next");
    }


    TEST_METHOD (TrackWithNoTransitionsReadsNoise)
    {
        DiskImage          disk;
        Disk2NibbleEngine  eng;
        vector<Byte>       packed (1, 0);
        vector<uint8_t>    nibbles;

        MakeDisk (disk, packed, 8, {});
        StartOn (eng, disk, kFluxQt);

        Assert::IsTrue (eng.IsOnFluxTrack());

        nibbles = ReadNibbles (eng, 20000);

        Assert::IsTrue (eng.GetFluxPulseCount() > 100, L"a blank flux track must still produce noise");
        Assert::IsTrue (nibbles.size() > 10);
    }


    TEST_METHOD (HeadKeepsItsAngleMovingBetweenBitAndFlux)
    {
        DiskImage          disk;
        Disk2NibbleEngine  eng;
        vector<Byte>       packed;
        size_t             bitCount  = 0;
        double             fluxAngle = 0;
        double             bitAngle  = 0;
        uint64_t           revUnits  = 0;

        MakeTrackBits (51200, packed, bitCount);
        MakeDisk (disk, packed, bitCount, FluxTestImages::BitsToNominalFlux (packed, bitCount));

        StartOn (eng, disk, kBitBitQt);
        eng.Tick (static_cast<uint32_t> (bitCount * Disk2NibbleEngine::kCyclesPerBit / 3));

        bitAngle = static_cast<double> (eng.GetBitPosition()) / bitCount;

        eng.SetCurrentTrack (kFluxQt);
        Assert::IsTrue (eng.IsOnFluxTrack());

        revUnits  = disk.GetFluxTrack (1).GetRevolutionTicks() * 45;
        fluxAngle = static_cast<double> (eng.GetFluxTime() % revUnits) / revUnits;

        Assert::AreEqual (bitAngle, fluxAngle, 1.0 / bitCount, L"bit to flux must keep the angle");

        eng.Tick (static_cast<uint32_t> (bitCount * Disk2NibbleEngine::kCyclesPerBit / 5));
        fluxAngle = static_cast<double> (eng.GetFluxTime() % revUnits) / revUnits;

        eng.SetCurrentTrack (kBitBitQt);
        Assert::IsFalse (eng.IsOnFluxTrack());

        bitAngle = static_cast<double> (eng.GetBitPosition()) / bitCount;
        Assert::AreEqual (fluxAngle, bitAngle, 2.0 / bitCount, L"flux to bit must keep the angle");
    }


    //  Puts the engine in write mode on the flux track with a byte loaded,
    //  and shifts it out for a while.
    static void WriteSome (Disk2NibbleEngine & eng, uint32_t cycles)
    {
        eng.SetWriteMode     (true);
        eng.SetShiftLoadMode (true);
        eng.WriteLatch       (0xD5);
        eng.Tick             (8);
        eng.SetShiftLoadMode (false);
        eng.Tick             (cycles);
    }


    static void MakeFluxOnlyDisk (DiskImage & disk)
    {
        vector<Byte>  packed;
        size_t        bitCount = 0;

        MakeTrackBits (51200, packed, bitCount);
        MakeDisk (disk, packed, bitCount, FluxTestImages::BitsToNominalFlux (packed, bitCount));
        disk.ClearDirty();
    }


    TEST_METHOD (FluxWriteIsHeldUntilWriteModeEnds)
    {
        DiskImage          disk;
        Disk2NibbleEngine  eng;
        uint64_t           total = 0;
        vector<Byte>       before;

        MakeFluxOnlyDisk (disk);
        StartOn (eng, disk, kFluxQt);

        total  = disk.GetFluxTrack (1).GetTotalTicks();
        before = disk.GetFluxTrack (1).GetBytes();

        WriteSome (eng, 400);
        Assert::IsFalse (disk.IsDirty(), L"a write still in progress has not reached the image");

        eng.SetWriteMode (false);

        Assert::IsTrue   (disk.IsTrackDirty (1));
        Assert::IsTrue   (disk.GetFluxTrack (1).GetBytes() != before, L"the write must reach the flux");
        Assert::IsTrue   (disk.GetTrackKind (1) == TrackKind::Flux, L"a written flux track stays flux");
        Assert::AreEqual (total, disk.GetFluxTrack (1).GetTotalTicks(), L"a write must not change the revolution");
    }


    TEST_METHOD (FlushInTheMiddleOfAFluxWriteSavesIt)
    {
        DiskImage          disk;
        Disk2NibbleEngine  eng;
        vector<Byte>       before;
        HRESULT            hr = S_OK;

        MakeFluxOnlyDisk (disk);
        StartOn (eng, disk, kFluxQt);

        before = disk.GetFluxTrack (1).GetBytes();

        WriteSome (eng, 400);

        hr = disk.Flush();
        Assert::IsTrue (SUCCEEDED (hr));

        Assert::IsTrue (disk.GetFluxTrack (1).GetBytes() != before,
                        L"a flush taken mid-write must include the write");

        // The engine is no longer registered, so asking again does nothing.
        disk.CommitPendingWrite();
    }


    TEST_METHOD (WriteProtectedFluxDiskIsNeverWritten)
    {
        DiskImage          disk;
        Disk2NibbleEngine  eng;
        vector<Byte>       before;

        MakeFluxOnlyDisk (disk);
        disk.SetUserWriteProtected (true);
        StartOn (eng, disk, kFluxQt);

        before = disk.GetFluxTrack (1).GetBytes();

        WriteSome (eng, 400);
        eng.SetWriteMode (false);

        Assert::IsFalse (disk.IsDirty());
        Assert::IsTrue  (disk.GetFluxTrack (1).GetBytes() == before);
    }


    TEST_METHOD (SteppingOffAFluxTrackEndsTheWrite)
    {
        DiskImage          disk;
        Disk2NibbleEngine  eng;

        MakeFluxOnlyDisk (disk);
        StartOn (eng, disk, kFluxQt);

        WriteSome (eng, 400);
        eng.SetCurrentTrack (kBitBitQt);

        Assert::IsTrue (disk.IsTrackDirty (1));
    }


    //  A flux track in slot 1 of about kSplitTrackCells cells, short so that a
    //  test can commit a write hundreds of times.
    static constexpr size_t  kSplitTrackCells = 2000;


    static size_t MakeShortFluxDisk (DiskImage & disk)
    {
        vector<Byte>  packed;
        size_t        bitCount = 0;

        MakeTrackBits (kSplitTrackCells, packed, bitCount);
        MakeDisk (disk, packed, bitCount, FluxTestImages::BitsToNominalFlux (packed, bitCount));
        disk.ClearDirty();

        return bitCount;
    }


    //  Cells of the data nibbles, written after `lead` cells are read. The
    //  image is committed after every `piece` cells, or not until the end when
    //  `piece` is 0.
    static void WriteCells (DiskImage & disk, int quarterTrack, size_t lead, size_t count, size_t piece)
    {
        constexpr size_t   kBitsPerNibble = 8;

        Disk2NibbleEngine  eng;
        uint8_t            nibble = 0;
        size_t             i      = 0;

        StartOn (eng, disk, quarterTrack);

        for (i = 0; i < lead; i++)
        {
            (void) eng.StepCell (false, 0);
        }

        for (i = 0; i < count; i++)
        {
            nibble = GetDataNibbles()[(i / kBitsPerNibble) % GetDataNibbles().size()];

            (void) eng.StepCell (true, (uint8_t) ((nibble >> (kBitsPerNibble - 1 - i % kBitsPerNibble)) & 1));

            if (piece > 0 && (i + 1) % piece == 0)
            {
                disk.CommitPendingWrite();
            }
        }

        eng.SetWriteMode (false);
    }


    static void CheckSameTransitions (const DiskImage & whole, const DiskImage & split, const std::wstring & label)
    {
        vector<uint64_t>  expected;
        vector<uint64_t>  actual;
        uint64_t          farthest  = 0;
        size_t            different = 0;
        size_t            i         = 0;

        whole.GetFluxTrack (1).GetTransitionTicks (expected);
        split.GetFluxTrack (1).GetTransitionTicks (actual);

        Assert::IsFalse (expected.empty());

        for (i = 0; i < min (expected.size(), actual.size()); i++)
        {
            different += (expected[i] != actual[i]) ? 1 : 0;
            farthest   = max (farthest, max (expected[i], actual[i]) - min (expected[i], actual[i]));
        }

        Assert::IsTrue (expected == actual, std::format (L"{}: {} transitions in place of {}, {} of them moved, by up to {} ticks", label, actual.size(), expected.size(), different, farthest).c_str());
    }


    static void CheckSplitWrite (size_t lead, size_t count, const vector<size_t> & pieces = { 3, 8, 45, 333 })
    {
        for (size_t piece : pieces)
        {
            DiskImage  before;
            DiskImage  whole;
            DiskImage  split;

            (void) MakeShortFluxDisk (before);
            (void) MakeShortFluxDisk (whole);
            (void) MakeShortFluxDisk (split);

            WriteCells (whole, kFluxQt, lead, count, 0);
            WriteCells (split, kFluxQt, lead, count, piece);

            Assert::IsTrue (whole.GetFluxTrack (1).GetBytes() != before.GetFluxTrack (1).GetBytes(), L"the write must change the track");
            CheckSameTransitions (whole, split, std::format (L"{} cells after {}, committed every {}", count, lead, piece));
        }
    }


    //  A save during a write commits the cells written so far, and the rest go
    //  in at the next commit.
    TEST_METHOD (AFluxWriteCommittedInPieces_HasTheTransitionsOfAWholeOne)
    {
        CheckSplitWrite (0,   600);
        CheckSplitWrite (100, 600);
        CheckSplitWrite (333, 7);
    }


    TEST_METHOD (AFluxWriteCommittedInPieces_AcrossTheEndOfTheTurn_HasTheTransitionsOfAWholeOne)
    {
        CheckSplitWrite (kSplitTrackCells - 200, 600);
    }


    //  The end of the write goes over its start, as at the end of a format.
    TEST_METHOD (AFluxWriteLongerThanATurn_ReplacesItsFirstCellsWithItsLast)
    {
        CheckSplitWrite (100, kSplitTrackCells + 1000, { 45, 333 });
    }


    //  A write at quarter track 2, between the bit track in slot 0 and the
    //  flux track in slot 1. Both lose the same stretch however many times the
    //  image is committed during the write.
    static void CheckSplitWriteBesideTracks (bool isFluxWritten)
    {
        constexpr int     kBetweenQt = 2;
        constexpr size_t  kLead      = 700;
        constexpr size_t  kCells     = 5000;

        vector<Byte>  packed;
        size_t        bitCount = 0;

        MakeTrackBits (kCells, packed, bitCount);

        for (size_t piece : { 8, 45, 333 })
        {
            DiskImage  before;
            DiskImage  disks[2];
            int        d = 0;

            (void) MakeShortFluxDisk (before);

            for (d = 0; d < 2; d++)
            {
                (void) MakeShortFluxDisk (disks[d]);
                disks[d].SetLoadedForTest (true, false);

                if (isFluxWritten)
                {
                    disks[d].EnsureTrackSlots    (3);
                    disks[d].SetFluxTrack        (2, FluxTestImages::BitsToNominalFlux (packed, bitCount));
                    disks[d].SetQuarterTrackSlot (kBetweenQt, 2);
                }

                WriteCells (disks[d], kBetweenQt, kLead, isFluxWritten ? kCells / 2 : kCells, d == 0 ? 0 : piece);
            }

            Assert::IsTrue (disks[0].GetFluxTrack (1).GetBytes() != before.GetFluxTrack (1).GetBytes(), L"the flux track beside the write must change");
            Assert::IsTrue (disks[0].GetTrackBits (0) != before.GetTrackBits (0), L"the bit track beside the write must change");

            CheckSameTransitions (disks[0], disks[1], std::format (L"the flux track beside a write committed every {}", piece));
            Assert::IsTrue (disks[0].GetTrackBits (0) == disks[1].GetTrackBits (0), std::format (L"the bit track beside a write committed every {}", piece).c_str());
        }
    }


    TEST_METHOD (AHalfTrackBitWriteCommittedInPieces_ErasesTheSameStretchBesideIt)
    {
        CheckSplitWriteBesideTracks (false);
    }


    TEST_METHOD (AHalfTrackFluxWriteCommittedInPieces_ErasesTheSameStretchBesideIt)
    {
        CheckSplitWriteBesideTracks (true);
    }


    //  The sequencer shifts the nibbles out, and most commits are between two
    //  clocks of a cell.
    TEST_METHOD (AFluxWriteCommittedBetweenClocks_HasTheTransitionsOfAWholeOne)
    {
        constexpr int       kNibbles    = 40;
        constexpr uint32_t  kLoadCycles = 4;
        constexpr uint32_t  kPieces[]   = { 3, 7, 11, 7 };

        DiskImage  disks[2];
        int        d = 0;
        int        i = 0;

        for (d = 0; d < 2; d++)
        {
            Disk2NibbleEngine  eng;

            (void) MakeShortFluxDisk (disks[d]);
            StartOn (eng, disks[d], kFluxQt);
            eng.Tick (1001);
            eng.SetWriteMode (true);

            for (i = 0; i < kNibbles; i++)
            {
                eng.SetShiftLoadMode (true);
                eng.WriteLatch       (GetDataNibbles()[i % GetDataNibbles().size()]);
                eng.Tick             (kLoadCycles);
                eng.SetShiftLoadMode (false);

                for (uint32_t cycles : kPieces)
                {
                    eng.Tick (cycles);

                    if (d == 1)
                    {
                        disks[d].CommitPendingWrite();
                    }
                }
            }

            eng.SetWriteMode (false);
        }

        CheckSameTransitions (disks[0], disks[1], L"committed between clocks");
    }


    TEST_METHOD (BitTrackStepsKeepTheAngle)
    {
        DiskImage          disk;
        Disk2NibbleEngine  eng;

        disk.EnsureTrackSlots (2);
        disk.ClearQuarterTrackMap();
        disk.ResizeTrack (0, 1000);
        disk.ResizeTrack (1, 600);
        disk.SetQuarterTrackSlot (0, 0);
        disk.SetQuarterTrackSlot (4, 1);

        StartOn (eng, disk, 0);
        eng.Tick (800 * Disk2NibbleEngine::kCyclesPerBit);

        Assert::AreEqual (static_cast<size_t> (800), eng.GetBitPosition());

        eng.SetCurrentTrack (4);
        Assert::AreEqual (static_cast<size_t> (480), eng.GetBitPosition(),
                          L"bit to bit must keep the fraction of a revolution, not the bit index");

        eng.SetCurrentTrack (0);
        Assert::AreEqual (static_cast<size_t> (800), eng.GetBitPosition(),
                          L"stepping back must return to the same angle");
    }


    //  A self-sync track of exactly bitCount bits with a marker run of
    //  nibbles starting within one sync byte of the given fraction of the
    //  revolution. Padding with zeros instead would read as weak bits.
    static vector<Byte> MakeMarkedTrack (size_t bitCount, double markerAngle, const vector<uint8_t> & marker)
    {
        vector<uint8_t>  bits;
        vector<Byte>     packed;
        size_t           markerBit = static_cast<size_t> (markerAngle * static_cast<double> (bitCount));
        size_t           i         = 0;



        while (bits.size() + 10 <= markerBit)
        {
            AppendByte (bits, 0xFF, 10);
        }

        for (i = 0; i < marker.size(); i++)
        {
            AppendByte (bits, marker[i], 8);
        }

        while (bits.size() + 10 <= bitCount)
        {
            AppendByte (bits, 0xFF, 10);
        }

        bits.resize (bitCount, 0);
        packed.assign ((bitCount + 7) / 8, 0);

        for (i = 0; i < bitCount; i++)
        {
            packed[i >> 3] = static_cast<Byte> (packed[i >> 3] | (bits[i] << (7 - (i & 7))));
        }

        return packed;
    }


    //  Two tracks of the lengths real images show at their extremes, each with
    //  the same marker at the same angle. The head leaves the long track just
    //  ahead of its marker and must meet the short track's marker within the
    //  same short window -- which is what cross-track sync protections and
    //  spiral loaders count on.
    TEST_METHOD (MarkerAtTheSameAngleIsFoundAfterAStep)
    {
        static constexpr size_t  kLongBits    = 51062;
        static constexpr size_t  kShortBits   = 45588;
        static constexpr double  kMarkerAngle = 0.5;
        static constexpr double  kLeadAngle   = 0.01;
        static constexpr double  kWindowRevs  = 0.03;

        const vector<uint8_t>       marker  = { 0xD5, 0xAA, 0xAD, 0xE7, 0xF3, 0xFC, 0xEE, 0xDE, 0xAA, 0xEB };
        vector<WozSyntheticTrack>   tracks (2);
        vector<Byte>                woz;
        vector<uint8_t>             nibbles;
        DiskImage                   disk;
        Disk2NibbleEngine           eng;
        size_t                      leadBit = static_cast<size_t> ((kMarkerAngle - kLeadAngle) * kLongBits);
        uint32_t                    window  = static_cast<uint32_t> (kWindowRevs * kLongBits * Disk2NibbleEngine::kCyclesPerBit);
        HRESULT                     hr      = S_OK;



        tracks[0].data          = MakeMarkedTrack (kLongBits, kMarkerAngle, marker);
        tracks[0].bitCount      = kLongBits;
        tracks[0].quarterTracks = { 0 };
        tracks[1].data          = MakeMarkedTrack (kShortBits, kMarkerAngle, marker);
        tracks[1].bitCount      = kShortBits;
        tracks[1].quarterTracks = { 4 };

        hr = WozLoader::BuildSyntheticV21 (tracks, woz);
        Assert::IsTrue (SUCCEEDED (hr));

        hr = WozLoader::Load (woz, disk);
        Assert::IsTrue (SUCCEEDED (hr));

        StartOn (eng, disk, 0);

        while (eng.GetBitPosition() < leadBit)
        {
            eng.Tick (1);
        }

        eng.SetCurrentTrack (4);

        nibbles = ReadNibbles (eng, window);

        Assert::IsTrue (Contains (nibbles, marker),
                        L"the marker at the same angle on the next track must arrive in the same window");
    }
};
