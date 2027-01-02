#include "Pch.h"
#include "../EhmTestHelper.h"
#include "FakeFolderWatcher.h"
#include "CassoExplorer/Model/FolderWatch.h"
#include "CassoExplorer/Model/FolderWatchPause.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FolderWatchTests
//
//  Which folders are watched as the browser moves around, and what a burst of
//  changes under one of them comes back as.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FolderWatchTests)
{
public:

    static constexpr const wchar_t *  kDisks = L"C:\\Disks";
    static constexpr const wchar_t *  kGames = L"C:\\Games";
    static constexpr const wchar_t *  kDocs  = L"C:\\Docs";



    TEST_METHOD (WatchesWhatItIsGiven)
    {
        FakeFolderWatcher  watcher;
        FolderWatch       watch (watcher);

        watch.SetWatched ({ kDisks, kGames });

        Assert::AreEqual ((size_t) 2, watcher.watched.size());
        Assert::AreEqual ((size_t) 2, watch.GetWatched().size());
    }



    TEST_METHOD (AnUnchangedListCostsNothing)
    {
        FakeFolderWatcher  watcher;
        FolderWatch       watch (watcher);

        watch.SetWatched ({ kDisks, kGames });
        watcher.watched.clear();
        watcher.unwatched.clear();

        watch.SetWatched ({ kDisks, kGames });

        Assert::IsTrue (watcher.watched.empty(),   L"Nothing is watched a second time");
        Assert::IsTrue (watcher.unwatched.empty(), L"and nothing is dropped");
    }



    TEST_METHOD (OnlyTheDifferenceIsWatchedAndDropped)
    {
        FakeFolderWatcher  watcher;
        FolderWatch       watch (watcher);

        watch.SetWatched ({ kDisks, kGames });
        watcher.watched.clear();
        watcher.unwatched.clear();

        //  The tree closes one folder and opens another.
        watch.SetWatched ({ kDisks, kDocs });

        Assert::AreEqual ((size_t) 1, watcher.watched.size());
        Assert::AreEqual ((size_t) 1, watcher.unwatched.size());
        Assert::AreEqual ((size_t) 2, watch.GetWatched().size());
    }



    TEST_METHOD (TheSameFolderSpeltDifferentlyIsOneWatch)
    {
        FakeFolderWatcher  watcher;
        FolderWatch       watch (watcher);

        watch.SetWatched ({ L"C:\\Disks", L"c:\\disks\\", L"C:\\DISKS" });

        Assert::AreEqual ((size_t) 1, watcher.watched.size());
    }



    TEST_METHOD (ABurstUnderOneFolderComesBackOnce)
    {
        FakeFolderWatcher          watcher;
        FolderWatch                watch (watcher);
        std::vector<FolderChanges>  changed;
        int                         i       = 0;

        watch.SetWatched ({ kDisks });

        for (i = 0; i < 100; i++)
        {
            watcher.Fire (watcher.watched[0]);
        }

        Assert::IsTrue   (watch.TakeChanged (changed));
        Assert::AreEqual ((size_t) 1, changed.size(), L"A hundred changes are one folder to re-read");
    }



    TEST_METHOD (TakingTheChangesClearsThem)
    {
        FakeFolderWatcher          watcher;
        FolderWatch                watch (watcher);
        std::vector<FolderChanges>  changed;

        watch.SetWatched ({ kDisks });
        watcher.Fire (watcher.watched[0]);

        Assert::IsTrue  (watch.TakeChanged (changed));
        Assert::IsFalse (watch.TakeChanged (changed), L"and nothing is reported twice");
        Assert::IsTrue  (changed.empty());
    }



    TEST_METHOD (AChangeWakesTheOwner)
    {
        FakeFolderWatcher  watcher;
        FolderWatch       watch (watcher);
        int               woken = 0;

        watch.SetOnChanged ([&] () { woken++; });
        watch.SetWatched ({ kDisks });
        watcher.Fire (watcher.watched[0]);

        Assert::AreEqual (1, woken);
    }



    TEST_METHOD (AFolderThatCannotBeWatchedIsTriedAgain)
    {
        FakeFolderWatcher  watcher;
        FolderWatch       watch (watcher);

        watcher.failWatch = true;
        watch.SetWatched ({ kDisks });

        Assert::IsTrue (watch.GetWatched().empty(), L"An unwatchable folder is not recorded");

        //  The share comes back.
        watcher.failWatch = false;
        watch.SetWatched ({ kDisks });

        Assert::AreEqual ((size_t) 1, watch.GetWatched().size());
    }



    TEST_METHOD (EverythingIsDroppedOnTheWayOut)
    {
        FakeFolderWatcher  watcher;

        {
            FolderWatch  watch (watcher);

            watch.SetWatched ({ kDisks, kGames });
        }

        Assert::AreEqual ((size_t) 2, watcher.unwatched.size(), L"Both watches are given up");
        Assert::IsTrue   (watcher.callbacks.empty());
    }



    //  Windows doesn't move a folder while one inside it is watched, in any
    //  window.
    TEST_METHOD (APauseClosesTheWatchesInsideTheFolder_InEveryWindow)
    {
        FakeFolderWatcher  first;
        FakeFolderWatcher  second;
        FolderWatch        firstWatch  (first);
        FolderWatch        secondWatch (second);
        FolderWatchPause   pause;

        firstWatch.SetWatched  ({ kDisks, L"C:\\Disks\\Sub", L"C:\\Disks\\Sub\\Deep", L"C:\\Disks\\Subway" });
        secondWatch.SetWatched ({ L"C:\\Disks\\Sub\\Deep", kGames });

        pause.Start ({ L"C:\\DISKS\\sub\\" });

        Assert::AreEqual ((size_t) 2, first.watched.size(),  L"The parent and a folder whose name only starts the same are watched");
        Assert::AreEqual ((size_t) 1, second.watched.size(), L"The other window's watch is closed too");

        //  The tree is read again while the delete's prompt is open.
        firstWatch.SetWatched ({ kDisks, L"C:\\Disks\\Sub", L"C:\\Disks\\Sub\\Deep" });
        Assert::AreEqual ((size_t) 1, first.watched.size(), L"A paused folder isn't watched again");

        pause.Stop();

        Assert::AreEqual ((size_t) 3, first.watched.size());
        Assert::AreEqual ((size_t) 2, second.watched.size());
    }



    TEST_METHOD (EndingAPauseReportsThePausedFoldersOnce)
    {
        FakeFolderWatcher          watcher;
        FolderWatch                watch (watcher);
        std::vector<FolderChanges>  changed;

        watch.SetWatched ({ kDisks, kGames });

        {
            FolderWatchPause  pause;

            pause.Start ({ kDisks });
            Assert::IsFalse (watch.TakeChanged (changed));
        }

        Assert::IsTrue   (watch.TakeChanged (changed), L"A change made during the pause isn't lost");
        Assert::AreEqual ((size_t) 1, changed.size());
        Assert::AreEqual (std::wstring (L"c:\\disks"), changed[0].GetDirectory());
        Assert::IsTrue   (changed[0].IsUnknown(), L"Nothing reported what changed meanwhile");
    }



    TEST_METHOD (ChangesComeBackByEntry)
    {
        FakeFolderWatcher           watcher;
        FolderWatch                 watch (watcher);
        std::vector<FolderChanges>  changed;

        watch.SetWatched ({ kDisks });
        watcher.Fire (watcher.watched[0], { { FolderChange::Kind::Added, L"a.dsk" } });
        watcher.Fire (watcher.watched[0], { { FolderChange::Kind::Modified, L"a.dsk" }, { FolderChange::Kind::Modified, L"b.dsk" } });

        Assert::IsTrue   (watch.TakeChanged (changed));
        Assert::AreEqual ((size_t) 1, changed.size());
        Assert::IsFalse  (changed[0].IsUnknown());
        Assert::AreEqual ((size_t) 2, changed[0].GetEntries().size());
    }



    //  A folder watched through its drive can be moved, and its changes are
    //  reported during the move.
    TEST_METHOD (APause_LeavesAWatchThatBlocksNothing)
    {
        FakeFolderWatcher           watcher;
        FolderWatch                 watch (watcher);
        FolderWatchPause            pause;
        std::vector<FolderChanges>  changed;

        watcher.hasOpenHandle = false;
        watch.SetWatched ({ kDisks });

        pause.Start ({ kDisks });
        Assert::AreEqual ((size_t) 1, watcher.watched.size());

        watch.SetWatched ({ kDisks, L"C:\\Disks\\Sub" });
        Assert::AreEqual ((size_t) 1, watcher.watched.size(), L"A new watch can open its folder, so it waits");

        pause.Stop();
        Assert::AreEqual ((size_t) 2, watcher.watched.size());
        Assert::IsTrue   (watch.TakeChanged (changed));
        Assert::AreEqual ((size_t) 1, changed.size(), L"Only the folder that waited is read again");
    }



    TEST_METHOD (OverlappingPausesEndWithTheLast)
    {
        FakeFolderWatcher  watcher;
        FolderWatch        watch (watcher);
        FolderWatchPause   first;
        FolderWatchPause   second;

        watch.SetWatched ({ kDisks });

        first.Start  ({ kDisks });
        second.Start ({ kDisks });
        first.Stop();
        Assert::IsTrue (watcher.watched.empty());

        second.Stop();
        Assert::AreEqual ((size_t) 1, watcher.watched.size());
    }
};
