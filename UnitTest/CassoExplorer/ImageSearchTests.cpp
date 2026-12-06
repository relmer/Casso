#include "Pch.h"
#include "ScratchImages.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "CassoExplorer/Model/ImageSearch.h"
#include "CassoExplorer/Model/SearchExpression.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ImageSearchTests
//
//  A search inside one disk image: matches by name and by File contents, and
//  a stop partway through.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ImageSearchTests)
{
public:

    static constexpr const char     *  kPath  = "C:\\Disks\\prodos.po";
    static constexpr const wchar_t  *  kImage = L"C:\\Disks\\prodos.po";

    static std::vector<IShellItemVerbs::ShellFolderItem> Search (const std::wstring & query, const std::function<bool()> & isStopped)
    {
        FakeDiskFileIo                                 io;
        SearchExpression::MatchOptions                 options;
        std::vector<IShellItemVerbs::ShellFolderItem>  items;



        io.files[kPath]  = ScratchImages::GetProDos (false);
        io.stamps[kPath] = FileStamp { io.files[kPath].size(), 1 };
        options.contents = true;

        ImageSearch::Search (io, kImage, SearchExpression::Parse (query, options), SIZE_MAX, isStopped, items);

        return items;
    }


    TEST_METHOD (FindsAFileByName)
    {
        std::vector<IShellItemVerbs::ShellFolderItem>  items = Search (L"notes", {});



        Assert::AreEqual ((size_t) 1, items.size());
        Assert::AreEqual (std::wstring (L"NOTES"), items[0].name);
        Assert::AreEqual (std::wstring (kImage), items[0].imagePath);
    }


    TEST_METHOD (FindsAFileByItsContents)
    {
        std::vector<IShellItemVerbs::ShellFolderItem>  items = Search (L"printable", {});



        Assert::AreEqual ((size_t) 1, items.size());
        Assert::AreEqual (std::wstring (L"NOTES"), items[0].name);
    }


    TEST_METHOD (StopEndsTheSearchBetweenFiles)
    {
        int                                            checks = 0;
        std::vector<IShellItemVerbs::ShellFolderItem>  items;



        Assert::IsTrue (Search (L"o", {}).size() > 1, L"The image has several matches to stop among");

        //  Not stopped before the image or before its first file, then stopped.
        items = Search (L"o", [&checks]() { return ++checks > 2; });

        Assert::IsTrue (items.size() <= 1);
        Assert::AreEqual (3, checks, L"No file after the stop is looked at");
    }
};
