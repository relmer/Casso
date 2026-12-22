#include "Pch.h"

#include "Config/RealSpeedDiskList.h"
#include "Core/JsonValue.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RealSpeedDiskListTests
//
//  The disks set to load at real speed, matched by path or by contents.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RealSpeedDiskListTests)
{
public:

    static constexpr const char *  kPath    = "C:\\Disks\\Game.woz";
    static constexpr const char *  kMoved   = "C:\\Other\\Game.woz";
    static constexpr const char *  kHash    = "aa11";
    static constexpr const char *  kWritten = "bb22";


    TEST_METHOD (SetMarked_AddsAndRemoves)
    {
        RealSpeedDiskList  list;



        Assert::IsFalse (list.IsMarked (kPath, kHash));

        list.SetMarked (kPath, kHash, true);
        Assert::IsTrue (list.IsMarked (kPath, kHash));

        list.SetMarked (kPath, kHash, true);
        Assert::AreEqual ((size_t) 1, list.GetEntries().size(), L"marking twice adds one entry");

        list.SetMarked (kPath, kHash, false);
        Assert::IsFalse (list.IsMarked (kPath, kHash));
        Assert::AreEqual ((size_t) 0, list.GetEntries().size());
    }


    TEST_METHOD (Match_FollowsAMovedFile)
    {
        RealSpeedDiskList  list;



        list.SetMarked (kPath, kHash, true);

        Assert::IsTrue (list.Match (kMoved, kHash), L"same contents, new path");
        Assert::AreEqual (std::string (kMoved), list.GetEntries()[0].path, L"the entry takes the new path");
    }


    TEST_METHOD (Match_FollowsAWrittenFile)
    {
        RealSpeedDiskList  list;



        list.SetMarked (kPath, kHash, true);

        Assert::IsTrue (list.Match (kPath, kWritten), L"same path, new contents");
        Assert::AreEqual (std::string (kWritten), list.GetEntries()[0].sha256, L"the entry takes the new contents");
        Assert::IsTrue (list.IsMarked (kMoved, kWritten));
    }


    TEST_METHOD (Match_MissesADifferentDisk)
    {
        RealSpeedDiskList  list;



        list.SetMarked (kPath, kHash, true);

        Assert::IsFalse (list.Match (kMoved, kWritten));
        Assert::IsFalse (list.Match ("", ""), L"an empty path and hash match nothing");
    }


    TEST_METHOD (Json_RoundTripsAndDropsBadEntries)
    {
        std::vector<RealSpeedDiskEntry>  entries = { { kPath, kHash }, { "", "" } };
        std::vector<RealSpeedDiskEntry>  loaded;
        JsonValue                        json    = RealSpeedDiskList::EntriesToJson (entries);



        RealSpeedDiskList::EntriesFromJson (json, loaded);

        Assert::AreEqual ((size_t) 1, loaded.size(), L"the empty entry is dropped");
        Assert::AreEqual (std::string (kPath), loaded[0].path);
        Assert::AreEqual (std::string (kHash), loaded[0].sha256);
    }
};
