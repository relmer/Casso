#include "Pch.h"

#include "../EhmTestHelper.h"

#include "Devices/Disk/DiskImageSession.h"
#include "Devices/Disk/WozRealSpeedTag.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Machines/Apple2/Common/WozMetadata.h"
#include "Devices/Disk/Stamp/FormatStamp.h"
#include "Devices/Disk/Stamp/FormatStampChunk.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WozRealSpeedTagTests
//
//  The real speed key in a WOZ file's META.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WozRealSpeedTagTests)
{
public:

    static std::vector<Byte> MakeWoz()
    {
        std::vector<Byte>  bits (6400, 0xFF);
        std::vector<Byte>  woz;
        HRESULT            hr = WozLoader::BuildSyntheticV2 (1, false, bits, bits.size() * 8, woz);



        Assert::IsTrue (SUCCEEDED (hr));
        return woz;
    }


    TEST_METHOD (TryRead_NoKey_ReturnsFalse)
    {
        std::vector<Byte>  woz  = MakeWoz();
        bool               isOn = false;



        Assert::IsFalse (WozRealSpeedTag::TryRead (woz, isOn));
        Assert::IsFalse (WozRealSpeedTag::TryRead (std::vector<Byte> (64, 0), isOn), L"not a WOZ");
    }


    TEST_METHOD (Write_ThenRead_RoundTripsBothValues)
    {
        std::vector<Byte>  woz  = MakeWoz();
        bool               isOn = false;
        HRESULT            hr   = S_OK;



        hr = WozRealSpeedTag::Write (woz, true);
        Assert::IsTrue (SUCCEEDED (hr));
        Assert::IsTrue (WozRealSpeedTag::TryRead (woz, isOn));
        Assert::IsTrue (isOn);

        hr = WozRealSpeedTag::Write (woz, false);
        Assert::IsTrue (SUCCEEDED (hr));
        Assert::IsTrue (WozRealSpeedTag::TryRead (woz, isOn), L"an off key takes precedence over the prefs too");
        Assert::IsFalse (isOn);
    }


    TEST_METHOD (DescribeWozChunks_ListsTheLoadSpeedOfATaggedImage)
    {
        std::vector<Byte>  woz = MakeWoz();



        Assert::IsTrue (DiskImageSession::DescribeWozChunks (woz).find ("load speed") == std::string::npos, L"no key, no line");

        AssertSucceeded (WozRealSpeedTag::Write (woz, true));
        Assert::IsTrue (DiskImageSession::DescribeWozChunks (woz).find ("real speed") != std::string::npos);

        AssertSucceeded (WozRealSpeedTag::Write (woz, false));
        Assert::IsTrue (DiskImageSession::DescribeWozChunks (woz).find ("load speed") == std::string::npos, L"maximum speed is the default, so no line");
    }


    TEST_METHOD (CopyCassTo_PutsTheChunkInTheImage)
    {
        std::vector<Byte>  woz  = MakeWoz();
        WozMetadata        meta;
        std::string        text;
        HRESULT            hr   = WozRealSpeedTag::Write (woz, true);



        Assert::IsTrue (SUCCEEDED (hr));

        hr = WozRealSpeedTag::CopyCassTo (woz, meta);
        Assert::IsTrue (SUCCEEDED (hr));
        Assert::AreEqual ((size_t) 1, meta.passThrough.size());
        Assert::IsTrue (memcmp (meta.passThrough[0].id, "CASS", 4) == 0);

        text.assign (meta.passThrough[0].payload.begin(), meta.passThrough[0].payload.end());
        Assert::IsTrue (text.find ("\"realSpeed\"") != std::string::npos);
    }


    TEST_METHOD (Write_KeepsTheFormatStamp_AndTheStampKeepsTheSetting)
    {
        std::vector<Byte>  woz   = MakeWoz();
        FormatStamp        stamp;
        FormatStamp        read;
        std::string        text;
        std::string        fresh;
        bool               isOn  = false;
        HRESULT            hr    = S_OK;
        StampState         state = StampState::Absent;



        stamp.source = StampSource::Inspector;
        stamp.tracks.push_back (StampTrack {});

        hr = FormatStampChunk::SetStampInFile (woz, stamp);
        Assert::IsTrue (SUCCEEDED (hr));

        hr = WozRealSpeedTag::Write (woz, true);
        Assert::IsTrue (SUCCEEDED (hr));

        hr = FormatStampChunk::GetStampFromFile (woz, text, state, read);
        Assert::IsTrue (SUCCEEDED (hr));
        Assert::IsTrue (state == StampState::Readable, L"the stamp survives the setting");
        Assert::AreEqual ((size_t) 1, read.tracks.size());

        hr = FormatStampChunk::SetStampInFile (woz, stamp);
        Assert::IsTrue (SUCCEEDED (hr));
        Assert::IsTrue (WozRealSpeedTag::TryRead (woz, isOn), L"the setting survives a new stamp");
        Assert::IsTrue (isOn);
    }


    TEST_METHOD (SettingsOnly_IsNoStamp)
    {
        std::vector<Byte>  woz   = MakeWoz();
        FormatStamp        read;
        std::string        text;
        HRESULT            hr    = WozRealSpeedTag::Write (woz, false);
        StampState         state = StampState::Unreadable;



        Assert::IsTrue (SUCCEEDED (hr));

        hr = FormatStampChunk::GetStampFromFile (woz, text, state, read);
        Assert::IsTrue (SUCCEEDED (hr));
        Assert::IsTrue (state == StampState::Absent);
    }
};
