#include "Pch.h"
#include "CassoExplorer/Model/FolderChanges.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FolderChangesTests
//
//  What a run of changes in one folder comes to, entry by entry.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FolderChangesTests)
{
public:

    using Kind = FolderChange::Kind;



    static FolderChanges Merge (const std::vector<FolderChange> & changes)
    {
        FolderChanges  merged (L"c:\\disks");

        for (const FolderChange & change : changes)
        {
            merged.Merge (change);
        }

        return merged;
    }



    TEST_METHOD (AFileWrittenOften_IsOneEntry)
    {
        FolderChanges  merged = Merge ({ { Kind::Modified, L"a.log" }, { Kind::Modified, L"A.LOG" }, { Kind::Modified, L"a.log" } });

        Assert::AreEqual ((size_t) 1, merged.GetEntries().size());
        Assert::IsTrue   (merged.GetEntries()[0].isWrittenOnly);
        Assert::IsFalse  (merged.IsUnknown());
    }



    TEST_METHOD (AnAddedFileThatIsThenWritten_IsNotWrittenOnly)
    {
        FolderChanges  merged = Merge ({ { Kind::Added, L"new.dsk" }, { Kind::Modified, L"new.dsk" } });

        Assert::AreEqual ((size_t) 1, merged.GetEntries().size());
        Assert::IsFalse  (merged.GetEntries()[0].isWrittenOnly);
    }



    TEST_METHOD (AWrittenFileThatIsThenRemoved_IsNotWrittenOnly)
    {
        FolderChanges  merged = Merge ({ { Kind::Modified, L"old.dsk" }, { Kind::Removed, L"old.dsk" } });

        Assert::AreEqual ((size_t) 1, merged.GetEntries().size());
        Assert::IsFalse  (merged.GetEntries()[0].isWrittenOnly);
    }



    TEST_METHOD (ARename_IsBothNames)
    {
        FolderChanges  merged = Merge ({ { Kind::Renamed, L"new", L"old" } });

        Assert::AreEqual ((size_t) 2, merged.GetEntries().size());
        Assert::AreEqual (std::wstring (L"old"), merged.GetEntries()[0].name);
        Assert::IsTrue   (merged.GetEntries()[0].oldName.empty());
        Assert::AreEqual (std::wstring (L"new"), merged.GetEntries()[1].name);
        Assert::AreEqual (std::wstring (L"old"), merged.GetEntries()[1].oldName);
    }



    TEST_METHOD (TwoRenames_HaveTheFirstName)
    {
        FolderChanges  merged = Merge ({ { Kind::Renamed, L"b", L"a" }, { Kind::Renamed, L"c", L"b" } });

        Assert::AreEqual ((size_t) 3, merged.GetEntries().size());
        Assert::IsTrue   (merged.GetEntries()[1].oldName.empty(), L"b is gone");
        Assert::AreEqual (std::wstring (L"a"), merged.GetEntries()[2].oldName);
    }



    TEST_METHOD (ARenameOfCaseOnly_IsOneEntryWithTheNewCase)
    {
        FolderChanges  merged = Merge ({ { Kind::Renamed, L"GAMES", L"games" } });

        Assert::AreEqual ((size_t) 1, merged.GetEntries().size());
        Assert::AreEqual (std::wstring (L"GAMES"), merged.GetEntries()[0].name);
        Assert::AreEqual (std::wstring (L"games"), merged.GetEntries()[0].oldName);
    }



    TEST_METHOD (ANameUsedAgainAfterARename_IsANewFile)
    {
        FolderChanges  merged = Merge ({ { Kind::Renamed, L"b", L"a" }, { Kind::Removed, L"b" }, { Kind::Added, L"b" } });

        Assert::AreEqual ((size_t) 2, merged.GetEntries().size());
        Assert::IsTrue   (merged.GetEntries()[1].oldName.empty(), L"The new b was never a");
    }



    TEST_METHOD (AnUnknownChange_ReplacesTheRest)
    {
        FolderChanges  merged = Merge ({ { Kind::Added, L"a" }, {}, { Kind::Added, L"b" } });

        Assert::IsTrue (merged.IsUnknown());
        Assert::IsTrue (merged.GetEntries().empty());
    }



    TEST_METHOD (IsAffected_FindsAnEntryInAnyCase_AndIsTrueWhenUnknown)
    {
        FolderChanges  merged = Merge ({ { Kind::Modified, L"a.dsk" }, { Kind::Renamed, L"c.dsk", L"b.dsk" } });

        Assert::IsTrue  (merged.IsAffected (L"A.DSK"));
        Assert::IsTrue  (merged.IsAffected (L"b.dsk"));
        Assert::IsTrue  (merged.IsAffected (L"c.dsk"));
        Assert::IsFalse (merged.IsAffected (L"other.dsk"));

        merged.Merge (FolderChange());
        Assert::IsTrue  (merged.IsAffected (L"other.dsk"));
    }



    TEST_METHOD (TooManyEntries_AreUnknown)
    {
        FolderChanges  merged (L"c:\\disks");
        size_t         i      = 0;

        for (i = 0; i < FolderChanges::kMaxEntries; i++)
        {
            merged.Merge ({ Kind::Added, std::to_wstring (i) });
        }

        Assert::IsFalse  (merged.IsUnknown());
        Assert::AreEqual (FolderChanges::kMaxEntries, merged.GetEntries().size());

        merged.Merge ({ Kind::Added, L"one more" });
        Assert::IsTrue (merged.IsUnknown());
    }
};
