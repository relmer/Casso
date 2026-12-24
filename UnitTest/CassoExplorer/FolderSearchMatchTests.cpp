#include "Pch.h"

#include "FakeSearchFolder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FolderSearchMatchTests
//
//  Which files of a folder a search query matches, from the entries of the
//  folder's listing and the files' text. The folder is a FakeSearchFolder.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FolderSearchMatchTests)
{
public:

    using Names = std::vector<std::wstring>;

    static constexpr uint64_t  kSmallBytes = 20 * 1024;
    static constexpr uint64_t  kHugeBytes  = 5ull * 1024 * 1024 * 1024;



    static FakeSearchFolder MakeFolder()
    {
        FakeSearchFolder  folder;



        folder.Add (L"needle_plain.txt", L"plain");
        folder.Add (L"content_only.txt", L"has needleword inside");
        folder.Add (L"other.txt",        L"nothing");
        folder.Add (L"needle_sys.txt",   L"x", FILE_ATTRIBUTE_SYSTEM);
        folder.Add (L"deep_needle.txt",  L"x");

        return folder;
    }



    static void AssertFound (const Names & expected, const Names & found)
    {
        std::wstring  text;



        for (const std::wstring & name : found)
        {
            text += name + L"\n";
        }

        Assert::IsTrue (expected == found, (L"found:\n" + text).c_str());
    }



    //  A word in the name and another in the text match the file together.
    TEST_METHOD (Contents_MatchWordByWordWithTheName)
    {
        FakeSearchFolder  folder = MakeFolder();



        AssertFound ({ L"content_only.txt" }, folder.Search (L"content needleword"));
        AssertFound ({ L"content_only.txt" }, folder.Search (L"content:needleword"));
        AssertFound ({},                      folder.Search (L"name:needleword"));
    }



    TEST_METHOD (Contents_AreNotReadForASearchOfNames)
    {
        FakeSearchFolder  folder = MakeFolder();



        AssertFound      ({}, folder.Search (L"needleword", false));
        Assert::AreEqual (0, folder.GetReadCount());
    }



    TEST_METHOD (Syntax_CombinesTermsWithOrNotAndRegularExpressions)
    {
        FakeSearchFolder  folder = MakeFolder();



        AssertFound ({ L"needle_plain.txt", L"deep_needle.txt" }, folder.Search (L"plain OR deep", false));
        AssertFound ({ L"needle_plain.txt", L"needle_sys.txt" },  folder.Search (L"needle -deep", false));
        AssertFound ({ L"needle_plain.txt", L"needle_sys.txt" },  folder.Search (L"/^needle_(plain|sys)\\.txt$/", false));
        AssertFound ({ L"needle_sys.txt" },                       folder.Search (L"ext:txt attributes:system", false));
    }



    //  The size of a file past 4 GB takes both halves of the entry's size.
    TEST_METHOD (Filters_TestTheEntrysSize)
    {
        FakeSearchFolder  folder;



        folder.Add (L"tiny_needle.txt",  L"", FILE_ATTRIBUTE_ARCHIVE, 1);
        folder.Add (L"small_needle.txt", L"", FILE_ATTRIBUTE_ARCHIVE, kSmallBytes);
        folder.Add (L"huge_needle.txt",  L"", FILE_ATTRIBUTE_ARCHIVE, kHugeBytes);

        AssertFound ({ L"small_needle.txt" }, folder.Search (L"needle size:small"));
        AssertFound ({ L"huge_needle.txt" },  folder.Search (L"needle size:>4gb"));
    }



    TEST_METHOD (Filters_TestTheEntrysDate)
    {
        FakeSearchFolder  folder = MakeFolder();



        AssertFound ({ L"needle_plain.txt" }, folder.Search (L"needle_plain datemodified:today"));
        AssertFound ({ L"needle_plain.txt" }, folder.Search (L"needle_plain datemodified:11/5/2026"));
        AssertFound ({},                      folder.Search (L"needle_plain datemodified:\"last year\""));
    }
};
