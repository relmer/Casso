#include "Pch.h"

#include "CassoExplorer/Window/ExplorerWindowParts.h"
#include "Seams/IDiskPictures.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/CassoExplorerNamedControl.h"
#include "CassoExplorer/CassoExplorerWindow.h"
#include "CassoExplorer/Window/IExplorerWindow.h"
#include "Core/AppMessages.h"
#include "Core/AppTimerIds.h"
#include "Core/TextEncoding.h"
#include "Seams/ThemedMessageBoxes.h"
#include "Seams/Win32HostDialogs.h"
#include "Seams/Win32InfoTips.h"
#include "Seams/Win32ShellIcons.h"
#include "Seams/Win32ShellItemVerbs.h"
#include "Seams/ILinkAnnouncements.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerServices::CreateWin32
//
////////////////////////////////////////////////////////////////////////////////

ExplorerServices ExplorerServices::CreateWin32()
{
    ExplorerServices  services;



    services.dialogs      = std::make_unique<Win32HostDialogs>();
    services.messageBoxes = std::make_unique<ThemedMessageBoxes>();
    services.shellIcons   = std::make_unique<Win32ShellIcons>();
    services.infoTips     = std::make_unique<Win32InfoTips>();
    services.shellVerbs   = std::make_unique<Win32ShellItemVerbs>();

    return services;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWindowParts::ExplorerWindowParts
//
//  The context's references to the components bind before the components
//  are constructed; each component only stores the context.
//
////////////////////////////////////////////////////////////////////////////////

ExplorerWindowParts::ExplorerWindowParts (IExplorerWindow             & window,
                                          CassoExplorerBrowser        & browser,
                                          CassoExplorerActions        & actions,
                                          CassoExplorerPrefs          & prefs,
                                          CassoExplorerWindowContext  & app,
                                          DxuiDpiScaler               & scaler,
                                          const DxuiTheme *           & theme,
                                          ExplorerServices              services)
    : services (std::move (services)),
      commands (CassoExplorerCommands::Handlers {
                    [this] (int id)       { commandManager.Dispatch (id); },
                    [this] (int id)       { return commandManager.IsEnabled (id); },
                    [this] (int id)       { return commandManager.IsChecked (id); },
                    [this] (int id)       { return commandManager.GetCommandLabel (id); } }),
      context  { .window           = window,
                 .browser          = browser,
                 .actions          = actions,
                 .prefs            = prefs,
                 .app              = app,
                 .explorerOptions  = explorerOptions,
                 .dialogs          = *this->services.dialogs,
                 .messageBoxes     = *this->services.messageBoxes,
                 .shellIcons       = *this->services.shellIcons,
                 .infoTips         = *this->services.infoTips,
                 .shellVerbs       = *this->services.shellVerbs,
                 .commands         = commands,
                 .scaler           = scaler,
                 .theme            = theme,
                 .layout           = layout,
                 .listPane         = listPane,
                 .folderSync       = folderSync,
                 .cassoLinkManager = cassoLinkManager,
                 .linkDrives       = linkDrives,
                 .linkListActions  = linkListActions,
                 .fullSendWindows  = fullSendWindows,
                 .linkJobs         = linkJobs,
                 .linkWizard       = linkWizard,
                 .dragDrop         = dragDrop,
                 .tabManager       = tabManager,
                 .preview          = preview,
                 .addressBar       = addressBar,
                 .menus            = menus,
                 .commandManager   = commandManager,
                 .verbs            = verbs,
                 .imageTools       = imageTools,
                 .clipboard        = clipboard,
                 .prompts          = prompts,
                 .deletion         = deletion,
                 .undo             = undo,
                 .rename           = rename,
                 .manifestSync     = manifestSync,
                 .opener           = opener,
                 .cassoTarget      = cassoTarget,
                 .properties       = properties,
                 .input            = input,
                 .tips             = tips,
                 .themes           = themes,
                 .statusBar        = statusBar,
                 .toolbars         = toolbars,
                 .treePane         = treePane,
                 .pickerMode       = pickerMode,
                 .pickerBar        = pickerBar,
                 .pickerSearch     = pickerSearch,
                 .walkthroughs     = walkthroughs,
                 .screenPopup      = screenPopup }
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWindowParts::Prepare
//
//  Before the window is created, whose creation can bring on the first
//  layout: the theme chosen, and the bands docked. The tabs run across the
//  top, above the bars each tab's location drives, as a browser's do.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWindowParts::Prepare()
{
    themes.ChooseInitial();
    layout.DockBands();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWindowParts::CreateControls
//
//  The window's controls, in the order they are drawn: each is created as a
//  child of the window, and the later ones are drawn over the earlier.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWindowParts::CreateControls()
{
    IExplorerWindow                          & window          = context.window;
    CassoExplorerNamedControl<DxuiSplitter>  * treeSplitter    = nullptr;
    CassoExplorerNamedControl<DxuiSplitter>  * previewSplitter = nullptr;



    treePane.Create();
    listPane.Create();
    linkListActions.CreateListActions();
    preview.Create();
    treeSplitter    = window.CreateChild<CassoExplorerNamedControl<DxuiSplitter>>();
    previewSplitter = window.CreateChild<CassoExplorerNamedControl<DxuiSplitter>>();

    treeSplitter->SetAccessibleName    (L"Folder pane width");
    previewSplitter->SetAccessibleName (L"Preview pane width");

    layout.SetSplitters (treeSplitter, previewSplitter);
    statusBar.Create();
    pickerBar.Create();
    pickerSearch.Create();
    tabManager.Create();
    toolbars.CreateNavBar();
    addressBar.Create();
    toolbars.CreateMenuBar();
    rename.Create();
    toolbars.CreateCommandBar();
    preview.CreateToolbar();
    toolbars.Create();

    toolbars.SetCommandBarDropDowns();
    tips.Create (window.GetPopupHost());

    //  The buttons along a context menu's edge have only a word under their
    //  icons, so each has a tip, as Explorer's do.
    if (window.GetPopupHost() != nullptr)
    {
        window.GetPopupHost()->GetContextMenu().SetOnIconHover ([this] (const DxuiCommand * command)
        {
            POINT  pointer = {};
            RECT   anchor  = {};

            if (command == nullptr || !GetCursorPos (&pointer) || !ScreenToClient (context.window.GetHwnd(), &pointer))
            {
                tips.HideHoverTip (ExplorerTips::TipOwner::Menu);
                return;
            }

            anchor = { pointer.x, pointer.y, pointer.x + 1, pointer.y + 1 };
            tips.ShowHoverTip (ExplorerTips::TipOwner::Menu, anchor, ExplorerMenus::GetIconButtonTip (*command));
        });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWindowParts::Configure
//
//  The services set up and the controls configured once they all exist. The
//  shell draws a row's icon at the pixel size it is laid out at, and the
//  browser has the icons before the first nodes and rows are built.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWindowParts::Configure()
{
    HWND               hwnd  = context.window.GetHwnd();
    int                dpi   = (hwnd != nullptr) ? (int) GetDpiForWindow (hwnd) : (int) DxuiDpiScaler::kBaseDpi;
    Win32ShellIcons  * shell = dynamic_cast<Win32ShellIcons *> (services.shellIcons.get());



    services.shellIcons->SetSizePx (MulDiv (DxuiTreeView::s_kIconDip, dpi, (int) DxuiDpiScaler::kBaseDpi));
    context.browser.SetShellIcons (services.shellIcons.get());

    //  With a window to post to, the tree starts with its fixed roots, and
    //  the shell's are added when the read finishes.
    if (hwnd != nullptr && services.shellVerbs != nullptr)
    {
        shellRoots = std::make_unique<PickerShellRoots> (&PickerShellRoots::ReadFromShell);
        shellRoots->SetTarget (hwnd, (UINT) AppMessage::ExplorerShellListed);
        shellRoots->Refresh();
        context.browser.GetTreeModel().SetShellRoots ({}, {});
    }

    context.browser.SetShellVerbs (services.shellVerbs.get());
    context.browser.GetPreviewer().GetMonitorChoice().SetPreviewMonitor (preview.GetPicture().GetMonitor(), context.prefs.previewCustomArgb);
    context.browser.GetPreviewer().GetViewState().SetDefaultDecodeOptions (context.prefs.copyOptions);
    explorerOptions = FolderOptions::ReadFromShell();
    context.browser.SetFolderOptions (explorerOptions);
    treePane.ApplyNavPaneOptions();
    listPane.SizeListIcons();
    listPane.StartLoaders();

    //  The tree's icons load in the background when the shell supplies them;
    //  a test's stand-in loads none.
    if (shell != nullptr)
    {
        shell->LoadTreeInBackground (hwnd, (UINT) AppMessage::ExplorerTreeIcons);
        listPane.GetBars().StartReading (hwnd, (UINT) AppMessage::ExplorerCardRead);
    }

    services.infoTips->Start (hwnd, (UINT) AppMessage::ExplorerInfoTip);

    layout.ConfigureWidgets();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWindowParts::TakeShellRoots
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerWindowParts::TakeShellRoots()
{
    PickerShellRoots::Folders  navRoots;
    PickerShellRoots::Folders  pinned;



    if (shellRoots == nullptr || !shellRoots->TryGet (navRoots, pinned))
    {
        return;
    }

    shellRoots.reset();

    context.browser.GetTreeModel().SetShellRoots (std::move (navRoots), std::move (pinned));
    context.browser.GetTreeModel().SetShellVerbs (services.shellVerbs.get());
    treePane.RefreshTree();
    treePane.RevealLocationInTree();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWindowParts::HandleAppMessage
//
//  The window's private messages, other than a second launch's arguments.
//  Returns whether the message is one of them.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerWindowParts::HandleAppMessage (UINT msg, WPARAM wParam, LPARAM lParam)
{
    std::vector<Win32IntentChannel::Reply>  replies;



    if (preview.GetShell().HandleHelperMessage (msg, wParam, lParam))
    {
        return true;
    }

    if (msg == (UINT) AppMessage::ExplorerShellPreview)
    {
        preview.GetShell().HandleResult();
        return true;
    }

    if (msg == (UINT) AppMessage::ExplorerFolderChanged)
    {
        folderSync.HandleFolderChanged();
        return true;
    }

    if (msg == (UINT) AppMessage::ExplorerElevation)
    {
        *(bool *) wParam = opener.ConfirmElevation (*(const std::wstring *) lParam);
        return true;
    }

    if (msg == (UINT) AppMessage::ExplorerCardProgress)
    {
        opener.HandleCardProgress();
        return true;
    }

    if (msg == (UINT) AppMessage::ExplorerThumbnail)
    {
        preview.TakeThumbnail();
        return true;
    }

    if (msg == (UINT) AppMessage::ExplorerFileSystemCheck)
    {
        preview.TakeFileSystemCheck();
        return true;
    }

    //  The bin's changes come in bursts, as a folder's do, and matter only
    //  while it is shown.
    if (msg == (UINT) AppMessage::ExplorerRecycleBin)
    {
        if (context.browser.GetLocation().kind == Location::Kind::RecycleBin)
        {
            SetTimer (context.window.GetHwnd(), (UINT_PTR) AppTimerId::ExplorerRecycleBin, CassoExplorerWindow::kFolderSettleMs, nullptr);
        }

        return true;
    }

    //  A shell folder's listing is in: the list shows it if it is still the
    //  folder shown, and the tree fills the node that asked for it.
    if (msg == (UINT) AppMessage::ExplorerShellListed)
    {
        for (const std::wstring & key : context.browser.GetShellListings().TakeArrivedKeys())
        {
            listPane.HandleShellListed (key);
        }

        for (const std::wstring & key : context.browser.GetLoader().GetHostListings().TakeArrivedKeys())
        {
            listPane.HandleShellListed (key);
        }

        for (const std::wstring & key : context.browser.GetLoader().GetCassoImages().TakeArrivedKeys())
        {
            listPane.HandleShellListed (key);
        }

        treePane.ApplyChildChecks();
        TakeShellRoots();

        //  A disk image decoded or listed for the preview: the preview is made
        //  again, from the cached decode or the listing.
        if (!context.browser.GetPreviewer().GetDiskImages().GetDecodes().TakeArrivedKeys().empty()
            | !context.browser.GetPreviewer().GetDiskImages().GetListings().TakeArrivedKeys().empty())
        {
            context.browser.GetPreviewer().UpdatePreview();
            preview.FillPreview();
        }

        preview.TakeMaps();

        return true;
    }

    if (msg == (UINT) AppMessage::ExplorerCassoLink)
    {
        cassoLinkManager.HandleConnectionChanged();
        return true;
    }

    if (msg == (UINT) AppMessage::ExplorerRunningCasso)
    {
        cassoLinkManager.HandleRunningChanged();
        return true;
    }

    if (msg == (UINT) AppMessage::ExplorerDropMenu)
    {
        dragDrop.ShowDropMenu();
        return true;
    }

    if (msg == (UINT) AppMessage::ExplorerCutPasted)
    {
        clipboard.FinishCut();
        return true;
    }

    if (msg == (UINT) AppMessage::ExplorerPasteDone)
    {
        clipboard.FinishPaste (std::unique_ptr<ExplorerClipboard::PendingPaste> ((ExplorerClipboard::PendingPaste *) lParam));
        return true;
    }

    if (msg == (UINT) AppMessage::ExplorerInfoTip)
    {
        listPane.RefreshTip();
        return true;
    }

    if (msg == (UINT) AppMessage::ExplorerContentDetails)
    {
        listPane.HandleContentDetailsArrived();
        return true;
    }

    if (msg == (UINT) AppMessage::ExplorerVolumeFacts)
    {
        if (context.browser.ApplyVolumeFacts())
        {
            listPane.RefreshVolumeCells();
        }

        return true;
    }

    if (msg == (UINT) AppMessage::ExplorerCardRead)
    {
        listPane.HandleCardRead();
        return true;
    }

    if (msg == (UINT) AppMessage::ExplorerTreeIcons)
    {
        Win32ShellIcons *  shell = dynamic_cast<Win32ShellIcons *> (services.shellIcons.get());

        if (shell != nullptr && shell->TakeLoaded())
        {
            treePane.RefreshTreeIcons();
        }

        return true;
    }

    if (msg == (UINT) AppMessage::ExplorerIconsLoaded)
    {
        listPane.HandleIconsLoaded();
        return true;
    }

    if (msg == (UINT) AppMessage::ExplorerPicturesReady && wParam == IDiskPictures::kQueueChanged)
    {
        statusBar.Fill();
        return true;
    }

    if (msg == (UINT) AppMessage::ExplorerPicturesReady)
    {
        listPane.HandlePicturesReady (wParam);
        preview.HandlePicturesReady();
        screenPopup.Refresh();

        if (context.app.host != nullptr)
        {
            context.app.host->OfferBootRoms (context.window.GetHwnd(), context.theme);
        }

        return true;
    }

    //  New's file types join the command bar's New once the shell lists them.
    if (msg == (UINT) AppMessage::ExplorerNewChoices)
    {
        toolbars.SetCommandBarDropDowns();
        return true;
    }

    //  An installer that changes a file association may also add commands.
    if (msg == (UINT) AppMessage::ExplorerAssocChanged)
    {
        menus.RefreshPackagedCommands();
        return true;
    }

    if (msg == (UINT) AppMessage::ExplorerRunCommand)
    {
        if (commandManager.IsEnabled ((int) wParam))
        {
            commandManager.Dispatch ((int) wParam);
        }

        return true;
    }

    if (msg != (UINT) AppMessage::ExplorerReply)
    {
        return false;
    }

    replies.swap (pendingReplies);

    for (const Win32IntentChannel::Reply & reply : replies)
    {
        std::wstring  text = TextEncoding::NarrowToWide (reply.text);

        switch (reply.kind)
        {
            case Win32IntentChannel::ReplyKind::MachineDescription:
                cassoTarget.SetCassoDriveCount (reply.driveCount);
                break;

            case Win32IntentChannel::ReplyKind::InsertDone:
                statusBar.SetDetail (L"Inserted into Casso");
                break;

            case Win32IntentChannel::ReplyKind::InsertRefused:
                context.window.ShowMessage (L"Casso did not insert the disk.\n\n" + text, MB_ICONWARNING);
                break;

            case Win32IntentChannel::ReplyKind::ReloadConflict:
            case Win32IntentChannel::ReplyKind::ReloadRefused:
                context.window.ShowMessage (L"Casso did not reload the changed disk.\n\n" + text, MB_ICONWARNING);
                break;

            default:
                break;
        }
    }

    context.window.Invalidate();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWindowParts::HandleTimer
//
//  The window's timers, other than the animation tick. Returns whether the
//  timer is one of them.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerWindowParts::HandleTimer (UINT_PTR timerId)
{
    HWND  hwnd = context.window.GetHwnd();



    if (timerId == (UINT_PTR) AppTimerId::ExplorerFileSystemCheck)
    {
        KillTimer (hwnd, timerId);
        preview.GetThumbnail().TickCheck();
        return true;
    }

    if (timerId == (UINT_PTR) AppTimerId::ExplorerShellPreview)
    {
        preview.GetShell().ShowBytes();
        return true;
    }

    //  The Recycle Bin restores on its own time, so the folder is read again
    //  each second for a while after an undo.
    if (timerId == (UINT_PTR) AppTimerId::ExplorerRestore)
    {
        if (undo.CountDownRestore())
        {
            KillTimer (hwnd, (UINT_PTR) AppTimerId::ExplorerRestore);
        }

        folderSync.RefreshAfterHostChange();
        return true;
    }

    if (timerId == (UINT_PTR) AppTimerId::ExplorerRecycleBin)
    {
        KillTimer (hwnd, (UINT_PTR) AppTimerId::ExplorerRecycleBin);

        if (context.browser.GetLocation().kind == Location::Kind::RecycleBin)
        {
            folderSync.RefreshAfterHostChange();
        }

        return true;
    }

    if (timerId == (UINT_PTR) AppTimerId::ExplorerDeviceSoon || timerId == (UINT_PTR) AppTimerId::ExplorerDeviceLate)
    {
        folderSync.HandleDeviceTimer (timerId);
        return true;
    }

    if (timerId == (UINT_PTR) AppTimerId::ExplorerDrive)
    {
        folderSync.PollDrives();
        manifestSync.ResolveTransfers (GetTickCount64());
        linkListActions.PollFirewall();

        //  An announcement since the last look is listed, on the same poll
        //  as a drive.
        if (context.app.announced != nullptr && context.app.running != nullptr && context.app.links != nullptr
            && context.app.announced->GetChangeCount() != cassoLinkManager.GetAnnouncedChanges())
        {
            cassoLinkManager.HandleRunningChanged();
        }

        if (context.app.links != nullptr)
        {
            context.app.links->MoveDrives();
        }

        return true;
    }

    if (timerId == (UINT_PTR) AppTimerId::ExplorerLinkTransfer)
    {
        context.cassoLinkManager.HandleTransferTimer();
        return true;
    }

    if (timerId == (UINT_PTR) AppTimerId::ExplorerCassette)
    {
        context.cassoLinkManager.HandleCassetteTimer();
        return true;
    }

    if (timerId == (UINT_PTR) AppTimerId::ExplorerRefresh)
    {
        KillTimer (hwnd, (UINT_PTR) AppTimerId::ExplorerRefresh);
        listPane.SetContentHidden (false);
        listPane.FillList();
        context.window.Invalidate();
        return true;
    }

    if (timerId == (UINT_PTR) AppTimerId::ExplorerFolder)
    {
        folderSync.HandleSettleTimer();
        return true;
    }

    return false;
}
