#include "Pch.h"
#include "Core/FolderChangeRouter.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChangeRouterTests
//
//  Which watched folders get a change made on a drive.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FolderChangeRouterTests)
{
public:

    using Action   = FolderChangeRouter::Action;
    using Kind     = FolderChange::Kind;
    using Delivery = FolderChangeRouter::Delivery;

    static constexpr uint64_t  kRoot  = 1;
    static constexpr uint64_t  kDisks = 2;
    static constexpr uint64_t  kGames = 3;



    static FolderChangeRouter MakeRouter()
    {
        FolderChangeRouter  router;

        router.Add (kRoot,  L"");
        router.Add (kDisks, L"Disks");
        router.Add (kGames, L"Disks\\Games");

        return router;
    }



    TEST_METHOD (AChange_GoesToTheFolderThatContainsTheFile)
    {
        std::vector<Delivery>  routed = MakeRouter().Route ({ { Action::Modified, L"disks\\GAMES\\a.dsk" } });

        Assert::AreEqual ((size_t) 1, routed.size());
        Assert::AreEqual (kGames, routed[0].id);
        Assert::AreEqual ((size_t) 1, routed[0].changes.size());
        Assert::IsTrue   (routed[0].changes[0].kind == Kind::Modified);
        Assert::AreEqual (std::wstring (L"a.dsk"), routed[0].changes[0].name);
    }



    TEST_METHOD (AChangeInTheRoot_GoesToTheRoot)
    {
        std::vector<Delivery>  routed = MakeRouter().Route ({ { Action::Added, L"a.dsk" } });

        Assert::AreEqual ((size_t) 1, routed.size());
        Assert::AreEqual (kRoot, routed[0].id);
        Assert::IsTrue   (routed[0].changes[0].kind == Kind::Added);
    }



    TEST_METHOD (ChangesInOtherFolders_AreDiscarded)
    {
        std::vector<Delivery>  routed = MakeRouter().Route ({ { Action::Added,    L"Windows\\Temp\\a.tmp" },
                                                              { Action::Modified, L"Disks\\Games\\Saved\\a.dsk" },
                                                              { Action::Removed,  L"Disks2\\a.dsk" },
                                                              { Action::Removed,  L"Disks\\Game\\a.dsk" } });

        Assert::IsTrue (routed.empty());
    }



    TEST_METHOD (TheSameFolderAddedTwice_GetsTheChangeTwice)
    {
        FolderChangeRouter     router = MakeRouter();
        std::vector<Delivery>  routed;

        router.Add (9, L"DISKS");
        routed = router.Route ({ { Action::Added, L"Disks\\a.dsk" } });

        Assert::AreEqual ((size_t) 2, routed.size());

        router.Remove (kDisks);
        routed = router.Route ({ { Action::Added, L"Disks\\a.dsk" } });

        Assert::AreEqual ((size_t) 1, routed.size());
        Assert::AreEqual ((uint64_t) 9, routed[0].id);
    }



    TEST_METHOD (ARename_IsOneChange)
    {
        std::vector<Delivery>  routed = MakeRouter().Route ({ { Action::RenamedFrom, L"Disks\\old.dsk" }, { Action::RenamedTo, L"Disks\\new.dsk" } });

        Assert::AreEqual ((size_t) 1, routed.size());
        Assert::AreEqual ((size_t) 1, routed[0].changes.size());
        Assert::IsTrue   (routed[0].changes[0].kind == Kind::Renamed);
        Assert::AreEqual (std::wstring (L"old.dsk"), routed[0].changes[0].oldName);
        Assert::AreEqual (std::wstring (L"new.dsk"), routed[0].changes[0].name);
    }



    TEST_METHOD (HalfARename_IsARemovalOrAnAddition)
    {
        std::vector<Delivery>  from = MakeRouter().Route ({ { Action::RenamedFrom, L"Disks\\old.dsk" } });
        std::vector<Delivery>  to   = MakeRouter().Route ({ { Action::RenamedTo,   L"Disks\\new.dsk" } });

        Assert::AreEqual ((size_t) 1, from.size());
        Assert::IsTrue   (from[0].changes[0].kind == Kind::Removed);
        Assert::AreEqual ((size_t) 1, to.size());
        Assert::IsTrue   (to[0].changes[0].kind == Kind::Added);
    }



    TEST_METHOD (AWatchedFolderRenamed_IsARenameInItsParentAndUnknownBelow)
    {
        std::vector<Delivery>  routed = MakeRouter().Route ({ { Action::RenamedFrom, L"Disks" }, { Action::RenamedTo, L"Disks2" } });

        Assert::AreEqual ((size_t) 3, routed.size());
        Assert::AreEqual (kRoot, routed[0].id);
        Assert::IsTrue   (routed[0].changes[0].kind == Kind::Renamed);
        Assert::IsTrue   (routed[1].changes[0].kind == Kind::Unknown, L"The folder itself");
        Assert::IsTrue   (routed[2].changes[0].kind == Kind::Unknown, L"and the one inside it");
    }



    TEST_METHOD (AFolderRenamedBack_IsUnknownAgain)
    {
        std::vector<Delivery>  routed = MakeRouter().Route ({ { Action::RenamedFrom, L"Disks2" }, { Action::RenamedTo, L"Disks" } });

        Assert::AreEqual ((size_t) 3, routed.size());
        Assert::IsTrue   (routed[2].changes[0].kind == Kind::Unknown);
    }



    TEST_METHOD (AnUnwatchedFolderAboveAWatchedOne_MakesItUnknown)
    {
        FolderChangeRouter     router;
        std::vector<Delivery>  routed;

        router.Add (kGames, L"Disks\\Apple\\Games");
        routed = router.Route ({ { Action::Removed, L"Disks" }, { Action::Added, L"Disks\\Apple\\Games\\a.dsk" } });

        Assert::AreEqual ((size_t) 1, routed.size());
        Assert::AreEqual ((size_t) 1, routed[0].changes.size(), L"A later change adds nothing to an unknown one");
        Assert::IsTrue   (routed[0].changes[0].kind == Kind::Unknown);
    }



    TEST_METHOD (AWrittenFolder_IsOnlyAChangeInItsParent)
    {
        std::vector<Delivery>  routed = MakeRouter().Route ({ { Action::Modified, L"Disks\\Games" } });

        Assert::AreEqual ((size_t) 1, routed.size());
        Assert::AreEqual (kDisks, routed[0].id);
    }



    TEST_METHOD (LostChanges_AreUnknownInEveryFolder)
    {
        std::vector<Delivery>  routed = MakeRouter().RouteUnknown();

        Assert::AreEqual ((size_t) 3, routed.size());

        for (const Delivery & delivery : routed)
        {
            Assert::AreEqual ((size_t) 1, delivery.changes.size());
            Assert::IsTrue   (delivery.changes[0].kind == Kind::Unknown);
        }
    }
};
