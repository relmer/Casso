#include "Pch.h"

#include "CassoLink/Session/TrackCrosstalk.h"
#include "Devices/Disk/DiskFieldFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCrosstalkTests
//
//  Reads between two tracks, built in memory, against the track beside them:
//  noisy reads of the track, and data that the track doesn't have. Each
//  stream that isn't a read of the track passes every check but one.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (TrackCrosstalkTests)
{
public:

    static constexpr int     kTrack        = 9;
    static constexpr int     kOtherTrack   = 30;
    static constexpr size_t  kSyncs        = 14;
    static constexpr size_t  kMarks        = 3;
    static constexpr size_t  kAddressBytes = kMarks + DiskFieldFormat::kAddressNibbles + kMarks;
    static constexpr size_t  kTurnBits     = 12345;      // how far around a read starts from its track
    static constexpr size_t  kFewErrors    = 24;         // a wrong nibble in this many, which no data field's checksum is right with by chance
    static constexpr Byte    kHiddenMark   = 0xAE;       // the end of a data prolog that isn't DOS's


    static int  GetSectors (DiskFieldKind kind)
    {
        return kind == DiskFieldKind::Sixteen ? 16 : 13;
    }


    //  Where a sector's data field begins: its body, after the prolog.
    static size_t  GetDataAt (DiskFieldKind kind, int sector)
    {
        size_t  body = (size_t) DiskFieldFormat::GetBodyLength (kind) + 1;



        return (size_t) sector * (2 * kSyncs + kAddressBytes + 2 * kMarks + body) + 2 * kSyncs + kAddressBytes + kMarks;
    }


    static size_t  GetAddressAt (DiskFieldKind kind, int sector)
    {
        return GetDataAt (kind, sector) - kMarks - kSyncs - kAddressBytes;
    }


    static std::vector<Byte>  MakeAddress (DiskFieldKind kind, int track, int sector)
    {
        static constexpr Byte  kVolume = 254;

        std::vector<Byte>  nibbles { 0xD5, 0xAA, (Byte) (kind == DiskFieldKind::Sixteen ? 0x96 : 0xB5) };



        for (Byte value : { kVolume, (Byte) track, (Byte) sector, DiskFieldFormat::ComputeAddressChecksum (kVolume, (Byte) track, (Byte) sector) })
        {
            Byte  odd  = 0;
            Byte  even = 0;

            DiskFieldFormat::Encode44 (value, odd, even);
            nibbles.insert (nibbles.end(), { odd, even });
        }

        return nibbles;
    }


    static std::vector<Byte>  MakeBody (DiskFieldKind kind, std::span<const Byte> data)
    {
        std::vector<Byte>  body;
        Byte               checksum = 0;



        DiskFieldFormat::EncodeData (kind, data, body, checksum);
        body.push_back (checksum);

        return body;
    }


    static std::vector<Byte>  MakeData (int track, int sector)
    {
        std::vector<Byte>  data (DiskFieldFormat::kSectorBytes);
        uint32_t           seed = (uint32_t) (track * 100 + sector + 1);



        for (Byte & value : data)
        {
            seed  = seed * 1103515245u + 12345u;
            value = (Byte) (seed >> 16);
        }

        return data;
    }


    //  A track's nibbles, each sector from `sectorsWithData` on empty.
    static std::vector<Byte>  MakeTrack (DiskFieldKind kind, int track = kTrack, int sectorsWithData = INT_MAX)
    {
        std::vector<Byte>  nibbles;



        for (int sector = 0; sector < GetSectors (kind); sector++)
        {
            std::vector<Byte>  address = MakeAddress (kind, track, sector);
            std::vector<Byte>  body    = MakeBody (kind, sector < sectorsWithData ? MakeData (track, sector) : std::vector<Byte> (DiskFieldFormat::kSectorBytes));

            nibbles.insert (nibbles.end(), kSyncs, 0xFF);
            nibbles.insert (nibbles.end(), address.begin(), address.end());
            nibbles.insert (nibbles.end(), { 0xDE, 0xAA, 0xEB });
            nibbles.insert (nibbles.end(), kSyncs, 0xFF);
            nibbles.insert (nibbles.end(), { 0xD5, 0xAA, 0xAD });
            nibbles.insert (nibbles.end(), body.begin(), body.end());
            nibbles.insert (nibbles.end(), { 0xDE, 0xAA, 0xEB });
        }

        return nibbles;
    }


    static void  Replace (std::vector<Byte> & ioNibbles, size_t at, const std::vector<Byte> & with)
    {
        std::copy (with.begin(), with.end(), ioNibbles.begin() + (ptrdiff_t) at);
    }


    //  Every data field with a prolog that isn't DOS's, so none decodes.
    static void  HideData (std::vector<Byte> & ioNibbles, DiskFieldKind kind = DiskFieldKind::Sixteen)
    {
        for (int sector = 0; sector < GetSectors (kind); sector++)
        {
            ioNibbles[GetDataAt (kind, sector) - 1] = kHiddenMark;
        }
    }


    //  A wrong nibble in every `every` of each data field.
    static void  AddErrors (std::vector<Byte> & ioNibbles, DiskFieldKind kind, size_t every)
    {
        for (int sector = 0; sector < GetSectors (kind); sector++)
        {
            size_t  first = GetDataAt (kind, sector);

            for (size_t at = 0; at < (size_t) DiskFieldFormat::GetBodyLength (kind); at += every)
            {
                ioNibbles[first + at] = ioNibbles[first + at] == 0xAB ? (Byte) 0xAD : (Byte) 0xAB;
            }
        }
    }


    static std::vector<uint8_t>  ToBits (const std::vector<Byte> & nibbles, size_t turn = 0)
    {
        std::vector<uint8_t>  bits;



        for (Byte value : nibbles)
        {
            for (int bit = CHAR_BIT - 1; bit >= 0; bit--)
            {
                bits.push_back ((uint8_t) ((value >> bit) & 1));
            }
        }

        std::rotate (bits.begin(), bits.begin() + (ptrdiff_t) (turn % bits.size()), bits.end());

        return bits;
    }


    static bool  IsRead (const std::vector<Byte> & position, const std::vector<Byte> & whole)
    {
        double  share  = 0.0;
        bool    isRead = TrackCrosstalk::IsReadOf (ToBits (position, kTurnBits), ToBits (whole), share);



        Assert::AreEqual (isRead, share > 0.0, L"The share is 0 only for a stream that isn't a read of the track");

        return isRead;
    }


    //  The track read with wrong nibbles in its data fields, starting at
    //  another place in the turn.
    TEST_METHOD (ANoisyReadOfATrack_IsAReadOfIt)
    {
        for (DiskFieldKind kind : { DiskFieldKind::Sixteen, DiskFieldKind::Thirteen })
        {
            std::vector<Byte>  whole    = MakeTrack (kind);
            std::vector<Byte>  position = whole;



            AddErrors (position, kind, kFewErrors);

            Assert::IsTrue  (IsRead (position, whole),                                kind == DiskFieldKind::Sixteen ? L"16 sectors" : L"13 sectors");
            Assert::IsFalse (IsRead (position, MakeTrack (kind, kOtherTrack)), kind == DiskFieldKind::Sixteen ? L"16 sectors, the other track" : L"13 sectors, the other track");
        }
    }


    //  A stretch of noise longer than a sector in the read isn't a difference.
    TEST_METHOD (AReadWithALongStretchOfNoise_IsAReadOfTheTrack)
    {
        static constexpr int  kFirst = 5;
        static constexpr int  kEnd   = 9;

        std::vector<Byte>  whole    = MakeTrack (DiskFieldKind::Sixteen);
        std::vector<Byte>  position = whole;



        std::fill (position.begin() + (ptrdiff_t) GetAddressAt (DiskFieldKind::Sixteen, kFirst), position.begin() + (ptrdiff_t) GetAddressAt (DiskFieldKind::Sixteen, kEnd), (Byte) 0);

        Assert::IsTrue (IsRead (position, whole));
    }


    //  The track's sectors, but for one with another byte. Its checksum is
    //  right, so it is data that the track doesn't have.
    TEST_METHOD (ASectorWithAnotherByte_IsNotARead)
    {
        static constexpr int  kSector = 7;

        for (DiskFieldKind kind : { DiskFieldKind::Sixteen, DiskFieldKind::Thirteen })
        {
            std::vector<Byte>  whole    = MakeTrack (kind);
            std::vector<Byte>  position = whole;
            std::vector<Byte>  data     = MakeData (kTrack, kSector);



            data[0] ^= 0xFF;
            Replace (position, GetDataAt (kind, kSector), MakeBody (kind, data));

            Assert::IsFalse (IsRead (position, whole), kind == DiskFieldKind::Sixteen ? L"16 sectors" : L"13 sectors");
        }
    }


    //  The track's address fields and data in a format that doesn't decode,
    //  one sector's other than the track's. Noise over another sector allows
    //  for the track's bits that the read doesn't have.
    TEST_METHOD (ASectorOfOtherDataThatDoesNotDecode_IsNotARead)
    {
        static constexpr int  kSector = 7;
        static constexpr int  kNoise  = 12;

        std::vector<Byte>  whole = MakeTrack (DiskFieldKind::Sixteen);
        std::vector<Byte>  position;



        HideData (whole);
        position = whole;
        std::fill (position.begin() + (ptrdiff_t) GetAddressAt (DiskFieldKind::Sixteen, kNoise), position.begin() + (ptrdiff_t) GetAddressAt (DiskFieldKind::Sixteen, kNoise + 1), (Byte) 0);

        Assert::IsTrue (IsRead (position, whole), L"The track's data");

        Replace (position, GetDataAt (DiskFieldKind::Sixteen, kSector), MakeBody (DiskFieldKind::Sixteen, MakeData (kOtherTrack, kSector)));

        Assert::IsFalse (IsRead (position, whole), L"Another sector's data");
    }


    //  A half track formatted with the track's address fields and empty
    //  sectors. The track has all of its bits, in empty sectors.
    TEST_METHOD (EmptySectorsWhereTheTrackHasData_AreNotARead)
    {
        static constexpr int  kWithData = 8;

        std::vector<Byte>  whole    = MakeTrack (DiskFieldKind::Sixteen, kTrack, kWithData);
        std::vector<Byte>  position = MakeTrack (DiskFieldKind::Sixteen, kTrack, 0);



        HideData (whole);
        HideData (position);

        Assert::IsFalse (IsRead (position, whole));
    }


    //  An address field with a wrong nibble isn't the track's. Half of the
    //  track's address fields are enough for a read, and one fewer isn't.
    TEST_METHOD (AReadWithFewerThanHalfTheAddressFields_IsNotARead)
    {
        static constexpr int  kHalf = 8;

        std::vector<Byte>  whole    = MakeTrack (DiskFieldKind::Sixteen);
        std::vector<Byte>  position = whole;



        for (int sector = 0; sector <= kHalf; sector++)
        {
            Assert::IsTrue (IsRead (position, whole), std::format (L"{} missing", sector).c_str());

            position[GetAddressAt (DiskFieldKind::Sixteen, sector) + kMarks] ^= 0x04;
        }

        Assert::IsFalse (IsRead (position, whole), L"Fewer than half");
    }


    //  A track with few address fields, the rest in a format that isn't DOS's,
    //  and a stream like it: three alike aren't enough for a read.
    TEST_METHOD (ATrackWithThreeAddressFields_HasNoReads)
    {
        static constexpr int   kFew       = 3;
        static constexpr int   kSectors   = 16;
        static constexpr Byte  kOtherMark = 0x97;

        std::vector<Byte>  whole = MakeTrack (DiskFieldKind::Sixteen);
        std::vector<Byte>  position;



        for (int sector = kFew + 1; sector < kSectors; sector++)
        {
            whole[GetAddressAt (DiskFieldKind::Sixteen, sector) + kMarks - 1] = kOtherMark;
        }

        position = whole;
        Assert::IsTrue (IsRead (position, whole), L"Four");

        whole[GetAddressAt (DiskFieldKind::Sixteen, kFew) + kMarks - 1] = kOtherMark;
        position = whole;
        Assert::IsFalse (IsRead (position, whole), L"Three");
    }


    //  Address fields the track doesn't have, their checksums right and
    //  their data fields in a format that doesn't decode. One can be misread.
    TEST_METHOD (AddressFieldsTheTrackDoesNotHave_AreNotARead)
    {
        std::vector<Byte>  whole = MakeTrack (DiskFieldKind::Sixteen);
        std::vector<Byte>  position;



        HideData (whole);
        position = whole;

        Replace (position, GetAddressAt (DiskFieldKind::Sixteen, 0), MakeAddress (DiskFieldKind::Sixteen, kOtherTrack, 0));
        Assert::IsTrue (IsRead (position, whole), L"One");

        Replace (position, GetAddressAt (DiskFieldKind::Sixteen, 1), MakeAddress (DiskFieldKind::Sixteen, kOtherTrack, 1));
        Assert::IsFalse (IsRead (position, whole), L"Two");
    }


    //  The track's address fields with too many wrong nibbles between them,
    //  no two far apart.
    TEST_METHOD (TooFewOfTheTracksBits_AreNotARead)
    {
        static constexpr size_t  kManyErrors = 10;

        std::vector<Byte>  whole    = MakeTrack (DiskFieldKind::Sixteen);
        std::vector<Byte>  position = whole;



        AddErrors (position, DiskFieldKind::Sixteen, kManyErrors);
        Assert::IsTrue (IsRead (position, whole), L"A nibble in ten wrong");

        AddErrors (position, DiskFieldKind::Sixteen, kManyErrors - 1);
        Assert::IsFalse (IsRead (position, whole), L"And another in nine");
    }


    //  A stream with no bits, or fewer than a comparison has, isn't a read.
    TEST_METHOD (AnEmptyStream_IsNotARead)
    {
        std::vector<uint8_t>  whole = ToBits (MakeTrack (DiskFieldKind::Sixteen));
        std::vector<uint8_t>  few (10, (uint8_t) 1);
        double                share = 1.0;



        Assert::IsFalse (TrackCrosstalk::IsReadOf ({}, whole, share));
        Assert::IsFalse (TrackCrosstalk::IsReadOf (whole, {}, share));
        Assert::IsFalse (TrackCrosstalk::IsReadOf (few, whole, share));
        Assert::AreEqual (0.0, share);
    }
};
