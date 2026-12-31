#include "Pch.h"

#include "RecoveryTestTrack.h"
#include "CassoLink/Diagnostics/SectorRecovery.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SectorRecoveryTests
//
//  A sector's data from captures of a track whose passes have bits flipped,
//  dropped, and added, the sector of a field whose address field is damaged,
//  and the class of each result, with the cases that are neither good nor
//  recovered.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SectorRecoveryTests)
{
public:
    static constexpr int  kTrack  = 17;
    static constexpr int  kSector = 5;

    using Edit       = RecoveryTestTrack::Edit;
    using EditKind   = RecoveryTestTrack::EditKind;
    using Edits      = RecoveryTestTrack::Edits;
    using SectorData = SectorRecovery::SectorData;


    //  Adds every pass of `sector` in a capture, and returns how many.
    static size_t  AddCapture (SectorRecovery & recovery, int capture, std::span<const Byte> bytes, int sector = kSector)
    {
        std::vector<CapturedField>  fields;
        size_t                      count = 0;



        SectorRecovery::FindFields (bytes, kTrack, fields);

        for (const CapturedField & field : fields)
        {
            if (field.sector == sector)
            {
                recovery.AddField (capture, field.nibbles);
                count++;
            }
        }

        return count;
    }


    //  Edits `count` bits of the sector's field, at places that differ for
    //  each `pass`.
    static Edits  MakeEdits (const RecoveryTestTrack & track, EditKind kind, int pass, int count = 1)
    {
        static constexpr size_t  kStep  = 613;
        static constexpr size_t  kApart = 977;

        Edits  edits;



        for (int each = 0; each < count; each++)
        {
            size_t  at = (100 + (size_t) pass * kStep + (size_t) each * kApart) % (RecoveryTestTrack::kFieldBits - 100);

            edits.push_back ({ kind, track.GetFieldAt (kSector) + at });
        }

        return edits;
    }


    //  `captures` captures, no pass of which returns the sector whole.
    static void  AssertRecovered (int captures, const std::function<Edits (const RecoveryTestTrack & track, int pass)> & makeEdits)
    {
        RecoveryTestTrack  track (kTrack);
        SectorRecovery     recovery;
        SectorData         data = {};



        for (int capture = 0; capture < captures; capture++)
        {
            std::vector<Byte>           bytes = track.Capture (makeEdits (track, 2 * capture), makeEdits (track, 2 * capture + 1));
            std::vector<CapturedField>  fields;

            SectorRecovery::FindFields (bytes, kTrack, fields);
            Assert::AreEqual<size_t> (2, AddCapture (recovery, capture, bytes), L"two passes in a capture");

            for (const CapturedField & field : fields)
            {
                Assert::IsFalse (field.sector == kSector && SectorRecovery::TryDecode (field.nibbles, data), L"no single read is whole");
            }
        }

        Assert::AreEqual<int> ((int) SectorClass::Recovered, (int) recovery.Classify (data));
        Assert::IsTrue (data == track.GetData (kSector), L"the sector's data");
    }


    TEST_METHOD (CleanCapture_HasEverySectorTwice_AndEachIsGood)
    {
        RecoveryTestTrack           track (kTrack);
        std::vector<Byte>           bytes  = track.Capture ({}, {});
        std::vector<CapturedField>  fields;
        std::array<int, 16>         counts = {};



        SectorRecovery::FindFields (bytes, kTrack, fields);

        for (const CapturedField & field : fields)
        {
            counts[(size_t) field.sector]++;
            Assert::IsFalse (field.isByPlace, L"each has its address field");
        }

        for (int sector = 0; sector < RecoveryTestTrack::kSectors; sector++)
        {
            SectorRecovery  recovery;
            SectorData      data = {};

            Assert::IsTrue (counts[(size_t) sector] >= 2, std::format (L"sector {}", sector).c_str());

            AddCapture (recovery, 0, bytes, sector);
            Assert::AreEqual<int> ((int) SectorClass::Good, (int) recovery.Classify (data), std::format (L"sector {}", sector).c_str());
            Assert::IsTrue (data == track.GetData (sector), std::format (L"sector {}'s data", sector).c_str());
        }
    }


    TEST_METHOD (DroppedBits_InEveryPass_AreRecovered)
    {
        AssertRecovered (6, [] (const RecoveryTestTrack & track, int pass) { return MakeEdits (track, EditKind::Drop, pass); });
    }


    TEST_METHOD (AddedBits_InEveryPass_AreRecovered)
    {
        AssertRecovered (6, [] (const RecoveryTestTrack & track, int pass) { return MakeEdits (track, EditKind::Add, pass); });
    }


    TEST_METHOD (FlippedBits_InEveryPass_AreRecovered)
    {
        AssertRecovered (6, [] (const RecoveryTestTrack & track, int pass) { return MakeEdits (track, EditKind::Flip, pass, 2); });
    }


    //  A pulse lost at the start of a byte, where the latch passes over the
    //  zero bits that follow and the bytes after it are out of step.
    TEST_METHOD (LostPulsesAtTheStartOfAByte_AreRecovered)
    {
        AssertRecovered (6, [] (const RecoveryTestTrack & track, int pass)
        {
            size_t  nibble = (size_t) (17 + pass * 23);

            return Edits { { EditKind::Flip, track.GetFieldAt (kSector) + nibble * 8 } };
        });
    }


    //  All three in one pass: a dropped, an added, and a flipped bit.
    TEST_METHOD (DroppedAddedAndFlippedBits_InOnePass_AreRecovered)
    {
        AssertRecovered (8, [] (const RecoveryTestTrack & track, int pass)
        {
            Edits  edits = MakeEdits (track, EditKind::Drop, pass);

            for (EditKind kind : { EditKind::Add, EditKind::Flip })
            {
                Edits  more = MakeEdits (track, kind, pass + (kind == EditKind::Add ? 40 : 80));

                edits.insert (edits.end(), more.begin(), more.end());
            }

            return edits;
        });
    }


    //  Three bits dropped together, the most a realignment covers.
    TEST_METHOD (ThreeBitsDroppedTogether_AreRecovered)
    {
        AssertRecovered (6, [] (const RecoveryTestTrack & track, int pass)
        {
            size_t  at = track.GetFieldAt (kSector) + 200 + (size_t) pass * 181;

            return Edits { { EditKind::Drop, at }, { EditKind::Drop, at + 1 }, { EditKind::Drop, at + 2 } };
        });
    }


    //  The sector's address field has a bad checksum on every pass, and its
    //  data field reads: the sector is the one after the sector before it.
    TEST_METHOD (DamagedAddressChecksum_IsPlacedAfterTheSectorBefore_AndIsGood)
    {
        RecoveryTestTrack           track (kTrack);
        size_t                      at      = track.GetAddressAt (kSector) + 3 * 8 + 5 * 8 + 7;
        Edits                       edits   = { { EditKind::Flip, at } };
        std::vector<Byte>           bytes   = track.Capture (edits, edits);
        std::vector<CapturedField>  fields;
        SectorRecovery              recovery;
        SectorData                  data    = {};
        size_t                      placed  = 0;



        SectorRecovery::FindFields (bytes, kTrack, fields);

        for (const CapturedField & field : fields)
        {
            placed += field.isByPlace ? 1 : 0;
            Assert::IsTrue (!field.isByPlace || field.sector == kSector, L"only this sector is placed");
        }

        Assert::AreEqual<size_t> (2, placed, L"it is placed on both passes");
        Assert::AreEqual<size_t> (2, AddCapture (recovery, 0, bytes));
        Assert::AreEqual<int> ((int) SectorClass::Good, (int) recovery.Classify (data));
        Assert::IsTrue (data == track.GetData (kSector), L"the sector's data");
    }


    //  Two sectors in a row whose address prologues are damaged, on a track
    //  numbered in steps of 2: each is counted from the last good address.
    TEST_METHOD (TwoDamagedAddressesInARow_ArePlaced_ByTheTracksOrder)
    {
        static constexpr int  kStride = 7;
        static constexpr int  kFirst  = 4 * kStride % 16;
        static constexpr int  kSecond = 5 * kStride % 16;

        RecoveryTestTrack           track (kTrack, kStride);
        Edits                       edits  = { { EditKind::Flip, track.GetAddressAt (kFirst) + 1 }, { EditKind::Flip, track.GetAddressAt (kSecond) + 1 } };
        std::vector<Byte>           bytes  = track.Capture (edits, edits);
        std::vector<CapturedField>  fields;
        size_t                      placed = 0;



        SectorRecovery::FindFields (bytes, kTrack, fields);

        for (const CapturedField & field : fields)
        {
            SectorData  data = {};

            if (field.nibbles.size() < NibbleFormat::kDataNibbleCount)
            {
                continue;
            }

            Assert::IsTrue (SectorRecovery::TryDecode (field.nibbles, data), L"each whole field reads");
            Assert::IsTrue (data == track.GetData (field.sector), std::format (L"sector {}", field.sector).c_str());

            placed += field.isByPlace ? 1 : 0;
        }

        Assert::AreEqual<size_t> (4, placed, L"both, on both passes");
    }


    //  A field with no good address field ahead of it can't be placed, and
    //  nor can the fields of another track.
    TEST_METHOD (FieldsWithNothingToPlaceThem_AreNotReturned)
    {
        RecoveryTestTrack           other (kTrack + 1);
        RecoveryTestTrack           track (kTrack);
        std::vector<Byte>           bytes  = track.Capture ({}, {}, track.GetFieldAt (kSector) - 3 * 8);
        std::vector<CapturedField>  fields;



        SectorRecovery::FindFields (other.Capture ({}, {}), kTrack, fields);
        Assert::AreEqual<size_t> (0, fields.size(), L"another track's sectors");

        SectorRecovery::FindFields (bytes, kTrack, fields);
        Assert::IsTrue (!fields.empty(), L"the sectors after it are returned");
        Assert::AreEqual<int> (kSector + 1, fields.front().sector, L"the first field, with its address not in the capture, isn't");
    }


    TEST_METHOD (OneRead_IsReadOnce_AndTwoThatMatchAreGood)
    {
        SectorRecovery  recovery;
        SectorData      source = RecoveryTestTrack::MakeData (kTrack, kSector);
        SectorData      data   = {};



        Assert::AreEqual<int> ((int) SectorClass::Unreadable, (int) recovery.Classify (data), L"no read");

        recovery.AddRead (source);
        Assert::AreEqual<int> ((int) SectorClass::ReadOnce, (int) recovery.Classify (data), L"one read");
        Assert::IsTrue (data == source);

        recovery.AddRead (source);
        Assert::AreEqual<int> ((int) SectorClass::Good, (int) recovery.Classify (data), L"two reads");
    }


    //  Two reads that both pass their checksums and differ: neither is
    //  better than the other.
    TEST_METHOD (TwoReadsThatDiffer_AreUnreadable)
    {
        SectorRecovery  recovery;
        SectorData      data = {};



        recovery.AddRead (RecoveryTestTrack::MakeData (kTrack, 1));
        recovery.AddRead (RecoveryTestTrack::MakeData (kTrack, 2));

        Assert::AreEqual<int> ((int) SectorClass::Unreadable, (int) recovery.Classify (data));
        Assert::IsTrue (data == SectorData {}, L"zeros");
    }


    //  One whole read, and captures that are all damaged at the same place:
    //  nothing but the checksum confirms the read.
    TEST_METHOD (OneReadAndCapturesThatFail_AreReconstructed)
    {
        RecoveryTestTrack  track (kTrack);
        SectorRecovery     recovery;
        Edits              edits = MakeEdits (track, EditKind::Flip, 1);
        SectorData         data  = {};



        recovery.AddRead (track.GetData (kSector));

        for (int capture = 0; capture < 6; capture++)
        {
            AddCapture (recovery, capture, track.Capture (edits, edits));
        }

        Assert::AreEqual<int> ((int) SectorClass::Reconstructed, (int) recovery.Classify (data));
        Assert::IsTrue (data == track.GetData (kSector));
    }


    //  The even captures are all damaged at one place, so their vote fails.
    //  The odd ones' vote passes, and no separate combination matches it.
    TEST_METHOD (OneVoteThatPasses_IsReconstructed_NotRecovered)
    {
        RecoveryTestTrack  track (kTrack);
        SectorRecovery     recovery;
        SectorData         data  = {};



        for (int capture = 0; capture < 6; capture++)
        {
            Edits  same = MakeEdits (track, EditKind::Flip, 1);

            AddCapture (recovery, capture, capture % 2 == 0 ? track.Capture (same, same)
                                                            : track.Capture (MakeEdits (track, EditKind::Drop, capture), MakeEdits (track, EditKind::Drop, capture + 10)));
        }

        Assert::AreEqual<int> ((int) SectorClass::Reconstructed, (int) recovery.Classify (data));
        Assert::IsTrue (data == track.GetData (kSector));
    }


    //  The even captures have one sector's data and the odd ones another's,
    //  each with a different bit dropped on every pass: two votes that pass
    //  and don't match.
    TEST_METHOD (TwoVotesThatDiffer_AreUnreadable_NotRecovered)
    {
        std::array<SectorData, RecoveryTestTrack::kSectors>  changed = {};
        RecoveryTestTrack                                    track (kTrack);
        SectorRecovery                                       recovery;
        SectorData                                           data    = {};



        for (int sector = 0; sector < RecoveryTestTrack::kSectors; sector++)
        {
            changed[(size_t) sector] = RecoveryTestTrack::MakeData (kTrack + 1, sector);
        }

        RecoveryTestTrack  other (kTrack, changed);

        for (int capture = 0; capture < 6; capture++)
        {
            const RecoveryTestTrack  & source = capture % 2 == 0 ? track : other;

            AddCapture (recovery, capture, source.Capture (MakeEdits (source, EditKind::Drop, capture), MakeEdits (source, EditKind::Drop, capture + 10)));
        }

        Assert::AreEqual<int> ((int) SectorClass::Unreadable, (int) recovery.Classify (data));
    }


    //  A bit wrong on every pass, as a spot that always reads the same way:
    //  the two votes match, and neither passes its checksum.
    TEST_METHOD (TheSameWrongBitOnEveryPass_IsUnreadable_NotRecovered)
    {
        RecoveryTestTrack  track (kTrack);
        SectorRecovery     recovery;
        Edits              edits = MakeEdits (track, EditKind::Flip, 1);
        SectorData         data  = {};



        for (int capture = 0; capture < 6; capture++)
        {
            AddCapture (recovery, capture, track.Capture (edits, edits));
        }

        Assert::AreEqual<int> ((int) SectorClass::Unreadable, (int) recovery.Classify (data));
        Assert::IsTrue (data == SectorData {}, L"zeros");
    }


    //  A stretch of the field that reads as noise on every pass, with bits
    //  added and dropped, is not recovered from 25 captures.
    TEST_METHOD (NoiseOnEveryPass_IsUnreadable)
    {
        static constexpr size_t  kNoiseBits = 200;

        RecoveryTestTrack  track (kTrack);
        SectorRecovery     recovery;
        SectorData         data = {};
        uint32_t           seed = 99;



        auto  makeNoise = [&track, &seed] ()
        {
            Edits  edits;

            for (size_t bit = 0; bit < kNoiseBits; bit++)
            {
                seed = seed * 1664525u + 1013904223u;

                if ((seed >> 30) != 0)
                {
                    edits.push_back ({ (EditKind) ((seed >> 30) - 1), track.GetFieldAt (kSector) + 900 + bit });
                }
            }

            return edits;
        };

        for (int capture = 0; capture < 25; capture++)
        {
            AddCapture (recovery, capture, track.Capture (makeNoise(), makeNoise()));
        }

        Assert::AreEqual<int> ((int) SectorClass::Unreadable, (int) recovery.Classify (data));
    }
};
