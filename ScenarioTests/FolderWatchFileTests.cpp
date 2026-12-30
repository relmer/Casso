#include "Pch.h"

#include "CassoExplorer/Model/FolderWatch.h"
#include "CassoExplorer/Model/FolderWatchPause.h"
#include "Seams/Win32FolderWatcher.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FolderWatchFileTests
//
//  Real watches on real folders, in the temporary folder. FolderWatchTests in
//  the unit suite has the rules, in memory.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FolderWatchFileTests)
{
public:

    //  Moving a folder to the Recycle Bin is a rename, which Windows fails
    //  while a folder inside it is watched.
    TEST_METHOD (AFolderWithAWatchedSubfolder_MovesOnlyDuringAPause)
    {
        std::filesystem::path  root     = std::filesystem::temp_directory_path() / std::format (L"CassoFolderWatch{}", ::GetCurrentProcessId());
        std::filesystem::path  from     = root / L"from";
        std::filesystem::path  to       = root / L"to";
        std::error_code        watched;
        std::error_code        paused;
        std::error_code        cleanup;
        Win32FolderWatcher     watcher;
        FolderWatch            watch (watcher);
        FolderWatchPause       pause;



        std::filesystem::create_directories (from / L"sub" / L"deep");
        watch.SetWatched ({ root.wstring(), from.wstring(), (from / L"sub").wstring(), (from / L"sub" / L"deep").wstring() });
        Assert::AreEqual ((size_t) 4, watch.GetWatched().size());

        std::filesystem::rename (from, to, watched);

        pause.Start ({ from.wstring() });
        std::filesystem::rename (from, to, paused);
        pause.Stop();

        watch.SetWatched ({});
        std::filesystem::remove_all (root, cleanup);

        Assert::IsTrue  ((bool) watched, L"Windows fails the move while the subfolders are watched");
        Assert::IsFalse ((bool) paused,  L"The move succeeds during the pause");
    }
};
