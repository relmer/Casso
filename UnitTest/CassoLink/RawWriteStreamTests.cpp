#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CassoLink/Session/RawWriteSpacing.h"
#include "CassoLink/Session/RawWriteStream.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/FluxBitView.h"
#include "Machines/Apple2/Common/TrackBitReader.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "../EmuTests/FluxTestImages.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RawWriteStreamTests
//
//  A WOZ track's bits and a NIB track's nibbles as the bytes and zero bits
//  the raw write module writes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RawWriteStreamTests)
{
public:

    using Bits = std::vector<uint8_t>;

    //  Nibbles that don't repeat within a track.
    static void FillRandom (std::vector<Byte> & ioNibbles)
    {
        uint32_t  seed = 12345;



        for (Byte & nibble : ioNibbles)
        {
            seed   = seed * 1103515245 + 12345;
            nibble = (Byte) (0x96 | (seed >> 16));
        }
    }


    static void AppendByte (Byte value, size_t zeros, Bits & ioBits)
    {
        for (int bit = 7; bit >= 0; bit--)
        {
            ioBits.push_back ((uint8_t) ((value >> bit) & 1));
        }

        ioBits.insert (ioBits.end(), zeros, 0);
    }


    //  Nibbles, 9- and 10-bit sync bytes and a weak-bit run longer than one
    //  byte's zeros come back bit for bit.
    TEST_METHOD (FromBits_WritesEveryBitBack)
    {
        Bits            bits;
        Bits            written;
        RawWriteStream  stream;



        for (size_t i = 0; i + 1 < RawWriteStream::kSyncRun; i++)
        {
            AppendByte (0xFF, 2, bits);
        }

        AppendByte (0xFF, 1, bits);
        AppendByte (0xD5, 0, bits);
        AppendByte (0xAA, 0, bits);
        AppendByte (0x96, 0, bits);
        bits.insert (bits.end(), RawWriteStream::kMaxZeros * 2 + 13, 0);
        AppendByte (0xEB, 0, bits);

        RawWriteStream::FromBits (bits, stream);
        stream.ToBits (written);

        Assert::IsTrue  (written.size() >= bits.size() && written.size() < bits.size() + RawWriteStream::kBitsPerByte);
        Assert::IsTrue  (std::equal (bits.begin(), bits.end(), written.begin()));
        Assert::IsFalse (std::any_of (written.begin() + bits.size(), written.end(), [] (uint8_t bit) { return bit != 0; }));
        Assert::AreEqual (written.size(), stream.GetCellCount());
        Assert::AreEqual ((Byte) 2, stream.zeros[0]);
        Assert::AreEqual ((Byte) 1, stream.zeros[RawWriteStream::kSyncRun - 1]);
        Assert::AreEqual ((Byte) 0xD5, stream.values[RawWriteStream::kSyncRun]);
    }


    static constexpr size_t  kPackedTrack   = 6000;
    static constexpr size_t  kPackedGroupAt = 3000;
    static constexpr size_t  kPackedApart   = 40;

    //  A track with no sync run: a lone prolog and sync byte, then a group of
    //  prologs with sector data right up to each one.
    static void MakePackedTrack (Bits & outBits)
    {
        std::vector<Byte>  nibbles (kPackedTrack, 0xBD);



        nibbles[499]  = 0xFF;
        nibbles[500]  = 0xD5;
        nibbles[501]  = 0xAA;
        nibbles[502]  = 0xAA;

        for (size_t sector = 0; sector < 4; sector++)
        {
            nibbles[kPackedGroupAt + kPackedApart * sector]     = 0xD5;
            nibbles[kPackedGroupAt + kPackedApart * sector + 1] = 0xAA;
            nibbles[kPackedGroupAt + kPackedApart * sector + 2] = 0xAA;
        }

        outBits.clear();

        for (size_t i = 0; i < kPackedTrack; i++)
        {
            AppendByte (nibbles[i], i == 499 ? 2 : 0, outBits);
        }
    }


    //  A packed track with no run of kSyncRun sync bytes, as Karateka's, starts
    //  at the first prolog of its densest group, not at a lone sync byte or in
    //  the sector data before the prolog.
    TEST_METHOD (FromBits_WithNoSyncGap_StartsAtTheGroupOfPrologs)
    {
        Bits            bits;
        RawWriteStream  stream;



        MakePackedTrack (bits);

        RawWriteStream::FromBits (bits, stream);

        Assert::AreEqual (kPackedTrack, stream.values.size());
        Assert::AreEqual ((Byte) 0xD5, stream.values[0]);
        Assert::AreEqual ((Byte) 0xAA, stream.values[2]);
        Assert::AreEqual ((Byte) 0xD5, stream.values[kPackedApart]);
        Assert::AreEqual ((Byte) 0xBD, stream.values.back());
    }


    //  A packed track shorter than the turn gets sync bytes in front of its
    //  prolog, enough for the end of the write to overlap them, and the image's
    //  bytes follow whole.
    TEST_METHOD (FitToTurn_WithNoSyncGap_PutsSyncBytesBeforeTheProlog)
    {
        Bits            bits;
        RawWriteStream  stream;
        RawWriteFit     fit;
        size_t          syncs = 0;



        MakePackedTrack (bits);
        RawWriteStream::FromBits (bits, stream);

        Assert::IsTrue (stream.FitToTurn (bits.size() + 100, fit));

        while (stream.values[syncs] == 0xFF)
        {
            Assert::AreEqual ((Byte) RawWriteStream::kSyncZeros, stream.zeros[syncs]);
            syncs++;
        }

        Assert::AreEqual (syncs, fit.addedSyncs);
        Assert::IsTrue   (syncs * (RawWriteStream::kBitsPerByte + RawWriteStream::kSyncZeros) >= 80);
        Assert::AreEqual (kPackedTrack + syncs, stream.values.size());
        Assert::AreEqual ((Byte) 0xD5, stream.values[syncs]);
        Assert::AreEqual ((Byte) 0xBD, stream.values.back());
    }


    //  The fit has the source cell of the first source byte written, the
    //  source track's cells, and the cells of the sync bytes added ahead of
    //  that byte, wherever the source track starts.
    TEST_METHOD (FitToTurn_HasTheSourceCellOfItsFirstSourceByte)
    {
        static constexpr size_t  kShift    = 1000;
        static constexpr size_t  kSyncCell = RawWriteStream::kBitsPerByte + RawWriteStream::kSyncZeros;

        Bits  bits;



        MakePackedTrack (bits);

        //  The group's first prolog is past the sync byte at 499, which has
        //  two zero bits after it.
        for (size_t shift : { (size_t) 0, kShift })
        {
            Bits            rotated = bits;
            RawWriteStream  stream;
            RawWriteFit     fit;

            std::rotate (rotated.begin(), rotated.begin() + (ptrdiff_t) shift, rotated.end());

            RawWriteStream::FromBits (rotated, stream);
            Assert::IsTrue (stream.FitToTurn (bits.size() + 100, fit));

            Assert::AreEqual (kPackedGroupAt * RawWriteStream::kBitsPerByte + RawWriteStream::kSyncZeros - shift, fit.seamCell);
            Assert::AreEqual (bits.size(), fit.sourceCells);
            Assert::AreEqual (fit.addedSyncs * kSyncCell, fit.leadCells);
            Assert::IsTrue   (fit.addedSyncs > 0);
        }
    }


    //  A track of data with one run of 16 sync bytes and a D4 D5 D6 marker
    //  right after it, as Lode Runner's track 0 has, and a run of `filler`
    //  BA bytes elsewhere, too long for its turn by `over` cells. With
    //  `syncAfter`, a run of sync bytes starts a few bytes after the filler.
    static void  MakeMarkedTrack (size_t filler, size_t over, RawWriteStream & outStream, size_t & outTurn, bool syncAfter = true)
    {
        static constexpr size_t  kBytes      = 6300;
        static constexpr size_t  kSyncs      = 16;
        static constexpr size_t  kRunAt      = 3000;
        static constexpr size_t  kBAAt       = 5000;
        static constexpr size_t  kAfterSyncs = 6;
        static constexpr size_t  kAfterGap   = 4;

        outStream = RawWriteStream();

        for (size_t at = 0; at < kBytes; at++)
        {
            outStream.values.push_back ((Byte) (0x96 + (at * 7) % 0x60));
            outStream.zeros.push_back  (0);
        }

        for (size_t at = 0; at < kSyncs; at++)
        {
            outStream.values[kRunAt + at] = 0xFF;
            outStream.zeros[kRunAt + at]  = RawWriteStream::kSyncZeros;
        }

        outStream.values[kRunAt + kSyncs]     = 0xD4;
        outStream.values[kRunAt + kSyncs + 1] = 0xD5;
        outStream.values[kRunAt + kSyncs + 2] = 0xD6;

        std::fill_n (outStream.values.begin() + kBAAt, filler, (Byte) 0xBA);

        for (size_t at = 0; syncAfter && at < kAfterSyncs; at++)
        {
            outStream.values[kBAAt + filler + kAfterGap + at] = 0xFF;
            outStream.zeros[kBAAt + filler + kAfterGap + at]  = RawWriteStream::kSyncZeros;
        }

        outTurn = outStream.GetCellCount() - over;
    }


    //  The first byte after the sync bytes a fitted stream starts with.
    static Byte  GetFirstAfterSeam (const RawWriteStream & stream)
    {
        size_t  at = 0;

        while (at < stream.values.size() && stream.values[at] == 0xFF)
        {
            at++;
        }

        return stream.values[at];
    }


    //  A track too long for the turn, with its only sync run right ahead of
    //  a marker, has its seam at a run of filler bytes long enough to take
    //  the overlap, so the end of the write lands on the filler, not the
    //  marker.
    TEST_METHOD (FitToTurn_PutsATooLongTracksOverlap_OnFiller)
    {
        RawWriteStream  stream;
        RawWriteFit     fit;
        size_t          turn = 0;



        MakeMarkedTrack (120, 500, stream, turn);

        Assert::IsFalse  (stream.FitToTurn (turn, fit), L"The track is too long, so it wraps");
        Assert::AreEqual ((Byte) 0xBA, GetFirstAfterSeam (stream), L"The overlap is on the filler");
        Assert::AreEqual ((size_t) 0, fit.cutBytes, L"Nothing is cut");
        Assert::IsTrue   ((fit.written - fit.longest) + 8 * (RawWriteStream::kBitsPerByte + RawWriteStream::kSyncZeros) < 120 * RawWriteStream::kBitsPerByte, L"The filler is longer than the overlap");
    }


    //  With no run long enough to take the overlap, the seam stays in the
    //  sync run.
    TEST_METHOD (FitToTurn_KeepsTheSeamInTheSyncRun_WithNoFillerForTheOverlap)
    {
        RawWriteStream  stream;
        RawWriteFit     fit;
        size_t          turn = 0;



        MakeMarkedTrack (20, 500, stream, turn);

        Assert::IsFalse (stream.FitToTurn (turn, fit), L"The track is too long, so it is cut");
        Assert::AreEqual ((Byte) 0xD4, GetFirstAfterSeam (stream), L"The seam is in the sync run");
    }


    //  A run of filler inside a long field with no sync bytes after it, as
    //  Karateka's track 0 has, puts the bytes after a wrap out of frame, so
    //  the seam stays in the sync run and the end is cut.
    TEST_METHOD (FitToTurn_CutsTheEnd_WithNoSyncRunAfterTheFiller)
    {
        RawWriteStream  stream;
        RawWriteFit     fit;
        size_t          turn = 0;



        MakeMarkedTrack (120, 500, stream, turn, false);

        Assert::IsFalse  (stream.FitToTurn (turn, fit), L"The track is too long, so it is cut");
        Assert::IsTrue   (fit.cutBytes > 0, L"Bytes are cut from the end");
        Assert::AreEqual ((Byte) 0xFF, stream.values[0], L"The stream starts with sync bytes");
        Assert::AreEqual ((Byte) 0xD4, GetFirstAfterSeam (stream), L"The seam is in the sync run");
    }


    //  A run of one byte inside a sector's data field, as a DOS sector of
    //  zeros has, is data: the seam stays in the sync run, as with no filler.
    TEST_METHOD (FitToTurn_DoesntPutTheSeam_InADataField)
    {
        RawWriteStream  stream;
        RawWriteFit     fit;
        size_t          turn = 0;



        MakeMarkedTrack (120, 500, stream, turn);

        stream.values[4900] = 0xD5;
        stream.values[4901] = 0xAA;
        stream.values[4902] = 0xAD;

        Assert::IsFalse (stream.FitToTurn (turn, fit), L"The track is too long, so it is cut");
        Assert::AreEqual ((Byte) 0xD4, GetFirstAfterSeam (stream), L"The seam is in the sync run");
    }


    //  A track that fits the turn within a few cells has sync bytes dropped
    //  between sectors, for a margin against the drive's speed drifting.
    TEST_METHOD (FitToTurn_LeavesAMargin_ForATrackThatJustFits)
    {
        RawWriteStream  stream;
        RawWriteFit     fit;
        size_t          turn = 0;



        MakeMarkedTrack (0, 0, stream, turn);

        for (size_t gap : { 1000, 2000, 4000, 5500 })
        {
            for (size_t at = 0; at < 20; at++)
            {
                stream.values[gap + at] = 0xFF;
                stream.zeros[gap + at]  = RawWriteStream::kSyncZeros;
            }
        }

        Assert::IsTrue (stream.FitToTurn (stream.GetCellCount(), fit));
        Assert::IsTrue (fit.gapSyncs > 0, L"Sync bytes are dropped between sectors");
        Assert::IsTrue (fit.written + turn / 500 <= fit.longest, L"The track ends a margin short of the longest fit");
    }


    //  A track longer than the turn with weak-bit stretches, as Karateka's
    //  track 2.5, is fitted by shortening its longest runs of zero bits, each
    //  left long enough to read as weak; its bytes stay as they are.
    TEST_METHOD (FitToTurn_ShortensWeakStretches_PastTheTurn)
    {
        Bits               bits;
        RawWriteStream     stream;
        RawWriteFit        fit;
        std::vector<Byte>  values;



        MakePackedTrack (bits);

        for (size_t at : { 1000, 2000, 4000 })
        {
            bits.insert (bits.begin() + (ptrdiff_t) (at * 8), 100, 0);
        }

        RawWriteStream::FromBits (bits, stream);
        values = stream.values;

        Assert::IsTrue (stream.FitToTurn (bits.size() - 150, fit));
        Assert::IsTrue (fit.weakCells > 0);
        Assert::AreEqual ((size_t) 0, fit.gapSyncs);
        Assert::IsTrue (stream.GetCellCount() <= bits.size() - 150 + 80);
        Assert::IsTrue (std::search (stream.values.begin(), stream.values.end(), values.begin(), values.end()) != stream.values.end());

        for (Byte zeros : stream.zeros)
        {
            Assert::IsTrue (zeros <= 2 || zeros >= 16);
        }
    }


    //  A track of sectors with sync runs between them, a little longer than
    //  the turn, is fitted by dropping sync bytes from the runs, each left
    //  long enough to read; its sector bytes stay as they are.
    TEST_METHOD (FitToTurn_ShortensTheSyncRunsBetweenSectors_PastTheTurn)
    {
        static constexpr size_t  kSectors     = 16;
        static constexpr size_t  kGap         = 20;
        static constexpr size_t  kSectorBytes = 300;

        Bits               bits;
        RawWriteStream     stream;
        RawWriteFit        fit;
        std::vector<Byte>  sector (kSectorBytes);
        std::vector<Byte>  before;
        std::vector<Byte>  after;
        size_t             run    = 0;
        size_t             fewest = SIZE_MAX;



        FillRandom (sector);

        for (size_t i = 0; i < kSectors; i++)
        {
            for (size_t sync = 0; sync < kGap; sync++)
            {
                AppendByte (0xFF, RawWriteStream::kSyncZeros, bits);
            }

            AppendByte (0xD5, 0, bits);
            AppendByte (0xAA, 0, bits);
            before.push_back (0xD5);
            before.push_back (0xAA);

            for (size_t at = 0; at < kSectorBytes; at++)
            {
                AppendByte ((Byte) (sector[at] ^ i), 0, bits);
                before.push_back ((Byte) (sector[at] ^ i));
            }
        }

        RawWriteStream::FromBits (bits, stream);

        Assert::IsTrue (stream.FitToTurn (bits.size() - 300, fit));
        Assert::IsTrue (stream.GetCellCount() < bits.size() - 300 + 80);
        Assert::IsTrue (fit.gapSyncs > 0);
        Assert::AreEqual ((size_t) 0, fit.weakCells);

        for (size_t i = 0; i < stream.values.size(); i++)
        {
            bool  isSync = stream.values[i] == 0xFF && stream.zeros[i] == RawWriteStream::kSyncZeros;

            if (isSync)
            {
                run++;
                continue;
            }

            if (run > 0)
            {
                fewest = std::min (fewest, run);
            }

            run = 0;
            after.push_back (stream.values[i]);
        }

        Assert::IsTrue (fewest >= 6, std::format (L"a run of {} sync bytes", fewest).c_str());
        Assert::IsTrue (std::search (after.begin(), after.end(), before.begin(), before.begin() + kSectorBytes + 2) != after.end());
        Assert::AreEqual (before.size(), after.size());
    }


    //  $FF bytes of sector data with a zero bit after each, as a capture can
    //  have, look like the track's longest sync run. The seam goes between
    //  sectors, and the fit drops only bytes from the gaps.
    TEST_METHOD (FitToTurn_WithALongRunOfFFInTheData_LeavesTheDataWhole)
    {
        static constexpr size_t  kSectors   = 16;
        static constexpr size_t  kGap       = 20;
        static constexpr size_t  kFieldGap  = 6;
        static constexpr size_t  kDataBytes = 343;
        static constexpr size_t  kRunAt     = 218;
        static constexpr size_t  kRun       = 98;

        Bits               bits;
        RawWriteStream     stream;
        RawWriteFit        fit;
        std::vector<Byte>  data (kDataBytes);
        std::vector<Byte>  field = { 0xD5, 0xAA, 0xAD };



        FillRandom (data);
        std::fill_n (data.begin() + kRunAt, kRun, (Byte) 0xFF);
        field.insert (field.end(), data.begin(), data.end());

        for (size_t i = 0; i < kSectors; i++)
        {
            for (size_t sync = 0; sync < kGap; sync++)
            {
                AppendByte (0xFF, RawWriteStream::kSyncZeros, bits);
            }

            for (Byte value : { 0xD5, 0xAA, 0x96, 0xFE, 0xAA, 0xAB, 0xAE, 0xDE, 0xAA, 0xEB })
            {
                AppendByte (value, 0, bits);
            }

            for (size_t sync = 0; sync < kFieldGap; sync++)
            {
                AppendByte (0xFF, RawWriteStream::kSyncZeros, bits);
            }

            for (size_t at = 0; at < field.size(); at++)
            {
                bool  isInRun = at >= kRunAt + 3 && at < kRunAt + 3 + kRun;

                AppendByte (field[at], isInRun ? 1 : 0, bits);
            }
        }

        RawWriteStream::FromBits (bits, stream);

        Assert::IsTrue (stream.FitToTurn (bits.size() - 300, fit));
        Assert::IsTrue (fit.gapSyncs > 0);

        for (size_t i = 0, from = 0; i < kSectors; i++)
        {
            auto  found = std::search (stream.values.begin() + (ptrdiff_t) from, stream.values.end(), field.begin(), field.end());

            Assert::IsTrue (found != stream.values.end(), std::format (L"sector {} has all its data", i).c_str());
            from = (size_t) (found - stream.values.begin()) + field.size();
        }
    }


    //  The Coveted Mirror has two zero bits after each data prolog, so its last
    //  byte, $AD, looks like a sync byte. A first data byte of $AD after it
    //  isn't filler.
    TEST_METHOD (FitToTurn_WithZeroBitsAfterTheDataProlog_LeavesTheDataWhole)
    {
        static constexpr size_t  kSectors   = 16;
        static constexpr size_t  kSeamGap   = 30;
        static constexpr size_t  kGap       = 6;
        static constexpr size_t  kDataBytes = 343;
        static constexpr size_t  kMarkEnd   = 2;

        Bits               bits;
        RawWriteStream     stream;
        RawWriteFit        fit;
        std::vector<Byte>  data (kDataBytes);
        std::vector<Byte>  field = { 0xD5, 0xAA, 0xAD };



        FillRandom (data);
        data[0] = 0xAD;
        data[1] = 0xBF;
        field.insert (field.end(), data.begin(), data.end());

        for (size_t i = 0; i < kSectors; i++)
        {
            for (size_t sync = 0; sync < (i == 0 ? kSeamGap : kGap); sync++)
            {
                AppendByte (0xFF, RawWriteStream::kSyncZeros, bits);
            }

            for (Byte value : { 0xD5, 0xAA, 0x96, 0xFE, 0xAA, 0xAB, 0xAE, 0xDE, 0xAA, 0xEB })
            {
                AppendByte (value, 0, bits);
            }

            for (size_t sync = 0; sync < kGap; sync++)
            {
                AppendByte (0xFF, RawWriteStream::kSyncZeros, bits);
            }

            for (size_t at = 0; at < field.size(); at++)
            {
                AppendByte (field[at], at == kMarkEnd ? RawWriteStream::kSyncZeros : 0, bits);
            }

            for (Byte value : { 0xDE, 0xAA, 0xEB })
            {
                AppendByte (value, 0, bits);
            }
        }

        RawWriteStream::FromBits (bits, stream);
        stream.FitToTurn (bits.size() - 100, fit);

        Assert::AreEqual ((size_t) 0, fit.gapSyncs);

        for (size_t i = 0, from = 0; i < kSectors; i++)
        {
            auto  found = std::search (stream.values.begin() + (ptrdiff_t) from, stream.values.end(), field.begin(), field.end());

            Assert::IsTrue (found != stream.values.end(), std::format (L"sector {} has all its data", i).c_str());
            from = (size_t) (found - stream.values.begin()) + field.size();
        }
    }


    //  A track whose data fields have `dataBytes` bytes after their prolog, a
    //  run of `run` bytes of `runValue` in them from `runAt`, each with
    //  `runZeros` zero bits after, and the epilog `epilog`. `third` is the
    //  third byte of its address prologs and `dataThird` of its data prologs.
    //  outFields has each field, from its prolog to its last data byte.
    static void MakeFieldTrack (size_t                            sectors,
                                Byte                              third,
                                size_t                            dataBytes,
                                size_t                            runAt,
                                size_t                            run,
                                Byte                              runValue,
                                size_t                            runZeros,
                                const std::vector<Byte>         & epilog,
                                Bits                            & outBits,
                                std::vector<std::vector<Byte>>  & outFields,
                                Byte                              dataThird = 0xAD)
    {
        static constexpr size_t  kGap      = 20;
        static constexpr size_t  kFieldGap = 6;

        std::vector<Byte>  random (sectors * dataBytes);



        FillRandom (random);

        for (size_t i = 0; i < sectors; i++)
        {
            std::vector<Byte>  field = { 0xD5, 0xAA, dataThird };

            for (size_t at = 0; at < dataBytes; at++)
            {
                Byte  value   = random[i * dataBytes + at];
                bool  isInRun = at >= runAt && at < runAt + run;

                //  AA is not a data byte on any disk.
                value = value == 0xAA ? (Byte) 0xAB : value;
                field.push_back (isInRun ? runValue : value);
            }

            for (size_t sync = 0; sync < kGap; sync++)
            {
                AppendByte (0xFF, RawWriteStream::kSyncZeros, outBits);
            }

            for (Byte value : { (Byte) 0xD5, (Byte) 0xAA, third, (Byte) 0xFE, (Byte) 0xAB, (Byte) 0xAB, (Byte) 0xAE, (Byte) 0xDE, (Byte) 0xAA, (Byte) 0xEB })
            {
                AppendByte (value, 0, outBits);
            }

            for (size_t sync = 0; sync < kFieldGap; sync++)
            {
                AppendByte (0xFF, RawWriteStream::kSyncZeros, outBits);
            }

            for (size_t at = 0; at < field.size(); at++)
            {
                bool  isInRun = at >= runAt + 3 && at < runAt + 3 + run;

                AppendByte (field[at], isInRun ? runZeros : 0, outBits);
            }

            for (Byte value : epilog)
            {
                AppendByte (value, 0, outBits);
            }

            outFields.push_back (std::move (field));
        }
    }


    static constexpr size_t  kThirteenSectors   = 13;
    static constexpr size_t  kThirteenDataBytes = 411;    // a 13-sector data field's bytes, with its checksum
    static constexpr Byte    kThirteenThird     = 0xB5;   // the third byte of a 13-sector address prolog


    //  $FF bytes at the end of a 13-sector disk's data field, past the length
    //  of a 16-sector one, are data as well: with zero bits after them, they
    //  aren't the seam or a gap to trim.
    TEST_METHOD (FitToTurn_WithFFLateInA13SectorField_LeavesTheDataWhole)
    {
        Bits                            bits;
        RawWriteStream                  stream;
        RawWriteFit                     fit;
        std::vector<std::vector<Byte>>  fields;



        MakeFieldTrack (kThirteenSectors, kThirteenThird, kThirteenDataBytes, 350, 40, 0xFF, 1, { 0xDE, 0xAA, 0xEB }, bits, fields);
        RawWriteStream::FromBits (bits, stream);

        Assert::IsTrue (stream.FitToTurn (bits.size() - 300, fit));
        Assert::IsTrue (fit.gapSyncs > 0);
        AssertFieldsWhole (stream, fields);
    }


    //  With a changed epilog, a 13-sector disk's address prolog indicates
    //  the length of the data field after it.
    TEST_METHOD (FitToTurn_WithAChangedEpilogOnA13SectorField_LeavesTheDataWhole)
    {
        Bits                            bits;
        RawWriteStream                  stream;
        RawWriteFit                     fit;
        std::vector<std::vector<Byte>>  fields;



        MakeFieldTrack (kThirteenSectors, kThirteenThird, kThirteenDataBytes, 350, 40, 0xFF, 1, { 0xDF, 0xAB, 0xEB }, bits, fields);
        RawWriteStream::FromBits (bits, stream);

        Assert::IsTrue (stream.FitToTurn (bits.size() - 300, fit));
        Assert::IsTrue (fit.gapSyncs > 0);
        AssertFieldsWhole (stream, fields);
    }


    //  A run of one byte at the end of a 13-sector data field isn't filler
    //  for the end of a track too long for the turn to overlap.
    TEST_METHOD (FitToTurn_DoesntPutTheSeam_LateInA13SectorField)
    {
        Bits                            bits;
        RawWriteStream                  stream;
        RawWriteFit                     fit;
        std::vector<std::vector<Byte>>  fields;



        MakeFieldTrack (kThirteenSectors, kThirteenThird, kThirteenDataBytes, 350, 61, 0xAB, 0, { 0xDE, 0xAA, 0xEB }, bits, fields);
        RawWriteStream::FromBits (bits, stream);

        Assert::IsFalse  (stream.FitToTurn (bits.size() - 2100, fit), L"The track is too long, so it is cut");
        Assert::AreEqual ((Byte) 0xD5, GetFirstAfterSeam (stream), L"The seam is in the gap ahead of an address field");
    }


    //  The gaps after data fields shorter than a standard one are gaps: the
    //  seam goes in one, and the fit trims them.
    TEST_METHOD (FitToTurn_WithShortDataFields_PutsTheSeamInAGap)
    {
        static constexpr size_t  kSectors   = 20;
        static constexpr size_t  kDataBytes = 250;

        for (const std::vector<Byte> & epilog : { std::vector<Byte> { 0xDE, 0xAA, 0xEB }, std::vector<Byte> { 0xDF, 0xAB, 0xEB } })
        {
            Bits                            bits;
            RawWriteStream                  stream;
            RawWriteFit                     fit;
            std::vector<std::vector<Byte>>  fields;



            MakeFieldTrack (kSectors, 0x96, kDataBytes, 100, 40, 0xFF, 1, epilog, bits, fields);
            RawWriteStream::FromBits (bits, stream);

            Assert::IsTrue   (stream.FitToTurn (bits.size() - 300, fit), L"The gaps are trimmed to fit");
            Assert::AreEqual ((Byte) 0xD5, GetFirstAfterSeam (stream), L"The seam is in the gap ahead of an address field");
            AssertFieldsWhole (stream, fields);
        }
    }


    static constexpr size_t  kUltimaSectors   = 16;
    static constexpr size_t  kUltimaDataBytes = 343;
    static constexpr Byte    kUltimaThird     = 0x97;   // the third byte of one of Ultima IV's address prologs
    static constexpr Byte    kUltimaDataThird = 0xB5;   // and of its data prologs


    //  Zeros in one of Ultima IV's sectors, after its D5 AA B5 data prolog,
    //  aren't filler for the end of a track too long for the turn to overlap.
    TEST_METHOD (FitToTurn_DoesntPutTheSeam_InAnUltimaIVSectorsZeros)
    {
        Bits                            bits;
        RawWriteStream                  stream;
        RawWriteFit                     fit;
        std::vector<std::vector<Byte>>  fields;



        MakeFieldTrack (kUltimaSectors, kUltimaThird, kUltimaDataBytes, 4, 339, 0x96, 0, { 0xDE, 0xAA, 0xEB }, bits, fields, kUltimaDataThird);
        RawWriteStream::FromBits (bits, stream);

        Assert::IsFalse  (stream.FitToTurn (bits.size() - 2600, fit), L"The track is too long, so it is cut");
        Assert::AreEqual ((Byte) 0xD5, GetFirstAfterSeam (stream), L"The seam is in the gap ahead of an address field");
    }


    //  $FF bytes in one of Ultima IV's sectors, with zero bits after them,
    //  aren't the seam or a gap to trim.
    TEST_METHOD (FitToTurn_WithFFInAnUltimaIVSector_LeavesTheDataWhole)
    {
        Bits                            bits;
        RawWriteStream                  stream;
        RawWriteFit                     fit;
        std::vector<std::vector<Byte>>  fields;



        MakeFieldTrack (kUltimaSectors, kUltimaThird, kUltimaDataBytes, 218, 98, 0xFF, 1, { 0xDE, 0xAA, 0xEB }, bits, fields, kUltimaDataThird);
        RawWriteStream::FromBits (bits, stream);

        Assert::IsTrue (stream.FitToTurn (bits.size() - 300, fit));
        Assert::IsTrue (fit.gapSyncs > 0);
        AssertFieldsWhole (stream, fields);
    }


    static constexpr size_t  kGappedSectors = 16;
    static constexpr size_t  kAddressBytes  = 14;     // D5 AA 96, eight bytes, DE AA EB
    static constexpr size_t  kFieldBytes    = 349;    // D5 AA AD, 343 bytes, DE AA EB

    //  A track of 6-and-2 sectors. Each gap ahead of an address field is
    //  `plain` bytes of `gapValue` with no zero bits after, then `syncs` of
    //  it as 10-bit sync bytes; `fieldGap` $FF sync bytes go between each
    //  address field and its data field.
    static void MakeGappedTrack (Byte gapValue, size_t plain, size_t syncs, size_t fieldGap, Bits & outBits, std::vector<std::vector<Byte>> & outFields)
    {
        std::vector<Byte>  random (kGappedSectors * (kAddressBytes + kFieldBytes));
        size_t             next = 0;



        FillRandom (random);
        outFields.clear();

        for (size_t sector = 0; sector < kGappedSectors; sector++)
        {
            std::vector<Byte>  field = { 0xD5, 0xAA, 0xAD };

            for (size_t i = 0; i < plain; i++)
            {
                AppendByte (gapValue, 0, outBits);
            }

            for (size_t i = 0; i < syncs; i++)
            {
                AppendByte (gapValue, RawWriteStream::kSyncZeros, outBits);
            }

            for (Byte value : { 0xD5, 0xAA, 0x96 })
            {
                AppendByte (value, 0, outBits);
            }

            for (size_t i = 0; i < kAddressBytes - 6; i++)
            {
                AppendByte (random[next++], 0, outBits);
            }

            for (Byte value : { 0xDE, 0xAA, 0xEB })
            {
                AppendByte (value, 0, outBits);
            }

            for (size_t i = 0; i < fieldGap; i++)
            {
                AppendByte (0xFF, RawWriteStream::kSyncZeros, outBits);
            }

            for (size_t i = 0; i < kFieldBytes - 6; i++)
            {
                field.push_back (random[next++]);
            }

            field.insert (field.end(), { 0xDE, 0xAA, 0xEB });

            for (Byte value : field)
            {
                AppendByte (value, 0, outBits);
            }

            outFields.push_back (std::move (field));
        }
    }


    //  The bytes of `gapValue` ahead of each address field but the first,
    //  which is next to the seam.
    static std::vector<size_t> GetGaps (const RawWriteStream & stream, Byte gapValue)
    {
        std::vector<size_t>  gaps;
        size_t               run = 0;



        for (size_t at = 0; at + 2 < stream.values.size(); at++)
        {
            if (stream.values[at] == 0xD5 && stream.values[at + 1] == 0xAA && stream.values[at + 2] == 0x96)
            {
                gaps.push_back (run);
            }

            run = (stream.values[at] == gapValue && stream.zeros[at] <= RawWriteStream::kSyncZeros) ? run + 1 : 0;
        }

        gaps.erase (gaps.begin());

        return gaps;
    }


    static void AssertFieldsWhole (const RawWriteStream & stream, const std::vector<std::vector<Byte>> & fields)
    {
        for (const std::vector<Byte> & field : fields)
        {
            Assert::IsTrue (std::search (stream.values.begin(), stream.values.end(), field.begin(), field.end()) != stream.values.end(), L"Every data field is whole");
        }
    }


    //  Ultima III's gaps are runs of 10-bit $D7, which are trimmed like
    //  $FF sync bytes, by the same few bytes from each gap.
    TEST_METHOD (FitToTurn_TrimsGapsEvenly_OfAnySyncByte)
    {
        Bits                            bits;
        RawWriteStream                  stream;
        RawWriteFit                     fit;
        std::vector<std::vector<Byte>>  fields;
        std::vector<size_t>             gaps;



        MakeGappedTrack (0xD7, 0, 20, 6, bits, fields);
        RawWriteStream::FromBits (bits, stream);

        Assert::IsTrue (stream.FitToTurn (bits.size() - 600, fit));

        gaps = GetGaps (stream, 0xD7);

        Assert::IsTrue (*std::ranges::max_element (gaps) < 20, L"The gaps are trimmed");
        Assert::IsTrue (*std::ranges::max_element (gaps) - *std::ranges::min_element (gaps) <= 1, L"The gaps are trimmed evenly");
        Assert::IsTrue (*std::ranges::min_element (gaps) >= 6, L"Each gap has enough sync bytes for a drive to frame bytes");
        Assert::AreEqual ((size_t) 0, fit.weakCells);
        AssertFieldsWhole (stream, fields);
    }


    //  nordbert's gaps are twenty 8-bit $FF bytes and then four sync bytes.
    //  The 8-bit bytes are filler and are trimmed; no sync byte is dropped.
    TEST_METHOD (FitToTurn_TrimsTheEightBitFiller_AheadOfSyncBytes)
    {
        Bits                            bits;
        RawWriteStream                  stream;
        RawWriteFit                     fit;
        std::vector<std::vector<Byte>>  fields;
        std::vector<size_t>             syncs (1, 0);



        MakeGappedTrack (0xFF, 20, 4, 6, bits, fields);
        RawWriteStream::FromBits (bits, stream);

        Assert::IsTrue (stream.FitToTurn (bits.size() - 400, fit));
        AssertFieldsWhole (stream, fields);

        for (size_t at = 0; at + 2 < stream.values.size(); at++)
        {
            if (stream.values[at] == 0xD5 && stream.values[at + 1] == 0xAA && stream.values[at + 2] == 0x96)
            {
                Assert::IsTrue (syncs.back() >= 4, L"Each gap keeps its sync bytes");
                syncs.push_back (0);
            }

            syncs.back() = (stream.values[at] == 0xFF && stream.zeros[at] == RawWriteStream::kSyncZeros) ? syncs.back() + 1 : 0;
        }
    }


    //  Ultima I's longest sync run is between an address field and its data
    //  field. The seam isn't put there, since the sync bytes added at the
    //  seam would put the data field past where a reader looks for it.
    TEST_METHOD (FitToTurn_DoesntPutTheSeam_BetweenAnAddressAndItsData)
    {
        Bits                            bits;
        RawWriteStream                  stream;
        RawWriteFit                     fit;
        std::vector<std::vector<Byte>>  fields;
        size_t                          address = 0;



        MakeGappedTrack (0xFF, 0, 8, 9, bits, fields);
        RawWriteStream::FromBits (bits, stream);

        Assert::IsTrue (stream.FitToTurn (bits.size() + 800, fit));
        Assert::IsTrue (fit.addedSyncs > 50, L"Sync bytes are added at the seam");

        for (size_t at = 0; at + 2 < stream.values.size(); at++)
        {
            if (stream.values[at] == 0xD5 && stream.values[at + 1] == 0xAA && stream.values[at + 2] == 0x96)
            {
                address = at;
            }

            if (stream.values[at] == 0xD5 && stream.values[at + 1] == 0xAA && stream.values[at + 2] == 0xAD)
            {
                Assert::IsTrue (at - address < kAddressBytes + 16, L"Each data field follows its address field closely");
            }
        }
    }


    //  A track with gaps and a weak-bit stretch is fitted from its gaps, and
    //  the stretch, which a protection can time, stays as long as it is.
    TEST_METHOD (FitToTurn_TrimsGaps_BeforeWeakBits)
    {
        Bits                            bits;
        RawWriteStream                  stream;
        RawWriteFit                     fit;
        std::vector<std::vector<Byte>>  fields;



        MakeGappedTrack (0xFF, 0, 20, 6, bits, fields);
        bits.insert (bits.begin() + 3000 * 8, 100, 0);
        RawWriteStream::FromBits (bits, stream);

        Assert::IsTrue (stream.FitToTurn (bits.size() - 300, fit));
        Assert::IsTrue (fit.gapSyncs > 0);
        Assert::AreEqual ((size_t) 0, fit.weakCells);
    }


    //  The tracks that will wrap are listed before the write, each with the
    //  bits it is over by.
    TEST_METHOD (DescribeOverruns_ListsTheTracksThatWrap)
    {
        Bits                        packed;
        Bits                        shorter;
        std::vector<RawWriteTrack>  tracks (2);
        std::string                 text;



        MakePackedTrack (packed);
        shorter.assign (packed.begin(), packed.end() - 2000);

        tracks[0].position = 4;
        tracks[1].position = 8;
        RawWriteStream::FromBits (packed,  tracks[0].stream);
        RawWriteStream::FromBits (shorter, tracks[1].stream);

        text = RawWriteStream::DescribeOverruns (tracks, packed.size() - 100);

        Assert::IsTrue (text.starts_with ("This track is too long for this drive: 1 by ") && text.ends_with (" bits. Its last bytes will be left out."), TextEncoding::NarrowToWide (text).c_str());
        Assert::IsTrue (text.find ("2 by ") == std::string::npos);
        Assert::IsTrue (text.find ("wrap") == std::string::npos);
        Assert::IsTrue (RawWriteStream::DescribeOverruns (tracks, packed.size() + 1000).empty());
    }


    //  Several cut tracks are listed in one sentence.
    TEST_METHOD (DescribeOverruns_ListsSeveralCutTracks)
    {
        Bits                        packed;
        std::vector<RawWriteTrack>  tracks (2);
        std::string                 text;



        MakePackedTrack (packed);

        tracks[0].position = 4;
        tracks[1].position = 8;
        RawWriteStream::FromBits (packed, tracks[0].stream);
        RawWriteStream::FromBits (packed, tracks[1].stream);

        text = RawWriteStream::DescribeOverruns (tracks, packed.size() - 100);

        Assert::IsTrue (text.starts_with ("These tracks are too long for this drive: 1 by "), TextEncoding::NarrowToWide (text).c_str());
        Assert::IsTrue (text.find (", 2 by ") != std::string::npos);
        Assert::IsTrue (text.ends_with (" bits. Their last bytes will be left out."));
    }


    //  One track that wrapped around gets the one-track sentence.
    TEST_METHOD (DescribeUnfitTracks_OneWrapped)
    {
        std::string  text = RawWriteStream::DescribeUnfitTracks ({ 4 }, {});



        Assert::AreEqual (std::string ("Track 1 is too long for this drive and wrapped around. This copy may not work."), text, TextEncoding::NarrowToWide (text).c_str());
    }


    //  Several truncated tracks are listed in one sentence, a half track
    //  among them.
    TEST_METHOD (DescribeUnfitTracks_SeveralTruncated)
    {
        std::string  text = RawWriteStream::DescribeUnfitTracks ({}, { 16, 18, 20 });



        Assert::AreEqual (std::string ("Tracks 4, 4.5, 5 are too long for this drive and were truncated to fit. This copy may not work."), text, TextEncoding::NarrowToWide (text).c_str());
    }


    //  Wrapped and truncated tracks get a sentence each, and the warning
    //  comes once, at the end.
    TEST_METHOD (DescribeUnfitTracks_WrappedAndTruncated_WarnsOnce)
    {
        std::string  text  = RawWriteStream::DescribeUnfitTracks ({ 0, 4 }, { 16, 20 });
        size_t       first = text.find ("may not work");



        Assert::AreEqual (std::string ("Tracks 0, 1 are too long for this drive and wrapped around. Tracks 4, 5 are too long for this drive and were truncated to fit. This copy may not work."), text, TextEncoding::NarrowToWide (text).c_str());
        Assert::IsTrue (first != std::string::npos);
        Assert::IsTrue (text.find ("may not work", first + 1) == std::string::npos);
    }


    //  A packed track longer than the turn has nothing to drop, so its last
    //  bytes are cut: the added sync bytes and the prolog after them stay
    //  whole, and the write is within the longest fit.
    TEST_METHOD (FitToTurn_WithNoSyncGap_CutsTheEnd_PastTheTurn)
    {
        Bits            bits;
        RawWriteStream  stream;
        RawWriteStream  source;
        RawWriteFit     fit;
        size_t          kept = 0;



        MakePackedTrack (bits);
        RawWriteStream::FromBits (bits, stream);
        source = stream;

        Assert::IsFalse  (stream.FitToTurn (bits.size() - 100, fit));
        Assert::IsFalse  (fit.fits);
        Assert::IsTrue   (fit.cutBytes > 0);
        Assert::IsTrue   (fit.written <= fit.longest);
        Assert::IsTrue   (fit.written + fit.cutCells > fit.longest);
        Assert::AreEqual (stream.GetCellCount(), fit.written);

        for (size_t at = 0; at < fit.addedSyncs; at++)
        {
            Assert::AreEqual ((Byte) 0xFF, stream.values[at]);
        }

        kept = stream.values.size() - fit.addedSyncs;

        Assert::AreEqual ((Byte) 0xD5, stream.values[fit.addedSyncs]);
        Assert::AreEqual (source.values.size() - fit.cutBytes, kept);
        Assert::IsTrue   (std::equal (source.values.begin(), source.values.begin() + (ptrdiff_t) kept, stream.values.begin() + (ptrdiff_t) fit.addedSyncs), L"The cut bytes are the source's last");
        Assert::IsTrue   (RawWriteStream::DescribeTrack (RawWriteTrack(), fit).find ("left out the last") != std::string::npos);
    }


    //  A packed track that fits has nothing cut.
    TEST_METHOD (FitToTurn_WithNoSyncGap_CutsNothing_WithinTheTurn)
    {
        Bits            bits;
        RawWriteStream  stream;
        RawWriteFit     fit;



        MakePackedTrack (bits);
        RawWriteStream::FromBits (bits, stream);

        Assert::IsTrue   (stream.FitToTurn (bits.size() + 100, fit));
        Assert::AreEqual ((size_t) 0, fit.cutBytes);
    }


    //  Writes a D5 AA sector of 16 bytes at `at`, its bytes after the prolog
    //  from `seed`.
    static void PutSector (std::vector<Byte> & ioValues, size_t at, uint32_t seed)
    {
        ioValues[at]     = 0xD5;
        ioValues[at + 1] = 0xAA;

        for (size_t i = 2; i < 16; i++)
        {
            seed               = seed * 1103515245 + 12345;
            ioValues[at + i]   = (Byte) (0x96 | (seed >> 16));
        }
    }


    //  A quarter position that is the track beside it read from another
    //  starting point, with noise between its sectors, is an off-center read.
    //  A half track with a sector the tracks beside don't have, as Karateka's
    //  track 2.5, isn't, even though the rest of it is its neighbors bleeding
    //  through.
    TEST_METHOD (IsOffCenterRead_IsTheTrackBesideButNotAHalfTracksSector)
    {
        RawWriteStream  whole;
        RawWriteStream  offCenter;
        RawWriteStream  halfTrack;



        whole.values.assign (6000, 0xAB);

        for (size_t sector = 0; sector < 10; sector++)
        {
            PutSector (whole.values, 100 + sector * 500, (uint32_t) sector);
        }

        offCenter.values.assign (whole.values.begin() + 1234, whole.values.end());
        offCenter.values.insert (offCenter.values.end(), whole.values.begin(), whole.values.begin() + 1234);

        for (size_t at = 0; at < offCenter.values.size(); at += 200)
        {
            offCenter.values[at] = 0xFF;
        }

        halfTrack.values = whole.values;
        PutSector (halfTrack.values, 2300, 99);

        whole.zeros.assign     (whole.values.size(),     0);
        offCenter.zeros.assign (offCenter.values.size(), 0);
        halfTrack.zeros.assign (halfTrack.values.size(), 0);

        Assert::IsTrue  (RawWriteStream::IsOffCenterRead (offCenter, nullptr, &whole));
        Assert::IsTrue  (RawWriteStream::IsOffCenterRead (offCenter, &whole, nullptr));
        Assert::IsFalse (RawWriteStream::IsOffCenterRead (halfTrack, &whole, &whole));
        Assert::IsFalse (RawWriteStream::IsOffCenterRead (offCenter, nullptr, nullptr));
    }


    //  A half track with no D5 AA prologs and no track beside it, as on a
    //  disk with half tracks only and sector marks that aren't the standard
    //  ones, isn't an off-center read. Beside a track with the same bytes, it is one.
    TEST_METHOD (IsOffCenterRead_IsNotATrackWithNoTrackBeside)
    {
        RawWriteStream  halfTrack;
        RawWriteStream  whole;



        halfTrack.values.assign (6000, 0xAB);
        halfTrack.zeros.assign  (6000, 0);
        whole.values.assign (6000, 0xAB);
        whole.zeros.assign  (6000, 0);

        Assert::IsFalse (RawWriteStream::IsOffCenterRead (halfTrack, nullptr, nullptr));
        Assert::IsTrue  (RawWriteStream::IsOffCenterRead (halfTrack, &whole, nullptr));
    }


    //  A turn of kSectors standard sectors: sync bytes, an address field with
    //  the track and sector, and a data field of random nibbles from `seed`,
    //  the first kSameNibbles of them the same for every seed.
    static constexpr size_t  kSectors     = 16;
    static constexpr size_t  kSameNibbles = 13;

    static void AppendSector (Byte track, size_t sector, uint32_t seed, Bits & ioBits)
    {
        static constexpr size_t  kGapSyncs    = 12;
        static constexpr size_t  kDataNibbles = 343;



        for (size_t i = 0; i < kGapSyncs; i++)
        {
            AppendByte (0xFF, 2, ioBits);
        }

        for (Byte value : { (Byte) 0xD5, (Byte) 0xAA, (Byte) 0x96, (Byte) 0xFF, (Byte) 0xFE, (Byte) (0xAA | track), (Byte) (0xAA | (track << 1)), (Byte) (0xAA | (sector >> 1)), (Byte) (0xAA | sector), (Byte) 0xDE, (Byte) 0xAA, (Byte) 0xEB })
        {
            AppendByte (value, 0, ioBits);
        }

        for (size_t i = 0; i < RawWriteStream::kSyncRun; i++)
        {
            AppendByte (0xFF, 2, ioBits);
        }

        AppendByte (0xD5, 0, ioBits);
        AppendByte (0xAA, 0, ioBits);
        AppendByte (0xAD, 0, ioBits);

        for (size_t i = 0; i < kDataNibbles; i++)
        {
            seed = i == kSameNibbles ? seed * 2654435761u + 7 : seed * 1103515245 + 12345;
            AppendByte (i < kSameNibbles ? (Byte) (0x96 + i) : (Byte) (0x96 | (seed >> 16)), 0, ioBits);
        }

        AppendByte (0xDE, 0, ioBits);
        AppendByte (0xAA, 0, ioBits);
        AppendByte (0xEB, 0, ioBits);
    }


    static void MakeSectors (Byte track, uint32_t seed, Bits & outBits)
    {
        outBits.clear();

        for (size_t sector = 0; sector < kSectors; sector++)
        {
            AppendSector (track, sector, seed + (uint32_t) sector, outBits);
        }
    }


    static bool IsOffCenter (const Bits & quarter, const Bits & below, const Bits & above)
    {
        RawWriteStream  streams[3];



        RawWriteStream::FromBits (quarter, streams[0]);
        RawWriteStream::FromBits (below,   streams[1]);
        RawWriteStream::FromBits (above,   streams[2]);

        return RawWriteStream::IsOffCenterRead (streams[0], &streams[1], &streams[2]);
    }


    //  The address fields and the first nibbles of each data field are the same
    //  as the track's below, but the data after them isn't. One such sector is
    //  enough.
    TEST_METHOD (IsOffCenterRead_IsNotATrackWithOtherDataInTheSameSectors)
    {
        Bits  below;
        Bits  above;
        Bits  quarter;
        Bits  oneSector;



        MakeSectors (3, 1000, below);
        MakeSectors (4, 2000, above);
        MakeSectors (3, 3000, quarter);

        for (size_t sector = 0; sector < kSectors; sector++)
        {
            AppendSector (3, sector, (sector == 5 ? 3000 : 1000) + (uint32_t) sector, oneSector);
        }

        Assert::IsFalse (IsOffCenter (quarter,   below, above), L"Every sector has other data");
        Assert::IsFalse (IsOffCenter (oneSector, below, above), L"One sector has other data");
    }


    //  As Bandits's half tracks, which have no D5 AA prologs.
    TEST_METHOD (IsOffCenterRead_IsNotATrackWithNoPrologsAndOtherBytes)
    {
        std::vector<Byte>  nibbles (6000);
        Bits               below;
        Bits               above;
        Bits               quarter;



        FillRandom (nibbles);
        MakeSectors (3, 1000, below);
        MakeSectors (4, 2000, above);

        for (Byte nibble : nibbles)
        {
            AppendByte (nibble == 0xD5 ? (Byte) 0xD6 : nibble, 0, quarter);
        }

        Assert::IsFalse (IsOffCenter (quarter, below, above));
        Assert::IsTrue  (IsOffCenter (quarter, below, quarter), L"The track above has the same bytes");
    }


    //  Identical to a track beside it, half its sectors from each, or either
    //  with misread bits in the data: a bit changed, dropped or added here and
    //  there, as in a capture.
    TEST_METHOD (IsOffCenterRead_IsTheTracksBeside_MixedOrMisread)
    {
        static constexpr size_t  kMisreadEvery = 1500;

        Bits  below;
        Bits  above;
        Bits  mixed;
        Bits  misread;
        Bits  sector;



        MakeSectors (3, 1000, below);
        MakeSectors (4, 2000, above);

        for (size_t each = 0; each < kSectors; each++)
        {
            bool  isBelow = each < kSectors / 2;

            AppendSector (isBelow ? (Byte) 3 : (Byte) 4, each, (isBelow ? 1000 : 2000) + (uint32_t) each, mixed);

            sector.clear();
            AppendSector (isBelow ? (Byte) 3 : (Byte) 4, each, (isBelow ? 1000 : 2000) + (uint32_t) each, sector);

            sector[kMisreadEvery] ^= 1;
            sector.erase  (sector.begin() + (ptrdiff_t) (kMisreadEvery + kMisreadEvery / 2));
            sector.insert (sector.begin() + (ptrdiff_t) (kMisreadEvery * 2 - each), 1);
            misread.insert (misread.end(), sector.begin(), sector.end());
        }

        Assert::IsTrue (IsOffCenter (below,   below, above), L"Identical to the track below");
        Assert::IsTrue (IsOffCenter (above,   below, above), L"Identical to the track above");
        Assert::IsTrue (IsOffCenter (mixed,   below, above), L"Half of each");
        Assert::IsTrue (IsOffCenter (misread, below, above), L"Half of each, misread");
    }


    //  A read of a track three quarters of a track away matches neither track
    //  beside it, and has unreadable bytes all through it.
    TEST_METHOD (IsOffCenterRead_IsAStreamWithUnreadableBytesThroughIt)
    {
        std::vector<Byte>  nibbles (6000);
        Bits               below;
        Bits               quarter;
        Bits               unreadable;



        FillRandom (nibbles);
        MakeSectors (3, 1000, below);

        for (size_t at = 0; at < nibbles.size(); at++)
        {
            Byte  nibble = nibbles[at] == 0xD5 ? (Byte) 0xD6 : nibbles[at];

            AppendByte (nibble, 0, quarter);
            AppendByte (nibble, at % 10 == 0 ? 5 : 0, unreadable);
        }

        Assert::IsFalse (IsOffCenter (quarter,    below, below));
        Assert::IsTrue  (IsOffCenter (unreadable, below, below));
    }


    //  The whole tracks beside it are written as a plan's arcs, so they aren't
    //  in the list. A quarter position that is a read of one of them is dropped.
    TEST_METHOD (DropOffCenterReads_DropsAReadOfAPlannedTrack)
    {
        std::vector<RawWriteTrack>  tracks (1);
        std::vector<RawWriteTrack>  planned (1);
        std::vector<RawWriteSkip>   skipped;
        Bits                        bits;



        MakeSectors (3, 1000, bits);

        tracks[0].position  = 13;
        planned[0].position = 12;
        RawWriteStream::FromBits (bits, tracks[0].stream);
        RawWriteStream::FromBits (bits, planned[0].stream);

        RawWriteStream::DropOffCenterReads (tracks, skipped, planned);

        Assert::AreEqual ((size_t) 0, tracks.size());
        Assert::AreEqual ((size_t) 1, skipped.size());
        Assert::AreEqual (13, skipped[0].position);
    }


    //  A stream at several quarter positions in a row is written at one of
    //  them: a whole track when it has one, and otherwise the half track. The
    //  positions are of streams with different data, each at the ones listed.
    TEST_METHOD (GetImageTracks_WritesAStreamAtSeveralPositionsOnce)
    {
        struct Case
        {
            std::vector<std::vector<int>>  streams;
            std::vector<int>               written;
        };

        static const Case  s_kCases[] =
        {
            { { { 1, 2, 3 } },                { 2 }    },
            { { { 1, 2 } },                   { 2 }    },
            { { { 2, 3 } },                   { 2 }    },
            { { { 1 } },                      { 1 }    },
            { { { 3 } },                      { 3 }    },
            { { { 2 }, { 3 } },               { 2, 3 } },
            { { { 3, 4, 5 } },                { 4 }    },
            { { { 0, 1, 2 } },                { 0 }    },
            { { { 2, 3, 4 } },                { 4 }    },
            { { { 3, 4, 5, 6 } },             { 4 }    },
            { { { 1, 2, 3, 4 } },             { 4 }    },
            { { { 1, 2, 3 }, { 5, 6, 7 } },   { 2, 6 } },
        };

        for (const Case & each : s_kCases)
        {
            std::vector<WozSyntheticTrack>       source;
            std::vector<RawWriteTrack>           tracks;
            std::vector<RawWriteSkip>            skipped;
            std::vector<RawWriteSpacing::Range>  close;
            std::vector<int>                     written;
            int                                  tooLong = 0;
            HRESULT                              hr      = S_OK;

            for (const std::vector<int> & positions : each.streams)
            {
                source.push_back (MakeWozTrack ((uint32_t) source.size() + 1, false));
                source.back().quarterTracks = positions;
            }

            hr = RawWriteStream::GetImageTracks (MakeWoz (source), tracks, skipped, tooLong);
            Assert::IsTrue (SUCCEEDED (hr));

            std::ranges::transform (tracks, std::back_inserter (written), &RawWriteTrack::position);
            Assert::IsTrue (each.written == written);
            Assert::IsTrue (skipped.empty());

            //  Two streams at 0.25 to 0.75 and 1.25 to 1.75 are a full track apart.
            RawWriteSpacing::Find (tracks, close);
            Assert::AreEqual (each.written == std::vector<int> { 2, 3 }, !close.empty());
        }
    }


    //  The tracks of an image can be separate copies of the same bits.
    TEST_METHOD (GetImageTracks_WritesTwoCopiesOfAStreamOnce)
    {
        std::vector<WozSyntheticTrack>  source  = { MakeWozTrack (1, false), MakeWozTrack (1, false), MakeWozTrack (1, true) };
        std::vector<RawWriteTrack>      tracks;
        std::vector<RawWriteSkip>       skipped;
        int                             tooLong = 0;
        HRESULT                         hr      = S_OK;



        source[0].quarterTracks = { 5 };
        source[1].quarterTracks = { 6 };
        source[2].quarterTracks = { 9 };

        hr = RawWriteStream::GetImageTracks (MakeWoz (source), tracks, skipped, tooLong);

        Assert::IsTrue   (SUCCEEDED (hr));
        Assert::AreEqual ((size_t) 2, tracks.size());
        Assert::AreEqual (6, tracks[0].position);
        Assert::AreEqual (9, tracks[1].position);
    }


    //  As Karateka's tracks 2 to 3: a quarter position that is track 2 read off
    //  center is dropped, half track 2.5 with a sector of its own is kept, and
    //  track 3, only 2.5's edge, becomes an erase of sync bytes written ahead
    //  of 2.5.
    TEST_METHOD (DropOffCenterReads_ErasesAHalfTracksEdgeBeforeIt)
    {
        std::vector<RawWriteTrack>  tracks (4);
        std::vector<RawWriteSkip>   skipped;
        std::vector<Byte>           two (6000, 0xAB);
        std::vector<Byte>           half (6000, 0xAD);



        for (size_t sector = 0; sector < 10; sector++)
        {
            PutSector (two,  100 + sector * 500, (uint32_t) sector);
            PutSector (half, 300 + sector * 500, (uint32_t) (sector + 50));
        }

        for (size_t at = 0; at < half.size(); at += 37)
        {
            half[at] = (Byte) (0x96 + at % 50);
        }

        tracks[0].position      = 8;
        tracks[0].stream.values = two;
        tracks[1].position      = 9;
        tracks[1].stream.values.assign (two.begin() + 700, two.end());
        tracks[1].stream.values.insert (tracks[1].stream.values.end(), two.begin(), two.begin() + 700);
        tracks[2].position      = 10;
        tracks[2].stream.values = half;
        tracks[3].position      = 12;
        tracks[3].stream.values.assign (half.begin() + 1000, half.begin() + 3000);

        for (RawWriteTrack & track : tracks)
        {
            track.stream.zeros.assign (track.stream.values.size(), 0);
        }

        std::erase_if (tracks[3].stream.values, [] (Byte value) { return value == 0xD5; });
        tracks[3].stream.zeros.resize (tracks[3].stream.values.size());

        RawWriteStream::DropOffCenterReads (tracks, skipped);

        Assert::AreEqual ((size_t) 3, tracks.size());
        Assert::AreEqual (8,  tracks[0].position);
        Assert::AreEqual (12, tracks[1].position);
        Assert::AreEqual (10, tracks[2].position);
        Assert::IsTrue   (tracks[1].isErase);
        Assert::IsFalse  (tracks[0].isErase || tracks[2].isErase);
        Assert::AreEqual ((size_t) 1, skipped.size());
        Assert::AreEqual (9, skipped[0].position);
        Assert::IsTrue   (skipped[0].reason == RawWriteSkip::Reason::OffCenterRead);
        Assert::IsTrue (std::none_of (tracks[1].stream.values.begin(), tracks[1].stream.values.end(), [] (Byte value) { return value == 0xD5; }));
        Assert::AreNotEqual ((Byte) 0xFF, tracks[1].stream.values.back());

        //  The sync bytes come in runs as an ordinary track's gaps do, not thousands in a row.
        Assert::IsTrue (std::search_n (tracks[1].stream.values.begin(), tracks[1].stream.values.end(), 16, (Byte) 0xFF) == tracks[1].stream.values.end());
        Assert::IsTrue (std::count (tracks[1].stream.values.begin(), tracks[1].stream.values.end(), (Byte) 0xFF) * 10 > (ptrdiff_t) tracks[1].stream.values.size() * 9);
    }


    //  As Lode Runner's tracks 32.5 and 33: track 33 is mostly sync bytes, as
    //  part of 32.5 is, and has a little data that isn't in 32.5. The image has
    //  no separate read at 32.75. Track 33 isn't 32.5's edge, so both are written.
    TEST_METHOD (DropOffCenterReads_WritesAMostlySyncTrackWithOtherData)
    {
        static constexpr size_t  s_kDataBytes[] = { 3500, 400 };

        std::vector<RawWriteTrack>  tracks (2);
        std::vector<RawWriteSkip>   skipped;
        uint32_t                    seed = 1;



        tracks[0].position = 130;
        tracks[1].position = 132;

        for (size_t i = 0; i < tracks.size(); i++)
        {
            tracks[i].stream.values.assign (6000, 0xFF);
            tracks[i].stream.zeros.assign  (6000, 0);

            for (size_t at = 0; at < s_kDataBytes[i]; at++)
            {
                seed                               = seed * 1103515245 + 12345;
                tracks[i].stream.values[1000 + at] = (Byte) (0x96 | (seed >> 16));
            }
        }

        RawWriteStream::DropOffCenterReads (tracks, skipped);

        Assert::AreEqual ((size_t) 2, tracks.size());
        Assert::AreEqual (130, tracks[0].position);
        Assert::AreEqual (132, tracks[1].position);
        Assert::IsFalse  (tracks[0].isErase || tracks[1].isErase);
        Assert::IsTrue   (skipped.empty());
    }


    //  The activity log's line for a track: its bits against the turn, what
    //  was added and dropped to fit, and the excess of one that wraps; and
    //  the positions not written, on one line.
    TEST_METHOD (DescribeTrack_HasTheFitAndWhatWasDropped)
    {
        static constexpr RawWriteSkip::Reason  kOffCenter = RawWriteSkip::Reason::OffCenterRead;
        static constexpr RawWriteSkip::Reason  kNoBits    = RawWriteSkip::Reason::NoBits;

        RawWriteTrack  track;
        RawWriteFit    fit;



        track.position = 10;
        fit.written    = 51040;
        fit.longest    = 51190;
        fit.turn       = 51250;
        fit.addedSyncs = 6;
        fit.weakCells  = 120;
        fit.gapSyncs   = 4;
        fit.fits       = true;

        Assert::AreEqual (std::string ("Raw write of track 2.5: 51040 bits, 51190 fit a turn of 51250. Added 6 sync bytes at the seam. Dropped 120 bits from weak-bit runs and 4 sync bytes between sectors."),
                          RawWriteStream::DescribeTrack (track, fit));

        track.position = 12;
        track.isErase  = true;
        fit            = RawWriteFit();
        fit.written    = 51300;
        fit.longest    = 51190;
        fit.turn       = 51250;

        Assert::AreEqual (std::string ("Raw write of track 3: an erase of sync bytes, 51300 bits, 51190 fit a turn of 51250. Too long by 110 bits, so it wraps."),
                          RawWriteStream::DescribeTrack (track, fit));

        Assert::AreEqual (std::string ("Tracks 2.25, 2.75 are not written in a raw write: they are off-center reads of the tracks beside them."),
                          RawWriteStream::DescribeSkipped ({ { 9, kOffCenter }, { 11, kOffCenter } }));
        Assert::AreEqual (std::string ("Track 2.25 is not written in a raw write: it is an off-center read of the tracks beside it."),
                          RawWriteStream::DescribeSkipped ({ { 9, kOffCenter } }));
        Assert::AreEqual (std::string ("Track 2.25 is not written in a raw write: it is an off-center read of the tracks beside it. Tracks 1, 3 are not written in a raw write: they are flux tracks with no data."),
                          RawWriteStream::DescribeSkipped ({ { 4, kNoBits }, { 9, kOffCenter }, { 12, kNoBits } }));
        Assert::AreEqual (std::string ("Track 1 is not written in a raw write: it is a flux track with no data."),
                          RawWriteStream::DescribeSkipped ({ { 4, kNoBits } }));
        Assert::AreEqual (std::string(), RawWriteStream::DescribeSkipped ({}));
    }


    //  A weak-bit run is written with one flux change each eight cells, so a
    //  real drive's read amplifier keeps its level; a shorter run of zeros
    //  is written as zeros. Every cell is still written.
    TEST_METHOD (BuildModuleStream_WritesWeakRunsWithAFluxChangeEachByte)
    {
        RawWriteStream        stream;
        std::vector<Byte>     module;
        std::vector<uint8_t>  plain;
        std::vector<uint8_t>  written;
        size_t                count = 0;



        stream.values = { 0xD5, 0xAA, 0x96, 0xEB };
        stream.zeros  = { 0, 12, 40, 0 };

        Assert::IsTrue (stream.BuildModuleStream (module, count));

        //  0xAA with 4, then a $00 for its other 8; 0x96 with 0, then five 0x80.
        Assert::AreEqual ((size_t) 10, count);
        Assert::AreEqual ((Byte) 0x00, module[2]);
        Assert::AreEqual ((Byte) 0x96, module[3]);

        for (size_t i = 4; i < 9; i++)
        {
            Assert::AreEqual ((Byte) 0x80, module[i]);
        }

        stream.ToBits (plain);
        stream.ToWrittenBits (written);

        Assert::AreEqual (plain.size(), written.size());
        Assert::AreEqual ((ptrdiff_t) 5, std::count (written.begin(), written.end(), (uint8_t) 1) - std::count (plain.begin(), plain.end(), (uint8_t) 1));
    }


    //  A no-flux erase is $00 bytes only, each with the module's zeros: no
    //  weak-bit filler and no flux changes in the bytes the module takes. It
    //  has the turn's cells less up to a byte, and less than a byte more, as
    //  the module adds cells around it so that the end of the write overlaps
    //  the start.
    TEST_METHOD (MakeNoFluxErase_IsAllZeroBytes_PastTheTurn)
    {
        static constexpr size_t  kTurn      = 51200;
        static constexpr size_t  kByteCells = RawWriteStream::kBitsPerByte + RawWriteStream::kModuleZeros;

        RawWriteStream     stream;
        std::vector<Byte>  module;
        size_t             count = 0;



        RawWriteStream::MakeNoFluxErase (kTurn, stream);

        Assert::IsFalse  (stream.values.empty());
        Assert::AreEqual (stream.values.size(), stream.zeros.size());
        Assert::IsTrue   (stream.GetCellCount() >= kTurn + kTurn / 100, L"the erase goes 1% past the turn");
        Assert::IsTrue   (stream.GetCellCount() < kTurn + kTurn / 100 + kByteCells, L"the erase is no more than a byte past that");
        Assert::IsTrue   (stream.BuildModuleStream (module, count));
        Assert::AreEqual (stream.values.size(), count);

        for (size_t i = 0; i < count; i++)
        {
            Assert::AreEqual ((Byte) 0x00, module[i], L"a module byte of the erase");
            Assert::AreEqual ((Byte) RawWriteStream::kModuleZeros, module[RawWriteStream::kMaxBytes + i], L"a count of zeros of the erase");
        }
    }


    //  A track whose bits don't end on a byte is padded with zero bits.
    TEST_METHOD (FromBits_PadsThePartLastByte)
    {
        Bits            bits = { 1, 0, 1 };
        RawWriteStream  stream;



        RawWriteStream::FromBits (bits, stream);

        Assert::AreEqual ((size_t) 1, stream.values.size());
        Assert::AreEqual ((Byte) 0xA0, stream.values[0]);
    }


    //  A NIB track read past its revolution is cut where it repeats, and a
    //  run of $FF is written as sync bytes, a lone $FF as a nibble.
    TEST_METHOD (FromNibbles_CutsTheRepeat_AndWritesSyncRunsAsSyncBytes)
    {
        std::vector<Byte>  revolution (6000);
        std::vector<Byte>  track;
        RawWriteStream     stream;



        FillRandom (revolution);

        std::fill_n (revolution.begin() + 100, 6, (Byte) 0xFF);
        revolution[106] = 0x96;
        revolution[300] = 0xFF;
        revolution[299] = 0x96;
        revolution[301] = 0x97;

        track = revolution;
        track.insert (track.end(), revolution.begin(), revolution.begin() + 656);

        RawWriteStream::FromNibbles (track, stream);

        Assert::AreEqual (revolution.size(), stream.values.size());
        Assert::AreEqual ((Byte) RawWriteStream::kSyncZeros, stream.zeros[100]);
        Assert::AreEqual ((Byte) RawWriteStream::kSyncZeros, stream.zeros[105]);
        Assert::AreEqual ((Byte) 0, stream.zeros[106]);
        Assert::AreEqual ((Byte) 0, stream.zeros[300]);
    }


    //  A track that doesn't repeat, as an NB2 track, is written whole.
    TEST_METHOD (FromNibbles_KeepsATrackThatDoesntRepeat)
    {
        std::vector<Byte>  track (6384);
        RawWriteStream     stream;



        FillRandom (track);

        RawWriteStream::FromNibbles (track, stream);

        Assert::AreEqual (track.size(), stream.values.size());
    }


    //  A WOZ track at quarter track 0, packed as a WOZ stores it: runs of sync
    //  bytes, each followed by nibbles that differ with the seed. A flux track
    //  has the same bits as flux at the nominal cell.
    static WozSyntheticTrack MakeWozTrack (uint32_t seed, bool isFlux, double firstCell = FluxTestImages::kNominalCellTicks, double secondCell = FluxTestImages::kNominalCellTicks)
    {
        static constexpr size_t  kSectors   = 16;
        static constexpr size_t  kSyncs     = 20;
        static constexpr size_t  kNibbles   = 340;
        static constexpr size_t  kGroupBits = 64;

        Bits               bits;
        std::vector<Byte>  packed;
        WozSyntheticTrack  track;



        for (size_t sector = 0; sector < kSectors; sector++)
        {
            for (size_t sync = 0; sync < kSyncs; sync++)
            {
                AppendByte (0xFF, RawWriteStream::kSyncZeros, bits);
            }

            for (size_t nibble = 0; nibble < kNibbles; nibble++)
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

        track.isFlux        = isFlux;
        track.bitCount      = bits.size();
        track.data          = isFlux ? FluxTestImages::BitsToFlux (packed, bits.size(), FluxTestImages::MakeAlternating (bits.size(), kGroupBits, firstCell, secondCell)) : packed;
        track.quarterTracks = { 0 };

        return track;
    }


    static std::vector<Byte> MakeWoz (const std::vector<WozSyntheticTrack> & tracks)
    {
        HRESULT            hr = S_OK;
        std::vector<Byte>  file;



        hr = WozLoader::BuildSyntheticV21 (tracks, file);
        Assert::IsTrue (SUCCEEDED (hr));

        return file;
    }


    //  The stream for quarter track 0's flux as the data separator decodes it.
    static void DecodeFlux (const std::vector<Byte> & file, RawWriteStream & outStream)
    {
        HRESULT      hr     = S_OK;
        DiskImage    image;
        FluxBitView  view;
        Bits         bits;
        int          slot   = 0;
        bool         isFlux = false;



        hr = WozLoader::Load (file, image);
        CHRA (hr);

        slot   = image.ResolveQuarterTrack (0);
        isFlux = image.GetTrackKind (slot) == TrackKind::Flux;
        CBRA (isFlux);

        view.Build (image.GetFluxTrack (slot));
        TrackBitReader::UnpackBits (view.GetBits(), 0, view.GetBitCount(), bits);
        RawWriteStream::FromBits (bits, outStream);

    Error:
        return;
    }


    static void AssertSameBits (const RawWriteStream & expected, const RawWriteStream & actual)
    {
        Bits  expectedBits;
        Bits  actualBits;



        expected.ToBits (expectedBits);
        actual.ToBits (actualBits);

        Assert::IsFalse (expectedBits.empty(), L"the flux decodes to bits");
        Assert::IsTrue  (expectedBits == actualBits, L"the stream has the bits the flux decodes to");
    }


    //  A flux track is written as the bits a drive reads from it, rather than
    //  left out because its slot has no bit buffer.
    TEST_METHOD (GetImageTracks_WritesAFluxTrack_AsItsDecodedBits)
    {
        HRESULT                     hr      = S_OK;
        std::vector<Byte>           file    = MakeWoz ({ MakeWozTrack (7, true) });
        std::vector<RawWriteTrack>  tracks;
        std::vector<RawWriteSkip>   skipped;
        RawWriteStream              expected;
        int                         tooLong = -1;



        DecodeFlux (file, expected);

        hr = RawWriteStream::GetImageTracks (file, tracks, skipped, tooLong);

        Assert::IsTrue   (SUCCEEDED (hr));
        Assert::AreEqual ((size_t) 1, tracks.size());
        Assert::AreEqual (0, tracks[0].position);
        Assert::IsTrue   (skipped.empty());
        AssertSameBits   (expected, tracks[0].stream);
    }


    //  A quarter track in both TMAP and FLUX is the flux track, as the format
    //  specifies, so the write has the flux's bits and not the bit track's.
    TEST_METHOD (GetImageTracks_WritesTheFlux_OfATrackInTmapAndFlux)
    {
        HRESULT                     hr       = S_OK;
        WozSyntheticTrack           bitTrack = MakeWozTrack (99, false);
        std::vector<Byte>           file     = MakeWoz ({ bitTrack, MakeWozTrack (7, true) });
        std::vector<RawWriteTrack>  tracks;
        std::vector<RawWriteSkip>   skipped;
        RawWriteStream              expected;
        RawWriteStream              fromBitTrack;
        Bits                        bits;
        int                         tooLong  = -1;



        DecodeFlux (file, expected);
        TrackBitReader::UnpackBits (bitTrack.data, 0, bitTrack.bitCount, bits);
        RawWriteStream::FromBits (bits, fromBitTrack);

        hr = RawWriteStream::GetImageTracks (file, tracks, skipped, tooLong);

        Assert::IsTrue   (SUCCEEDED (hr));
        Assert::AreEqual ((size_t) 1, tracks.size());
        Assert::IsFalse  (fromBitTrack.values == tracks[0].stream.values, L"the bit track isn't the one written");
        AssertSameBits   (expected, tracks[0].stream);
    }


    //  A flux track written in groups of fast and slow cells, as a disk whose
    //  copy protection is in its bit rate, is marked and gets a line in the
    //  log. A track at one bit rate, a little off the nominal one, isn't.
    TEST_METHOD (GetImageTracks_MarksAFluxTrack_WhoseBitRateVaries)
    {
        static constexpr double  kFast     = FluxTestImages::kNominalCellTicks * 0.955;
        static constexpr double  kSlow     = FluxTestImages::kNominalCellTicks * 1.04;
        static constexpr double  kSlowDisk = FluxTestImages::kNominalCellTicks * 1.01;

        HRESULT                     hr      = S_OK;
        std::vector<Byte>           varied  = MakeWoz ({ MakeWozTrack (7, true, kFast, kSlow) });
        std::vector<Byte>           steady  = MakeWoz ({ MakeWozTrack (7, true, kSlowDisk, kSlowDisk) });
        std::vector<RawWriteTrack>  tracks;
        std::vector<RawWriteSkip>   skipped;
        int                         tooLong = -1;



        hr = RawWriteStream::GetImageTracks (varied, tracks, skipped, tooLong);

        Assert::IsTrue   (SUCCEEDED (hr));
        Assert::AreEqual ((size_t) 1, tracks.size());
        Assert::IsTrue   (tracks[0].hasVariedBitRate);
        Assert::AreEqual (std::string ("The bit rate of track 0 varies along the track, and a raw write has one bit rate. Copy protection that depends on the bit rate fails on the copy."),
                          RawWriteStream::DescribeVariedBitRate (tracks));

        hr = RawWriteStream::GetImageTracks (steady, tracks, skipped, tooLong);

        Assert::IsTrue   (SUCCEEDED (hr));
        Assert::AreEqual ((size_t) 1, tracks.size());
        Assert::IsFalse  (tracks[0].hasVariedBitRate);
        Assert::AreEqual (std::string(), RawWriteStream::DescribeVariedBitRate (tracks));
    }


    //  A flux track with no data has nothing to write, and the log lists it.
    TEST_METHOD (GetImageTracks_ListsAFluxTrackWithNoData_AsSkipped)
    {
        HRESULT                     hr      = S_OK;
        WozSyntheticTrack           empty;
        std::vector<RawWriteTrack>  tracks;
        std::vector<RawWriteSkip>   skipped;
        std::vector<Byte>           file;
        int                         tooLong = -1;



        empty.isFlux        = true;
        empty.quarterTracks = { 0 };
        file                = MakeWoz ({ empty });

        hr = RawWriteStream::GetImageTracks (file, tracks, skipped, tooLong);

        Assert::IsTrue   (SUCCEEDED (hr));
        Assert::IsTrue   (tracks.empty());
        Assert::AreEqual ((size_t) 1, skipped.size());
        Assert::AreEqual (0, skipped[0].position);
        Assert::IsTrue   (skipped[0].reason == RawWriteSkip::Reason::NoBits);
    }
};
