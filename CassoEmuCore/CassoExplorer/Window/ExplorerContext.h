#pragma once

#include "Pch.h"

#include "CassoExplorer/ICassoExplorerHost.h"

class CassoExplorerActions;
class CassoExplorerBrowser;
class CassoExplorerCommands;
class CassoLinkConnections;
class CassoLinkDriveManager;
class CassoLinkManager;
class GivenNames;
class IDiskPictures;
class IDiskThumbnailBuilder;
class ExplorerAddressBar;
class ExplorerCommandManager;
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
class ExplorerStatusBar;
class ExplorerTabManager;
class ExplorerThemes;
class ExplorerTips;
class ExplorerToolbars;
class ExplorerTreePane;
class FirewallMonitor;
class FullSendWindowManager;
class IExplorerWindow;
class IFolderWatcher;
class IHostDialogs;
class IContentDetails;
class IInfoTips;
class IPackagedCommands;
class IPropertyColumns;
class ILinkAnnouncements;
class IShellIcons;
class IShellItemVerbs;
class IShellPreview;
class PhysicalCards;
class RunningCassoRegistry;
struct CassoExplorerPrefs;
struct FolderOptions;
struct PickerRequest;
struct PickerOutcome;
class ExplorerPickerMode;
class ExplorerPickerBar;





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
    IFileSystem                * fs          = nullptr;
    std::wstring                 baseDir;
    std::wstring                 titlePrefix;
    CassoExplorerWindowRequest   request;
    ICassoExplorerHost         * host        = nullptr;   // other windows, the session and File > Exit; without it the window is the process's only window
    IFolderWatcher             * watcher     = nullptr;   // without it, a change made elsewhere appears on the next navigation
    CassoLinkConnections       * links       = nullptr;   // without it, no CassoLink connections are listed
    RunningCassoRegistry       * running     = nullptr;   // without it, running Cassos are not listed as connections
    ILinkAnnouncements         * announced   = nullptr;   // without it, no Apple is listed from a universal boot disk's announcements
    FirewallMonitor            * firewall    = nullptr;   // without it, no connection is reported blocked by Windows Firewall
    PhysicalCards              * cards       = nullptr;   // without it, no card can be opened
    IDiskPictures              * pictures    = nullptr;   // without it, a disk image has the floppy icon in every view
    GivenNames                 * givenNames  = nullptr;   // without it, a renamed image's name isn't stored for its disk's fingerprint
    const PickerRequest        * picker      = nullptr;   // with it, the window is a picker for this request
    PickerOutcome              * outcome     = nullptr;   // where a picker's confirm puts the path
    bool                         isInline    = false;     // with it, a disk image's thumbnail is built when its result is taken, on the calling thread
    IDiskThumbnailBuilder      * thumbnails  = nullptr;   // without it, an image of tracks is built by DiskThumbnailWorker::Build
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
    IShellIcons                 & shellIcons;
    IInfoTips                   & infoTips;
    IShellItemVerbs             & shellVerbs;
    IShellIcons                 & listIcons;
    IShellIcons                 & dragIcons;
    IContentDetails             & contentDetails;
    IPropertyColumns            & propertyColumns;
    IPackagedCommands           & packagedCommands;
    IShellPreview               & shellPreview;
    CassoExplorerCommands       & commands;
    DxuiDpiScaler               & scaler;
    const DxuiTheme *           & theme;
    ExplorerLayout              & layout;
    ExplorerListPane            & listPane;
    ExplorerFolderSync          & folderSync;
    CassoLinkManager            & cassoLinkManager;
    CassoLinkDriveManager       & linkDrives;
    FullSendWindowManager       & fullSendWindows;
    ExplorerDragDrop            & dragDrop;
    ExplorerTabManager          & tabManager;
    ExplorerPreviewManager      & preview;
    ExplorerAddressBar          & addressBar;
    ExplorerMenus               & menus;
    ExplorerCommandManager      & commandManager;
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

    //  Whether the window is a picker, which lists and chooses and changes
    //  no file.
    bool  IsPicker () const { return app.picker != nullptr; }
};
