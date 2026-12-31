#include "Pch.h"

#include "Debugger/Reverse/KeyframeArena.h"
#include "Debugger/Reverse/KeyframeLayout.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  KeyframeArenaTests
//
//  The keyframe store's parts apart from the store: the layout math, and an
//  arena small enough to wrap and to drop its oldest group after a few
//  keyframes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (KeyframeArenaTests)
{
public:

    static constexpr size_t  kSlots      = 8;
    static constexpr size_t  kArenaBytes = 100;
    static constexpr size_t  kStateBytes = 64;


    //  Lists a keyframe at position and places packedBytes of it.
    static void AddKeyframe (KeyframeArena & arena, uint64_t position, bool isWhole, size_t packedBytes)
    {
        KeyframeInfo       info;
        std::vector<Byte>  packed (packedBytes, static_cast<Byte> (position));
        bool               isSideDropped = false;



        info.position   = position;
        info.cycle      = position * 10;
        info.stateBytes = kStateBytes;
        info.isWhole    = isWhole;

        (void) arena.List (info);
        AssertSucceeded (arena.PlaceNext (packed, {}, position, isSideDropped), L"PlaceNext");
    }


    //  In the least arena, a short group has room for more keyframes. With a
    //  longer one, the arena is larger, so that the group can end in it.
    TEST_METHOD (TheLeastArenaHasRoomForTheNewestGroupToEnd)
    {
        KeyframeSettings  settings;
        size_t            bound    = KeyframeLayout::GetPackedBound (kStateBytes);
        size_t            least    = KeyframeLayout::GetLeastArena  (settings, kStateBytes, 0);
        size_t            large    = KeyframeLayout::GetLeastArena  (settings, kStateBytes, least);



        Assert::IsTrue  (KeyframeLayout::HasGroupRoom (least, 6 * bound,     kStateBytes));
        Assert::IsFalse (KeyframeLayout::HasGroupRoom (least, 6 * bound + 1, kStateBytes));
        Assert::IsTrue  (KeyframeLayout::HasGroupRoom (large, least,         kStateBytes));
        Assert::IsFalse (KeyframeLayout::HasGroupRoom (large, least + 1,     kStateBytes));
    }


    //  A 3 MB memory card's state in the default budget.
    TEST_METHOD (AStateOfSeveralMegabytesFitsTheDefaultBudget)
    {
        constexpr size_t  kLargeState = 3500 * 1024;
        KeyframeSettings  settings;
        size_t            slots       = 0;
        size_t            bytes       = 0;



        KeyframeLayout::ComputeLayout (settings, kLargeState, 0, 0, KeyframeArena::GetEntryBytes(), slots, bytes);

        Assert::IsTrue (bytes <= settings.budgetBytes);
    }


    TEST_METHOD (ALayoutNeverGivesLessThanTheLeastArena)
    {
        KeyframeSettings  settings;
        size_t            slots = 0;
        size_t            bytes = 0;



        settings.budgetBytes = 1;

        KeyframeLayout::ComputeLayout (settings, kStateBytes, 0, 0, KeyframeArena::GetEntryBytes(), slots, bytes);

        Assert::AreEqual (KeyframeLayout::GetLeastArena (settings, kStateBytes, 0), bytes);
        Assert::AreEqual (2 * KeyframeLayout::GetGroupSlots (settings), slots, L"room for the newest group in half the table");
    }


    TEST_METHOD (AGroupEndsAtWholeEveryOnceItsDifferencesGrowByAWhole)
    {
        KeyframeSettings  settings;
        size_t            slots  = 100000;
        size_t            length = settings.wholeEvery;
        size_t            whole  = 20000;



        Assert::IsFalse (KeyframeLayout::IsGroupDone (settings, length - 1,            slots, 0, whole, whole), L"short of wholeEvery");
        Assert::IsFalse (KeyframeLayout::IsGroupDone (settings, length,                slots, 0, 0,     whole), L"differences that have not grown");
        Assert::IsFalse (KeyframeLayout::IsGroupDone (settings, length,                slots, 0, 10,    whole), L"growth that costs less than a whole");
        Assert::IsTrue  (KeyframeLayout::IsGroupDone (settings, length,                slots, 0, (whole + length - 1) / length, whole), L"growth that costs a whole");
        Assert::IsFalse (KeyframeLayout::IsGroupDone (settings, length,                slots, whole * 7, 0, whole), L"steady differences short of 8 whole snapshots");
        Assert::IsTrue  (KeyframeLayout::IsGroupDone (settings, length,                slots, whole * 8, 0, whole), L"steady differences that pack to 8 whole snapshots");
        Assert::IsTrue  (KeyframeLayout::IsGroupDone (settings, settings.longestGroup, slots, 0, 0,     whole), L"the longest group");
    }


    //  Differences that stay the same size leave the drift at zero; once they
    //  pack larger than the group's first ones, the drift is the difference.
    TEST_METHOD (TheDriftIsHowMuchLargerRecentDifferencesPack)
    {
        KeyframeArena  arena;



        arena.NoteGroupPacked (20000, true);

        for (int i = 0; i < 100; i++)
        {
            arena.NoteGroupPacked (150, false);
        }

        Assert::AreEqual<size_t> (0, arena.GetGroupDrift(), L"steady differences");

        for (int i = 0; i < 200; i++)
        {
            arena.NoteGroupPacked (650, false);
        }

        Assert::AreEqual (500.0, (double) arena.GetGroupDrift(), 2.0, L"grown by 500 bytes");

        arena.NoteGroupPacked (20000, true);
        Assert::AreEqual<size_t> (0, arena.GetGroupDrift(), L"a whole snapshot starts over");
    }


    TEST_METHOD (APlacedKeyframeIsFoundByPositionAndCycle)
    {
        KeyframeArena  arena;
        size_t         index = 0;



        AssertSucceeded (arena.Allocate (kSlots, kArenaBytes), L"Allocate");

        AddKeyframe (arena, 1, true,  20);
        AddKeyframe (arena, 2, false, 10);
        AddKeyframe (arena, 3, false, 10);

        Assert::AreEqual ((size_t) 3,  arena.GetCount());
        Assert::AreEqual ((size_t) 40, arena.GetStoredBytes());
        Assert::AreEqual ((size_t) 3,  arena.GetGroupLength());
        Assert::AreEqual ((size_t) 20, arena.GetGroupWhole());
        Assert::AreEqual ((size_t) 20, arena.GetGroupDiffs());

        Assert::IsTrue   (arena.TryFindByPosition (2, index));
        Assert::AreEqual ((size_t) 1, index);
        Assert::IsTrue   (arena.TryFindAtOrBefore (25, index), L"cycle 25 is after keyframe 2's cycle 20");
        Assert::AreEqual ((size_t) 1, index);
        Assert::IsFalse  (arena.TryFindByPosition (0, index), L"before every keyframe");
        Assert::AreEqual ((size_t) 0, arena.FindGroupStart (2));
        Assert::AreEqual ((Byte) 3, arena.GetPacked (2).data[0], L"each keyframe's bytes where it was placed");
    }


    TEST_METHOD (AFullArenaDropsItsOldestGroupAndWraps)
    {
        KeyframeArena               arena;
        std::vector<KeyframeDrop>   drops;



        AssertSucceeded (arena.Allocate (kSlots, kArenaBytes), L"Allocate");
        arena.SetDropCallback ([&] (KeyframeDrop drop) { drops.push_back (drop); });

        AddKeyframe (arena, 1, true,  40);
        AddKeyframe (arena, 2, false, 10);
        AddKeyframe (arena, 3, true,  40);

        // 90 of 100 bytes stored: the next 40 drop the first group.
        AddKeyframe (arena, 4, false, 40);

        Assert::AreEqual ((size_t) 2, arena.GetCount(), L"the oldest group went whole");
        Assert::AreEqual ((size_t) 2, drops.size());
        Assert::IsTrue   (drops[0] == KeyframeDrop::Oldest);
        Assert::AreEqual ((uint64_t) 3, arena.GetInfo (0).position);
        Assert::IsTrue   (arena.IsFull(), L"dropped for room");
        Assert::AreEqual ((Byte) 4, arena.GetPacked (1).data[0], L"the newest at the start of the arena");
    }


    TEST_METHOD (TheNewestGroupIsNeverDropped)
    {
        KeyframeArena  arena;



        AssertSucceeded (arena.Allocate (kSlots, kArenaBytes), L"Allocate");

        AddKeyframe (arena, 1, true,  40);
        AddKeyframe (arena, 2, false, 10);

        Assert::IsFalse  (arena.TryDropOldestGroup(), L"no whole keyframe follows it");
        Assert::AreEqual ((size_t) 2, arena.GetCount());
    }


    TEST_METHOD (DroppingTheNewestLeavesRoomAndRecountsTheGroup)
    {
        KeyframeArena  arena;



        AssertSucceeded (arena.Allocate (kSlots, kArenaBytes), L"Allocate");

        AddKeyframe (arena, 1, true,  20);
        AddKeyframe (arena, 2, false, 10);
        AddKeyframe (arena, 3, false, 10);

        Assert::IsTrue   (arena.DropNewerThan (true, 2));
        arena.RecountNewestGroup();

        Assert::AreEqual ((size_t) 2,  arena.GetCount());
        Assert::AreEqual ((size_t) 30, arena.GetStoredBytes());
        Assert::AreEqual ((size_t) 2,  arena.GetGroupLength());
        Assert::AreEqual ((size_t) 10, arena.GetGroupDiffs());
        Assert::IsFalse  (arena.DropNewerThan (true, 2), L"nothing past position 2");
    }


    TEST_METHOD (AnUnplacedKeyframeIsListedAndDroppedWithoutBytes)
    {
        KeyframeArena  arena;
        KeyframeInfo   info;



        AssertSucceeded (arena.Allocate (kSlots, kArenaBytes), L"Allocate");

        AddKeyframe (arena, 1, true, 20);

        info.position   = 2;
        info.stateBytes = kStateBytes;
        (void) arena.List (info);

        Assert::AreEqual ((size_t) 1, arena.GetUnplacedCount());
        Assert::AreEqual ((size_t) 1, arena.GetPlacedCount());

        arena.DropUnplaced();

        Assert::AreEqual ((size_t) 1,  arena.GetCount());
        Assert::AreEqual ((size_t) 20, arena.GetStoredBytes());
    }
};
