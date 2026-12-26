#include "Pch.h"
#include "Machines/Apple2/Common/Disk2NibbleEngine.h"
#include "Core/StateWriter.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2NibbleEngineTests
//
//  Phase 9 unit-level acceptance for the bit-stream engine, independent
//  of the controller surface.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Disk2NibbleEngineTests)
{
public:

    static constexpr size_t   kSyntheticTrackBytes = 64;
    static constexpr int      kBitsPerNibble       = 8;

    TEST_METHOD (BitTimingMatches4uSPerBit)
    {
        DiskImage             img;
        Disk2NibbleEngine     eng;

        img.ResizeTrack (0, kSyntheticTrackBytes * kBitsPerNibble);

        eng.SetDiskImage (&img);
        eng.SetMotorOn   (true);

        // The Logic State Sequencer runs at 2 MHz (two LSS clocks per CPU
        // cycle) and advances the head one bit per eight LSS clocks --
        // i.e. one bit every kCyclesPerBit (4) CPU cycles, the standard
        // ~250 kbps data rate. A full bit cell's worth of cycles advances
        // exactly one bit.
        eng.Tick (Disk2NibbleEngine::kCyclesPerBit);
        Assert::AreEqual (size_t (1), eng.GetBitPosition(),
            L"One bit cell (4 cycles) must produce one bit advance");

        eng.Tick (Disk2NibbleEngine::kCyclesPerBit * 5);
        Assert::AreEqual (size_t (6), eng.GetBitPosition(),
            L"5 more bits' worth of cycles must advance 5 bits");

        // Sub-bit-cell ticks accumulate across calls: the LSS clock is
        // retained between Tick calls, so two half-cell ticks make one
        // whole bit advance rather than being rounded away.
        eng.Tick (Disk2NibbleEngine::kCyclesPerBit / 2);
        eng.Tick (Disk2NibbleEngine::kCyclesPerBit / 2);
        Assert::AreEqual (size_t (7), eng.GetBitPosition(),
            L"Two half-cell ticks must sum to one bit advance");
    }

    TEST_METHOD (ReadAdvancesPosition)
    {
        DiskImage             img;
        Disk2NibbleEngine     eng;

        img.ResizeTrack (0, kSyntheticTrackBytes * kBitsPerNibble);

        eng.SetDiskImage (&img);
        eng.SetMotorOn   (true);

        eng.Tick (Disk2NibbleEngine::kCyclesPerBit * 16);

        Assert::AreEqual (size_t (16), eng.GetBitPosition(),
            L"Ticking 16 bit-times must advance 16 bits");
    }

    TEST_METHOD (ReadLagIsOffByDefault)
    {
        Disk2NibbleEngine     eng;

        Assert::AreEqual (0, eng.GetReadLagCells(),
            L"An engine must default to nominal speed");
    }

    TEST_METHOD (ReadLagAddsOneClockEveryNCells)
    {
        constexpr int         kLagCells = 10;
        constexpr int         kCells    = 100;
        DiskImage             img;
        Disk2NibbleEngine     eng;

        img.ResizeTrack (0, kSyntheticTrackBytes * kBitsPerNibble);

        eng.SetDiskImage    (&img);
        eng.SetReadLagCells (kLagCells);
        eng.SetMotorOn      (true);

        // 800 clocks: nine groups of ten cells plus an extra clock each take
        // 729, and the last 71 pass the read clock of nine more cells.
        eng.Tick (Disk2NibbleEngine::kCyclesPerBit * kCells);

        Assert::AreEqual (size_t (99), eng.GetBitPosition(),
            L"A read lag of 10 cells must turn the disk one cell short in 100");
    }

    TEST_METHOD (ReadLagDoesNotApplyToWrites)
    {
        constexpr int         kLagCells = 10;
        constexpr int         kCells    = 100;
        DiskImage             img;
        Disk2NibbleEngine     eng;

        img.ResizeTrack (0, kSyntheticTrackBytes * kBitsPerNibble);

        eng.SetDiskImage    (&img);
        eng.SetReadLagCells (kLagCells);
        eng.SetMotorOn      (true);
        eng.SetWriteMode    (true);
        eng.WriteLatch      (0xFF);

        eng.Tick (Disk2NibbleEngine::kCyclesPerBit * kCells);

        Assert::AreEqual (size_t (kCells), eng.GetBitPosition(),
            L"A write must use the nominal cell");
    }

    TEST_METHOD (ResetClearsTheReadLagCount)
    {
        constexpr int         kLagCells = 2;
        constexpr uint32_t    kCycles   = 15;
        DiskImage             img;
        Disk2NibbleEngine     eng;

        img.ResizeTrack (0, kSyntheticTrackBytes * kBitsPerNibble);

        eng.SetDiskImage    (&img);
        eng.SetReadLagCells (kLagCells);
        eng.SetMotorOn      (true);

        // After one cell read the count is 1 of 2.
        eng.Tick (Disk2NibbleEngine::kCyclesPerBit);

        eng.Reset();
        eng.SetMotorOn (true);

        // From a count of 0 the extra clocks come after cells 2 and 4, and
        // cell 4's read clock is clock 30. From a count of 1 they come after
        // cells 1 and 3, and cell 4's read clock is clock 31.
        eng.Tick (kCycles);

        Assert::AreEqual (kLagCells, eng.GetReadLagCells(),
            L"Reset must keep the read lag setting");
        Assert::AreEqual (size_t (4), eng.GetBitPosition(),
            L"Reset must clear the count of cells since the last extra clock");
    }

    TEST_METHOD (WriteAdvancesPositionAndMarksDirty)
    {
        DiskImage             img;
        Disk2NibbleEngine     eng;

        img.ResizeTrack (0, kSyntheticTrackBytes * kBitsPerNibble);

        eng.SetDiskImage (&img);
        eng.SetMotorOn   (true);
        eng.SetWriteMode (true);
        eng.WriteLatch   (0xFF);

        eng.Tick (Disk2NibbleEngine::kCyclesPerBit * 8);

        Assert::IsTrue (img.IsDirty(),
            L"Write-mode tick must mark the image dirty");
        Assert::AreEqual (size_t (8), eng.GetBitPosition(),
            L"Write-mode tick must still advance the bit cursor");
    }

    TEST_METHOD (MotorOffFreezesPosition)
    {
        DiskImage             img;
        Disk2NibbleEngine     eng;

        img.ResizeTrack (0, kSyntheticTrackBytes * kBitsPerNibble);

        eng.SetDiskImage (&img);
        eng.SetMotorOn   (false);

        eng.Tick (Disk2NibbleEngine::kCyclesPerBit * 100);

        Assert::AreEqual (size_t (0), eng.GetBitPosition(),
            L"Motor off must freeze the bit cursor");
    }

    TEST_METHOD (EmptyDriveReadsNoiseAndHoldsPosition)
    {
        Disk2NibbleEngine  eng;

        eng.SetMotorOn (true);
        eng.Tick (Disk2NibbleEngine::kCyclesPerBit * 4000);

        Assert::AreEqual (size_t (0), eng.GetBitPosition(),
            L"with no disk there is nothing to turn under the head");
        Assert::IsTrue (eng.GetReadNibbles() > 0,
            L"an empty drive must still assemble nibbles out of noise");
    }

    TEST_METHOD (UnrecordedTrackStillTurnsUnderTheHead)
    {
        DiskImage          img;
        Disk2NibbleEngine  eng;

        eng.SetDiskImage (&img);
        eng.SetMotorOn   (true);
        eng.Tick (Disk2NibbleEngine::kCyclesPerBit * 10);

        Assert::AreEqual (size_t (10), eng.GetBitPosition(),
            L"a disk with nothing recorded under the head still turns");
    }

    TEST_METHOD (SetCurrentTrackClampsToValidRange)
    {
        Disk2NibbleEngine    eng;

        eng.SetCurrentTrack (-5);
        Assert::AreEqual (Disk2NibbleEngine::kMinTrack, eng.GetCurrentTrack(),
            L"Negative tracks must clamp to kMinTrack");

        eng.SetCurrentTrack (1000);
        Assert::AreEqual (Disk2NibbleEngine::kMaxTrack, eng.GetCurrentTrack(),
            L"Out-of-range tracks must clamp to kMaxTrack");
    }

    TEST_METHOD (ResetClearsLifetimeNibbleCounters)
    {
        // Regression for the PowerCycle path: the status-bar
        // tooltip reads GetReadNibbles / GetWriteNibbles, so a power cycle
        // that did not zero them left the tooltip showing stale pre-cycle
        // counts. Reset() is invoked from Disk2Controller::PowerCycle
        // (via Disk2Controller::Reset), so clearing the counters here is
        // what restores the tooltip after a manual cold boot.
        Disk2NibbleEngine    eng;

        eng.WriteLatch (0xAA);
        eng.WriteLatch (0xAA);
        eng.WriteLatch (0xAA);

        Assert::AreEqual (uint64_t (3), eng.GetWriteNibbles(),
            L"Pre-condition: WriteLatch must bump the lifetime write counter");

        eng.Reset();

        Assert::AreEqual (uint64_t (0), eng.GetReadNibbles(),
            L"Reset must zero the lifetime read-nibble counter");
        Assert::AreEqual (uint64_t (0), eng.GetWriteNibbles(),
            L"Reset must zero the lifetime write-nibble counter");
    }


    //  Writes 32 cells at track 2.5, between two tracks of 64 one bits.
    static void WriteBetweenTracks (DiskImage & img, Disk2NibbleEngine & eng)
    {
        img.LoadFromBytes (DiskFormat::Dsk, std::vector<Byte> (DiskImage::kDos33ImageSize, 0), "blank.dsk");

        for (int track = 2; track <= 3; track++)
        {
            img.ResizeTrack (track, 64);

            for (size_t at = 0; at < 64; at++)
            {
                img.WriteBit (track, at, 1);
            }
        }

        eng.SetDiskImage    (&img);
        eng.SetMotorOn      (true);
        eng.SetCurrentTrack (10);
        eng.SetWriteMode    (true);

        for (int cell = 0; cell < 32; cell++)
        {
            eng.StepCell (true, 1);
        }
    }


    static int CountOnes (const DiskImage & img, int track)
    {
        int  ones = 0;

        for (size_t at = 0; at < 64; at++)
        {
            ones += img.ReadBit (track, at);
        }

        return ones;
    }


    TEST_METHOD (AHalfTrackWrite_TrimsTheTracksBeside_WhenItEnds)
    {
        DiskImage          img;
        Disk2NibbleEngine  eng;

        WriteBetweenTracks (img, eng);
        Assert::AreEqual (64, CountOnes (img, 2), L"track 2 before the write ends");

        eng.SetWriteMode (false);

        Assert::IsTrue (CountOnes (img, 2) < 64, L"track 2 is trimmed");
        Assert::IsTrue (CountOnes (img, 3) < 64, L"track 3 is trimmed");
    }


    //  The disk store frees an image before the engine gets the next one, so
    //  the engine must not access the old image. Here the old image is alive,
    //  and a trim of it would clear bits.
    TEST_METHOD (ADiskChange_DuringAWrite_LeavesTheOldImageAlone)
    {
        DiskImage          img;
        DiskImage          next;
        Disk2NibbleEngine  eng;

        WriteBetweenTracks (img, eng);

        eng.SetDiskImage (&next);
        eng.SetWriteMode (false);

        Assert::AreEqual (64, CountOnes (img, 2), L"track 2 of the old image");
        Assert::AreEqual (64, CountOnes (img, 3), L"track 3 of the old image");
    }

    static constexpr int     kBandTurn = 64;
    static constexpr int     kWide     = 22;    // 5.5


    //  A whole turn written at a quarter track: every cell with a transition,
    //  every other one, or none.
    static void WriteTurn (Disk2NibbleEngine & eng, int position, int every)
    {
        eng.SetCurrentTrack (position);
        eng.SetWriteMode    (true);

        for (int cell = 0; cell < kBandTurn; cell++)
        {
            eng.StepCell (true, (uint8_t) (every > 0 && cell % every == 0 ? 1 : 0));
        }

        eng.SetWriteMode (false);
    }


    //  Whether the head at a quarter track, after a step from another, reads
    //  a turn with a transition in every cell. The first cells can have the
    //  read amplifier's noise in them.
    static bool ReadsAllOnes (Disk2NibbleEngine & eng, int from, int position)
    {
        int  ones = 0;

        eng.SetCurrentTrack (from);
        eng.SetCurrentTrack (position);

        for (int cell = 0; cell < 2 * kBandTurn; cell++)
        {
            ones += eng.StepCell (false, 0) != 0 && cell >= kBandTurn ? 1 : 0;
        }

        return ones == kBandTurn;
    }


    static void MakeBand (DiskImage & img, Disk2NibbleEngine & eng)
    {
        img.LoadFromBytes (DiskFormat::Dsk, std::vector<Byte> (DiskImage::kDos33ImageSize, 0), "blank.dsk");

        for (int track = 0; track < DiskImage::kDefaultTrackCount; track++)
        {
            img.ResizeTrack (track, kBandTurn);
        }

        eng.SetDiskImage (&img);
        eng.SetMotorOn   (true);

        for (int position : { 18, 20, 22, 24, 26 })
        {
            WriteTurn (eng, position, 0);
        }

        WriteTurn (eng, kWide, 1);
        WriteTurn (eng, 16,    2);
        WriteTurn (eng, 28,    2);
    }


    static void AssertBandReads (Disk2NibbleEngine & eng)
    {
        Assert::IsTrue  (ReadsAllOnes (eng, 20, 21), L"5.25 from below");
        Assert::IsTrue  (ReadsAllOnes (eng, 24, 21), L"5.25 from above");
        Assert::IsTrue  (ReadsAllOnes (eng, 20, 22), L"5.5 from below");
        Assert::IsTrue  (ReadsAllOnes (eng, 24, 22), L"5.5 from above");
        Assert::IsTrue  (ReadsAllOnes (eng, 20, 23), L"5.75 from below");
        Assert::IsTrue  (ReadsAllOnes (eng, 24, 23), L"5.75 from above");
        Assert::IsFalse (ReadsAllOnes (eng, 16, 19), L"4.75 from below");
        Assert::IsFalse (ReadsAllOnes (eng, 24, 19), L"4.75 from above");
        Assert::IsFalse (ReadsAllOnes (eng, 20, 25), L"6.25 from below");
        Assert::IsFalse (ReadsAllOnes (eng, 28, 25), L"6.25 from above");
    }


    //  A track written once at 5.5 between erased tracks. As measured on two
    //  real drives, 5 reads it from above only, and 6 from below only.
    TEST_METHOD (ATrackBetweenErasedTracks_ReadsAHalfTrackAway_FromItsFarSide)
    {
        DiskImage          img;
        Disk2NibbleEngine  eng;

        MakeBand        (img, eng);
        AssertBandReads (eng);

        Assert::IsTrue  (ReadsAllOnes (eng, 28, 20), L"5 from above");
        Assert::IsFalse (ReadsAllOnes (eng, 16, 20), L"5 from below");
        Assert::IsTrue  (ReadsAllOnes (eng, 16, 24), L"6 from below");
        Assert::IsFalse (ReadsAllOnes (eng, 28, 24), L"6 from above");
    }


    //  A save has no direction, so the saved image reads the wide track at 5
    //  and 6 from both sides, as an image of the original disk does.
    TEST_METHOD (ATrackBetweenErasedTracks_SavedAndLoaded_ReadsAtBothWholeTracks)
    {
        DiskImage          img;
        DiskImage          loaded;
        Disk2NibbleEngine  eng;
        vector<Byte>       file;

        MakeBand (img, eng);

        Assert::AreEqual (S_OK, WozLoader::Serialize (img, file));
        Assert::AreEqual (S_OK, WozLoader::Load (file, loaded));

        eng.SetDiskImage (&loaded);
        AssertBandReads  (eng);

        for (int from : { 16, 28 })
        {
            Assert::IsTrue (ReadsAllOnes (eng, from, 20), L"5 after a load");
            Assert::IsTrue (ReadsAllOnes (eng, from, 24), L"6 after a load");
        }
    }


    //  A loaded image reads by its map, though a blank track of it is beside
    //  one with data.
    TEST_METHOD (ABlankTrackOfALoadedImage_ReadsBlank_FromBothSides)
    {
        DiskImage          img;
        Disk2NibbleEngine  eng;

        img.ResizeTrack (5, kBandTurn);
        img.ResizeTrack (6, kBandTurn);

        for (size_t at = 0; at < kBandTurn; at++)
        {
            img.WriteBit (6, at, 1);
        }

        img.ClearQuarterTrackMap();
        img.SetQuarterTrackSlot (20, 5);

        for (int position : { 21, 22, 23 })
        {
            img.SetQuarterTrackSlot (position, 6);
        }

        eng.SetDiskImage (&img);
        eng.SetMotorOn   (true);

        Assert::IsTrue  (ReadsAllOnes (eng, 24, 22));
        Assert::IsFalse (ReadsAllOnes (eng, 24, 20), L"5 from above");
        Assert::IsFalse (ReadsAllOnes (eng, 16, 20), L"5 from below");
    }


    //  A write a half track away erases the earlier track, and what is read
    //  there from its side is the later one.
    TEST_METHOD (ALaterWriteAHalfTrackAway_ErasesTheEarlierTrack)
    {
        DiskImage          img;
        Disk2NibbleEngine  eng;

        MakeBand  (img, eng);
        WriteTurn (eng, 24, 2);

        Assert::IsFalse (ReadsAllOnes (eng, 20, 22), L"5.5 from below");
        Assert::IsFalse (ReadsAllOnes (eng, 28, 22), L"5.5 from above");
    }


    //  The arm came from above, so the head reads the track at 5.5, and a
    //  write goes to 5.
    TEST_METHOD (AWriteWhereTheNextTrackReads_GoesToItsPosition)
    {
        DiskImage          img;
        Disk2NibbleEngine  eng;

        MakeBand (img, eng);
        Assert::IsTrue (ReadsAllOnes (eng, 28, 20));

        WriteTurn (eng, 20, 1);

        Assert::AreEqual (img.ResolveQuarterTrack (20), eng.GetSlot());
        Assert::IsTrue   (ReadsAllOnes (eng, 16, 20), L"5 from below");
        Assert::IsFalse  (ReadsAllOnes (eng, 28, 22), L"5.5 is erased");
    }



    //  The old image can be saved after the drive has another disk. That must
    //  not end a write to the new one.
    TEST_METHOD (ASaveOfTheOldImage_AfterADiskChangeDuringAWrite_LeavesTheNewWriteOpen)
    {
        DiskImage          img;
        DiskImage          next;
        Disk2NibbleEngine  eng;

        WriteBetweenTracks (img,  eng);
        WriteBetweenTracks (next, eng);

        img.CommitPendingWrite();
        Assert::AreEqual (64, CountOnes (next, 2), L"track 2 of the new image before the write ends");

        eng.SetWriteMode (false);
        Assert::AreEqual (32, CountOnes (next, 2), L"track 2 of the new image after it");
        Assert::AreEqual (64, CountOnes (img, 2), L"track 2 of the old image");
    }


    //  Write mode is on when the motor stops, as when a program turns the
    //  motor off in the middle of a write.
    TEST_METHOD (AHalfTrackWrite_TrimsTheTracksBeside_WhenTheMotorStops)
    {
        DiskImage          img;
        Disk2NibbleEngine  eng;

        WriteBetweenTracks (img, eng);

        eng.SetMotorOn (false);

        Assert::AreEqual (32, CountOnes (img, 2), L"track 2 when the motor stops");
        Assert::AreEqual (32, CountOnes (img, 3), L"track 3 when the motor stops");

        eng.SetWriteMode (false);

        Assert::AreEqual (32, CountOnes (img, 2), L"track 2 when write mode goes off later");
        Assert::AreEqual (32, CountOnes (img, 3), L"track 3 when write mode goes off later");
    }


    //  The //c's IWM steps cells and never sets write mode, so a write ends at
    //  the first cell that is read. Two writes of 8 cells, 16 cells apart.
    static void WriteTwiceBetweenTracks (DiskImage & img, Disk2NibbleEngine & eng)
    {
        for (int track = 2; track <= 3; track++)
        {
            img.ResizeTrack (track, 64);

            for (size_t at = 0; at < 64; at++)
            {
                img.WriteBit (track, at, 1);
            }
        }

        img.SetLoadedForTest (true, false);

        eng.SetDiskImage    (&img);
        eng.SetMotorOn      (true);
        eng.SetCurrentTrack (10);

        for (int cell = 0; cell <= 32; cell++)
        {
            eng.StepCell (cell < 8 || (cell >= 24 && cell < 32), 1);
        }
    }


    static std::string ReadCells (const DiskImage & img, int track)
    {
        std::string  cells;

        for (size_t at = 0; at < 64; at++)
        {
            cells.push_back (img.ReadBit (track, at) != 0 ? '1' : '0');
        }

        return cells;
    }


    TEST_METHOD (TwoWritesAtAHalfTrack_EachTrimWhatTheyOverlap)
    {
        const std::string  kTrimmed = std::string (8, '0') + std::string (16, '1') + std::string (8, '0') + std::string (32, '1');
        DiskImage          img;
        Disk2NibbleEngine  eng;

        WriteTwiceBetweenTracks (img, eng);
        eng.SetMotorOn (false);

        Assert::AreEqual (kTrimmed, ReadCells (img, 2), L"track 2");
        Assert::AreEqual (kTrimmed, ReadCells (img, 3), L"track 3");
    }


    //  The half track has flux, and the tracks beside it have cells. A flux
    //  turn isn't a whole number of cells, so only cells well inside each
    //  stretch are checked.
    TEST_METHOD (TwoWritesAtAHalfTrackWithFlux_EachTrimWhatTheyOverlap)
    {
        static constexpr int   kFluxSlot = DiskImage::kDefaultTrackCount;
        static constexpr Byte  kTicks    = 63;
        DiskImage              img;
        Disk2NibbleEngine      eng;

        img.EnsureTrackSlots    (kFluxSlot + 1);
        img.SetFluxTrack        (kFluxSlot, vector<Byte> (32, kTicks));
        img.SetQuarterTrackSlot (10, kFluxSlot);

        WriteTwiceBetweenTracks (img, eng);
        eng.SetMotorOn (false);

        Assert::IsTrue (eng.IsOnFluxTrack(), L"the half track must have flux");

        for (int track = 2; track <= 3; track++)
        {
            Assert::AreEqual ((uint8_t) 0, img.ReadBit (track, 4),  L"a cell beside the first write");
            Assert::AreEqual ((uint8_t) 1, img.ReadBit (track, 12), L"a cell just after the first write");
            Assert::AreEqual ((uint8_t) 1, img.ReadBit (track, 20), L"a cell just before the second write");
            Assert::AreEqual ((uint8_t) 0, img.ReadBit (track, 28), L"a cell beside the second write");
            Assert::AreEqual ((uint8_t) 1, img.ReadBit (track, 40), L"a cell after the second write");
        }
    }


    TEST_METHOD (ADiskChange_AfterTheMotorStops_LeavesTheNextImageAlone)
    {
        DiskImage          img;
        DiskImage          next;
        Disk2NibbleEngine  eng;

        WriteBetweenTracks (img, eng);
        eng.SetMotorOn (false);

        //  Every cell of the next disk's tracks is a 1.
        for (int track = 2; track <= 3; track++)
        {
            next.ResizeTrack (track, 64);

            for (size_t at = 0; at < 64; at++)
            {
                next.WriteBit (track, at, 1);
            }
        }

        eng.SetDiskImage    (&next);
        eng.SetWriteMode    (false);
        eng.SetMotorOn      (true);
        eng.SetCurrentTrack (0);

        Assert::AreEqual (32, CountOnes (img,  2), L"track 2 of the disk that was written");
        Assert::AreEqual (32, CountOnes (img,  3), L"track 3 of the disk that was written");
        Assert::AreEqual (64, CountOnes (next, 2), L"track 2 of the next disk");
        Assert::AreEqual (64, CountOnes (next, 3), L"track 3 of the next disk");
    }

    ////////////////////////////////////////////////////////////////////////////
    //
    //  ConsumeFreshNibble helpers
    //
    //  Lay down a byte-aligned MSB-set stream on track 0 of a
    //  synthetic DiskImage and tick the engine bit-by-bit so the
    //  LSS sees the deterministic pattern these tests need.
    //
    ////////////////////////////////////////////////////////////////////////////

    static void WriteByteAt (DiskImage & img, size_t bitOffset, uint8_t value)
    {
        int   i = 0;

        for (i = 0; i < 8; i++)
        {
            uint8_t  bit = (uint8_t) ((value >> (7 - i)) & 1);

            img.WriteBit (0, bitOffset + (size_t) i, bit);
        }
    }

    static void PrepareSingleByteStream (DiskImage & img, Disk2NibbleEngine & eng, uint8_t value)
    {
        size_t   i = 0;

        img.ResizeTrack (0, 256);

        for (i = 0; i < 32; i++)
        {
            WriteByteAt (img, i * 8, value);
        }

        eng.SetDiskImage (&img);
        eng.SetMotorOn   (true);

        // Drain the MC3470 head-amplifier's one-cell pipeline delay so
        // subsequent "TickBits (eng, 8)" calls assemble a full nibble
        // matching the documented "8 bits per nibble" model.
        eng.Tick (Disk2NibbleEngine::kCyclesPerBit);
    }

    static void TickBits (Disk2NibbleEngine & eng, int bits)
    {
        eng.Tick ((uint32_t) (Disk2NibbleEngine::kCyclesPerBit * bits));
    }


    TEST_METHOD (ConsumeFreshNibble_returnsFalse_onFreshEngine)
    {
        Disk2NibbleEngine     eng;
        uint8_t               out = 0xCC;

        Assert::IsFalse (eng.ConsumeFreshNibble (out),
            L"A brand-new engine has no fresh nibble to consume");
        Assert::AreEqual ((int) 0xCC, (int) out,
            L"ConsumeFreshNibble must not write outNibble when returning false");
    }


    TEST_METHOD (ConsumeFreshNibble_returnsFalse_whenLatchIsStale)
    {
        // After one assembled nibble is consumed, a subsequent
        // call without any further bit advancement must return
        // false (no new "byte ready" rising edge has occurred).
        DiskImage             img;
        Disk2NibbleEngine     eng;
        uint8_t               out = 0;

        PrepareSingleByteStream (img, eng, 0xFF);

        TickBits (eng, 8);

        Assert::IsTrue (eng.ConsumeFreshNibble (out),
            L"First assembly must produce a fresh nibble");
        Assert::AreEqual ((int) 0xFF, (int) out,
            L"Consumed value must match the assembled byte");

        out = 0xCC;
        Assert::IsFalse (eng.ConsumeFreshNibble (out),
            L"Second ConsumeFreshNibble with no further bits must return false");
        Assert::AreEqual ((int) 0xCC, (int) out,
            L"Stale ConsumeFreshNibble must not write outNibble");
    }


    TEST_METHOD (ConsumeFreshNibble_returnsTrue_onlyOnceAfterAssembly)
    {
        // Advance bits until the next nibble assembles, verify
        // ConsumeFreshNibble returns true exactly once, then
        // returns false until the NEXT assembly.
        DiskImage             img;
        Disk2NibbleEngine     eng;
        uint8_t               out = 0;

        PrepareSingleByteStream (img, eng, 0xFF);

        TickBits (eng, 8);
        Assert::IsTrue  (eng.ConsumeFreshNibble (out), L"First assembly");
        Assert::IsFalse (eng.ConsumeFreshNibble (out), L"Immediate re-consume");

        TickBits (eng, 8);
        Assert::IsTrue  (eng.ConsumeFreshNibble (out), L"Second assembly");
        Assert::IsFalse (eng.ConsumeFreshNibble (out), L"Immediate re-consume");

        TickBits (eng, 8);
        Assert::IsTrue  (eng.ConsumeFreshNibble (out), L"Third assembly");
    }


    TEST_METHOD (ConsumeFreshNibble_returnsFalse_whenMsbClear)
    {
        // After an MSB-set assembly we keep ticking without
        // consuming. The LSS overwrites m_readLatch with
        // partial-assembly values whose MSB is clear (latch-delay
        // expires before the next "byte ready"). ConsumeFreshNibble
        // MUST refuse those even though the fresh flag has not been
        // cleared yet by a prior consume.
        DiskImage             img;
        Disk2NibbleEngine     eng;
        uint8_t               out = 0xCC;

        PrepareSingleByteStream (img, eng, 0xFF);

        TickBits (eng, 8);
        Assert::AreEqual ((int) 0xFF, (int) eng.PeekReadLatch(),
            L"Pre-condition: latch holds the full assembled nibble");

        // Two more bits run the latch-delay out and reload the
        // latch with a partial (MSB-clear) value.
        TickBits (eng, 2);

        Assert::AreEqual (0, (int) (eng.PeekReadLatch() & 0x80),
            L"Pre-condition: latch MSB has been cleared by partial reassembly");

        Assert::IsFalse (eng.ConsumeFreshNibble (out),
            L"ConsumeFreshNibble must reject MSB-clear latch even when fresh flag is set");
        Assert::AreEqual ((int) 0xCC, (int) out,
            L"Rejected ConsumeFreshNibble must not write outNibble");
    }


    TEST_METHOD (ConsumeFreshNibble_doesNotAffectCpuVisibleReadLatch)
    {
        // Two engines fed the same bit stream. One has
        // ReadLatch+ConsumeFreshNibble interleaved on every bit
        // (controller pattern); the other only ReadLatch. The
        // ReadLatch return sequences MUST be identical -- the
        // passive-watcher side channel must not perturb the
        // CPU-visible byte.
        DiskImage             imgA;
        DiskImage             imgB;
        Disk2NibbleEngine     engA;
        Disk2NibbleEngine     engB;
        int                   i        = 0;
        uint8_t               sink     = 0;

        PrepareSingleByteStream (imgA, engA, 0xD5);
        PrepareSingleByteStream (imgB, engB, 0xD5);

        for (i = 0; i < 256; i++)
        {
            uint8_t  a = 0;
            uint8_t  b = 0;

            TickBits (engA, 1);
            TickBits (engB, 1);

            a = engA.ReadLatch();
            b = engB.ReadLatch();

            Assert::AreEqual ((int) a, (int) b,
                L"Interleaved ConsumeFreshNibble must not change the CPU-visible ReadLatch");

            engA.ConsumeFreshNibble (sink);
        }
    }


    TEST_METHOD (WeakBits_UnformattedTrackProducesMixedBitsViaHeadAmpFloat)
    {
        // MC3470 read-amplifier model: when the sliding 4-bit head
        // window is all zeros (no signal locked to the surface), the
        // amplifier "floats" and the output bit is randomized with
        // ~30% probability of a 1. This is the behavior WOZ-2.0
        // copy-protection schemes (Karateka RWTS18, Lode Runner) key
        // off to detect bit-exact copies that have replaced the
        // floating region with deterministic zeros or ones.
        //
        // Drive the engine across a fully-zero track and count the
        // 1-bits in the working shift register over a large sample.
        // The empirical rate must land in a band around 30% --
        // statistically wide enough to be insensitive to the exact
        // LCG constants but tight enough to fail if the weak-bit
        // path is silently bypassed.
        DiskImage             img;
        Disk2NibbleEngine     eng;
        const int             kSampleBits = 100000;
        int                   onesCount   = 0;
        int                   i           = 0;
        double                rate        = 0.0;

        // 4096-bit track of all zeros. Engine will only ever see
        // window == 0 once the initial seed bits drain, so every
        // subsequent output bit must come from the weak-bit RNG.
        img.ResizeTrack (0, 4096);

        eng.SetDiskImage (&img);
        eng.SetMotorOn   (true);

        for (i = 0; i < kSampleBits; i++)
        {
            eng.Tick (Disk2NibbleEngine::kCyclesPerBit);

            // PeekReadLatch reflects the latest assembled state.
            // We count by sampling the latch's LSB each cell -- a
            // proxy for the most-recently-shifted-in bit.
            if ((eng.PeekReadLatch() & 0x01) != 0)
            {
                onesCount++;
            }
        }

        rate = (double) onesCount / (double) kSampleBits;

        // ~30% target ± wide tolerance. If the weak-bit path is
        // disabled entirely, rate collapses to 0.0 and this fails.
        // If the threshold drifts catastrophically, rate moves out
        // of the 0.20..0.40 band.
        Assert::IsTrue (rate > 0.20 && rate < 0.40,
            L"Weak-bit rate must be in the ~30% band over unformatted track");
    }


    TEST_METHOD (WeakBits_FormattedTrackIsDeterministicAcrossRuns)
    {
        // Sanity guard: weak-bit randomization MUST NOT leak into
        // tracks with real signal. A formatted track (any non-zero
        // pattern in every 4-cell window) keeps the head window
        // non-zero, taking the deterministic branch every cell.
        // Two engines fed the same formatted bit stream must produce
        // byte-identical latch sequences.
        DiskImage             imgA;
        DiskImage             imgB;
        Disk2NibbleEngine     engA;
        Disk2NibbleEngine     engB;
        int                   i        = 0;

        // 0xFF pattern -- every bit is 1, so the head window never
        // empties and the weak-bit RNG never fires.
        PrepareSingleByteStream (imgA, engA, 0xFF);
        PrepareSingleByteStream (imgB, engB, 0xFF);

        for (i = 0; i < 256; i++)
        {
            engA.Tick (Disk2NibbleEngine::kCyclesPerBit);
            engB.Tick (Disk2NibbleEngine::kCyclesPerBit);

            Assert::AreEqual ((int) engA.PeekReadLatch(), (int) engB.PeekReadLatch(),
                L"Formatted-track latch sequence must be deterministic across engines");
        }
    }


    ////////////////////////////////////////////////////////////////////////////
    //
    //  Self-sync framing helpers
    //
    //  Lay down genuine 10-bit self-sync FF bytes (1111111100), the gap
    //  pattern DOS 3.3 / ProDOS write between fields. Unlike an all-ones
    //  stream, the two trailing zeros force the LSS through its re-align
    //  path every byte -- the mechanism that makes every reader converge
    //  on the same byte framing regardless of where it started reading.
    //
    ////////////////////////////////////////////////////////////////////////////

    static void WriteSelfSyncByte (DiskImage & img, size_t & bitPos)
    {
        int   i = 0;

        for (i = 0; i < 8; i++)
        {
            img.WriteBit (0, bitPos++, 1);
        }

        img.WriteBit (0, bitPos++, 0);
        img.WriteBit (0, bitPos++, 0);
    }


    TEST_METHOD (SelfSyncStreamFramesAsFFWithoutDrift)
    {
        // Port of apple2js disk2.spec.ts "reads an FF sync byte" /
        // "reads several FF sync bytes". A run of 10-bit self-sync FF
        // bytes must decode as a steady stream of 0xFF nibbles. Any
        // dropped or doubled bit cell would show up as a non-FF nibble
        // once the framing slipped -- the exact failure signature seen
        // when a protected loader stalls hunting for a prologue.
        DiskImage             img;
        Disk2NibbleEngine     eng;
        const int             kSyncBytes = 64;
        size_t                bitPos     = 0;
        int                   b          = 0;
        int                   t          = 0;
        int                   freshReads = 0;
        int                   nonFF      = 0;
        uint8_t               nib        = 0;

        img.ResizeTrack (0, (size_t) kSyncBytes * 10);

        for (b = 0; b < kSyncBytes; b++)
        {
            WriteSelfSyncByte (img, bitPos);
        }

        eng.SetDiskImage (&img);
        eng.SetMotorOn   (true);



        // Tick one bit cell at a time across several full revolutions,
        // harvesting every freshly assembled nibble. Skip the first few
        // assemblies while the sequencer locks onto self-sync.
        for (t = 0; t < kSyncBytes * 10 * 4; t++)
        {
            eng.Tick (Disk2NibbleEngine::kCyclesPerBit);

            if (eng.ConsumeFreshNibble (nib))
            {
                freshReads++;

                if (freshReads > 4 && nib != 0xFF)
                {
                    nonFF++;
                }
            }
        }

        Assert::IsTrue (freshReads > 16,
            L"Self-sync stream must assemble a steady run of nibbles");
        Assert::AreEqual (0, nonFF,
            L"Every framed self-sync nibble must be 0xFF -- no bit-slip drift");
    }


    static void WriteDataByte (DiskImage & img, size_t & bitPos, uint8_t value)
    {
        int   i = 0;

        for (i = 0; i < 8; i++)
        {
            img.WriteBit (0, bitPos++, (uint8_t) ((value >> (7 - i)) & 1));
        }
    }


    static void WriteZeroRun (DiskImage & img, size_t & bitPos, int count)
    {
        int   i = 0;

        for (i = 0; i < count; i++)
        {
            img.WriteBit (0, bitPos++, 0);
        }
    }


    TEST_METHOD (LssReSyncsAfterLongZeroGap)
    {
        // The boundary case protected loaders depend on: a long zero
        // run (an intentional weak-bit / "fake bit" region, exactly the
        // 234 runs of 4+ zeros measured on Choplifter track 0) is
        // immediately followed by self-sync and a fresh prologue. The
        // weak region randomizes, but self-sync is self-correcting:
        // once enough FF sync bytes pass, framing MUST re-lock so the
        // post-gap D5 AA 96 prologue decodes cleanly. If the LSS could
        // not re-lock after a gap, the prologue after every weak region
        // would be unreadable -- which is what a stalled loader looks
        // like.
        DiskImage             img;
        Disk2NibbleEngine     eng;
        const int             kLeadSync  = 24;
        const int             kGapZeros  = 200;
        const int             kTailSync  = 32;
        size_t                bitPos     = 0;
        int                   b          = 0;
        int                   t          = 0;
        int                   prologues  = 0;
        uint8_t               nib        = 0;
        std::vector<uint8_t>  harvested;

        img.ResizeTrack (0, 4096);

        for (b = 0; b < kLeadSync; b++)
        {
            WriteSelfSyncByte (img, bitPos);
        }

        WriteDataByte (img, bitPos, 0xD5);
        WriteDataByte (img, bitPos, 0xAA);
        WriteDataByte (img, bitPos, 0x96);

        WriteZeroRun (img, bitPos, kGapZeros);

        for (b = 0; b < kTailSync; b++)
        {
            WriteSelfSyncByte (img, bitPos);
        }

        WriteDataByte (img, bitPos, 0xD5);
        WriteDataByte (img, bitPos, 0xAA);
        WriteDataByte (img, bitPos, 0x96);

        img.SetTrackBitCount (0, bitPos);

        eng.SetDiskImage (&img);
        eng.SetMotorOn   (true);



        harvested.reserve (1024);

        for (t = 0; t < (int) bitPos * 3; t++)
        {
            eng.Tick (Disk2NibbleEngine::kCyclesPerBit);

            if (eng.ConsumeFreshNibble (nib))
            {
                harvested.push_back (nib);
            }
        }

        for (b = 0; b + 2 < (int) harvested.size(); b++)
        {
            if (harvested[b] == 0xD5 && harvested[b + 1] == 0xAA && harvested[b + 2] == 0x96)
            {
                prologues++;
            }
        }

        // Both prologues -- the one before the gap and the one after --
        // must frame. Across ~3 revolutions each is seen multiple times;
        // the floor of 2 proves the post-gap prologue re-locked at least
        // once rather than being lost to permanent bit-slip.
        Assert::IsTrue (prologues >= 2,
            L"LSS must re-lock self-sync framing after a long zero/weak gap");
    }


    //  A track of distinct valid nibbles, the engine on it and at speed.
    static void PrepareVariedStream (DiskImage & img, Disk2NibbleEngine & eng)
    {
        static constexpr uint8_t  kNibbles[] = { 0x96, 0x97, 0x9A, 0x9B, 0x9D, 0x9E, 0x9F, 0xA6, 0xA7, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF, 0xB2, 0xB3 };
        size_t                    i          = 0;



        img.ResizeTrack (0, 32 * 8);

        for (i = 0; i < 32; i++)
        {
            WriteByteAt (img, i * 8, kNibbles[i % std::size (kNibbles)]);
        }

        eng.SetDiskImage (&img);
        eng.SetMotorOn   (true);
        TickBits (eng, 37);
    }


    TEST_METHOD (PeekNibbles_returnsWhatTheFollowingReadsReturn)
    {
        DiskImage             img;
        Disk2NibbleEngine     eng;
        std::vector<Byte>     peeked;
        std::vector<Byte>     read;
        bool                  isRandom = true;
        uint8_t               nibble   = 0;



        PrepareVariedStream (img, eng);
        eng.PeekNibbles (8, peeked, isRandom);

        while (read.size() < peeked.size())
        {
            TickBits (eng, 1);

            if (eng.ConsumeFreshNibble (nibble))
            {
                read.push_back (nibble);
            }
        }

        Assert::AreEqual ((size_t) 8, peeked.size());
        Assert::IsTrue   (peeked == read, L"the peek returns the nibbles the next reads take");
        Assert::IsFalse  (isRandom, L"no long run without a transition");
    }


    TEST_METHOD (PeekNibbles_leavesTheEngineAsItWas)
    {
        DiskImage           img;
        Disk2NibbleEngine   eng;
        StateWriter         before;
        StateWriter         after;
        std::vector<Byte>   peeked;
        bool                isRandom = false;



        PrepareVariedStream (img, eng);

        Assert::AreEqual (S_OK, eng.SaveState (before));
        eng.PeekNibbles (16, peeked, isRandom);
        Assert::AreEqual (S_OK, eng.SaveState (after));

        Assert::IsTrue (before.GetBytes() == after.GetBytes(), L"the engine's state, its latch and bit cursor among it, is the same");
    }


    TEST_METHOD (PeekNibbles_reportsALongRunWithoutTransitionsAsRandom)
    {
        DiskImage           img;
        Disk2NibbleEngine   eng;
        std::vector<Byte>   peeked;
        bool                isRandom = false;



        img.ResizeTrack (0, 32 * 8);
        eng.SetDiskImage (&img);
        eng.SetMotorOn   (true);

        eng.PeekNibbles (3, peeked, isRandom);

        Assert::IsTrue (isRandom, L"a track of zeros reads through the weak-bit rule");
    }
};

