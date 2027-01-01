#include "Pch.h"

#include "CassoExplorer/Model/FolderWatch.h"
#include "Seams/Win32FolderWatcher.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Win32VolumeWatchTests
//
//  Local folders watched through their drive, on real folders in the temporary
//  folder. FolderChangeRouterTests and FolderChangesTests in the unit suite
//  have the rules, in memory.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Win32VolumeWatchTests)
{
public:

    static constexpr DWORD  kWaitMs = 5000;
    static constexpr DWORD  kStepMs = 20;

    //  Longer than the watch collects changes between two reads.
    static constexpr DWORD  kQuietMs = 300;



    //  A folder tree that is deleted when the test ends, however it ends.
    struct Scratch
    {
        std::filesystem::path  root;

        explicit Scratch (const wchar_t * name)
        {
            root = std::filesystem::canonical (std::filesystem::temp_directory_path()) / std::format (L"CassoVolumeWatch {} {}", name, ::GetCurrentProcessId());
            std::filesystem::create_directories (root / L"top" / L"middle" / L"leaf");
        }

        ~Scratch()
        {
            std::error_code  error;

            std::filesystem::remove_all (root, error);
        }
    };



    static std::wstring Lower (const std::filesystem::path & path)
    {
        std::wstring  text = path.wstring();

        std::transform (text.begin(), text.end(), text.begin(), towlower);

        return text;
    }



    //  Whether the folder's changes, collected until then, pass the test before
    //  the time runs out.
    static bool WaitFor (FolderWatch & watch, const std::filesystem::path & folder, const std::function<bool (const FolderChanges &)> & test)
    {
        ULONGLONG                   start = GetTickCount64();
        std::vector<FolderChanges>  changed;

        while (GetTickCount64() - start < kWaitMs)
        {
            watch.TakeChanged (changed);

            for (const FolderChanges & changes : changed)
            {
                if (changes.GetDirectory() == Lower (folder) && test (changes))
                {
                    return true;
                }
            }

            Sleep (kStepMs);
        }

        return false;
    }



    static bool HasEntry (const FolderChanges & changes, const wchar_t * name)
    {
        return std::any_of (changes.GetEntries().begin(), changes.GetEntries().end(), [name] (const FolderChanges::Entry & entry) { return entry.name == name; });
    }



    TEST_METHOD (AFolderAboveAWatchedOne_CanBeRenamedAndBack)
    {
        Scratch                scratch (L"rename");
        std::filesystem::path  top    = scratch.root / L"top";
        std::filesystem::path  leaf   = top / L"middle" / L"leaf";
        std::filesystem::path  other  = scratch.root / L"other";
        std::error_code        error;
        Win32FolderWatcher     watcher;
        FolderWatch            watch (watcher);

        watch.SetWatched ({ leaf.wstring(), (top / L"middle").wstring() });
        Assert::AreEqual ((size_t) 2, watch.GetWatched().size());
        Assert::IsFalse  (watcher.HasOpenHandle (Lower (leaf)), L"The folder is watched through its drive");

        std::filesystem::rename (top, other, error);
        Assert::IsFalse ((bool) error, L"Windows renames a folder above a watched one");
        Assert::IsTrue  (WaitFor (watch, leaf, [] (const FolderChanges & changes) { return changes.IsUnknown(); }), L"The rename is reported");

        std::filesystem::rename (other, top, error);
        Assert::IsFalse ((bool) error);
        Assert::IsTrue  (WaitFor (watch, leaf, [] (const FolderChanges & changes) { return changes.IsUnknown(); }), L"and so is the rename back");

        std::ofstream (leaf / L"after.txt") << "x";
        Assert::IsTrue (WaitFor (watch, leaf, [] (const FolderChanges & changes) { return HasEntry (changes, L"after.txt"); }), L"The folder is watched again under its first path");
    }



    TEST_METHOD (AFolderAboveAWatchedOne_CanBeDeleted)
    {
        Scratch                scratch (L"delete");
        std::filesystem::path  top  = scratch.root / L"top";
        std::filesystem::path  leaf = top / L"middle" / L"leaf";
        std::error_code        error;
        Win32FolderWatcher     watcher;
        FolderWatch            watch (watcher);

        watch.SetWatched ({ leaf.wstring() });
        std::filesystem::remove_all (top, error);

        Assert::IsFalse ((bool) error);
        Assert::IsFalse (std::filesystem::exists (top));
        Assert::IsTrue  (WaitFor (watch, leaf, [] (const FolderChanges & changes) { return changes.IsUnknown(); }));
    }



    TEST_METHOD (EachChangeSpecifiesItsFile)
    {
        Scratch                scratch (L"files");
        std::filesystem::path  leaf = scratch.root / L"top" / L"middle" / L"leaf";
        Win32FolderWatcher     watcher;
        FolderWatch            watch (watcher);

        watch.SetWatched ({ leaf.wstring() });

        std::ofstream (leaf / L"a.txt") << "x";
        Assert::IsTrue (WaitFor (watch, leaf, [] (const FolderChanges & changes) { return HasEntry (changes, L"a.txt"); }));

        std::filesystem::rename (leaf / L"a.txt", leaf / L"b.txt");
        Assert::IsTrue (WaitFor (watch, leaf, [] (const FolderChanges & changes)
        {
            return std::any_of (changes.GetEntries().begin(), changes.GetEntries().end(), [] (const FolderChanges::Entry & entry) { return entry.name == L"b.txt" && entry.oldName == L"a.txt"; });
        }), L"A rename has the old name and the new one");
    }



    //  Windows reports a folder by the name the program used for it.
    //  A read is waiting when each rename starts, so it ends at the first part of
    //  the rename.
    TEST_METHOD (ARenameByItself_IsOneChange)
    {
        Scratch                scratch (L"single");
        std::filesystem::path  folder  = scratch.root / L"top";
        Win32FolderWatcher     watcher;
        FolderWatch            watch (watcher);
        std::wstring           from    = L"middle";

        watch.SetWatched ({ folder.wstring() });

        for (const wchar_t * to : { L"first", L"second", L"third" })
        {
            std::error_code  error;

            Sleep (kQuietMs);
            std::filesystem::rename (folder / from, folder / to, error);
            Assert::IsFalse ((bool) error);

            Assert::IsTrue (WaitFor (watch, folder, [&] (const FolderChanges & changes)
            {
                return std::any_of (changes.GetEntries().begin(), changes.GetEntries().end(), [&] (const FolderChanges::Entry & entry) { return entry.name == to && entry.oldName == from; });
            }), to);

            from = to;
        }
    }



    TEST_METHOD (AChangeMadeThroughAShortPath_IsReported)
    {
        Scratch                scratch (L"short names");
        std::filesystem::path  leaf   = scratch.root / L"top" / L"middle" / L"leaf";
        std::wstring           path   (MAX_PATH, L'\0');
        DWORD                  length = 0;
        Win32FolderWatcher     watcher;
        FolderWatch            watch (watcher);

        length = GetShortPathNameW (leaf.c_str(), path.data(), (DWORD) path.size());
        path.resize (length);

        if (path.find (L'~') == std::wstring::npos)
        {
            Assert::Fail (L"8.3 names are off for this drive, so this test can't run");
        }

        watch.SetWatched ({ leaf.wstring() });
        std::ofstream (std::filesystem::path (path) / L"a.txt") << "x";

        Assert::IsTrue (WaitFor (watch, leaf, [] (const FolderChanges & changes) { return HasEntry (changes, L"a.txt"); }));
    }



    TEST_METHOD (TwoWindows_BothGetAChange)
    {
        Scratch                scratch (L"windows");
        std::filesystem::path  leaf = scratch.root / L"top" / L"middle" / L"leaf";
        Win32FolderWatcher     firstWatcher;
        Win32FolderWatcher     secondWatcher;
        FolderWatch            first  (firstWatcher);
        FolderWatch            second (secondWatcher);

        first.SetWatched  ({ leaf.wstring() });
        second.SetWatched ({ leaf.wstring() });
        std::ofstream (leaf / L"a.txt") << "x";

        Assert::IsTrue (WaitFor (first,  leaf, [] (const FolderChanges & changes) { return HasEntry (changes, L"a.txt"); }));
        Assert::IsTrue (WaitFor (second, leaf, [] (const FolderChanges & changes) { return HasEntry (changes, L"a.txt"); }));

        first.SetWatched ({});
        std::ofstream (leaf / L"b.txt") << "x";

        Assert::IsTrue (WaitFor (second, leaf, [] (const FolderChanges & changes) { return HasEntry (changes, L"b.txt"); }), L"One window's watch ends without the other's");
    }
};
