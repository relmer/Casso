#include "Pch.h"

#include "CassoExplorer/Window/Managers/ExplorerFolderSync.h"
#include "CassoExplorer/CassoExplorerShell.h"
#include "CassoExplorer/Model/KnownFolderStore.h"
#include "CassoExplorer/Model/RefreshAnchor.h"
#include "CassoExplorer/Model/FolderWatch.h"
#include "Core/AppTimerIds.h"
#include "CassoExplorer/Window/Panes/ExplorerTreePane.h"
#include "CassoExplorer/Window/Panes/ExplorerAddressBar.h"
#include "CassoExplorer/Window/Panes/ExplorerListPane.h"
#include "CassoExplorer/Window/Managers/ExplorerRename.h"
#include "CassoExplorer/Window/Managers/ExplorerPreviewManager.h"
#include "CassoExplorer/Window/Panes/ExplorerStatusBar.h"
#include "Core/AppMessages.h"
#include "Core/TextEncoding.h"
#include "CassoExplorer/Model/DiskImageCatalog.h"
#include "CassoExplorer/Model/HostFolderNames.h"
#include "Devices/Disk/Partitions/PhysicalCards.h"
#include "CassoExplorer/Browser/BrowserRowPaths.h"
#include "CassoExplorer/Window/Managers/ExplorerTabManager.h"
#include "CassoExplorer/Window/Managers/ExplorerInput.h"
#include "Seams/IFolderThumbnails.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::ExplorerFolderSync
//
////////////////////////////////////////////////////////////////////////////////

ExplorerFolderSync::ExplorerFolderSync (ExplorerContext & context)
    : m_context    (context),
      m_mediaWatch (&HostFolderNames::IsMediaPresent, &GetLogicalDrives)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::RefreshAfterHostChange
//
//  The folder watcher's notice of the change arrives a moment later, so the
//  folder is reread now. The row whose name is select, such as a file just
//  renamed, is selected before the list is filled, so the preview pane stays
//  open.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerFolderSync::RefreshAfterHostChange (const std::wstring & select)
{
    HRESULT                          hr   = m_context.browser.Reload (true);
    const std::vector<CatalogRow>  & rows = m_context.browser.GetRows();



    IGNORE_RETURN_VALUE (hr, S_OK);

    for (size_t i = 0; i < rows.size() && !select.empty(); i++)
    {
        if (_wcsicmp (rows[i].name.c_str(), select.c_str()) == 0)
        {
            m_context.browser.GetSelection().SetSelectedRows ({ (int) i });
            break;
        }
    }

    m_context.listPane.FillList();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::RefreshTreeFolder
//
//  The tree's nodes for the folder read again now, as a settled burst of
//  changes reads them, for a copy whose watcher notice can arrive while the
//  copy's progress dialog is up.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerFolderSync::RefreshTreeFolder (const std::wstring & folder)
{
    FolderChanges  changes (folder);



    changes.Merge (FolderChange());

    if (RefreshOpenTreeFolders ({ changes }))
    {
        UpdateWatchedFolders();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::ChangeKnownFolder
//
//  The shared file is changed under its lock, then read back whole, so a
//  folder Casso recorded in the meantime shows too.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerFolderSync::ChangeKnownFolder (const std::wstring & folder, bool add)
{
    HRESULT                               hr = S_OK;



    if (m_context.app.fs == nullptr)
    {
        return;
    }

    KnownFolderStore  store (*m_context.app.fs, m_context.app.baseDir);

    hr = add ? store.Append (folder, (int64_t) _time64 (nullptr)) : store.Remove (folder);

    if (FAILED (hr))
    {
        m_context.window.ShowMessage (L"Casso's folder list could not be changed.", MB_ICONERROR);
        return;
    }

    ReloadKnownFolders();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::ReloadKnownFolders
//
//  Casso's root lists the folders on record, less any that are gone, which
//  are dropped from the record as they are noticed.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerFolderSync::ReloadKnownFolders()
{
    HRESULT                               hr      = S_OK;
    std::vector<KnownFolderStore::Entry>  entries;
    std::vector<std::wstring>             folders;
    bool                                  removed = false;



    if (m_context.app.fs == nullptr)
    {
        return;
    }

    KnownFolderStore  store (*m_context.app.fs, m_context.app.baseDir);

    hr = store.RemoveMissing (removed);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = store.Load (entries);
    IGNORE_RETURN_VALUE (hr, S_OK);

    folders = KnownFolderStore::ListRootFolders (*m_context.app.fs, m_context.app.baseDir, entries);

    m_context.browser.GetTreeModel().SetKnownFolders (folders);
    m_context.browser.GetTreeModel().Invalidate (TreeModel::kCassoRootId);

    if (m_context.app.folderThumbnails != nullptr)
    {
        m_context.app.folderThumbnails->SetKnownFolders (GetCassoFolders());
    }

    m_context.treePane.ReloadChildren (TreeModel::kCassoRootId);
    m_context.browser.GetLoader().StartCassoImages();
    UpdateWatchedFolders();
    m_context.window.Invalidate();

    hr = m_context.app.fs->ReadAllText (KnownFolderStore::GetFilePath (m_context.app.baseDir), m_knownFoldersText);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::ReloadKnownFoldersIfChanged
//
//  Casso writes its known folders while this window is open. The folder the
//  file is in also has this window's own prefs, so the file's text is compared
//  before the tree is rebuilt.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerFolderSync::ReloadKnownFoldersIfChanged()
{
    HRESULT      hr   = S_OK;
    std::string  text;



    if (m_context.app.fs == nullptr)
    {
        return;
    }

    hr = m_context.app.fs->ReadAllText (KnownFolderStore::GetFilePath (m_context.app.baseDir), text);
    IGNORE_RETURN_VALUE (hr, S_OK);

    if (text != m_knownFoldersText)
    {
        ReloadKnownFolders();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::RefreshQuickAccessIfChanged
//
//  Every program's jump list is written to the same folder, so only a change
//  to Quick access's own file reads the tree's roots again.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerFolderSync::RefreshQuickAccessIfChanged()
{
    int64_t  stamp   = 0;
    int64_t  recent  = 0;
    bool     changed = false;



    if (m_quickAccessDir.empty())
    {
        return;
    }

    stamp = GetQuickAccessStamp (m_quickAccessDir);

    if (stamp != m_quickAccessStamp)
    {
        m_quickAccessStamp = stamp;
        m_context.browser.RefreshShellRoots();
        m_context.treePane.RefreshTree();
        changed = true;
    }

    //  Recent's folder changes as a file joins Home's list, and the recent
    //  items' jump list as one leaves it.
    recent = GetFileStamp (m_quickAccessDir.substr (0, m_quickAccessDir.find_last_of (L'\\'))) ^ GetFileStamp (m_quickAccessDir + L"\\" + kRecentItemsFile);

    if (recent != m_recentStamp)
    {
        m_recentStamp = recent;
        changed       = true;
    }

    if (changed && m_context.browser.IsHomeLocation())
    {
        m_context.browser.RequestHomeRead();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::GetQuickAccessStamp
//
//  Quick access's file's last write, or zero where it cannot be read.
//
////////////////////////////////////////////////////////////////////////////////

int64_t ExplorerFolderSync::GetQuickAccessStamp (const std::wstring & directory)
{
    return GetFileStamp (directory + L"\\" + kQuickAccessFile);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::GetFileStamp
//
////////////////////////////////////////////////////////////////////////////////

int64_t ExplorerFolderSync::GetFileStamp (const std::wstring & path)
{
    WIN32_FILE_ATTRIBUTE_DATA  data  = {};
    ULARGE_INTEGER             when  = {};



    if (!GetFileAttributesExW (path.c_str(), GetFileExInfoStandard, &data))
    {
        return 0;
    }

    when.LowPart  = data.ftLastWriteTime.dwLowDateTime;
    when.HighPart = data.ftLastWriteTime.dwHighDateTime;

    return (int64_t) when.QuadPart;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::CheckDrives
//
//  A drive attached or removed while the window is open changes This PC, and
//  can bring back or take away a known folder.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerFolderSync::CheckDrives()
{
    HRESULT   hr           = S_OK;
    DWORD     mask         = GetLogicalDrives();
    DWORD     media        = m_mediaWatch.GetMask (mask);
    bool      cardsChanged = UpdateStorageCards();
    Location  showing;



    LeaveDriveWithoutMedia (media);

    //  A card reader has its drive letter with no card in it, so a card
    //  put in or taken out changes the media mask and not the drive mask.
    if (mask == m_driveMask && media == m_mediaMask && !cardsChanged)
    {
        return;
    }

    m_driveMask = mask;
    m_mediaMask = media;

    m_context.browser.GetTreeModel().SetDrives (HostFolderNames::GetDriveRoots());
    m_context.browser.GetTreeModel().Invalidate (TreeModel::kThisPcRootId);
    m_context.treePane.ReloadChildren (TreeModel::kThisPcRootId);
    ReloadKnownFolders();

    //  A card opened since the last look is opened in the tree to its
    //  partitions.
    for (const std::wstring & id : m_expandIds)
    {
        m_context.treePane.ExpandNode (id);
    }

    if (!m_expandIds.empty())
    {
        m_context.treePane.RevealLocationInTree();
    }

    m_expandIds.clear();

    if (!m_context.browser.GetBrowserModel().HasTabs())
    {
        return;
    }

    showing = m_context.browser.GetLocation();

    if (showing.kind == Location::Kind::Root && showing.path == TreeModel::kThisPcRootId)
    {
        m_context.browser.GetBrowserModel().InvalidateAllCatalogs();
        hr = m_context.browser.Refresh();
        IGNORE_RETURN_VALUE (hr, S_OK);
        m_context.listPane.FillList();
    }
    else if (m_context.browser.GetLoader().LeaveMissingLocation())
    {
        m_context.listPane.FillList();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::LeaveDriveWithoutMedia
//
//  An empty card reader's drive root exists, so a tab on it, or on a
//  folder or image under it, goes to This PC rather than listing what the
//  card had.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerFolderSync::LeaveDriveWithoutMedia (DWORD media)
{
    Location  showing;
    wchar_t   letter = 0;
    int       drive  = 0;



    if (!m_context.browser.GetBrowserModel().HasTabs())
    {
        return;
    }

    showing = m_context.browser.GetLocation();

    if (showing.kind != Location::Kind::HostFolder && showing.kind != Location::Kind::DiskImage &&
        showing.kind != Location::Kind::DiskDirectory)
    {
        return;
    }

    if (showing.path.size() < 2 || showing.path[1] != L':')
    {
        return;
    }

    letter = (wchar_t) towupper (showing.path[0]);

    if (letter < L'A' || letter > L'Z')
    {
        return;
    }

    drive = letter - L'A';

    if ((media & (1u << drive)) != 0)
    {
        return;
    }

    m_context.addressBar.GoToLocation (Location::MakeRoot (TreeModel::kThisPcRootId));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::PollDrives
//
//  Listing the cards calls GetVolumeInformationW for each volume, and for a
//  volume Windows can't read, as a CFFA card's are, Windows reads the card
//  again for each file system it has. So the cards are listed only when the
//  drive letters changed, or Windows reports a device attached or removed.
//  Which drives have media comes from the media watch's last check, since a
//  drive can take half a second to answer and the window can't move while
//  its thread waits.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerFolderSync::PollDrives()
{
    DWORD  mask = GetLogicalDrives();



    if (mask != m_driveMask || m_mediaWatch.GetMask (mask) != m_mediaMask)
    {
        CheckDrives();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::HandleDeviceChange
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerFolderSync::HandleDeviceChange()
{
    m_mediaWatch.Kick();

    SetTimer (m_context.window.GetHwnd(), (UINT_PTR) AppTimerId::ExplorerDeviceSoon, kDeviceSoonMs, nullptr);
    SetTimer (m_context.window.GetHwnd(), (UINT_PTR) AppTimerId::ExplorerDeviceLate, kDeviceLateMs, nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::HandleDeviceTimer
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerFolderSync::HandleDeviceTimer (UINT_PTR timerId)
{
    KillTimer (m_context.window.GetHwnd(), timerId);
    CheckDrives();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::UpdateThumbnailFolders
//
//  A file selected alone in a tab sets the order of the boots. A background
//  tab's selection is a list of keys, not paths, so a selection there
//  counts only in a host folder, where the key is the file's name.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerFolderSync::UpdateThumbnailFolders (bool listed)
{
    static constexpr std::wstring_view    kFirstKey  = L"0:";
    IFolderThumbnails                   * thumbnails = m_context.app.folderThumbnails;
    const BrowserModel                  & model      = m_context.browser.GetBrowserModel();
    Location                              casso      = Location::MakeRoot (TreeModel::kCassoRootId);
    ThumbnailTabs                         tabs;
    std::vector<std::wstring>             selected;
    size_t                                index      = 0;
    bool                                  isActive   = false;



    if (thumbnails == nullptr || !model.HasTabs())
    {
        return;
    }

    for (index = 0; index < model.GetTabCount(); index++)
    {
        const Location                   & location = model.GetTab (index).location;
        const std::vector<std::wstring>  & keys     = model.GetTab (index).selection;



        isActive = index == model.GetActiveIndex();

        if (location == casso)
        {
            tabs.casso = isActive ? ThumbnailTabs::CassoNode::Active
                                  : (tabs.casso == ThumbnailTabs::CassoNode::None ? ThumbnailTabs::CassoNode::Other : tabs.casso);
        }

        if (location.kind != Location::Kind::HostFolder)
        {
            continue;
        }

        if (isActive)
        {
            tabs.active = location.path;
            continue;
        }

        tabs.others.push_back (location.path);

        if (keys.size() == 1 && keys[0].starts_with (kFirstKey))
        {
            tabs.othersSelected.push_back ((std::filesystem::path (location.path) / keys[0].substr (kFirstKey.size())).wstring());
        }
    }

    m_context.browser.GetSelection().GetSelectedHostPaths (selected);

    if (selected.size() == 1)
    {
        tabs.activeSelected = selected[0];
    }

    thumbnails->SetWindowTabs (m_context.window.GetHwnd(), tabs);

    if (listed && !tabs.active.empty())
    {
        thumbnails->SweepFolder (tabs.active);
    }

    if (listed && model.GetActiveTab().location == casso)
    {
        thumbnails->SetKnownFolders (GetCassoFolders());
        thumbnails->SetCassoImages  (GetCassoImages());
    }

    if (tabs.casso == ThumbnailTabs::CassoNode::Active && m_context.input.HasHadInput())
    {
        thumbnails->StartKnownFolders();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::GetCassoImages
//
//  The images the Casso node's list has, when the list is at the node.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> ExplorerFolderSync::GetCassoImages()
{
    std::vector<std::wstring>  paths;



    for (const CatalogRow & row : m_context.browser.GetRows())
    {
        if (!row.hostPath.empty())
        {
            paths.push_back (row.hostPath);
        }
    }

    return paths;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::GetCassoFolders
//
//  The host folders the Casso node lists images from.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> ExplorerFolderSync::GetCassoFolders()
{
    HRESULT                    hr = S_OK;
    std::vector<TreeNode>      nodes;
    std::vector<std::wstring>  folders;



    hr = m_context.browser.GetTreeModel().GetChildren (TreeModel::kCassoRootId, nodes);
    CHR (hr);

    for (const TreeNode & node : nodes)
    {
        if (!node.missing && node.location.kind == Location::Kind::HostFolder && !node.location.path.empty())
        {
            folders.push_back (node.location.path);
        }
    }

Error:
    return folders;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::CheckOpenedCard
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerFolderSync::CheckOpenedCard()
{
    Location  location = m_context.browser.GetLocation();
    int       number   = 0;
    int       part     = 0;
    bool      isNew    = false;



    if (m_context.app.cards == nullptr ||
        PhysicalCards::ParsePath (TextEncoding::WideToUtf8 (location.path), number, part) == PhysicalCards::PathKind::None)
    {
        return;
    }

    isNew = m_context.app.cards->IsOpen (number) &&
            std::find (m_openCardDrives.begin(), m_openCardDrives.end(), number) == m_openCardDrives.end();

    if (isNew)
    {
        CheckDrives();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::UpdateStorageCards
//
//  Returns true when the storage cards differ from the last look. A card that
//  was removed is closed, so a card put back in is read again.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerFolderSync::UpdateStorageCards()
{
    HRESULT                                   hr      = S_OK;
    std::vector<PhysicalCards::StorageCard>   cards;
    std::vector<StorageCardTreeEntry>         entries;
    std::vector<int>                          drives;
    std::wstring                              key;
    bool                                      changed = false;



    BAIL_OUT_IF (m_context.app.cards == nullptr, S_OK);

    hr = m_context.app.cards->ListStorageCards (cards);
    CHR (hr);

    for (const PhysicalCards::StorageCard & card : cards)
    {
        std::wstring                 path         = TextEncoding::Utf8ToWide (PhysicalCards::MakeCardPath (card.drive.number));
        std::wstring                 letters;
        std::vector<WindowsVolume>   volumes;
        StorageCardTreeEntry         entry        { path, std::wstring() };
        PartitionLayoutKind          kind         = PartitionLayoutKind::None;
        std::vector<PartitionEntry>  partitions;
        HRESULT                      hrVolumes    = S_OK;
        HRESULT                      hrPartitions = S_OK;

        hrVolumes = m_context.app.cards->ListVolumes (card.drive.number, volumes);
        IGNORE_RETURN_VALUE (hrVolumes, S_OK);

        //  A volume Windows can't read, as a CFFA card is to it, is listed as
        //  the card's node rather than a drive letter.
        for (const WindowsVolume & volume : volumes)
        {
            if (volume.fileSystem.empty() && !volume.letter.empty())
            {
                entry.hiddenRoots.push_back (volume.letter + L"\\");
                letters += (letters.empty() ? L"" : L", ") + volume.letter;
            }
        }

        entry.label = PhysicalCards::FormatCardLabel (card.drive, letters);

        drives.push_back (card.drive.number);

        //  An open card's partitions are listed from the read made when it
        //  opened, so this reads nothing from the card.
        if (m_context.app.cards->IsOpen (card.drive.number))
        {
            hrPartitions = m_context.app.cards->ListPartitions (card.drive.number, kind, partitions);
            IGNORE_RETURN_VALUE (hrPartitions, S_OK);
        }

        for (const PartitionEntry & partition : partitions)
        {
            entry.partitions.push_back ({ TextEncoding::Utf8ToWide (partition.step), DiskImageCatalog::GetPartitionLabel (entry.path, partition, true) });
        }

        key += std::format (L"{}|{}|{}|{}|{}|{};", letters, card.drive.number, card.drive.bytes, entry.label, card.hasUnmounted ? 1 : 0, entry.partitions.size());

        for (const StorageCardTreeEntry::Partition & partition : entry.partitions)
        {
            key += partition.label + L";";
        }

        if (card.hasUnmounted)
        {
            entries.push_back (std::move (entry));
        }
    }

    changed = key != m_storageCardKey;
    BAIL_OUT_IF (!changed, S_OK);

    for (const StorageCardTreeEntry & entry : entries)
    {
        int   number   = 0;
        int   part     = 0;
        bool  isOpened = false;

        PhysicalCards::ParsePath (TextEncoding::WideToUtf8 (entry.path), number, part);
        isOpened = !entry.partitions.empty() && std::find (m_openCardDrives.begin(), m_openCardDrives.end(), number) == m_openCardDrives.end();

        if (isOpened)
        {
            m_expandIds.push_back (std::wstring (TreeModel::kStorageCardTag) + entry.path);
        }
    }

    m_openCardDrives.clear();

    for (const StorageCardTreeEntry & entry : entries)
    {
        int  number = 0;
        int  part   = 0;

        if (!entry.partitions.empty())
        {
            PhysicalCards::ParsePath (TextEncoding::WideToUtf8 (entry.path), number, part);
            m_openCardDrives.push_back (number);
        }
    }

    //  A tab on a card taken out goes to This PC. The active tab is left by
    //  LeaveMissingLocation, which lists it again.
    for (int number : m_storageCardDrives)
    {
        if (std::find (drives.begin(), drives.end(), number) == drives.end())
        {
            m_context.app.cards->Close (number);
            m_context.browser.GetBrowserModel().MoveTabsOffCard (TextEncoding::Utf8ToWide (PhysicalCards::MakeCardPath (number)),
                                                                 Location::MakeRoot (TreeModel::kThisPcRootId));
            m_context.tabManager.FillTabs();
        }
    }

    m_storageCardKey    = std::move (key);
    m_storageCardDrives = std::move (drives);

    m_context.browser.GetTreeModel().SetStorageCards (std::move (entries));

    //  The top level is rebuilt without the drive letters the card's node replaces.
    m_context.treePane.RefreshTree();

Error:
    return changed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::UpdateWatchedFolders
//
//  The folder the list is showing -- for an image, the folder holding it --
//  and every host folder the tree has open, since those are the folders whose
//  contents are on screen.
//
//  The host folders worth watching: the one the list is showing and every
//  one the tree has open. Cheap enough to call after anything that could
//  have changed either.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerFolderSync::UpdateWatchedFolders()
{
    std::vector<std::wstring>  folders;
    Location                   showing = m_context.browser.GetLocation();
    int                        row     = 0;



    if (m_folderWatch == nullptr)
    {
        return;
    }

    //  The shown folder's parent too: deleting the folder is a change there.
    if (showing.kind == Location::Kind::HostFolder && !showing.path.empty())
    {
        folders.push_back (showing.path);

        if (showing.path.size() > 3)
        {
            folders.push_back (BrowserRowPaths::GetParentFolder (showing.path));
        }
    }
    else if (!showing.path.empty())
    {
        folders.push_back (BrowserRowPaths::GetParentFolder (showing.path));
    }

    for (row = 0; row < m_context.treePane.GetVisibleCount(); row++)
    {
        const DxuiTreeNode *  node = m_context.treePane.GetNodeAt (row);
        Location              at;

        if (node != nullptr && node->expanded
            && m_context.browser.TryGetNodeLocation (node->id, at)
            && at.kind == Location::Kind::HostFolder && !at.path.empty())
        {
            folders.push_back (at.path);
        }
    }

    //  Casso's known folders file, which Casso writes while this window is open,
    //  and File Explorer's Quick access, which a pin made there changes.
    if (!m_context.app.baseDir.empty())
    {
        folders.push_back (m_context.app.baseDir);
    }

    if (!m_quickAccessDir.empty())
    {
        folders.push_back (m_quickAccessDir);
    }

    m_folderWatch->SetWatched (folders);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::IsSameFolder
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerFolderSync::IsSameFolder (const std::wstring & a, const std::wstring & b)
{
    return CompareStringOrdinal (a.c_str(), (int) a.size(), b.c_str(), (int) b.size(), TRUE) == CSTR_EQUAL;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::FindShownChanges
//
////////////////////////////////////////////////////////////////////////////////

const FolderChanges * ExplorerFolderSync::FindShownChanges (const std::vector<FolderChanges> & changes) const
{
    Location      showing  = m_context.browser.GetLocation();
    bool          isFolder = showing.kind == Location::Kind::HostFolder;
    bool          isImage  = showing.kind == Location::Kind::DiskImage || showing.kind == Location::Kind::DiskDirectory || showing.kind == Location::Kind::Partition;
    std::wstring  file     = showing.path.substr (0, showing.path.find (L'|'));
    std::wstring  shown;



    if (showing.path.empty())
    {
        return nullptr;
    }

    shown = isFolder ? showing.path : BrowserRowPaths::GetParentFolder (file);

    for (const FolderChanges & folder : changes)
    {
        if (IsSameFolder (folder.GetDirectory(), shown) && (!isImage || folder.IsAffected (TreeModel::GetLeaf (file))))
        {
            return &folder;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::FollowRenames
//
//  The tree's nodes for what was renamed take their new ids, so a renamed folder
//  stays open. A change reported inside it is for its old path, and is moved to
//  the new one. Returns whether the tree has a renamed node.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerFolderSync::FollowRenames (std::vector<FolderChanges> & inOutChanges)
{
    HostPathMove  move;
    bool          readCasso = false;
    bool          isMoved   = false;



    for (size_t i = 0; i < inOutChanges.size(); i++)
    {
        for (const FolderChanges::Entry & entry : inOutChanges[i].GetEntries())
        {
            if (!m_context.browser.TryFollowRename (inOutChanges[i].GetDirectory(), entry, move, readCasso))
            {
                continue;
            }

            isMoved = true;
            m_context.treePane.MoveNodes (move);

            if (readCasso)
            {
                m_context.treePane.ReloadChildren (TreeModel::kCassoRootId);
            }

            for (FolderChanges & other : inOutChanges)
            {
                std::wstring  directory = other.GetDirectory();

                if (move.Apply (directory) == HostPathMove::Effect::Moved)
                {
                    other.SetDirectory (directory);
                }
            }
        }
    }

    return isMoved;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::RefreshOpenTreeFolders
//
//  Updates the children of each tree node that the changes are in: a folder's
//  subfolders, or a disk image's directories. A file written in a folder doesn't
//  change the folder's nodes, and an image is read again only when the image
//  itself changed. Returns whether any node's children changed.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerFolderSync::RefreshOpenTreeFolders (const std::vector<FolderChanges> & changes)
{
    std::vector<std::pair<std::wstring, const FolderChanges *>>  stale;
    TreeModel                                                  & model    = m_context.browser.GetTreeModel();
    int                                                          row      = 0;
    bool                                                         reloaded = false;



    for (row = 0; row < m_context.treePane.GetVisibleCount(); row++)
    {
        const DxuiTreeNode *  node = m_context.treePane.GetNodeAt (row);
        Location              at;

        //  A closed folder is read again too, so its first subfolder gives it
        //  a chevron.
        if (node != nullptr
            && m_context.browser.TryGetNodeLocation (node->id, at) && !at.path.empty()
            && (node->expanded || at.kind == Location::Kind::HostFolder))
        {
            bool          isFolder = at.kind == Location::Kind::HostFolder;
            std::wstring  file     = at.path.substr (0, at.path.find (L'|'));
            std::wstring  holder   = isFolder ? at.path : BrowserRowPaths::GetParentFolder (at.path);

            for (const FolderChanges & folder : changes)
            {
                if (IsSameFolder (folder.GetDirectory(), holder) && (isFolder || folder.IsAffected (TreeModel::GetLeaf (file))))
                {
                    stale.emplace_back (node->id, isFolder ? &folder : nullptr);
                }
            }
        }
    }

    //  In row order, so a parent goes first; a node its parent's change took
    //  away has no row by the time its turn comes, and is passed over. An image
    //  or an archive that changed has no folder here, and is read again.
    for (const auto & [id, folder] : stale)
    {
        TreeModel::HostUpdate  update = TreeModel::HostUpdate::Unread;

        if (!m_context.treePane.HasNode (id))
        {
            continue;
        }

        if (folder != nullptr)
        {
            update = model.UpdateHostListing (id, *folder);
        }

        if (update == TreeModel::HostUpdate::Current || (update == TreeModel::HostUpdate::Unread && model.IsHostListingCurrent (id)))
        {
            continue;
        }

        if (update == TreeModel::HostUpdate::Unread)
        {
            model.Invalidate (id);
        }

        m_context.treePane.ReloadChildren (id);
        reloaded = true;
    }

    return reloaded;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::RefreshChangedFolders
//
//  Runs once a burst has settled, and updates the tree and the list for what the
//  watcher reported.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerFolderSync::RefreshChangedFolders()
{
    std::vector<FolderChanges>    changes;
    const FolderChanges         * shown   = nullptr;
    bool                          isMoved = false;



    if (m_folderWatch == nullptr)
    {
        return;
    }

    //  Not while a rename is open or a button is down: the rows under either
    //  would change. The changes wait, and the timer tries again.
    if (m_context.rename.IsRenaming() || m_context.listPane.IsBusy() || m_context.treePane.IsInteracting())
    {
        SetTimer (m_context.window.GetHwnd(), (UINT_PTR) AppTimerId::ExplorerFolder, CassoExplorerWindow::kFolderSettleMs, nullptr);
        return;
    }

    if (!m_folderWatch->TakeChanged (changes))
    {
        return;
    }

    ReloadKnownFoldersIfChanged();
    RefreshQuickAccessIfChanged();

    isMoved = FollowRenames (changes);

    //  A folder written to often -- a disk image Casso has mounted, say --
    //  must not cost the tree or the list anything when neither shows it.
    if (RefreshOpenTreeFolders (changes) || isMoved)
    {
        UpdateWatchedFolders();
    }

    //  The folder shown was deleted: the change is its parent's, so the list
    //  moves up, as Explorer's does, rather than staying on what is gone.
    if (m_context.browser.GetBrowserModel().HasTabs() && m_context.browser.GetLoader().LeaveMissingLocation())
    {
        m_context.listPane.FillList();
        return;
    }

    shown = m_context.browser.GetBrowserModel().HasTabs() ? FindShownChanges (changes) : nullptr;

    if (shown != nullptr)
    {
        UpdateList (*shown);
    }

    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::UpdateList
//
//  The same files stay selected, and the view stays on the same files, by the
//  rules RefreshAnchor sets out: a file added or removed elsewhere in the folder
//  is no reason to lose the selection or to move what is on screen. A selected
//  file that was renamed is selected under its new name.
//
//  The preview is read again only when a selected file is one that changed.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerFolderSync::UpdateList (const FolderChanges & changes)
{
    HRESULT                          hr        = S_OK;
    CassoExplorerBrowser::RowUpdate  update    = CassoExplorerBrowser::RowUpdate::Unread;
    bool                             isStale   = false;
    std::vector<std::wstring>        keys;
    RefreshAnchor::Before            before;
    RefreshAnchor::After             after;



    //  The view as it stands, in keys, before the rows under it change.
    m_context.browser.GetSelection().GetRowKeys (before.keys);
    m_context.listPane.CaptureView (before);

    for (int row : before.selected)
    {
        isStale = isStale || (row >= 0 && (size_t) row < m_context.browser.GetRows().size() && changes.IsAffected (m_context.browser.GetRows()[(size_t) row].name));
    }

    for (const FolderChanges::Entry & entry : changes.GetEntries())
    {
        if (!entry.oldName.empty())
        {
            std::replace (before.keys.begin(), before.keys.end(), BrowserSelection::MakeKey (entry.oldName, 0), BrowserSelection::MakeKey (entry.name, 0));
        }
    }

    update = m_context.browser.UpdateHostRows (changes);

    if (update == CassoExplorerBrowser::RowUpdate::Current && !isStale)
    {
        return;
    }

    if (update == CassoExplorerBrowser::RowUpdate::Unread)
    {
        //  Read without restoring the selection, since both it and the view
        //  come from the anchor.
        hr = m_context.browser.Reload (false);
        IGNORE_RETURN_VALUE (hr, S_OK);

        isStale = true;
    }

    m_context.browser.GetSelection().GetRowKeys (keys);
    after   = RefreshAnchor::Compute (before, keys);
    isStale = isStale || after.selected.size() != before.selected.size();

    //  The selection is set before the list is filled, so the preview pane
    //  doesn't close and reopen in between.
    if (isStale)
    {
        m_context.browser.GetSelection().SetSelectedRows (after.selected);
    }
    else
    {
        m_context.browser.GetSelection().MoveSelection (after.selected);
    }

    m_context.listPane.FillList();
    m_context.listPane.RestoreView (after);

    if (isStale)
    {
        m_context.preview.FillPreview();
    }

    m_context.statusBar.Fill();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::StartWatch
//
//  Posting is all that happens on the watcher's thread; the settle timer and
//  the re-read run here.
//
//  The watch on the folders on display, and the polls for drives and
//  Quick access; a change posted by the watch, and its settle timer.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerFolderSync::StartWatch()
{
    if (m_context.app.watcher == nullptr)
    {
        return;
    }

    m_folderWatch = std::make_unique<FolderWatch> (*m_context.app.watcher);

    m_folderWatch->SetOnChanged ([this] ()
    {
        PostMessageW (m_context.window.GetHwnd(), (UINT) AppMessage::ExplorerFolderChanged, 0, 0);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::StartPolling
//
//  The drives attached at the start, the drive letters polled and Windows'
//  device notifications watched for others, and the folder of File
//  Explorer's Quick access, with its file's last write.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerFolderSync::StartPolling()
{
    PWSTR    recent = nullptr;
    HRESULT  hr     = S_OK;



    m_driveMask = GetLogicalDrives();
    m_mediaMask = m_mediaWatch.GetMask (m_driveMask);
    m_mediaWatch.Start (kDrivePollMs);
    CheckDrives();
    SetTimer (m_context.window.GetHwnd(), (UINT_PTR) AppTimerId::ExplorerDrive, kDrivePollMs, nullptr);

    hr = m_deviceWatch.Start ([this]() { HandleDeviceChange(); });
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = SHGetKnownFolderPath (FOLDERID_Recent, 0, nullptr, &recent);

    if (SUCCEEDED (hr))
    {
        m_quickAccessDir   = std::wstring (recent) + L"\\AutomaticDestinations";
        m_quickAccessStamp = GetQuickAccessStamp (m_quickAccessDir);
        m_recentStamp      = GetFileStamp (recent) ^ GetFileStamp (m_quickAccessDir + L"\\" + kRecentItemsFile);
    }

    CoTaskMemFree (recent);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::HandleFolderChanged
//
//  A burst of changes settles before a re-read, for no longer than
//  kFolderMaxSettleMs from its first.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerFolderSync::HandleFolderChanged()
{
    ULONGLONG  now = GetTickCount64();



    if (m_firstChangeMs == 0)
    {
        m_firstChangeMs = now;
    }

    if (now - m_firstChangeMs < CassoExplorerWindow::kFolderMaxSettleMs)
    {
        SetTimer (m_context.window.GetHwnd(), (UINT_PTR) AppTimerId::ExplorerFolder, CassoExplorerWindow::kFolderSettleMs, nullptr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync::HandleSettleTimer
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerFolderSync::HandleSettleTimer()
{
    KillTimer (m_context.window.GetHwnd(), (UINT_PTR) AppTimerId::ExplorerFolder);
    m_firstChangeMs = 0;
    RefreshChangedFolders();
}