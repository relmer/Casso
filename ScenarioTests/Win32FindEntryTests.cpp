#include "Pch.h"
#include "EhmTestHelper.h"
#include "Config/Win32FileSystem.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Win32FindEntryTests
//
//  One entry looked up in a real folder.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Win32FindEntryTests)
{
public:

    TEST_METHOD (AnEntryIsTheOneAFullListingHas)
    {
        Win32FileSystem               fs;
        std::filesystem::path         folder  = std::filesystem::temp_directory_path() / (L"CassoFindEntry" + std::to_wstring (GetCurrentProcessId()));
        std::vector<FileSystemEntry>  all;
        FileSystemEntry               entry;
        std::error_code               error;
        bool                          isFound = false;

        std::filesystem::create_directories (folder / L"Sub");
        std::ofstream (folder / L"Note.txt") << "twelve bytes";

        AssertSucceeded (fs.EnumerateAllEntries (folder.wstring(), all));
        Assert::AreEqual ((size_t) 2, all.size());

        for (const FileSystemEntry & listed : all)
        {
            AssertSucceeded (fs.FindEntry (folder.wstring(), listed.name, entry, isFound));
            Assert::IsTrue (isFound);
            Assert::AreEqual (listed.name,         entry.name);
            Assert::AreEqual (listed.isFolder,     entry.isFolder);
            Assert::AreEqual (listed.sizeBytes,    entry.sizeBytes);
            Assert::AreEqual (listed.modifiedUnix, entry.modifiedUnix);
        }

        AssertSucceeded (fs.FindEntry (folder.wstring(), L"NOTE.TXT", entry, isFound));
        Assert::IsTrue (isFound);
        Assert::AreEqual (std::wstring (L"Note.txt"), entry.name, L"The name is as the disk has it");

        AssertSucceeded (fs.FindEntry (folder.wstring(), L"gone.txt", entry, isFound));
        Assert::IsFalse (isFound);

        std::filesystem::remove_all (folder, error);

        AssertSucceeded (fs.FindEntry (folder.wstring(), L"Note.txt", entry, isFound));
        Assert::IsFalse (isFound, L"A deleted folder has no entries");
    }
};
