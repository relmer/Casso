#include "Pch.h"
#include "CassoExplorer/Model/HostPathMove.h"
#include "CassoExplorer/Model/TreeModel.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  HostPathMoveTests
//
//  Which paths and tree ids a rename changes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (HostPathMoveTests)
{
public:

    using Effect = HostPathMove::Effect;



    static void CheckPath (const HostPathMove & move, const wchar_t * path, Effect effect, const wchar_t * expected)
    {
        std::wstring  actual = path;

        Assert::IsTrue   (move.Apply (actual) == effect, path);
        Assert::AreEqual (std::wstring (expected), actual);
    }



    static void CheckId (const HostPathMove & move, const std::wstring & id, const std::wstring & expected)
    {
        std::wstring  actual = id;
        Effect        effect = TreeModel::MoveId (move, actual);

        Assert::IsTrue   (effect == ((id == expected) ? Effect::None : Effect::Moved), id.c_str());
        Assert::AreEqual (expected, actual);
    }



    TEST_METHOD (Apply_ChangesTheItemAndEverythingInIt)
    {
        HostPathMove  move (L"C:\\Disks", L"Old", L"Renamed");

        CheckPath (move, L"C:\\Disks\\Old",              Effect::Moved, L"C:\\Disks\\Renamed");
        CheckPath (move, L"C:\\Disks\\Old\\Sub\\a.dsk",  Effect::Moved, L"C:\\Disks\\Renamed\\Sub\\a.dsk");
        CheckPath (move, L"C:\\Disks",                   Effect::None,  L"C:\\Disks");
        CheckPath (move, L"C:\\Disks\\Older",            Effect::None,  L"C:\\Disks\\Older");
    }



    TEST_METHOD (Apply_MatchesInAnyCase_AndLeavesTheFolderAsItIs)
    {
        HostPathMove  move (L"c:\\disks", L"Old", L"New");

        CheckPath (move, L"C:\\Disks\\OLD\\Sub", Effect::Moved, L"C:\\Disks\\New\\Sub");
    }



    TEST_METHOD (Apply_ChangesTheStepsInsideAnImage)
    {
        HostPathMove  move (L"C:\\Disks", L"a.hdv", L"b.hdv");

        CheckPath (move, L"C:\\Disks\\a.hdv|#2.po", Effect::Moved, L"C:\\Disks\\b.hdv|#2.po");
    }



    TEST_METHOD (Apply_FindsWhatTheRenamedItemReplaced)
    {
        HostPathMove  move (L"C:\\Disks", L"Old", L"New");

        CheckPath (move, L"C:\\Disks\\New",      Effect::Replaced, L"C:\\Disks\\New");
        CheckPath (move, L"C:\\Disks\\New\\Sub", Effect::Replaced, L"C:\\Disks\\New\\Sub");
    }



    TEST_METHOD (Apply_ARenameOfTheCaseAloneReplacesNothing)
    {
        HostPathMove  move (L"C:\\Disks", L"games", L"Games");

        CheckPath (move, L"C:\\Disks\\games\\a", Effect::Moved, L"C:\\Disks\\Games\\a");
        CheckPath (move, L"C:\\Disks\\Games",    Effect::Moved, L"C:\\Disks\\Games");
    }



    TEST_METHOD (MoveId_ChangesEachKindOfIdWithAHostPath)
    {
        HostPathMove  move (L"C:\\Disks", L"Old", L"New");
        std::wstring  before = L"C:\\Disks\\Old\\a.hdv";
        std::wstring  after  = L"C:\\Disks\\New\\a.hdv";

        CheckId (move, TreeModel::MakeFolderId         (true,  L"C:\\Disks\\Old"),      TreeModel::MakeFolderId         (true,  L"C:\\Disks\\New"));
        CheckId (move, TreeModel::MakeFolderId         (false, L"C:\\Disks\\Old"),      TreeModel::MakeFolderId         (false, L"C:\\Disks\\New"));
        CheckId (move, TreeModel::MakeImageId          (true,  before),                 TreeModel::MakeImageId          (true,  after));
        CheckId (move, TreeModel::MakePartitionId      (true,  before),                 TreeModel::MakePartitionId      (true,  after));
        CheckId (move, TreeModel::MakePartitionGroupId (true,  before, (VolumeKind) 2), TreeModel::MakePartitionGroupId (true,  after, (VolumeKind) 2));
        CheckId (move, TreeModel::MakeDirectoryId      (true,  before, "SUB", 1),       TreeModel::MakeDirectoryId      (true,  after, "SUB", 1));
        CheckId (move, TreeModel::kCassoRootId,                                         TreeModel::kCassoRootId);
        CheckId (move, L"nav:C:\\Disks\\Old",                                           L"nav:C:\\Disks\\Old");
    }
};
