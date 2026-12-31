#include "Pch.h"

#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/FakeImageWatcher.h"
#include "CassoExplorer/InspectorWindowSet.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Ui/DiskInspector/IDiskInspectorHost.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorWindowSetTests
//
//  Casso Explorer's inspector windows (FR-073 to FR-075, FR-078, FR-080):
//  one window per image, a second open bringing it to the front, a window
//  for each of several images, a changed file read again once its changes
//  settle, a file the window saved itself not read again, the note for a
//  file that is gone, a window's state saved as it closes, every window
//  closed with the app, and the theme the windows get. "Compare disk images"
//  (FR-117): one window for the two images, and an open window of the first
//  image used for the comparison.
//
////////////////////////////////////////////////////////////////////////////////





//  What the set did to one window.
struct FakeInspectorWindowLog
{
    int                     created      = 0;
    int                     fronted      = 0;
    int                     walkthroughs = 0;
    int                     shown        = 0;
    int                     frames       = 0;
    int                     reloads      = 0;
    int                     goneNotes    = 0;
    int                     exitPrompts  = 0;
    int                     closes       = 0;
    int                     destroyed    = 0;
    int                     maximized    = 0;
    bool                    isExitOk     = true;
    vector<std::wstring>    compared;
    const DxuiTheme       * theme        = nullptr;
    IDiskInspectorHost    * host         = nullptr;
    bool                    isPositioned = false;
    std::function<void()>   onExitPrompt;               // runs while the exit prompt is open
};


class FakeInspectorWindow : public InspectorWindowSet::Window
{
public:
    explicit FakeInspectorWindow (FakeInspectorWindowLog & log) : m_log (log) {}
    ~FakeInspectorWindow() override { m_log.destroyed++; }

    HRESULT  Create (HINSTANCE, HWND, const DxuiTheme * theme, IDiskInspectorHost * host) override { m_log.created++; m_log.theme = theme; m_log.host = host; return S_OK; }
    void     Front() override { m_log.fronted++; }
    void     ApplyPrefs (const DiskInspectorPrefs &, bool isPositioned) override { m_log.isPositioned = isPositioned; }
    void     GetPrefs (DiskInspectorPrefs & inOut) const override { inOut.x = kSavedX; }
    void     OpenWalkthrough() override { m_log.walkthroughs++; }
    HRESULT  ShowDisk() override { m_log.shown++; return S_OK; }
    HRESULT  RenderFrame() override { m_log.frames++; return S_OK; }
    void     ReloadDisk() override { m_log.reloads++; }
    void     NoteFileGone() override { m_log.goneNotes++; }
    void     CompareWith (const std::wstring & pathB) override { m_log.compared.push_back (pathB); }
    void     ChangeTheme (const DxuiTheme * theme) override { m_log.theme = theme; }
    HWND     GetHwnd() const override { return nullptr; }
    bool     ConfirmExit() override { m_log.exitPrompts++; if (m_log.onExitPrompt) { m_log.onExitPrompt(); } return m_log.isExitOk; }
    void     Close() override { m_log.closes++; }
    void     Maximize() override { m_log.maximized++; }

    static constexpr int  kSavedX = 321;

private:
    FakeInspectorWindowLog  & m_log;
};





TEST_CLASS (InspectorWindowSetTests)
{
public:

    static constexpr const wchar_t *  kMist    = L"C:\\Disks\\mist.dsk";
    static constexpr const wchar_t *  kBandits = L"C:\\Disks\\Bandits.woz";
    static constexpr const wchar_t *  kGame    = L"C:\\Games\\Game.nib";



    //  A set whose windows log to `logs`, in the order they were made, on a
    //  clock the test sets and with the files in `missing` gone.
    struct Rig
    {
        FakeImageWatcher                                 watcher;
        DiskInspectorPrefs                               prefs;
        vector<std::unique_ptr<FakeInspectorWindowLog>>  logs;
        vector<std::unique_ptr<FakeInspectorWindowLog>>  blockLogs;
        vector<std::wstring>                             blockPaths;
        ULONGLONG                                        nowMs      = 1000;
        std::set<std::wstring>                           missing;
        bool                                             isOptedOut = false;
        FakeDiskFileIo                                   fileIo;
        std::unique_ptr<InspectorWindowSet>              set;
        DxuiDarkTheme                                    dark;

        Rig()
        {
            InspectorWindowSet::Seams  seams;

            seams.makeWindow = [this] ()
            {
                logs.push_back (std::make_unique<FakeInspectorWindowLog>());
                return std::unique_ptr<InspectorWindowSet::Window> (std::make_unique<FakeInspectorWindow> (*logs.back()));
            };
            seams.makeBlockWindow = [this] (const std::wstring & path)
            {
                blockPaths.push_back (path);
                blockLogs.push_back (std::make_unique<FakeInspectorWindowLog>());
                return std::unique_ptr<InspectorWindowSet::Window> (std::make_unique<FakeInspectorWindow> (*blockLogs.back()));
            };
            seams.fileExists = [this] (const std::wstring & path) { return missing.count (path) == 0; };
            seams.nowMs      = [this] () { return nowMs; };
            seams.fileIo     = &fileIo;

            seams.areWalkthroughsOff = [this] () { return isOptedOut; };

            set = std::make_unique<InspectorWindowSet> (watcher, prefs, std::move (seams));
        }

        HRESULT  Open (const wchar_t * path) { return set->Open (nullptr, nullptr, path, dark); }
    };



    TEST_METHOD (AnImageOfBlocksOpensInBlockModeWithNoWalkthrough)
    {
        constexpr size_t  k800KBytes = 819200;

        Rig           rig;
        std::string   path = "C:\\Disks\\Big.hdv";



        rig.fileIo.files[path]  = vector<Byte> (k800KBytes);
        rig.fileIo.stamps[path] = { k800KBytes, 1 };

        Assert::AreEqual (S_OK, rig.Open (L"C:\\Disks\\Big.hdv"));
        Assert::AreEqual (S_OK, rig.Open (kMist));

        Assert::AreEqual ((size_t) 1, rig.blockPaths.size());
        Assert::AreEqual (std::wstring (L"C:\\Disks\\Big.hdv"), rig.blockPaths[0]);
        Assert::AreEqual (0, rig.blockLogs[0]->walkthroughs);
        Assert::AreEqual ((size_t) 1, rig.logs.size(), L"the 140K image opens in the track inspector");
    }


    TEST_METHOD (OnlyTheFirstWindowOpenTakesTheSavedPosition)
    {
        Rig  rig;



        Assert::AreEqual (S_OK, rig.Open (kMist));
        Assert::AreEqual (S_OK, rig.Open (kBandits));

        Assert::IsTrue  (rig.logs[0]->isPositioned, L"the first window is placed where the last one closed");
        Assert::IsFalse (rig.logs[1]->isPositioned, L"the second is placed by Windows");
    }



    TEST_METHOD (OpeningAnImageAgainFrontsItsWindow)
    {
        Rig  rig;



        Assert::AreEqual (S_OK, rig.Open (kMist));
        Assert::AreEqual (S_OK, rig.Open (L"c:\\disks\\MIST.DSK"));

        Assert::AreEqual ((size_t) 1, rig.set->GetCount());
        Assert::AreEqual ((size_t) 1, rig.logs.size());
        Assert::AreEqual (1, rig.logs[0]->shown);
        Assert::AreEqual (1, rig.logs[0]->fronted, L"the second open fronts the window, matched without regard to case");
    }



    TEST_METHOD (ComparingTwoImagesOpensOneWindowOnTheFirst)
    {
        Rig  rig;



        Assert::AreEqual (S_OK, rig.set->Compare (nullptr, nullptr, kBandits, kMist, rig.dark));

        Assert::AreEqual ((size_t) 1, rig.set->GetCount(), L"B has no window");
        Assert::AreEqual (1, rig.logs[0]->shown);
        Assert::AreEqual ((size_t) 1, rig.logs[0]->compared.size());
        Assert::AreEqual (std::wstring (kMist), rig.logs[0]->compared[0]);
    }



    TEST_METHOD (ABlockWindowOpenedForAComparisonIsMaximizedAndItsPlacementNotSaved)
    {
        constexpr size_t  k800KBytes = 819200;

        Rig           rig;
        std::string   pathA = "C:\\Disks\\A.hdv";
        std::string   pathC = "C:\\Disks\\C.hdv";



        for (const std::string & path : { pathA, pathC })
        {
            rig.fileIo.files[path]  = vector<Byte> (k800KBytes);
            rig.fileIo.stamps[path] = { k800KBytes, 1 };
        }

        Assert::AreEqual (S_OK, rig.set->Compare (nullptr, nullptr, L"C:\\Disks\\A.hdv", L"C:\\Disks\\B.hdv", rig.dark));
        Assert::AreEqual (1, rig.blockLogs[0]->maximized, L"the comparison opens maximized");

        rig.blockLogs[0]->host->OnInspectorClosed();
        Assert::AreEqual (0, rig.prefs.x, L"its placement isn't saved for the windows that aren't comparisons");

        Assert::AreEqual (S_OK, rig.Open (L"C:\\Disks\\C.hdv"));
        Assert::AreEqual (0, rig.blockLogs[1]->maximized, L"a window opened for one image isn't maximized");

        rig.blockLogs[1]->host->OnInspectorClosed();
        Assert::AreEqual (FakeInspectorWindow::kSavedX, rig.prefs.x, L"its placement is saved");
    }



    TEST_METHOD (ComparingFromAnOpenImageUsesItsWindow)
    {
        Rig  rig;



        Assert::AreEqual (S_OK, rig.Open (kMist));
        Assert::AreEqual (S_OK, rig.Open (kGame));
        Assert::AreEqual (S_OK, rig.set->Compare (nullptr, nullptr, kMist, kGame, rig.dark));

        Assert::AreEqual ((size_t) 2, rig.set->GetCount(), L"no window is added");
        Assert::AreEqual (1, rig.logs[0]->fronted);
        Assert::AreEqual ((size_t) 1, rig.logs[0]->compared.size());
        Assert::AreEqual (std::wstring (kGame), rig.logs[0]->compared[0]);
        Assert::IsTrue   (rig.logs[1]->compared.empty(), L"B's window is not changed");
    }



    TEST_METHOD (SeveralImagesOpenAWindowEach)
    {
        Rig  rig;



        Assert::AreEqual (S_OK, rig.Open (kMist));
        Assert::AreEqual (S_OK, rig.Open (kBandits));
        Assert::AreEqual (S_OK, rig.Open (kGame));

        Assert::AreEqual ((size_t) 3, rig.set->GetCount());
        Assert::AreEqual (0, rig.logs[0]->fronted);
    }



    TEST_METHOD (AFolderIsWatchedOnceWhileAnyOfItsFilesHasAWindow)
    {
        Rig  rig;



        Assert::AreEqual (S_OK, rig.Open (kMist));
        Assert::AreEqual (S_OK, rig.Open (kBandits));
        Assert::AreEqual ((size_t) 1, rig.watcher.watched.size());

        rig.logs[0]->host->OnInspectorClosed();
        rig.set->Tick();
        Assert::AreEqual ((size_t) 0, rig.watcher.unwatched.size(), L"Bandits.woz has a window open");

        rig.logs[1]->host->OnInspectorClosed();
        rig.set->Tick();
        Assert::AreEqual ((size_t) 1, rig.watcher.unwatched.size());
    }



    TEST_METHOD (AChangedFileIsReadAgainOnceItsChangesSettle)
    {
        Rig  rig;



        Assert::AreEqual (S_OK, rig.Open (kMist));

        rig.set->NoteChange ("C:\\Disks\\mist.dsk");
        rig.set->Tick();
        rig.nowMs += InspectorWindowSet::kSettleMs / 2;
        rig.set->NoteChange ("C:\\Disks\\MIST.DSK");
        rig.set->Tick();
        rig.nowMs += InspectorWindowSet::kSettleMs / 2;
        rig.set->Tick();
        Assert::AreEqual (0, rig.logs[0]->reloads, L"each change restarts the wait");

        rig.nowMs += InspectorWindowSet::kSettleMs;
        rig.set->Tick();
        rig.set->Tick();
        Assert::AreEqual (1, rig.logs[0]->reloads, L"a burst of changes is read once");
        Assert::AreEqual (0, rig.logs[0]->goneNotes);
    }



    TEST_METHOD (AFileAsTheWindowReadItIsNotReadAgain)
    {
        Rig          rig;
        std::string  path = "C:\\Disks\\mist.dsk";



        rig.fileIo.files[path]  = vector<Byte> (NibbleFormat::kImageByteSize, 0x11);
        rig.fileIo.stamps[path] = FileStamp { NibbleFormat::kImageByteSize, 1 };

        Assert::AreEqual (S_OK, rig.Open (kMist));
        (void) rig.logs[0]->host->PostInspectorRequest ({ InspectorRequestKind::CopyDisk, 0, 0, {}, -1 });

        rig.set->NoteChange (path);
        rig.set->Tick();
        rig.nowMs += InspectorWindowSet::kSettleMs;
        rig.set->Tick();
        Assert::AreEqual (0, rig.logs[0]->reloads, L"the file has the size and time of the window's read");

        rig.fileIo.stamps[path].modifiedUnix = 7;
        rig.set->NoteChange (path);
        rig.set->Tick();
        rig.nowMs += InspectorWindowSet::kSettleMs;
        rig.set->Tick();
        Assert::AreEqual (1, rig.logs[0]->reloads, L"a change from outside the window is read");
    }



    TEST_METHOD (AChangeToAnotherFileInTheFolderIsNotRead)
    {
        Rig  rig;



        Assert::AreEqual (S_OK, rig.Open (kMist));

        rig.set->NoteChange ("C:\\Disks\\mist.dsk.tmp");
        rig.set->Tick();
        rig.nowMs += InspectorWindowSet::kSettleMs * 2;
        rig.set->Tick();

        Assert::AreEqual (0, rig.logs[0]->reloads);
    }



    TEST_METHOD (AFileThatIsGoneKeepsItsAnalysisWithANote)
    {
        Rig  rig;



        Assert::AreEqual (S_OK, rig.Open (kMist));

        rig.missing.insert (kMist);
        rig.set->NoteChange ("C:\\Disks\\mist.dsk");
        rig.set->Tick();
        rig.nowMs += InspectorWindowSet::kSettleMs;
        rig.set->Tick();

        Assert::AreEqual (1, rig.logs[0]->goneNotes);
        Assert::AreEqual (0, rig.logs[0]->reloads);
        Assert::AreEqual ((size_t) 1, rig.set->GetCount(), L"the window stays open");
    }



    TEST_METHOD (AClosedWindowSavesItsStateAndIsReleased)
    {
        Rig  rig;



        Assert::AreEqual (S_OK, rig.Open (kMist));

        rig.logs[0]->host->OnInspectorClosed();
        Assert::AreEqual (FakeInspectorWindow::kSavedX, rig.prefs.x);

        rig.set->Tick();
        Assert::AreEqual ((size_t) 0, rig.set->GetCount());

        Assert::AreEqual (S_OK, rig.Open (kMist));
        Assert::AreEqual ((size_t) 2, rig.logs.size(), L"a closed window is opened again, not fronted");
    }



    TEST_METHOD (AClosedWindowIsNoLongerDrawnAndIsFreed)
    {
        Rig  rig;



        Assert::AreEqual (S_OK, rig.Open (kMist));
        Assert::AreEqual (S_OK, rig.Open (kGame));
        Assert::IsTrue (rig.set->IsTimerRunning());

        rig.logs[0]->host->OnInspectorClosed();
        rig.set->Tick();
        rig.set->Tick();

        Assert::AreEqual (0, rig.logs[0]->frames, L"a closed window isn't drawn");
        Assert::AreEqual (1, rig.logs[0]->destroyed, L"a closed window is freed");
        Assert::AreEqual (2, rig.logs[1]->frames);
        Assert::IsTrue (rig.set->IsTimerRunning(), L"the timer runs while a window is open");

        rig.logs[1]->host->OnInspectorClosed();
        rig.set->Tick();

        Assert::AreEqual (1, rig.logs[1]->destroyed);
        Assert::IsFalse (rig.set->IsTimerRunning(), L"the timer stops with no window open");
    }



    TEST_METHOD (EveryWindowClosesWithTheApp)
    {
        Rig  rig;



        Assert::AreEqual (S_OK, rig.Open (kMist));
        Assert::AreEqual (S_OK, rig.Open (kGame));

        rig.set->CloseAll();

        Assert::AreEqual ((size_t) 0, rig.set->GetCount());
        Assert::AreEqual (FakeInspectorWindow::kSavedX, rig.prefs.x);
        Assert::AreEqual ((size_t) 2, rig.watcher.unwatched.size());
        Assert::AreEqual (1, rig.logs[0]->closes, L"each window is hidden as the app exits");
        Assert::AreEqual (1, rig.logs[1]->destroyed);
        Assert::IsFalse (rig.set->IsTimerRunning());
    }



    TEST_METHOD (ExitPromptsInEveryWindowAndStopsOnCancel)
    {
        Rig  rig;



        Assert::AreEqual (S_OK, rig.Open (kMist));
        Assert::AreEqual (S_OK, rig.Open (kBandits));
        Assert::AreEqual (S_OK, rig.Open (kGame));

        Assert::IsTrue (rig.set->ConfirmExit());
        Assert::AreEqual (1, rig.logs[2]->exitPrompts, L"the last window prompts too, not only the first");

        rig.logs[1]->isExitOk = false;

        Assert::IsFalse (rig.set->ConfirmExit());
        Assert::AreEqual (2, rig.logs[1]->exitPrompts);
        Assert::AreEqual (1, rig.logs[2]->exitPrompts, L"a Cancel stops the prompts that follow it");
        Assert::AreEqual ((size_t) 3, rig.set->GetCount(), L"a canceled exit closes no window");
    }



    TEST_METHOD (ExitWhileAPromptIsOpenPromptsOnce)
    {
        Rig   rig;
        bool  isInnerExit = true;



        Assert::AreEqual (S_OK, rig.Open (kMist));
        rig.logs[0]->onExitPrompt = [&rig, &isInnerExit] () { isInnerExit = rig.set->ConfirmExit(); };

        Assert::IsTrue  (rig.set->ConfirmExit(), L"Discard in the open prompt lets the exit finish");
        Assert::IsFalse (isInnerExit, L"a second close while the prompt is open stops there");
        Assert::AreEqual (1, rig.logs[0]->exitPrompts);

        rig.set->CloseAll();

        Assert::AreEqual (1, rig.logs[0]->closes);
        Assert::AreEqual ((size_t) 0, rig.set->GetCount());
    }


    TEST_METHOD (ExitPassesOverAClosedWindow)
    {
        Rig  rig;



        Assert::AreEqual (S_OK, rig.Open (kMist));
        rig.logs[0]->host->OnInspectorClosed();

        Assert::IsTrue (rig.set->ConfirmExit());
        Assert::AreEqual (0, rig.logs[0]->exitPrompts);
    }



    TEST_METHOD (ExplorerSavesNoneOfTheDriveState)
    {
        DiskInspectorPrefs  prefs;
        JsonValue           json;
        bool                value = false;
        int                 drive = 0;



        prefs.w            = 1200;
        prefs.isFollowHead = true;
        prefs.isOpen       = true;
        prefs.lastDrive    = 1;
        json               = prefs.ToJson (false);

        Assert::IsFalse (json.HasBool ("followHead", value));
        Assert::IsFalse (json.HasBool ("open", value), L"Explorer's windows do not reopen at launch (FR-075)");
        Assert::IsFalse (json.HasInt ("lastDrive", drive));
        Assert::IsTrue  (prefs.ToJson (true).HasBool ("open", value));
    }



    TEST_METHOD (TheWalkthroughOpensTheFirstTimeOnly)
    {
        Rig  rig;



        Assert::AreEqual (S_OK, rig.Open (kMist));
        Assert::AreEqual (S_OK, rig.Open (kGame));

        Assert::AreEqual (1, rig.logs[0]->walkthroughs);
        Assert::AreEqual (0, rig.logs[1]->walkthroughs);
        Assert::IsTrue (rig.prefs.isWalkthroughSeen);
    }



    //  The walkthrough isn't seen, so it opens after the value is deleted.
    TEST_METHOD (TheWalkthroughDoesNotOpenWithTheOptOutSet)
    {
        Rig  rig;



        rig.isOptedOut = true;
        Assert::AreEqual (S_OK, rig.Open (kMist));
        Assert::AreEqual (0, rig.logs[0]->walkthroughs);
        Assert::IsFalse  (rig.prefs.isWalkthroughSeen);

        rig.isOptedOut = false;
        Assert::AreEqual (S_OK, rig.Open (kGame));
        Assert::AreEqual (1, rig.logs[1]->walkthroughs);
    }



    TEST_METHOD (TheWindowsHaveTheSetsOwnCopyOfTheTheme)
    {
        Rig             rig;
        DxuiLightTheme  light;



        Assert::AreEqual (S_OK, rig.Open (kMist));
        Assert::IsTrue (rig.logs[0]->theme != &rig.dark, L"an Explorer window's theme closes with it");
        Assert::AreEqual (rig.dark.Background(), rig.logs[0]->theme->Background());

        rig.set->SetTheme (light);
        Assert::IsTrue (rig.logs[0]->theme != &light);
        Assert::AreEqual (light.Background(), rig.logs[0]->theme->Background());
    }



    TEST_METHOD (OnlyTheFormatsTheInspectorReadsCanBeInspected)
    {
        //  A track image in a gzip file or a ZIP is accepted by its name, and
        //  the file isn't opened.
        for (const wchar_t * path : { L"a.dsk", L"a.DO", L"a.po", L"a.nib", L"a.nb2", L"a.woz", L"a.2mg", L"a.hdv", L"a.sider", L"a.dc42", L"a.image",
                                      L"a.dsk.gz", L"a.WOZ.gz", L"set.zip|disks/a.do" })
        {
            Assert::IsTrue (InspectorWindowSet::CanInspect (path), path);
        }

        for (const wchar_t * path : { L"a.zip", L"a.shk", L"a", L"dsk" })
        {
            Assert::IsFalse (InspectorWindowSet::CanInspect (path), path);
        }
    }
};
