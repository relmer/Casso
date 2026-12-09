#include "Pch.h"

#include "Devices/Disk/WozRealSpeedTag.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Machines/Apple2/Common/WozMetadata.h"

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


    TEST_METHOD (CopyMetaTo_PutsTheMetaChunkInTheImage)
    {
        std::vector<Byte>  woz = MakeWoz();
        WozMetadata        meta;
        std::string        text;
        HRESULT            hr  = WozRealSpeedTag::Write (woz, true);



        Assert::IsTrue (SUCCEEDED (hr));
        WozRealSpeedTag::CopyMetaTo (woz, meta);

        Assert::AreEqual ((size_t) 1, meta.passThrough.size());
        text.assign (meta.passThrough[0].payload.begin(), meta.passThrough[0].payload.end());
        Assert::IsTrue (text.find ("casso_real_speed\t1") != std::string::npos);
    }
};
