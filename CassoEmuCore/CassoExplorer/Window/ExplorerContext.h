#pragma once

#include "Pch.h"

#include "CassoExplorer/ICassoExplorerHost.h"

class CassoExplorerActions;
class CassoExplorerBrowser;
class CassoExplorerCommands;
class CassoLinkConnections;
class CassoLinkDriveManager;
class CassoLinkListActions;
class CassoLinkManager;
class GivenNames;
class IBlockMapCache;
class IDiskPictures;
class IExplorerHelp;
class IFolderThumbnails;
class IImageRecords;
class ExplorerAddressBar;
class ExplorerCommandManager;
class ExplorerImageTools;
class ExplorerVerbs;
class ExplorerDragDrop;
class ExplorerClipboard;
class ExplorerTransferPrompts;
class ExplorerDeletion;
class ExplorerUndo;
class ExplorerRename;
class ExplorerManifestSync;
class ExplorerOpen;
class ExplorerCassoTarget;
class ExplorerProperties;
class ExplorerFolderSync;
class ExplorerInput;
class ExplorerLayout;
class ExplorerListPane;
class ExplorerMenus;
class ExplorerPreviewManager;
class ExplorerScreenPopup;
class ExplorerStatusBar;
class ExplorerTabManager;
class ExplorerThemes;
class ExplorerTips;
class ExplorerWalkthroughs;
class ExplorerToolbars;
class ExplorerTreePane;
class FirewallMonitor;
class FullSendWindowManager;
class CassoLinkJobManager;
class CassoLinkWizardManager;
class IExplorerWindow;
class IFolderWatcher;
class IHostDialogs;
class IInfoTips;
class IMessageBoxes;
class ILinkAnnouncements;
class IShellIcons;
class IShellItemVerbs;
class PhysicalCards;
class RunningCassoRegistry;
struct CassoExplorerPrefs;
struct FolderOptions;
struct PickerRequest;
struct PickerOutcome;
class ExplorerPickerMode;
class ExplorerPickerBar;
class ExplorerPickerSearch;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerWindowContext
//
//  What the app supplies to a Casso Explorer window. Every pointer is
//  optional.
//
////////////////////////////////////////////////////////////////////////////////

struct CassoExplorerWindowContext
{
public:
    IFileSystem                * fs               = nullptr;
    std::wstring                 baseDir;
    std::wstring                 titlePrefix;
    CassoExplorerWindowRequest   request;
    ICassoExplorerHost         * host             = nullptr;   // other windows, the session and File > Exit; without it the window is the process's only window
    IFolderWatcher             * watcher          = nullptr;   // without it, a change made elsewhere appears on the next navigation
    CassoLinkConnections       * links            = nullptr;   // without it, no CassoLink connections are listed
    RunningCassoRegistry       * running          = nullptr;   // without it, running Cassos are not listed as connections
    ILinkAnnouncements         * announced        = nullptr;   // without it, no Apple is listed from a universal boot disk's announcements
    FirewallMonitor            * firewall         = nullptr;   // without it, no connection is reported blocked by Windows Firewall
    PhysicalCards              * cards            = nullptr;   // without it, no card can be opened
    IDiskPictures              * pictures         = nullptr;   // without it, a disk image has the floppy icon in every view
    IFolderThumbnails          * folderThumbnails = nullptr;   // without it, only the disk images in view are booted for thumbnails
    GivenNames                 * givenNames       = nullptr;   // without it, a renamed image's name isn't stored for its disk's fingerprint
    IImageRecords              * records          = nullptr;   // without it, every image is read each time it's listed or previewed
    IBlockMapCache             * blockMaps        = nullptr;   // without it, a block image's map is built each time it's previewed
    IExplorerHelp              * help             = nullptr;   // without it, a Learn more link opens nothing
    const PickerRequest        * picker           = nullptr;   // with it, the window is a picker for this request
    PickerOutcome              * outcome          = nullptr;   // where a picker's confirm puts the path
    bool                         walkthroughsOff  = false;     // with it, no walkthrough opens by itself
};





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerContext
//
//  The Casso Explorer window's services and components, as its components
//  access them.
//
////////////////////////////////////////////////////////////////////////////////

struct ExplorerContext
{
public:
    IExplorerWindow             & window;
    CassoExplorerBrowser        & browser;
    CassoExplorerActions        & actions;
    CassoExplorerPrefs          & prefs;
    CassoExplorerWindowContext  & app;
    FolderOptions               & explorerOptions;
    IHostDialogs                & dialogs;
    IMessageBoxes               & messageBoxes;
    IShellIcons                 & shellIcons;
    IInfoTips                   & infoTips;
    IShellItemVerbs             & shellVerbs;
    CassoExplorerCommands       & commands;
    DxuiDpiScaler               & scaler;
    const DxuiTheme *           & theme;
    ExplorerLayout              & layout;
    ExplorerListPane            & listPane;
    ExplorerFolderSync          & folderSync;
    CassoLinkManager            & cassoLinkManager;
    CassoLinkDriveManager       & linkDrives;
    CassoLinkListActions        & linkListActions;
    FullSendWindowManager       & fullSendWindows;
    CassoLinkJobManager         & linkJobs;
    CassoLinkWizardManager      & linkWizard;
    ExplorerDragDrop            & dragDrop;
    ExplorerTabManager          & tabManager;
    ExplorerPreviewManager      & preview;
    ExplorerAddressBar          & addressBar;
    ExplorerMenus               & menus;
    ExplorerCommandManager      & commandManager;
    ExplorerVerbs               & verbs;
    ExplorerImageTools          & imageTools;
    ExplorerClipboard           & clipboard;
    ExplorerTransferPrompts     & prompts;
    ExplorerDeletion            & deletion;
    ExplorerUndo                & undo;
    ExplorerRename              & rename;
    ExplorerManifestSync        & manifestSync;
    ExplorerOpen                & opener;
    ExplorerCassoTarget         & cassoTarget;
    ExplorerProperties          & properties;
    ExplorerInput               & input;
    ExplorerTips                & tips;
    ExplorerThemes              & themes;
    ExplorerStatusBar           & statusBar;
    ExplorerToolbars            & toolbars;
    ExplorerTreePane            & treePane;
    ExplorerPickerMode          & pickerMode;
    ExplorerPickerBar           & pickerBar;
    ExplorerPickerSearch        & pickerSearch;
    ExplorerWalkthroughs        & walkthroughs;
    ExplorerScreenPopup         & screenPopup;

    //  Whether the window is a picker, which lists and chooses and changes
    //  no file.
    bool  IsPicker () const { return app.picker != nullptr; }
};
