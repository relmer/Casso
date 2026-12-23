#include "Pch.h"
#include "../EhmTestHelper.h"
#include "CassoExplorer/Model/PreviewDecoder.h"
#include "CassoExplorer/Model/WozProperties.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImageSession.h"
#include "Machines/Apple2/Common/WozLoader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  WozDetailsTests
//
//  The details listed for a WOZ image with the metadata a published disk
//  has, and that metadata after a save from the Disk properties editor.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WozDetailsTests)
{
public:

    using Details = std::vector<std::pair<std::wstring, std::wstring>>;

    static constexpr size_t  kTrackBytes = 6400;

    //  A WOZ 2 image whose META chunk has `meta`, in order.
    static std::vector<Byte> MakeWoz (const std::vector<WozLoader::MetaField> & meta)
    {
        std::vector<Byte>  track (kTrackBytes, 0xFF);
        std::vector<Byte>  woz;
        WozLoader::Edits   edits;



        AssertSucceeded (WozLoader::BuildSyntheticV2 (WozLoader::kDiskType525, false, track, kTrackBytes * 8, woz));

        edits.bootSectorFormat = WozLoader::kBootSector16;
        edits.requiredRamK     = 48;
        edits.meta             = meta;

        AssertSucceeded (WozLoader::ApplyEdits (woz, edits));

        return woz;
    }

    static void GetDetails (const std::vector<Byte> & woz, Details & outDetails)
    {
        Assert::IsTrue (PreviewDecoder::ParseDetails (DiskImageSession::DescribeWozChunks (woz), outDetails));
    }

    static bool HasDetail (Details::const_iterator from, const Details & details, const wchar_t * label, const wchar_t * value)
    {
        return std::find (from, details.end(), std::pair<std::wstring, std::wstring> { label, value }) != details.end();
    }


    TEST_METHOD (Details_HaveBothHeadings_AndAValuePerLine)
    {
        Details  details;
        size_t   developer = 0;



        GetDetails (MakeWoz ({ { "title", "The Print Shop Color" }, { "publisher", "Broderbund" }, { "developer", "David Balsam|Martin Kahn" } }), details);

        Assert::IsTrue (HasDetail (details.begin(), details, L"WOZ info",     L""));
        Assert::IsTrue (HasDetail (details.begin(), details, L"WOZ metadata", L""));

        developer = (size_t) (std::find_if (details.begin(), details.end(), [] (const auto & detail) { return detail.first == L"Developer"; }) - details.begin());

        Assert::IsTrue   (developer + 1 < details.size(), L"a Developer line and one after it");
        Assert::AreEqual (std::wstring (L"David Balsam"), details[developer].second, L"the first of the values on the label's line");
        Assert::AreEqual (std::wstring(),                 details[developer + 1].first);
        Assert::AreEqual (std::wstring (L"Martin Kahn"),  details[developer + 1].second, L"and the next on a separate line");
    }


    //  The keys the WOZ reference doesn't define are under a Custom heading,
    //  as they are in the image.
    TEST_METHOD (Details_ListCustomKeysAsStored_UnderCustom)
    {
        Details                  details;
        Details::const_iterator  custom;



        GetDetails (MakeWoz ({ { "requires_rom", "Any" }, { "title", "Choplifter" }, { "collection", "wozaday" } }), details);

        custom = std::find (details.begin(), details.end(), std::pair<std::wstring, std::wstring> { L"Custom", L"" });

        Assert::IsTrue  (custom != details.end(), L"a Custom heading");
        Assert::IsTrue  (HasDetail (custom, details, L"requires_rom", L"Any"));
        Assert::IsTrue  (HasDetail (custom, details, L"collection",   L"wozaday"));
        Assert::IsFalse (HasDetail (custom, details, L"Title",        L"Choplifter"), L"a key the reference defines is above it");
    }


    //  Saved from the editor, whose fields have a list's values on a line
    //  each, every value is the one the image had, and its empty standard
    //  keys are written empty.
    TEST_METHOD (MetaAsTheEditorSavesIt_KeepsEveryValue)
    {
        const std::vector<WozLoader::MetaField>  published =
        {
            { "title",            "Hard Hat Mack" },
            { "subtitle",         "" },
            { "publisher",        "Electronic Arts" },
            { "developer",        "Michael Abbot|Matthew Alexander" },
            { "copyright",        "1983" },
            { "version",          "" },
            { "language",         "English" },
            { "requires_ram",     "48K" },
            { "requires_machine", "2|2+|2e|2c|2gs" },
            { "side",             "Disk 1, Side A" },
            { "contributor",      "Br\xC3\xB8" "derbund" },
            { "image_date",       "2018-07-24T03:01:12.552Z" },
            { "collection",       "wozaday" },
        };

        std::vector<Byte>                                  bytes = MakeWoz (published);
        WozLoader::Description                             woz;
        WozLoader::Description                             saved;
        WozLoader::Edits                                   edits;
        std::vector<std::pair<std::string, std::wstring>>  typed;
        std::string                                        text;



        WozLoader::Describe (bytes, woz);
        Assert::IsFalse (woz.meta.empty());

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

        for (const WozLoader::MetaField & field : published)
        {
            auto  found = std::find_if (saved.meta.begin(), saved.meta.end(), [&field] (const WozLoader::MetaField & each) { return each.key == field.key; });

            if (field.value.empty())
            {
                continue;
            }

            Assert::IsTrue   (found != saved.meta.end(), TextEncoding::Utf8ToWide (field.key).c_str());
            Assert::AreEqual (field.value, found->value, TextEncoding::Utf8ToWide (field.key).c_str());
        }

        text.assign (bytes.begin(), bytes.end());
        Assert::IsTrue (text.find ("subtitle\t\n") != std::string::npos, L"an empty standard key is written empty");
    }
};
