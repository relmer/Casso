#include "Pch.h"
#include "EhmTestHelper.h"
#include "CassoExplorer/Model/PreviewDecoder.h"
#include "CassoExplorer/Model/WozProperties.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImageSession.h"
#include "GuestSession.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WozEditRealImageTests
//
//  The details listed for real WOZ images from the Casso Disks folder, and
//  their metadata after the editor's edits are made in memory.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WozEditRealImageTests)
{
public:

    static constexpr const wchar_t *  kWoz2Name = L"The Print Shop Color side A.woz";

    //  The image from the Casso Disks folder, or empty when it isn't there,
    //  and the test is skipped.
    static std::vector<Byte> LoadGame (const wchar_t * name)
    {
        std::vector<Byte>  bytes = GuestSession::FindGameImage (name);

        if (bytes.empty())
        {
            Logger::WriteMessage ((L"SKIPPED: not in the Casso Disks folder: " + std::wstring (name)).c_str());
        }

        return bytes;
    }

    TEST_METHOD (Woz2_Details_HaveBothHeadings_AndAValuePerLine)
    {
        std::vector<Byte>                                   bytes = LoadGame (kWoz2Name);
        std::vector<std::pair<std::wstring, std::wstring>>  details;
        auto                                                is    = [&details] (size_t at, const wchar_t * label, const wchar_t * value)
        {
            return at < details.size() && details[at].first == label && details[at].second == value;
        };
        size_t                                              developer = 0;

        if (bytes.empty())
        {
            return;
        }

        Assert::IsTrue (PreviewDecoder::ParseDetails (DiskImageSession::DescribeWozChunks (bytes), details));

        Assert::IsTrue (std::any_of (details.begin(), details.end(), [] (const auto & d) { return d.first == L"WOZ info"     && d.second.empty(); }));
        Assert::IsTrue (std::any_of (details.begin(), details.end(), [] (const auto & d) { return d.first == L"WOZ metadata" && d.second.empty(); }));

        developer = (size_t) (std::find_if (details.begin(), details.end(), [] (const auto & d) { return d.first == L"Developer"; }) - details.begin());

        Assert::IsTrue (is (developer,     L"Developer", L"David Balsam"), L"the first of the values on the label's line");
        Assert::IsTrue (is (developer + 1, L"",          L"Martin Kahn"),  L"and the next on a line of its own");
    }

    TEST_METHOD (HardHatMack_MetaAsTheEditorSavesIt_KeepsEveryValue)
    {
        std::vector<Byte>                                    bytes = LoadGame (L"HardHatMack.woz");
        WozLoader::Description                               woz;
        WozLoader::Description                               saved;
        WozLoader::Edits                                     edits;
        std::vector<std::pair<std::string, std::wstring>>    typed;
        std::string                                          text;

        if (bytes.empty())
        {
            return;
        }

        WozLoader::Describe (bytes, woz);
        Assert::IsFalse (woz.meta.empty());

        //  As the editor fills its fields: a list's values a line each.
        for (const WozLoader::MetaField & field : woz.meta)
        {
            std::wstring  value = TextEncoding::Utf8ToWide (field.value);

            std::replace (value.begin(), value.end(), L'|', L'\n');
            typed.emplace_back (field.key, value);
        }

        edits.writeProtected     = woz.writeProtected;
        edits.bootSectorFormat   = woz.bootSectorFormat;
        edits.compatibleHardware = woz.compatibleHardware;
        edits.requiredRamK       = woz.requiredRamK;
        edits.meta               = WozProperties::MakeMeta (typed);

        AssertSucceeded (WozLoader::ApplyEdits (bytes, edits));
        WozLoader::Describe (bytes, saved);

        for (const WozLoader::MetaField & field : woz.meta)
        {
            auto  found = std::find_if (saved.meta.begin(), saved.meta.end(), [&field] (const WozLoader::MetaField & f) { return f.key == field.key; });

            Assert::IsTrue   (found != saved.meta.end(), TextEncoding::Utf8ToWide (field.key).c_str());
            Assert::AreEqual (field.value, found->value, TextEncoding::Utf8ToWide (field.key).c_str());
        }

        //  Its empty standard keys are written empty, as the image had them.
        text.assign (bytes.begin(), bytes.end());
        Assert::IsTrue (text.find ("subtitle\t\n") != std::string::npos);
    }

    TEST_METHOD (Choplifter_Details_ListCustomKeysAsStored_UnderCustom)
    {
        std::vector<Byte>                                   bytes = LoadGame (L"Choplifter.woz");
        std::vector<std::pair<std::wstring, std::wstring>>  details;
        size_t                                              custom = 0;

        if (bytes.empty())
        {
            return;
        }

        Assert::IsTrue (PreviewDecoder::ParseDetails (DiskImageSession::DescribeWozChunks (bytes), details));

        custom = (size_t) (std::find_if (details.begin(), details.end(), [] (const auto & d) { return d.first == L"Custom" && d.second.empty(); }) - details.begin());

        Assert::IsTrue (custom < details.size(), L"a Custom heading");
        Assert::IsTrue (std::find (details.begin() + (ptrdiff_t) custom, details.end(), std::pair<std::wstring, std::wstring> { L"requires_rom", L"Any" }) != details.end());
        Assert::IsTrue (std::find (details.begin() + (ptrdiff_t) custom, details.end(), std::pair<std::wstring, std::wstring> { L"collection", L"wozaday" }) != details.end());
    }
};
