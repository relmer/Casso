#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../CaptureTests/FakeHostDialogs.h"
#include "../CassoLink/FakeApple.h"
#include "../CassoLink/InMemoryCassoLinkFolder.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "../Dxui/MockDxuiTheme.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/FixtureProvider.h"
#include "../Inspector/RepairFixtures.h"
#include "../UiTests/InMemoryFileSystem.h"
#include "FakeDiskPictures.h"
#include "FakeExplorerWindow.h"
#include "FakeFolderWatcher.h"
#include "FakeMessageBoxes.h"
#include "RecordingExplorerServices.h"
#include "CassoExplorer/CassoExplorerActions.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Picker/PickerRequest.h"
#include "CassoExplorer/CassoExplorerWindow.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/DiskImagePictures.h"
#include "CassoExplorer/Window/ExplorerWindowParts.h"
#include "CassoExplorer/Window/Managers/ExplorerPreviewManager.h"
#include "CassoExplorer/Window/Panes/Preview/PreviewDiskThumbnail.h"
#include "CassoLink/FullSend/FullSendManifest.h"
#include "Core/AppMessages.h"
#include "Core/AppTimerIds.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/Partitions/PhysicalCards.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWindowPartsRig
//
//  The Casso Explorer window's parts over an in-memory host, with no window.
//
////////////////////////////////////////////////////////////////////////////////

struct ExplorerWindowPartsRig
{
    InMemoryFileSystem                       fs;
    FakeDiskFileIo                           io;
    std::unique_ptr<CassoExplorerBrowser>    heapBrowser = std::make_unique<CassoExplorerBrowser> (fs, io);    // on the heap: a test's stack frame stays under C6262's limit
    CassoExplorerBrowser                   & browser     = *heapBrowser;
    CassoExplorerActions                     actions     { browser, fs };
    CassoExplorerPrefs                       prefs;
    CassoExplorerWindowContext               app;
    FakeFolderWatcher                        watcher;
    std::unique_ptr<FakeApple>               heapApple   = std::make_unique<FakeApple>();
    FakeApple                              & apple       = *heapApple;
    FakeAppleFactory                         factory     { apple };
    InMemoryCassoLinkFolder                  folder;
    FakeDiskFileIo                           linkIo;
    std::unique_ptr<CassoLinkConnections>    links;
    DxuiDpiScaler                            scaler;
    const DxuiTheme                        * theme       = nullptr;
    FakeExplorerWindow                       window;
    RecordingShellVerbs                    * verbs       = nullptr;
    RecordingInfoTips                      * tips        = nullptr;
    BlankShellIcons                        * icons       = nullptr;
    FakeHostDialogs                        * dialogs     = nullptr;
    FakeMessageBoxes                       * boxes       = nullptr;
    std::unique_ptr<ExplorerWindowParts>     parts;

    ExplorerWindowPartsRig()
    {
        CassoLinkSettings  settings;
        ExplorerServices   services;



        settings.name      = "Test";
        settings.transport = LinkTransport::Emulated;
        settings.address   = "127.0.0.1:6502";
        prefs.links        = { settings };
        prefs.typedPaths   = { L"C:\\Disks", L"C:\\Games" };

        links = std::make_unique<CassoLinkConnections> (factory, folder, linkIo);

        app.fs      = &fs;
        app.watcher = &watcher;
        app.links   = links.get();

        services.dialogs      = std::make_unique<FakeHostDialogs>();
        services.messageBoxes = std::make_unique<FakeMessageBoxes>();
        services.shellIcons   = std::make_unique<BlankShellIcons>();
        services.infoTips     = std::make_unique<RecordingInfoTips>();
        services.shellVerbs   = std::make_unique<RecordingShellVerbs>();

        icons   = static_cast<BlankShellIcons *>     (services.shellIcons.get());
        tips    = static_cast<RecordingInfoTips *>   (services.infoTips.get());
        verbs   = static_cast<RecordingShellVerbs *> (services.shellVerbs.get());
        dialogs = static_cast<FakeHostDialogs *>     (services.dialogs.get());
        boxes   = static_cast<FakeMessageBoxes *>    (services.messageBoxes.get());

        parts = std::make_unique<ExplorerWindowParts> (window, browser, actions, prefs, app, scaler, theme, std::move (services));
    }

    ~ExplorerWindowPartsRig()
    {
        parts.reset();
        links.reset();
    }

    //  A fixture image at a path on the in-memory host.
    void  Seed (const char * fixture, const wchar_t * path)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  bytes;
        std::string        narrow;



        AssertSucceeded (fixtures.OpenFixture (fixture, bytes));
        AssertSucceeded (fs.WriteAllText (path, std::string (bytes.begin(), bytes.end())));

        for (const wchar_t * p = path; *p != L'\0'; p++)
        {
            narrow.push_back ((char) *p);
        }

        io.files[narrow]  = bytes;
        io.stamps[narrow] = FileStamp { bytes.size(), 100 };
    }

    //  Bytes at a path on the in-memory host.
    void  SeedBytes (const std::vector<Byte> & bytes, const wchar_t * path)
    {
        std::string  narrow = TextEncoding::WideToNarrow (path);



        AssertSucceeded (fs.WriteAllText (path, std::string (bytes.begin(), bytes.end())));

        io.files[narrow]  = bytes;
        io.stamps[narrow] = FileStamp { bytes.size(), 100 };
    }

    //  A left click at the middle of the bounds, through the window's
    //  input, as a real click arrives: a move, a press and a release.
    void  Click (const RECT & bounds)
    {
        DxuiMouseEvent  mouse;



        mouse.button      = DxuiMouseButton::Left;
        mouse.positionDip = { (bounds.left + bounds.right) / 2, (bounds.top + bounds.bottom) / 2 };

        for (DxuiMouseEventKind kind : { DxuiMouseEventKind::Move, DxuiMouseEventKind::Down, DxuiMouseEventKind::Up })
        {
            mouse.kind = kind;
            parts->input.HandleMouse (mouse);
        }
    }

    //  What the window runs as it opens, in order, then its first layout.
    void  Open()
    {
        parts->Prepare();
        parts->CreateControls();
        parts->Configure();
        parts->layout.SetClient (RECT { 0, 0, 1280, 800 });
        parts->layout.RecomputeLayout();
    }

    //  Polls `isDone`, with the window's message for loaded icons before each
    //  poll, for up to kWaitMs: the icons are loaded on other threads. A
    //  thumbnail being analyzed extends the wait up to kHangMs, so a loaded
    //  machine slows the test instead of failing it.
    static bool  WaitFor (ExplorerWindowPartsRig & rig, const std::function<bool()> & isDone)
    {
        static constexpr int  kWaitMs  = 5000;
        static constexpr int  kHangMs  = 120000;
        static constexpr int  kPollMs  = 10;
        auto                  start    = std::chrono::steady_clock::now();
        auto                  deadline = start + std::chrono::milliseconds (kWaitMs);
        auto                  hang     = start + std::chrono::milliseconds (kHangMs);
        bool                  done     = isDone();



        while (!done && std::chrono::steady_clock::now() < deadline)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (kPollMs));

            rig.parts->HandleAppMessage ((UINT) AppMessage::ExplorerIconsLoaded, 0, 0);
            rig.parts->preview.GetThumbnail().TakeResult();
            done = isDone();

            const PreviewDiskThumbnail & thumbnail = rig.parts->preview.GetThumbnail();

            if (thumbnail.IsShown() && !thumbnail.IsReady())
            {
                deadline = (std::min) (hang, std::chrono::steady_clock::now() + std::chrono::milliseconds (kWaitMs));
            }
        }

        return done;
    }
};
