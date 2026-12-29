#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/TrackCaptureTest.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TrackCaptureTestTests
//
//  Position validation, the TMAP entry of the position, the bits of the
//  revolution, and the outcomes of a read that fails or doesn't repeat.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (TrackCaptureTestTests)
{
public:
    static constexpr size_t  kRevolutionBytes = 4200;
    static constexpr size_t  kExtraBytes      = 700;
    static constexpr int     kBitsPerByte     = 8;
    static constexpr int     kSyncExtraBits   = 2;
    static constexpr int     kQuarterTracks   = 160;
    static constexpr Byte    kTopBit          = 0x80;


    //  A read of two revolutions and a little more, of bytes with their top
    //  bits set but for the sync bytes, which have it clear.
    static std::vector<Byte>  MakeRead (size_t syncCount)
    {
        std::vector<Byte>  revolution (kRevolutionBytes);
        std::vector<Byte>  read;
        uint32_t           state = 12345;



        for (Byte & value : revolution)
        {
            state = state * 1103515245u + 12345u;
            value = (Byte) (((state >> 16) & 0xFF) | kTopBit);
        }

        for (size_t at = 0; at < syncCount; at++)
        {
            revolution[at * 40] &= (Byte) ~kTopBit;
        }

        for (size_t at = 0; at < 2 * kRevolutionBytes + kExtraBytes; at++)
        {
            read.push_back (revolution[at % kRevolutionBytes]);
        }

        return read;
    }


    static void  SetupTest()
    {
        UnitTestHelpers::SetupForUnitTests();
    }


    TEST_METHOD_INITIALIZE (Setup)
    {
        SetupTest();
    }


    TEST_METHOD (IsPositionValid_AcceptsZeroThrough139)
    {
        Assert::IsTrue  (TrackCaptureTest::IsPositionValid (0));
        Assert::IsTrue  (TrackCaptureTest::IsPositionValid (1));
        Assert::IsTrue  (TrackCaptureTest::IsPositionValid (139));
    }


    TEST_METHOD (IsPositionValid_RejectsOutOfRange)
    {
        Assert::IsFalse (TrackCaptureTest::IsPositionValid (-1));
        Assert::IsFalse (TrackCaptureTest::IsPositionValid (140));
        Assert::IsFalse (TrackCaptureTest::IsPositionValid (160));
    }


    TEST_METHOD (BuildWoz_RejectsOutOfRangePosition)
    {
        TrackCaptureResult  result;
        std::vector<Byte>   read   = MakeRead (0);
        HRESULT             hrLow  = TrackCaptureTest::BuildWoz (-1,  read, result);
        HRESULT             hrHigh = TrackCaptureTest::BuildWoz (140, read, result);



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_PARAMETER), hrLow);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_PARAMETER), hrHigh);
        Assert::IsTrue   (result.woz.empty());
    }


    TEST_METHOD (BuildWoz_PlacesTrackAtPositionInTmap)
    {
        constexpr int       kPosition = 37;
        TrackCaptureResult  result;
        DiskImage           loaded;
        std::vector<Byte>   read      = MakeRead (0);
        int                 mapped    = 0;



        Assert::AreEqual (S_OK, TrackCaptureTest::BuildWoz (kPosition, read, result));
        Assert::AreEqual (kPosition, result.position);
        Assert::AreEqual (S_OK, WozLoader::Load (result.woz, loaded));

        for (int quarter = 0; quarter < kQuarterTracks; quarter++)
        {
            mapped += loaded.ResolveQuarterTrack (quarter) >= 0 ? 1 : 0;
        }

        Assert::AreEqual (1, mapped, L"Exactly one position is mapped");
        Assert::IsTrue   (loaded.ResolveQuarterTrack (kPosition) >= 0, L"The captured position is mapped");
        Assert::AreEqual (-1, loaded.ResolveQuarterTrack (kPosition - 1));
        Assert::AreEqual (-1, loaded.ResolveQuarterTrack (kPosition + 1));
    }


    TEST_METHOD (BuildWoz_PlacesTrackAtFirstAndLastPosition)
    {
        TrackCaptureResult  first;
        TrackCaptureResult  last;
        DiskImage           firstImage;
        DiskImage           lastImage;
        std::vector<Byte>   read = MakeRead (0);



        Assert::AreEqual (S_OK, TrackCaptureTest::BuildWoz (0,   read, first));
        Assert::AreEqual (S_OK, TrackCaptureTest::BuildWoz (139, read, last));
        Assert::AreEqual (S_OK, WozLoader::Load (first.woz, firstImage));
        Assert::AreEqual (S_OK, WozLoader::Load (last.woz,  lastImage));

        Assert::IsTrue (firstImage.ResolveQuarterTrack (0)   >= 0);
        Assert::IsTrue (lastImage.ResolveQuarterTrack  (139) >= 0);
    }


    TEST_METHOD (BuildWoz_PreservesBitCount)
    {
        TrackCaptureResult  result;
        DiskImage           loaded;
        std::vector<Byte>   read   = MakeRead (0);
        int                 slot   = 0;



        Assert::AreEqual (S_OK, TrackCaptureTest::BuildWoz (8, read, result));
        Assert::AreEqual (kRevolutionBytes,                 result.nibbleCount);
        Assert::AreEqual (kRevolutionBytes * kBitsPerByte,  result.bitCount);

        Assert::AreEqual (S_OK, WozLoader::Load (result.woz, loaded));

        slot = loaded.ResolveQuarterTrack (8);

        Assert::IsTrue  (slot >= 0);
        Assert::AreEqual (result.bitCount, loaded.GetTrackBitCount (slot));
    }


    TEST_METHOD (BuildWoz_AddsTwoBitsAfterEachSyncByte)
    {
        constexpr size_t    kSyncs = 5;
        TrackCaptureResult  result;
        std::vector<Byte>   read   = MakeRead (kSyncs);



        Assert::AreEqual (S_OK, TrackCaptureTest::BuildWoz (0, read, result));
        Assert::AreEqual (kRevolutionBytes * kBitsPerByte + kSyncs * kSyncExtraBits, result.bitCount);
    }


    //  A drive reads the place where a write started differently on each turn:
    //  one turn has a byte the other doesn't.
    TEST_METHOD (BuildWoz_TurnsThatDifferByAByte_HasTheRevolution)
    {
        TrackCaptureResult  result;
        std::vector<Byte>   read = MakeRead (0);



        read[100] ^= 0x01;
        read.erase (read.begin() + (std::ptrdiff_t) kRevolutionBytes + 900);
        read.erase (read.begin() + (std::ptrdiff_t) kRevolutionBytes + 2500);

        Assert::AreEqual (S_OK, TrackCaptureTest::BuildWoz (0, read, result));
        Assert::AreEqual (kRevolutionBytes, result.nibbleCount);
    }


    //  Sectors with the same data repeat a sector out as well, in all but
    //  their address fields.
    TEST_METHOD (BuildWoz_SectorsWithTheSameData_HasTheWholeRevolution)
    {
        static constexpr size_t  kSectorBytes = 396;
        static constexpr size_t  kSectors     = 16;

        TrackCaptureResult  result;
        std::vector<Byte>   read;



        for (size_t at = 0; at < 2 * kSectors * kSectorBytes + kExtraBytes; at++)
        {
            size_t  sector = at / kSectorBytes % kSectors;
            size_t  place  = at % kSectorBytes;

            read.push_back (place < 14 ? (Byte) (kTopBit | (sector * 7 + place * 3)) : place < 34 ? (Byte) 0xFF : (Byte) 0x96);
        }

        read[5] ^= 0x01;

        Assert::AreEqual (S_OK, TrackCaptureTest::BuildWoz (0, read, result));
        Assert::AreEqual (kSectors * kSectorBytes, result.nibbleCount);
    }


    TEST_METHOD (BuildWoz_RejectsReadWithNoRepeat)
    {
        TrackCaptureResult  result;
        std::vector<Byte>   read (kRevolutionBytes, 0);
        uint32_t            state = 99;



        for (Byte & value : read)
        {
            state = state * 1103515245u + 12345u;
            value = (Byte) (((state >> 16) & 0xFF) | kTopBit);
        }

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), TrackCaptureTest::BuildWoz (0, read, result));
        Assert::IsTrue   (result.woz.empty());
        Assert::AreEqual ((size_t) 0, result.bitCount);
    }


    TEST_METHOD (BuildWoz_RejectsEmptyRead)
    {
        TrackCaptureResult  result;
        std::vector<Byte>   read;



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), TrackCaptureTest::BuildWoz (0, read, result));
    }


    TEST_METHOD (GetCaptureResult_ReturnsFailedCall)
    {
        TrackCaptureResult  result;
        CassoLinkStatus     status;
        std::vector<Byte>   read = MakeRead (0);



        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_CRC), TrackCaptureTest::GetCaptureResult (HRESULT_FROM_WIN32 (ERROR_CRC), status, 0, read, result));
        Assert::IsTrue   (result.woz.empty());
    }


    TEST_METHOD (GetCaptureResult_FailsOnStatusError)
    {
        TrackCaptureResult  result;
        CassoLinkStatus     status;
        std::vector<Byte>   read = MakeRead (0);



        status.error = 3;

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_READ_FAULT), TrackCaptureTest::GetCaptureResult (S_OK, status, 0, read, result));
        Assert::IsTrue   (result.woz.empty());
    }


    //  Reads start at any place on the track, and the odd one out isn't chosen.
    TEST_METHOD (ChooseRead_HasTheOneTheOthersMatch)
    {
        TrackCaptureResult              result;
        std::vector<Byte>               read   = MakeRead (0);
        std::vector<Byte>               turned (read.begin() + 1000, read.end());
        std::vector<Byte>               other;
        std::vector<Byte>               noise  = { 1, 2, 3 };
        std::vector<std::vector<Byte>>  reads;



        for (Byte value : read)
        {
            other.push_back ((Byte) ((value ^ 0x15) | kTopBit));
        }

        turned.insert (turned.end(), read.begin() + (ptrdiff_t) (1000 + kExtraBytes), read.begin() + (ptrdiff_t) (2000 + kExtraBytes));

        reads = { other, read, turned };

        Assert::AreEqual (S_OK, TrackCaptureTest::ChooseRead (0, reads, result));
        Assert::AreEqual (3, result.readCount);
        Assert::AreEqual (2, result.matchCount);
        Assert::IsFalse  (result.hasSectors, L"the track has no sectors");

        reads = { noise, other, read };

        Assert::AreEqual (S_OK, TrackCaptureTest::ChooseRead (0, reads, result));
        Assert::AreEqual (1, result.matchCount);

        reads = { noise, noise, noise };

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), TrackCaptureTest::ChooseRead (0, reads, result));
        Assert::IsTrue   (result.woz.empty());
    }


    TEST_METHOD (GetCaptureResult_BuildsWozOnSuccess)
    {
        TrackCaptureResult  result;
        CassoLinkStatus     status;
        std::vector<Byte>   read = MakeRead (0);



        Assert::AreEqual (S_OK, TrackCaptureTest::GetCaptureResult (S_OK, status, 12, read, result));
        Assert::AreEqual (12, result.position);
        Assert::IsFalse  (result.woz.empty());
    }
};
