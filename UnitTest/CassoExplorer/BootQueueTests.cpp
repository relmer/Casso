#include "Pch.h"

#include "CassoExplorer/Model/BootQueue.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BootQueueTests
//
//  The order images are booted in. Folder A is ranked ahead of folder B.
//
////////////////////////////////////////////////////////////////////////////////

static constexpr int  s_kRankA = 0;
static constexpr int  s_kRankB = 1;





////////////////////////////////////////////////////////////////////////////////
//
//  RankAAheadOfB
//
////////////////////////////////////////////////////////////////////////////////

static int RankAAheadOfB (const std::wstring & folder)
{
    return _wcsicmp (folder.c_str(), L"C:\\A") == 0 ? s_kRankA : s_kRankB;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeItem
//
////////////////////////////////////////////////////////////////////////////////

static BootQueue::Item MakeItem (const wchar_t * path, BootQueue::Urgency urgency)
{
    return BootQueue::Item { path, std::string(), urgency == BootQueue::Urgency::Connection ? std::string ("link") : std::string(), urgency };
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeLevels
//
//  The tab facts as a test sets them: the image selected in the active tab,
//  the images selected in other tabs, and the active tab's folder.
//
////////////////////////////////////////////////////////////////////////////////

struct FakeLevels
{
    std::wstring               selectedActive;
    std::vector<std::wstring>  selectedOthers;
    std::wstring               activeFolder;



    BootQueue::LevelFn  MakeLevelFn()
    {
        return [this] (const std::wstring & path)
        {
            if (path == selectedActive)
            {
                return BootQueue::Level::SelectedActive;
            }

            if (std::find (selectedOthers.begin(), selectedOthers.end(), path) != selectedOthers.end())
            {
                return BootQueue::Level::Selected;
            }

            return std::filesystem::path (path).parent_path().wstring() == activeFolder ? BootQueue::Level::ActiveTab : BootQueue::Level::Other;
        };
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  TakeAll
//
//  Each path in the order TryTakeNext returns it.
//
////////////////////////////////////////////////////////////////////////////////

static std::vector<std::wstring> TakeAll (BootQueue & queue)
{
    std::vector<std::wstring>  paths;
    BootQueue::Item            item;



    while (queue.TryTakeNext (nullptr, RankAAheadOfB, item))
    {
        paths.push_back (item.path);
    }

    return paths;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TakeAllByLevel
//
//  Each path in the order TryTakeNext returns it with the levels' facts.
//
////////////////////////////////////////////////////////////////////////////////

static std::vector<std::wstring> TakeAllByLevel (BootQueue & queue, FakeLevels & levels)
{
    std::vector<std::wstring>  paths;
    BootQueue::Item            item;
    BootQueue::LevelFn         level = levels.MakeLevelFn();



    while (queue.TryTakeNext (level, RankAAheadOfB, item))
    {
        paths.push_back (item.path);
    }

    return paths;
}





TEST_CLASS (BootQueueTests)
{
public:

    TEST_METHOD (AConnectionsImage_GoesFirst_ThenInView_ThenFolderImages)
    {
        BootQueue                  queue;
        std::vector<std::wstring>  order;



        queue.TryAdd (MakeItem (L"C:\\A\\folder.dsk", BootQueue::Urgency::Folder));
        queue.TryAdd (MakeItem (L"C:\\B\\view.dsk",   BootQueue::Urgency::InView));
        queue.TryAdd (MakeItem (L"C:\\B\\link.dsk",   BootQueue::Urgency::Connection));

        order = TakeAll (queue);

        Assert::AreEqual (size_t (3), order.size());
        Assert::AreEqual (std::wstring (L"C:\\B\\link.dsk"),   order[0]);
        Assert::AreEqual (std::wstring (L"C:\\B\\view.dsk"),   order[1]);
        Assert::AreEqual (std::wstring (L"C:\\A\\folder.dsk"), order[2]);
    }

    TEST_METHOD (FolderImages_GoByTheirFoldersRank_ThenByWhenAdded)
    {
        BootQueue                  queue;
        std::vector<std::wstring>  order;



        queue.TryAdd (MakeItem (L"C:\\B\\one.dsk", BootQueue::Urgency::Folder));
        queue.TryAdd (MakeItem (L"C:\\A\\two.dsk", BootQueue::Urgency::Folder));
        queue.TryAdd (MakeItem (L"C:\\B\\three.dsk", BootQueue::Urgency::Folder));
        queue.TryAdd (MakeItem (L"C:\\A\\four.dsk", BootQueue::Urgency::Folder));

        order = TakeAll (queue);

        Assert::AreEqual (size_t (4), order.size());
        Assert::AreEqual (std::wstring (L"C:\\A\\two.dsk"),   order[0]);
        Assert::AreEqual (std::wstring (L"C:\\A\\four.dsk"),  order[1]);
        Assert::AreEqual (std::wstring (L"C:\\B\\one.dsk"),   order[2]);
        Assert::AreEqual (std::wstring (L"C:\\B\\three.dsk"), order[3]);
    }

    TEST_METHOD (AFolderImageComingIntoView_MovesAheadOfTheOtherFolderImages)
    {
        BootQueue                  queue;
        std::vector<std::wstring>  order;
        bool                       isMoved = false;



        queue.TryAdd (MakeItem (L"C:\\A\\first.dsk", BootQueue::Urgency::Folder));
        queue.TryAdd (MakeItem (L"C:\\B\\later.dsk", BootQueue::Urgency::Folder));
        queue.TryAdd (MakeItem (L"C:\\A\\view.dsk",  BootQueue::Urgency::InView));

        isMoved = queue.TryAdd (MakeItem (L"c:\\b\\LATER.dsk", BootQueue::Urgency::InView));
        order   = TakeAll (queue);

        Assert::IsTrue   (isMoved);
        Assert::AreEqual (size_t (3), order.size());
        Assert::AreEqual (std::wstring (L"C:\\A\\view.dsk"),  order[0]);
        Assert::AreEqual (std::wstring (L"c:\\b\\LATER.dsk"), order[1]);
        Assert::AreEqual (std::wstring (L"C:\\A\\first.dsk"), order[2]);
    }

    TEST_METHOD (MoveToFront_PutsTheImageAheadOfAllButAConnectionsImage)
    {
        BootQueue                  queue;
        std::vector<std::wstring>  order;



        queue.TryAdd (MakeItem (L"C:\\A\\view.dsk",    BootQueue::Urgency::InView));
        queue.TryAdd (MakeItem (L"C:\\A\\folder.dsk",  BootQueue::Urgency::Folder));
        queue.TryAdd (MakeItem (L"C:\\B\\preview.dsk", BootQueue::Urgency::Folder));
        queue.TryAdd (MakeItem (L"C:\\B\\link.dsk",    BootQueue::Urgency::Connection));

        Assert::IsTrue  (queue.MoveToFront (L"c:\\b\\PREVIEW.dsk"));
        Assert::IsFalse (queue.MoveToFront (L"C:\\B\\link.dsk"));
        Assert::IsFalse (queue.MoveToFront (L"C:\\B\\gone.dsk"));

        order = TakeAll (queue);

        Assert::AreEqual (size_t (4), order.size());
        Assert::AreEqual (std::wstring (L"C:\\B\\link.dsk"),    order[0]);
        Assert::AreEqual (std::wstring (L"C:\\B\\preview.dsk"), order[1]);
        Assert::AreEqual (std::wstring (L"C:\\A\\view.dsk"),    order[2]);
        Assert::AreEqual (std::wstring (L"C:\\A\\folder.dsk"),  order[3]);
    }

    TEST_METHOD (AnImageAlreadyWaiting_IsNotAddedAgain)
    {
        BootQueue  queue;



        Assert::IsTrue   (queue.TryAdd (MakeItem (L"C:\\A\\one.dsk", BootQueue::Urgency::InView)));
        Assert::IsFalse  (queue.TryAdd (MakeItem (L"C:\\A\\ONE.dsk", BootQueue::Urgency::InView)));
        Assert::IsFalse  (queue.TryAdd (MakeItem (L"C:\\A\\one.dsk", BootQueue::Urgency::Folder)));
        Assert::AreEqual (size_t (1), queue.GetCount());
        Assert::IsTrue   (queue.Contains (L"c:\\a\\one.dsk"));
    }

    TEST_METHOD (Levels_GoSelectedActive_ThenSelected_ThenActiveTab_ThenTheRest)
    {
        BootQueue                  queue;
        FakeLevels                 levels;
        std::vector<std::wstring>  order;



        queue.TryAdd (MakeItem (L"C:\\B\\other.dsk",    BootQueue::Urgency::InView));
        queue.TryAdd (MakeItem (L"C:\\A\\tab.dsk",      BootQueue::Urgency::Folder));
        queue.TryAdd (MakeItem (L"C:\\B\\selected.dsk", BootQueue::Urgency::Folder));
        queue.TryAdd (MakeItem (L"C:\\A\\chosen.dsk",   BootQueue::Urgency::Folder));

        levels.selectedActive = L"C:\\A\\chosen.dsk";
        levels.selectedOthers = { L"C:\\B\\selected.dsk" };
        levels.activeFolder   = L"C:\\A";

        order = TakeAllByLevel (queue, levels);

        Assert::AreEqual (size_t (4), order.size());
        Assert::AreEqual (std::wstring (L"C:\\A\\chosen.dsk"),   order[0]);
        Assert::AreEqual (std::wstring (L"C:\\B\\selected.dsk"), order[1]);
        Assert::AreEqual (std::wstring (L"C:\\A\\tab.dsk"),      order[2]);
        Assert::AreEqual (std::wstring (L"C:\\B\\other.dsk"),    order[3]);
    }

    TEST_METHOD (AConnectionsImage_GoesAheadOfEveryLevel)
    {
        BootQueue                  queue;
        FakeLevels                 levels;
        std::vector<std::wstring>  order;



        queue.TryAdd (MakeItem (L"C:\\A\\chosen.dsk", BootQueue::Urgency::InView));
        queue.TryAdd (MakeItem (L"C:\\B\\link.dsk",   BootQueue::Urgency::Connection));

        levels.selectedActive = L"C:\\A\\chosen.dsk";

        order = TakeAllByLevel (queue, levels);

        Assert::AreEqual (size_t (2), order.size());
        Assert::AreEqual (std::wstring (L"C:\\B\\link.dsk"),   order[0]);
        Assert::AreEqual (std::wstring (L"C:\\A\\chosen.dsk"), order[1]);
    }

    TEST_METHOD (WithinALevel_InViewGoesFirst_ThenRank_ThenOrderAdded)
    {
        BootQueue                  queue;
        FakeLevels                 levels;
        std::vector<std::wstring>  order;



        queue.TryAdd (MakeItem (L"C:\\B\\one.dsk",  BootQueue::Urgency::Folder));
        queue.TryAdd (MakeItem (L"C:\\A\\two.dsk",  BootQueue::Urgency::Folder));
        queue.TryAdd (MakeItem (L"C:\\B\\view.dsk", BootQueue::Urgency::InView));
        queue.TryAdd (MakeItem (L"C:\\A\\four.dsk", BootQueue::Urgency::Folder));

        order = TakeAllByLevel (queue, levels);

        Assert::AreEqual (size_t (4), order.size());
        Assert::AreEqual (std::wstring (L"C:\\B\\view.dsk"), order[0]);
        Assert::AreEqual (std::wstring (L"C:\\A\\two.dsk"),  order[1]);
        Assert::AreEqual (std::wstring (L"C:\\A\\four.dsk"), order[2]);
        Assert::AreEqual (std::wstring (L"C:\\B\\one.dsk"),  order[3]);
    }

    TEST_METHOD (ATabSwitch_ReordersTheWaitingImages_AndRemovesNone)
    {
        BootQueue                  queue;
        FakeLevels                 levels;
        BootQueue::Item            item;
        std::vector<std::wstring>  order;
        size_t                     waiting = 0;



        queue.TryAdd (MakeItem (L"C:\\A\\first.dsk",  BootQueue::Urgency::InView));
        queue.TryAdd (MakeItem (L"C:\\A\\second.dsk", BootQueue::Urgency::Folder));
        queue.TryAdd (MakeItem (L"C:\\B\\third.dsk",  BootQueue::Urgency::Folder));
        queue.TryAdd (MakeItem (L"C:\\B\\fourth.dsk", BootQueue::Urgency::Folder));

        levels.activeFolder = L"C:\\A";
        queue.TryTakeNext (levels.MakeLevelFn(), RankAAheadOfB, item);

        //  B's tab becomes the active one: A's images drop behind B's.
        levels.activeFolder = L"C:\\B";
        waiting             = queue.GetCount();
        order               = TakeAllByLevel (queue, levels);

        Assert::AreEqual (std::wstring (L"C:\\A\\first.dsk"), item.path);
        Assert::AreEqual (size_t (3), waiting);
        Assert::AreEqual (size_t (3), order.size());
        Assert::AreEqual (std::wstring (L"C:\\B\\third.dsk"),  order[0]);
        Assert::AreEqual (std::wstring (L"C:\\B\\fourth.dsk"), order[1]);
        Assert::AreEqual (std::wstring (L"C:\\A\\second.dsk"), order[2]);
    }

    TEST_METHOD (ANewSelection_ReordersTheWaitingImages)
    {
        BootQueue                  queue;
        FakeLevels                 levels;
        BootQueue::Item            item;
        std::vector<std::wstring>  order;



        queue.TryAdd (MakeItem (L"C:\\A\\one.dsk",   BootQueue::Urgency::Folder));
        queue.TryAdd (MakeItem (L"C:\\A\\two.dsk",   BootQueue::Urgency::Folder));
        queue.TryAdd (MakeItem (L"C:\\A\\three.dsk", BootQueue::Urgency::Folder));

        levels.activeFolder   = L"C:\\A";
        levels.selectedActive = L"C:\\A\\two.dsk";
        queue.TryTakeNext (levels.MakeLevelFn(), RankAAheadOfB, item);

        levels.selectedActive = L"C:\\A\\three.dsk";
        order                 = TakeAllByLevel (queue, levels);

        Assert::AreEqual (std::wstring (L"C:\\A\\two.dsk"), item.path);
        Assert::AreEqual (size_t (2), order.size());
        Assert::AreEqual (std::wstring (L"C:\\A\\three.dsk"), order[0]);
        Assert::AreEqual (std::wstring (L"C:\\A\\one.dsk"),   order[1]);
    }

    TEST_METHOD (RemoveFolderImages_LeavesTheOthers)
    {
        BootQueue                  queue;
        std::vector<std::wstring>  order;
        size_t                     removed = 0;



        queue.TryAdd (MakeItem (L"C:\\A\\folder.dsk", BootQueue::Urgency::Folder));
        queue.TryAdd (MakeItem (L"C:\\A\\view.dsk",   BootQueue::Urgency::InView));
        queue.TryAdd (MakeItem (L"C:\\B\\folder.dsk", BootQueue::Urgency::Folder));

        removed = queue.RemoveFolderImages();
        order   = TakeAll (queue);

        Assert::AreEqual (size_t (2), removed);
        Assert::AreEqual (size_t (1), order.size());
        Assert::AreEqual (std::wstring (L"C:\\A\\view.dsk"), order[0]);
    }
};
