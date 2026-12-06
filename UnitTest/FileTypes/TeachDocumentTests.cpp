#include "Pch.h"
#include "../EhmTestHelper.h"
#include "FileTypes/IigsResources.h"
#include "FileTypes/TeachDocument.h"
#include "Machines/Apple2/Common/VolumeImage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  IigsResourcesTests and TeachDocumentTests
//
//  A resource fork built with one rStyleBlock, found by its type and ID,
//  and a Teach file's text styled by it.
//
////////////////////////////////////////////////////////////////////////////////

static void AppendLong (std::vector<Byte> & bytes, uint32_t value)
{
    for (int shift = 0; shift < 32; shift += 8)
    {
        bytes.push_back ((Byte) (value >> shift));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeFork
//
//  A fork with the map at 16, its index at 48, one entry and the end entry,
//  and the resource at 88.
//
////////////////////////////////////////////////////////////////////////////////

static std::vector<Byte> MakeFork (Word type, std::span<const Byte> resource)
{
    std::vector<Byte>  fork;



    AppendLong (fork, 0);
    AppendLong (fork, 16);
    fork.resize (16 + 14, 0);
    fork.push_back (32);
    fork.push_back (0);
    fork.resize (48, 0);
    fork.push_back ((Byte) type);
    fork.push_back ((Byte) (type >> 8));
    AppendLong (fork, 1);
    AppendLong (fork, 88);
    fork.push_back (0);
    fork.push_back (0);
    AppendLong (fork, (uint32_t) resource.size());
    AppendLong (fork, 0);
    fork.resize (88, 0);
    fork.insert (fork.end(), resource.begin(), resource.end());

    return fork;
}



TEST_CLASS (IigsResourcesTests)
{
public:

    TEST_METHOD (Find_ReturnsTheResourceOfTheTypeAndId)
    {
        std::vector<Byte>      data = { 1, 2, 3 };
        std::vector<Byte>      fork = MakeFork (0x8012, data);
        std::span<const Byte>  found;



        Assert::IsTrue   (IigsResources::Find (fork, 0x8012, 1, found));
        Assert::AreEqual ((size_t) 3, found.size());
        Assert::AreEqual ((Byte) 3, found[2]);

        Assert::IsFalse (IigsResources::Find (fork, 0x8012, 2, found));
        Assert::IsFalse (IigsResources::Find (fork, 0x8013, 1, found));
        Assert::IsFalse (IigsResources::Find (std::span<const Byte> (fork).first (60), 0x8012, 1, found), L"A cut-off index");
    }


    TEST_METHOD (List_ReadsEachEntrysTypeIdAttributesAndSize)
    {
        std::vector<Byte>                   data = { 1, 2, 3 };
        std::vector<Byte>                   fork = MakeFork (0x8029, data);
        std::vector<IigsResources::Entry>   entries;
        std::span<const Byte>               bytes;



        fork[58] = 0x40;
        fork[59] = 0x80;

        Assert::IsTrue   (IigsResources::List (fork, entries));
        Assert::AreEqual ((size_t) 1, entries.size());
        Assert::AreEqual ((Word) 0x8029, entries[0].type);
        Assert::AreEqual ((uint32_t) 1, entries[0].id);
        Assert::AreEqual ((Word) 0x8040, entries[0].attributes);
        Assert::AreEqual ((uint32_t) 3, entries[0].size);

        Assert::IsTrue   (IigsResources::GetResource (fork, entries[0], bytes));
        Assert::AreEqual ((Byte) 2, bytes[1]);
    }


    TEST_METHOD (List_OfACutOffIndex_ReturnsFalse)
    {
        std::vector<Byte>                   fork = MakeFork (0x8029, std::vector<Byte> { 1 });
        std::vector<IigsResources::Entry>   entries;



        Assert::IsFalse  (IigsResources::List (std::span<const Byte> (fork).first (75), entries));
        Assert::AreEqual ((size_t) 1, entries.size(), L"The entry read before the cut");
        Assert::IsFalse  (IigsResources::List (std::span<const Byte> (fork).first (6), entries));
        Assert::IsTrue   (entries.empty());
    }


    TEST_METHOD (GetResource_PastTheForksEnd_ReturnsFalse)
    {
        std::vector<Byte>       fork  = MakeFork (0x8029, std::vector<Byte> { 1 });
        IigsResources::Entry    entry;
        std::span<const Byte>   bytes;



        entry.offset = 88;
        entry.size   = 2;

        Assert::IsFalse (IigsResources::GetResource (fork, entry, bytes));
    }


    TEST_METHOD (GetTypeName_OfTheStandardTypes)
    {
        Assert::AreEqual (std::wstring (L"rIcon"),        std::wstring (IigsResources::GetTypeName (0x8001)));
        Assert::AreEqual (std::wstring (L"rStyleBlock"),  std::wstring (IigsResources::GetTypeName (0x8012)));
        Assert::AreEqual (std::wstring (L"rVersion"),     std::wstring (IigsResources::GetTypeName (0x8029)));
        Assert::AreEqual (std::wstring (L"rComment"),     std::wstring (IigsResources::GetTypeName (0x802A)));
        Assert::AreEqual (std::wstring (L"rPatternList"), std::wstring (IigsResources::GetTypeName (0x802F)));
        Assert::AreEqual (std::wstring (L"rRectList"),    std::wstring (IigsResources::GetTypeName (0xC001)));
        Assert::AreEqual (std::wstring (L"rFont"),        std::wstring (IigsResources::GetTypeName (0xC003)));

        Assert::IsTrue (IigsResources::GetTypeName (0x8000).empty());
        Assert::IsTrue (IigsResources::GetTypeName (0x8030).empty());
        Assert::IsTrue (IigsResources::GetTypeName (0xC004).empty());
        Assert::IsTrue (IigsResources::GetTypeName (0x0001).empty());
    }


    TEST_METHOD (ListParts_LabelsTheHeaderMapAndEachResource)
    {
        std::vector<Byte>                  fork = MakeFork (0x8029, std::vector<Byte> (17, 0x41));
        std::vector<IigsResources::Part>   parts;



        fork[8] = 52;

        Assert::IsTrue   (IigsResources::ListParts (fork, parts));
        Assert::AreEqual ((size_t) 3, parts.size());
        Assert::AreEqual (std::wstring (L"Header"), parts[0].label);
        Assert::AreEqual ((size_t) 16, parts[0].count);
        Assert::AreEqual (std::wstring (L"Resource map"), parts[1].label);
        Assert::AreEqual ((size_t) 16, parts[1].first);
        Assert::AreEqual ((size_t) 52, parts[1].count);
        Assert::AreEqual (std::wstring (L"rVersion $00000001"), parts[2].label);
        Assert::AreEqual ((size_t) 88, parts[2].first);
        Assert::AreEqual ((size_t) 17, parts[2].count);

        fork = MakeFork (0x7001, std::vector<Byte> { 1, 2 });
        fork.pop_back();

        Assert::IsTrue   (IigsResources::ListParts (fork, parts));
        Assert::AreEqual (std::wstring (L"$7001 $00000001"), parts.back().label);
        Assert::AreEqual ((size_t) 1, parts.back().count, L"Cut at the fork's end");
        Assert::IsFalse  (IigsResources::ListParts (std::span<const Byte> (fork).first (60), parts));
        Assert::IsTrue   (parts.empty());
    }
};



TEST_CLASS (TeachDocumentTests)
{
public:

    TEST_METHOD (Decode_StylesRunsAndAlignsFromTheRuler)
    {
        std::vector<Byte>  format = { 0, 0 };
        std::vector<Byte>  text   = { 'A', 'B', 0x0D, 'C', 'D', 'E' };
        std::vector<Byte>  fork;
        FileFacts          facts;
        DecodedFile        file;
        std::wstring       error;



        AppendLong (format, 8);
        format.insert (format.end(), { 0, 0, 0, 0, 0, 0, 1, 0 });
        AppendLong (format, 24);
        format.insert (format.end(), { 0xFE, 0xFF, 0x00, 12, 0, 0, 0, 0, 0, 0, 0, 0 });
        format.insert (format.end(), { 0xFE, 0xFF, 0x01, 12, 0, 0, 0, 0, 0, 0, 0, 0 });
        AppendLong (format, 2);
        AppendLong (format, 3);
        AppendLong (format, 0);
        AppendLong (format, 3);
        AppendLong (format, 12);

        fork               = MakeFork (IigsResources::kStyleBlock, format);
        facts.resourceFork = fork;

        AssertSucceeded (TeachDocument::Decode (text, facts, DecodeOptions(), file, error));

        Assert::AreEqual ((size_t) 2, file.paragraphs.size());
        Assert::IsTrue   (file.paragraphs[0].alignment == Alignment::Center);
        Assert::AreEqual (std::wstring (L"AB"), file.paragraphs[0].runs[0].text);
        Assert::IsFalse  (file.paragraphs[0].runs[0].bold);
        Assert::AreEqual (std::wstring (L"CDE"), file.paragraphs[1].runs[0].text);
        Assert::IsTrue   (file.paragraphs[1].runs[0].bold);
        Assert::IsTrue   (file.notes.empty());
    }


    TEST_METHOD (Decode_PlainWithoutTheResourceFork)
    {
        std::vector<Byte>  text = { 'H', 'i' };
        DecodedFile        file;
        std::wstring       error;



        AssertSucceeded (TeachDocument::Decode (text, FileFacts(), DecodeOptions(), file, error));

        Assert::AreEqual ((size_t) 1, file.paragraphs.size());
        Assert::AreEqual (std::wstring (L"Hi"), file.paragraphs[0].runs[0].text);
        Assert::AreEqual ((size_t) 1, file.notes.size());
    }
};
