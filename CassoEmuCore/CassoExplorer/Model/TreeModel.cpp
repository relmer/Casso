#include "Pch.h"

#include "CassoExplorer/Model/TreeModel.h"
#include "CassoExplorer/Model/FilesystemChoices.h"
#include "Core/PathResolver.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskCommandRunner.h"
#include "Machines/Apple2/Common/AppleFileName.h"
#include "Machines/Apple2/Common/BlankDiskBuilder.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Devices/Disk/MountDiagnosis.h"
#include "Devices/Disk/Archives/ContainerPath.h"
#include "Devices/Disk/Containers/ImageContainer.h"
#include "Devices/Disk/Partitions/PartitionAccess.h"
#include "Devices/Disk/Partitions/PhysicalCards.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::TreeModel
//
////////////////////////////////////////////////////////////////////////////////

TreeModel::TreeModel (IFileSystem & fs, HostFolderReader & hostFolders)
    : m_fs          (fs),
      m_hostFolders (hostFolders)
{
    m_childChecks.SetChecker ([this] (const std::wstring & path) { return HasTreeChildren (path); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::SetKnownFolders
//
////////////////////////////////////////////////////////////////////////////////

void TreeModel::SetKnownFolders (std::vector<std::wstring> folders)
{
    m_knownFolders = std::move (folders);

    m_children.erase (kCassoRootId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::IsKnownFolder
//
//  Case and a trailing separator do not make a different folder.
//
////////////////////////////////////////////////////////////////////////////////

bool TreeModel::IsKnownFolder (const std::wstring & path) const
{
    std::wstring  wanted = path;



    while (wanted.size() > 3 && (wanted.back() == L'\\' || wanted.back() == L'/'))
    {
        wanted.pop_back();
    }

    for (std::wstring known : m_knownFolders)
    {
        while (known.size() > 3 && (known.back() == L'\\' || known.back() == L'/'))
        {
            known.pop_back();
        }

        if (_wcsicmp (known.c_str(), wanted.c_str()) == 0)
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::SetDrives
//
////////////////////////////////////////////////////////////////////////////////

void TreeModel::SetDrives (std::vector<std::wstring> driveRoots)
{
    m_drives = std::move (driveRoots);

    m_children.erase (kThisPcRootId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::SetStorageCards
//
////////////////////////////////////////////////////////////////////////////////

void TreeModel::SetStorageCards (std::vector<StorageCardTreeEntry> cards)
{
    m_storageCards = std::move (cards);

    m_children.erase (kThisPcRootId);
    m_children.erase (kDesktopRootId);
    std::erase_if (m_children, [] (const auto & child) { return child.first.starts_with (kStorageCardTag); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::MakeFolderId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeModel::MakeFolderId (bool underCasso, const std::wstring & path)
{
    return std::wstring (underCasso ? kCassoRootId : kThisPcRootId) + path;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::MakeImageId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeModel::MakeImageId (bool underCasso, const std::wstring & path)
{
    return std::wstring (kImagePrefix) + (underCasso ? kCassoTag : kThisPcTag) + kSeparator + path;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::MakePartitionId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeModel::MakePartitionId (bool underCasso, const std::wstring & path)
{
    return std::wstring (kPartitionPrefix) + (underCasso ? kCassoTag : kThisPcTag) + kSeparator + path;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::MakePartitionGroupId
//
//  The root tag, the operating system's volume kind as a number, then the
//  image's path.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeModel::MakePartitionGroupId (bool underCasso, const std::wstring & path, VolumeKind system)
{
    return std::wstring (kGroupPrefix) + (underCasso ? kCassoTag : kThisPcTag) + kSeparator + std::to_wstring ((int) system) + kSeparator + path;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::MakeDirectoryId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeModel::MakeDirectoryId (bool underCasso, const std::wstring & path, const std::string & inner, size_t occurrence)
{
    std::wstring  id = std::wstring (kDirectoryPrefix) + (underCasso ? kCassoTag : kThisPcTag) + kSeparator + path
                     + kSeparator + TextEncoding::NarrowToWide (inner);



    //  A damaged directory can hold two entries of the same name, which would
    //  otherwise share an id. The first keeps the plain one.
    if (occurrence > 0)
    {
        id += kSeparator + std::to_wstring (occurrence);
    }

    return id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::IsUnderCasso
//
//  A folder's id starts with the Casso node's; an image's or a directory's
//  has the Casso tag after its prefix.
//
////////////////////////////////////////////////////////////////////////////////

bool TreeModel::IsUnderCasso (const std::wstring & id)
{
    bool          underCasso = false;
    std::wstring  path;
    std::string   inner;



    return id.starts_with (kCassoRootId) ? id != kCassoRootId
                                         : TryParseImageOrDirectoryId (id, underCasso, path, inner) && underCasso;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::TryParseImageOrDirectoryId
//
////////////////////////////////////////////////////////////////////////////////

bool TreeModel::TryParseImageOrDirectoryId (
    const std::wstring  & id,
    bool                & outUnderCasso,
    std::wstring        & outPath,
    std::string         & outInner)
{
    size_t        prefixLength = 0;
    size_t        firstBar     = 0;
    size_t        secondBar    = 0;
    std::wstring  tag;



    outUnderCasso = false;
    outPath.clear();
    outInner.clear();

    if (id.rfind (kImagePrefix, 0) == 0)
    {
        prefixLength = wcslen (kImagePrefix);
    }
    else if (id.rfind (kDirectoryPrefix, 0) == 0)
    {
        prefixLength = wcslen (kDirectoryPrefix);
    }
    else
    {
        return false;
    }

    firstBar = id.find (kSeparator, prefixLength);

    if (firstBar == std::wstring::npos)
    {
        return false;
    }

    tag           = id.substr (prefixLength, firstBar - prefixLength);
    outUnderCasso = tag == kCassoTag;
    secondBar     = id.find (kSeparator, firstBar + 1);

    //  A partition's step is part of the image's path.
    while (secondBar != std::wstring::npos)
    {
        size_t        nextBar   = id.find (kSeparator, secondBar + 1);
        std::wstring  step      = id.substr (secondBar + 1, (nextBar == std::wstring::npos) ? std::wstring::npos : nextBar - secondBar - 1);
        int           partition = 0;

        if (!PartitionAccess::TryParseStepName (TextEncoding::WideToNarrow (step), partition))
        {
            break;
        }

        secondBar = nextBar;
    }

    if (secondBar == std::wstring::npos)
    {
        outPath = id.substr (firstBar + 1);
    }
    else
    {
        size_t        thirdBar = id.find (kSeparator, secondBar + 1);
        std::wstring  inner    = id.substr (secondBar + 1, (thirdBar == std::wstring::npos) ? std::wstring::npos : thirdBar - secondBar - 1);

        outPath  = id.substr (firstBar + 1, secondBar - firstBar - 1);
        outInner = TextEncoding::WideToNarrow (inner);
    }

    return !outPath.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::GetLeaf
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeModel::GetLeaf (const std::wstring & path)
{
    size_t  cut = path.find_last_of (L"\\/");



    if (cut == std::wstring::npos)
    {
        return path;
    }

    return path.substr (cut + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::IsNavRootShown
//
//  Casso Explorer's own value where the user set one; otherwise what File
//  Explorer's pane does. Without the shell's roots, This PC shows alone.
//
////////////////////////////////////////////////////////////////////////////////

bool TreeModel::IsNavRootShown (NavRoot root) const
{
    const std::optional<bool>  & chosen   = (root == NavRoot::ThisPc)  ? m_navOptions.showThisPc
                                          : (root == NavRoot::Network) ? m_navOptions.showNetwork
                                                                       : m_navOptions.showLibraries;
    bool                         explorer = root == NavRoot::ThisPc;



    for (const IShellItemVerbs::ShellFolderItem & item : m_navRoots)
    {
        bool  matches = (root == NavRoot::ThisPc  && item.isThisPc)
                     || (root == NavRoot::Network && item.isNetwork)
                     || (root == NavRoot::Libraries && item.isLibraries);

        if (matches)
        {
            explorer = item.shownByShell;
        }
    }

    return chosen.value_or (explorer);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::GetRoots
//
////////////////////////////////////////////////////////////////////////////////

void TreeModel::GetRoots (std::vector<TreeNode> & outNodes) const
{
    TreeNode  casso = MakeRootNode (kCassoRootId);
    TreeNode  pc    = MakeRootNode (kThisPcRootId);
    TreeNode  bin   = MakeRootNode (Location::kRecycleBinId);
    size_t    rest  = 0;



    //  CassoLink first, at the top of the pane, then Casso.
    outNodes.clear();
    if (m_showCassoLink)
    {
        outNodes.push_back (MakeRootNode (kCassoLinkRootId));
        outNodes.back().id = kLinkCopyTag + outNodes.back().id;
    }

    outNodes.push_back (casso);

    //  With the all-folders option on, Explorer's pane has the desktop alone, with
    //  everything else under it.
    if (m_navOptions.showAllFolders && m_shellVerbs != nullptr)
    {
        outNodes.push_back (MakeRootNode (kDesktopRootId));
        return;
    }

    //  Without the shell's roots: This PC under its line, then the bin.
    if (m_navRoots.empty())
    {
        if (IsNavRootShown (NavRoot::ThisPc))
        {
            outNodes.push_back (pc);
        }

        if (m_showCassoLink)
        {
            outNodes.push_back (MakeRootNode (kCassoLinkRootId));
        }

        if (m_navOptions.showAllFolders)
        {
            outNodes.push_back (bin);
        }

        if (outNodes.size() > 2)
        {
            outNodes[2].dividerAbove = true;
        }

        return;
    }

    //  Explorer's order: Home, Gallery and OneDrive; a line; the pinned
    //  folders, then the frequent ones; a line; the rest, with Casso's own This PC where the shell's
    //  is; the Recycle Bin last, as with all folders shown.
    for (const IShellItemVerbs::ShellFolderItem & root : m_navRoots)
    {
        if (root.leading)
        {
            outNodes.push_back (MakeShellNode (root));
        }
    }

    //  Quick access lists its folders without opening them, as Explorer's
    //  pane does; each one opens under its own drive.
    for (size_t i = 0; i < m_pinned.size(); i++)
    {
        outNodes.push_back (MakeShellNode (m_pinned[i]));
        outNodes.back().dividerAbove = i == 0;
        outNodes.back().canExpand    = false;
        outNodes.back().pinned       = m_pinned[i].isPinned;
    }

    rest = outNodes.size();

    for (const IShellItemVerbs::ShellFolderItem & root : m_navRoots)
    {
        bool  hidden = (root.isThisPc    && !IsNavRootShown (NavRoot::ThisPc))
                    || (root.isNetwork   && !IsNavRootShown (NavRoot::Network))
                    || (root.isLibraries && !IsNavRootShown (NavRoot::Libraries));

        if (root.leading || root.isRecycleBin || hidden || IsHiddenDrive (root.path))
        {
            continue;
        }

        outNodes.push_back (root.isThisPc ? pc : MakeShellNode (root));

        if (root.isThisPc && m_showCassoLink)
        {
            outNodes.push_back (MakeRootNode (kCassoLinkRootId));
        }
    }

    if (rest < outNodes.size())
    {
        outNodes[rest].dividerAbove = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::MakeRootNode
//
//  Casso's root, This PC, the Recycle Bin, or the desktop's namespace. The
//  Recycle Bin has no folders to expand.
//
////////////////////////////////////////////////////////////////////////////////

TreeNode TreeModel::MakeRootNode (const std::wstring & id) const
{
    TreeNode  node;



    node.id        = id;
    node.label     = GetRootLabel (id);
    node.canExpand = id != Location::kRecycleBinId;

    if (id == kCassoRootId)
    {
        node.kind     = TreeNode::Kind::CassoRoot;
        node.location = Location::MakeRoot (kCassoRootId);
    }
    else if (id == kThisPcRootId)
    {
        node.kind     = TreeNode::Kind::ThisPcRoot;
        node.location = Location::MakeRoot (kThisPcRootId);
    }
    else if (id == kCassoLinkRootId)
    {
        node.kind     = TreeNode::Kind::CassoLinkRoot;
        node.location = Location::MakeRoot (kCassoLinkRootId);
    }
    else if (id == kStockDisksId || id == kDemoDisksId)
    {
        node.kind      = TreeNode::Kind::CassoRoot;
        node.location  = Location::MakeRoot (id);
        node.canExpand = false;
    }
    else if (id == kDriveTestId)
    {
        node.kind      = TreeNode::Kind::DriveTest;
        node.location  = Location::MakeRoot (id);
        node.canExpand = false;
    }
    else if (id == Location::kRecycleBinId)
    {
        node.kind     = TreeNode::Kind::RecycleBinRoot;
        node.location = Location::MakeRecycleBin();
    }
    else
    {
        node.kind     = TreeNode::Kind::ShellRoot;
        node.label    = L"Desktop";
        node.iconId   = L"shell:Desktop";
        node.location = Location::MakeShellFolder (IShellItemVerbs::kDesktopNamespaceId, node.label);
    }

    return node;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::ListDesktopRoot
//
//  The desktop's folders in the shell's order, with Casso's own This PC and
//  Recycle Bin in theirs, and the roots the pane's options hide left out.
//
//  A folder listed twice is listed once, in its later place: once Quick
//  access is read, the shell's desktop has a second item for Downloads, which
//  sorts ahead of Home.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TreeModel::ListDesktopRoot (std::vector<TreeNode> & outNodes)
{
    HRESULT                                        hr = S_OK;
    std::vector<IShellItemVerbs::ShellFolderItem>  items;



    outNodes.clear();

    CBREx (m_shellVerbs != nullptr, E_NOTIMPL);

    hr = m_shellVerbs->ListDesktopNamespace (items);
    CHR (hr);

    for (auto item = items.begin(); item != items.end(); item++)
    {
        bool  repeated = std::any_of (item + 1, items.end(), [&item] (const IShellItemVerbs::ShellFolderItem & later)
                                      { return _wcsicmp (later.id.c_str(), item->id.c_str()) == 0; });
        bool  hidden   = repeated
                      || (item->isThisPc    && !IsNavRootShown (NavRoot::ThisPc))
                      || (item->isNetwork   && !IsNavRootShown (NavRoot::Network))
                      || (item->isLibraries && !IsNavRootShown (NavRoot::Libraries));

        if (hidden || IsHiddenDrive (item->path))
        {
            continue;
        }

        outNodes.push_back (item->isThisPc     ? MakeRootNode (kThisPcRootId)
                          : item->isRecycleBin ? MakeRootNode (Location::kRecycleBinId)
                          :                      MakeShellNode (*item));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::RefreshShellRoots
//
////////////////////////////////////////////////////////////////////////////////

void TreeModel::RefreshShellRoots()
{
    HRESULT  hr = S_OK;



    m_navRoots.clear();
    m_pinned.clear();

    if (m_shellVerbs == nullptr)
    {
        return;
    }

    hr = m_shellVerbs->ListNavigationRoots (m_navRoots);

    if (FAILED (hr))
    {
        m_navRoots.clear();
        return;
    }

    hr = m_shellVerbs->ListPinnedFolders (m_pinned);

    if (FAILED (hr))
    {
        m_pinned.clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::IsPinnedFolder
//
////////////////////////////////////////////////////////////////////////////////

bool TreeModel::IsPinnedFolder (const std::wstring & path) const
{
    return std::any_of (m_pinned.begin(), m_pinned.end(), [&path] (const IShellItemVerbs::ShellFolderItem & folder)
    {
        return folder.isPinned && _wcsicmp (folder.path.c_str(), path.c_str()) == 0;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::IsFrequentFolder
//
//  In Quick access without a pin.
//
////////////////////////////////////////////////////////////////////////////////

bool TreeModel::IsFrequentFolder (const std::wstring & path) const
{
    return std::any_of (m_pinned.begin(), m_pinned.end(), [&path] (const IShellItemVerbs::ShellFolderItem & folder)
    {
        return !folder.isPinned && _wcsicmp (folder.path.c_str(), path.c_str()) == 0;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::MakeShellNode
//
////////////////////////////////////////////////////////////////////////////////

TreeNode TreeModel::MakeShellNode (const IShellItemVerbs::ShellFolderItem & item) const
{
    TreeNode  node;



    node.label  = item.name;
    node.iconId = item.iconId;

    if (!item.path.empty() && !item.isFile)
    {
        //  A drive at the top level, as a removable drive is, is grayed when
        //  it can't be read, as it is under This PC.
        bool  isDrive = item.path.size() <= 3 && item.path.size() >= 2 && item.path[1] == L':';
        bool  exists  = !isDrive || !m_directoryProbe || m_directoryProbe (item.path);

        node.id        = MakeFolderId (false, item.path);
        node.kind      = TreeNode::Kind::HostFolder;
        node.location  = Location::MakeHostFolder (item.path);
        node.missing   = !exists;
        node.canExpand = exists;
    }
    else
    {
        node.id        = std::wstring (kShellRootTag) + item.id;
        node.kind      = TreeNode::Kind::ShellRoot;
        node.location  = Location::MakeShellFolder (item.id, item.name);
        node.canExpand = item.hasSubfolders;
    }

    return node;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::ListShellFolders
//
//  The folders under a shell root, as Explorer's tree lists them.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TreeModel::ListShellFolders (const std::wstring & id, std::vector<TreeNode> & outNodes)
{
    HRESULT                                        hr      = S_OK;
    std::vector<IShellItemVerbs::ShellFolderItem>  items;
    bool                                           fetched = false;



    CBREx (m_shellVerbs != nullptr || m_shellFetch, E_NOTIMPL);

    //  Still being read: nothing yet, and nothing kept, so the next ask
    //  takes it.
    if (m_shellFetch)
    {
        fetched = m_shellFetch (id, items);
        CBREx (fetched, S_FALSE);   // EHM-ALLOW-SFALSE: still being read; GetChildren keeps nothing for it
    }
    else
    {
        hr = m_shellVerbs->ListShellFolder (id, items);
        CHR (hr);
    }

    for (const IShellItemVerbs::ShellFolderItem & item : items)
    {
        if (item.isFolder && !HostFolderReader::IsShellImage (item))
        {
            outNodes.push_back (MakeShellNode (item));
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::GetRootLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeModel::GetRootLabel (const std::wstring & id)
{
    if (id == kCassoRootId)
    {
        return L"Casso";
    }

    if (id == kThisPcRootId)
    {
        return L"This PC";
    }

    if (id == kCassoLinkRootId)
    {
        return L"CassoLink";
    }

    if (id == kStockDisksId)
    {
        return L"Stock disks";
    }

    if (id == kDemoDisksId)
    {
        return L"Demo disks";
    }

    if (id == kDriveTestId)
    {
        return L"Drive Test";
    }

    if (id == Location::kRecycleBinId)
    {
        return L"Recycle Bin";
    }

    if (id.starts_with (kLinkRootTag) && id.find (kSeparator) == std::wstring::npos)
    {
        return id.substr (wcslen (kLinkRootTag));
    }

    return std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::SetLinks
//
////////////////////////////////////////////////////////////////////////////////

void TreeModel::SetLinks (std::vector<LinkTreeEntry> links)
{
    for (const LinkTreeEntry & link : m_links)
    {
        m_children.erase (MakeLinkId (link.name));
    }

    m_children.erase (kCassoLinkRootId);
    m_realLinks = std::move (links);
    m_links     = m_realLinks;
    m_links.insert (m_links.end(), m_sampleLinks.begin(), m_sampleLinks.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::SetSampleLinks
//
////////////////////////////////////////////////////////////////////////////////

void TreeModel::SetSampleLinks (std::vector<LinkTreeEntry> samples)
{
    std::vector<LinkTreeEntry>  real = m_realLinks;



    m_sampleLinks = std::move (samples);
    SetLinks (std::move (real));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::SetFullSendFolder
//
////////////////////////////////////////////////////////////////////////////////

void TreeModel::SetFullSendFolder (std::wstring folder)
{
    m_children.erase (kCassoLinkRootId);
    m_fullSendFolder = std::move (folder);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::SetSampleDisksFolder
//
////////////////////////////////////////////////////////////////////////////////

void TreeModel::SetSampleDisksFolder (std::wstring folder)
{
    m_children.erase (kCassoRootId);
    m_sampleDisksFolder = std::move (folder);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::IsLinkFolder
//
////////////////////////////////////////////////////////////////////////////////

bool TreeModel::IsLinkFolder (const std::wstring & path) const
{
    bool  sent = !m_fullSendFolder.empty() && _wcsicmp (path.c_str(), m_fullSendFolder.c_str()) == 0;



    return sent || std::any_of (m_links.begin(), m_links.end(), [&path] (const LinkTreeEntry & link)
    {
        return !link.folder.empty() && _wcsicmp (path.c_str(), link.folder.c_str()) == 0;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::GetLinkFolders
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> TreeModel::GetLinkFolders() const
{
    std::vector<std::wstring>  folders;



    if (!m_fullSendFolder.empty())
    {
        folders.push_back (m_fullSendFolder);
    }

    for (const LinkTreeEntry & link : m_links)
    {
        if (!link.folder.empty())
        {
            folders.push_back (link.folder);
        }
    }

    return folders;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::SetUnseenFiles
//
////////////////////////////////////////////////////////////////////////////////

void TreeModel::SetUnseenFiles (const std::wstring & folder, int count)
{
    for (const LinkTreeEntry & link : m_links)
    {
        m_children.erase (MakeLinkId (link.name));
    }

    m_children.erase (kCassoLinkRootId);
    m_unseen[folder] = count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::GetUnseenFiles
//
////////////////////////////////////////////////////////////////////////////////

int TreeModel::GetUnseenFiles (const std::wstring & folder) const
{
    auto  found = m_unseen.find (folder);



    return found == m_unseen.end() ? 0 : found->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::IsReceivedFile
//
////////////////////////////////////////////////////////////////////////////////

bool TreeModel::IsReceivedFile (const std::wstring & name)
{
    std::wstring  extension = std::filesystem::path (name).extension().wstring();



    return std::none_of (std::begin (kNotReceived), std::end (kNotReceived), [&extension] (const wchar_t * other) { return _wcsicmp (extension.c_str(), other) == 0; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::MakeLinkId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeModel::MakeLinkId (const std::wstring & name)
{
    return kLinkRootTag + name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::MakeLinkDriveId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeModel::MakeLinkDriveId (const std::wstring & name, int slot, int drive)
{
    return std::format (L"{}{}{}{},{}", kLinkRootTag, name, kSeparator, slot, drive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::TryParseLinkId
//
//  A link's root has slot and drive 0.
//
////////////////////////////////////////////////////////////////////////////////

bool TreeModel::TryParseLinkId (const std::wstring & copyOrId, std::wstring & outName, int & outSlot, int & outDrive)
{
    std::wstring  id    = StripLinkCopy (copyOrId);
    size_t        bar   = id.find (kSeparator);
    size_t        comma = std::wstring::npos;
    bool          link  = id.starts_with (kLinkRootTag) && id.size() > wcslen (kLinkRootTag);



    outName  = std::wstring();
    outSlot  = 0;
    outDrive = 0;

    if (link)
    {
        outName = id.substr (wcslen (kLinkRootTag), bar == std::wstring::npos ? std::wstring::npos : bar - wcslen (kLinkRootTag));

        if (bar != std::wstring::npos)
        {
            comma = id.find (L',', bar);
            link  = comma != std::wstring::npos
                 && swscanf_s (id.c_str() + bar + 1, L"%d,%d", &outSlot, &outDrive) == 2
                 && outSlot >= 1 && outSlot <= 7 && outDrive >= 1;
        }
    }

    return link;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::StripLinkCopy
//
//  The id of the node a link's second copy repeats, or the id itself.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeModel::StripLinkCopy (const std::wstring & id)
{
    return id.starts_with (kLinkCopyTag) ? id.substr (wcslen (kLinkCopyTag)) : id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::GetLinkDriveLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeModel::GetLinkDriveLabel (int slot, int drive)
{
    return std::format (L"Slot {}, Drive {}", slot, drive);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::GetLinkDriveLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeModel::GetLinkDriveLabel (const LinkTreeEntry::Drive & drive)
{
    std::wstring  label = GetLinkDriveName (drive);



    //  A Sider's partition label has its volume's name, and its whole drive
    //  has no volume.
    if (drive.isWholeDrive)
    {
        return label;
    }

    if (drive.empty && drive.isBlockDevice)
    {
        label += L" (no disk)";
    }
    else if (drive.empty)
    {
        //  No address field was found: no disk, or one never formatted, which
        //  the drive reads alike.
        label += L" (no disk or unformatted)";
    }
    else if (drive.thirteenSector)
    {
        label += L" (13-sector disk)";
    }
    else if (!drive.volume.empty())
    {
        label += L": " + drive.volume;
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::GetLinkDriveName
//
//  The drive without its disk: "Internal Apple 3.5 (800K) S5,D1".
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeModel::GetLinkDriveName (const LinkTreeEntry::Drive & drive)
{
    std::wstring  name = drive.isBlockDevice ? GetBlockDeviceLabel (drive) : std::format (L"5.25 drive (140K) S{},D{}", drive.slot, drive.drive);



    return drive.isInternal ? L"Internal " + name : name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::GetLinkDriveTip
//
//  Where the drive is on the Apple: "Slot 5, SmartPort unit 3", "Slot 7,
//  ProDOS drive 2", or "Slot 6, Drive 1".
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeModel::GetLinkDriveTip (const LinkTreeEntry::Drive & drive)
{
    if (!drive.isBlockDevice)
    {
        return std::format (L"Slot {}, Drive {}", drive.slot, drive.drive);
    }

    if (drive.device.starts_with (L"."))
    {
        return std::wstring();
    }

    if (drive.partition != 0)
    {
        return std::format (L"Slot {}, Sider partition {}", drive.slot, drive.partition);
    }

    if (drive.isWholeDrive)
    {
        return std::format (L"Slot {}, Sider", drive.slot);
    }

    return std::format (L"Slot {}, {} {}", drive.slot, drive.isSmartPort ? L"SmartPort unit" : L"ProDOS drive", drive.unit);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::GetBlockDeviceLabel
//
//  "UniDisk 3.5 (800K) S5,D1": the drive's type, its size in K below a
//  megabyte and in MB from it, and where DOS and BASIC.SYSTEM find it. A
//  slot's third and later SmartPort units have no S,D, so they are labeled
//  with the unit: "Apple 3.5 (800K) S5, Unit 3". An Apple ///'s device is
//  labeled with its SOS name: ".D1, 140K". A Sider's whole drive is "Sider
//  (20 MB) S7", and its partition has the label of an image file's
//  partition: "Partition 18: HARD1 (2 MB)".
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeModel::GetBlockDeviceLabel (const LinkTreeEntry::Drive & drive)
{
    static constexpr uint32_t  kBlocksPerK    = 2;
    static constexpr uint32_t  kBlocksPerMb   = 2048;
    static constexpr int       kDrivesPerSlot = 2;
    std::wstring               size           = drive.blocks >= kBlocksPerMb ? std::format (L"{} MB", (drive.blocks + kBlocksPerMb / 2) / kBlocksPerMb)
                                                                             : std::format (L"{}K", drive.blocks / kBlocksPerK);
    std::wstring               place          = drive.unit <= kDrivesPerSlot ? std::format (L"S{},D{}", drive.slot, drive.unit)
                                                                             : std::format (L"S{}, Unit {}", drive.slot, drive.unit);



    if (drive.device.starts_with (L"."))
    {
        return std::format (L"{}, {}", drive.device, size);
    }

    if (drive.partition != 0)
    {
        return drive.device;
    }

    if (drive.isWholeDrive)
    {
        return std::format (L"Sider ({}) S{}", size, drive.slot);
    }

    return std::format (L"{} ({}) {}", GetBlockDeviceType (drive), size, place);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::GetBlockDeviceType
//
//  The drive's type from the name and type its SmartPort firmware reports,
//  or from its size when a ProDOS driver has no name for it.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeModel::GetBlockDeviceType (const LinkTreeEntry::Drive & drive)
{
    static constexpr Byte      kRamDisk    = 0x00;
    static constexpr Byte      kDisk35     = 0x01;
    static constexpr uint32_t  kBlocks140K = 280;
    std::wstring               upper       = drive.device;



    std::transform (upper.begin(), upper.end(), upper.begin(), towupper);

    if (upper.find (L"UNIDISK") != std::wstring::npos)
    {
        return L"UniDisk 3.5";
    }

    if (drive.isSmartPort && drive.kind == kDisk35)
    {
        return L"Apple 3.5";
    }

    if (upper == L"PROFILE")
    {
        return L"ProFile";
    }

    if (drive.isSmartPort && drive.kind == kRamDisk)
    {
        return L"RAM disk";
    }

    if (!drive.device.empty())
    {
        return drive.device;
    }

    return drive.blocks == kBlocks140K ? L"5.25 drive" : L"Disk";
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::AppendLinkRoots
//
////////////////////////////////////////////////////////////////////////////////

void TreeModel::AppendLinkRoots (std::vector<TreeNode> & outNodes, bool copy) const
{
    for (const LinkTreeEntry & link : m_links)
    {
        TreeNode  node;

        node.id        = MakeLinkId (link.name);
        node.kind      = TreeNode::Kind::CassoLinkConnection;
        std::wstring  shown = link.label.empty() ? link.name : link.label;

        node.label     = link.model.empty() ? shown : std::format (L"{} ({})", shown, link.model);
        node.location  = Location::MakeRoot (node.id);
        node.id        = copy ? kLinkCopyTag + node.id : node.id;
        node.offline   = !link.replying;
        node.warning   = !link.firewall.empty();
        node.transferring = link.transferring;
        node.canExpand = link.replying && !link.drives.empty();

        outNodes.push_back (node);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::GetLinkDriveTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeModel::GetLinkDriveTitle (const std::wstring & driveId) const
{
    std::wstring  name;
    int           slot  = 0;
    int           drive = 0;
    std::wstring  title;



    if (!TryParseLinkId (driveId, name, slot, drive))
    {
        return title;
    }

    title = GetLinkDriveLabel (slot, drive);

    for (const LinkTreeEntry & link : m_links)
    {
        for (const LinkTreeEntry::Drive & row : link.name == name ? link.drives : std::vector<LinkTreeEntry::Drive>())
        {
            if (row.slot == slot && row.drive == drive)
            {
                title = GetLinkDriveLabel (row);
            }
        }
    }

    return title;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::TryGetLinkDrive
//
////////////////////////////////////////////////////////////////////////////////

bool TreeModel::TryGetLinkDrive (const std::wstring & driveId, LinkTreeEntry::Drive & outDrive) const
{
    std::wstring  name;
    int           slot  = 0;
    int           drive = 0;



    if (!TryParseLinkId (driveId, name, slot, drive))
    {
        return false;
    }

    for (const LinkTreeEntry & link : m_links)
    {
        for (const LinkTreeEntry::Drive & row : link.name == name ? link.drives : std::vector<LinkTreeEntry::Drive>())
        {
            if (row.slot == slot && row.drive == drive)
            {
                outDrive = row;
                return true;
            }
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::IsThirteenSectorDrive
//
////////////////////////////////////////////////////////////////////////////////

bool TreeModel::IsThirteenSectorDrive (const std::wstring & driveId) const
{
    std::wstring  name;
    int           slot   = 0;
    int           drive  = 0;
    bool          is13   = false;



    if (!TryParseLinkId (driveId, name, slot, drive))
    {
        return is13;
    }

    for (const LinkTreeEntry & link : m_links)
    {
        for (const LinkTreeEntry::Drive & row : link.name == name ? link.drives : std::vector<LinkTreeEntry::Drive>())
        {
            is13 = is13 || (row.slot == slot && row.drive == drive && row.thirteenSector);
        }
    }

    return is13;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::ListLinkFolders
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TreeModel::ListLinkFolders (const std::wstring & driveId, std::vector<TreeNode> & outNodes) const
{
    HRESULT       hr     = S_OK;
    std::wstring  name;
    int           slot   = 0;
    int           drive  = 0;
    bool          parsed = TryParseLinkId (driveId, name, slot, drive) && drive != 0;



    CBREx (parsed, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    for (const LinkTreeEntry & link : m_links)
    {
        for (const LinkTreeEntry::Drive & row : link.name == name ? link.drives : std::vector<LinkTreeEntry::Drive>())
        {
            if (row.slot != slot || row.drive != drive)
            {
                continue;
            }

            //  A Sider's whole drive has its partitions under it.
            for (const LinkTreeEntry::Drive & part : (row.isWholeDrive && row.partition == 0) ? link.drives : std::vector<LinkTreeEntry::Drive>())
            {
                if (part.slot == slot && part.partition != 0)
                {
                    outNodes.push_back (MakeLinkDriveNode (name, part));
                }
            }

            for (const std::wstring & folder : row.folders)
            {
                TreeNode  node;

                node.id        = driveId + L"/" + folder;
                node.kind      = TreeNode::Kind::AppleDrive;
                node.label     = folder;
                node.location  = Location::MakeAppleDrive (driveId, TextEncoding::WideToNarrow (folder));
                node.canExpand = false;

                outNodes.push_back (node);
            }
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::GetLinkStatus
//
////////////////////////////////////////////////////////////////////////////////

bool TreeModel::GetLinkStatus (const std::wstring & name, std::wstring & outStatus) const
{
    auto  found = std::find_if (m_links.begin(), m_links.end(), [&name] (const LinkTreeEntry & link) { return link.name == name; });
    bool  waiting = found != m_links.end() && (!found->replying || (found->probing && found->drives.empty()));



    outStatus = waiting ? found->status : std::wstring();

    return waiting;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::IsLinkReplying
//
////////////////////////////////////////////////////////////////////////////////

bool TreeModel::IsLinkReplying (const std::wstring & name) const
{
    auto  found = std::find_if (m_links.begin(), m_links.end(), [&name] (const LinkTreeEntry & link) { return link.name == name; });



    return found != m_links.end() && found->replying;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::MakeLinkDriveNode
//
//  A Sider's whole drive expands to its partitions; any other drive, to its
//  top-level folders once its catalog is read.
//
////////////////////////////////////////////////////////////////////////////////

TreeNode TreeModel::MakeLinkDriveNode (const std::wstring & name, const LinkTreeEntry::Drive & drive)
{
    TreeNode  node;



    node.id        = MakeLinkDriveId (name, drive.slot, drive.drive);
    node.kind      = TreeNode::Kind::AppleDrive;
    node.label     = GetLinkDriveLabel (drive);
    node.location  = Location::MakeAppleDrive (node.id, std::string());
    node.canExpand = (drive.isWholeDrive && drive.partition == 0) || !drive.folders.empty();

    return node;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::ListLink
//
//  A link's drives once its Apple replies, and nothing before; the list has
//  the link's state then (GetLinkStatus). An ADTPro server has the folder it
//  shares.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TreeModel::ListLink (const std::wstring & name, std::vector<TreeNode> & outNodes)
{
    HRESULT                            hr     = S_OK;
    auto                               found  = std::find_if (m_links.begin(), m_links.end(), [&name] (const LinkTreeEntry & link) { return link.name == name; });
    bool                               known  = found != m_links.end();
    std::vector<LinkTreeEntry::Drive>  drives;



    CBREx (known, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    //  In the Apple's order: by slot, then by its drive or unit.
    drives = found->replying ? found->drives : std::vector<LinkTreeEntry::Drive>();

    std::stable_sort (drives.begin(), drives.end(), [] (const LinkTreeEntry::Drive & a, const LinkTreeEntry::Drive & b)
    {
        int  aNumber = a.isBlockDevice ? a.unit : a.drive;
        int  bNumber = b.isBlockDevice ? b.unit : b.drive;

        return (a.slot != b.slot) ? a.slot < b.slot : aNumber < bNumber;
    });

    //  A Sider's partitions are under its whole drive.
    for (const LinkTreeEntry::Drive & drive : drives)
    {
        if (drive.partition == 0)
        {
            outNodes.push_back (MakeLinkDriveNode (name, drive));
        }
    }

    if (!found->folder.empty())
    {
        TreeNode  shared;

        shared.id       = kAdtProId + found->folder;
        shared.kind     = TreeNode::Kind::HostFolder;
        shared.label    = std::filesystem::path (found->folder).filename().wstring();
        shared.label    = shared.label.empty() ? found->folder : shared.label;
        shared.location = Location::MakeHostFolder (found->folder);
        shared.unseen   = GetUnseenFiles (found->folder);
        shared.transferring = found->transferring;
        outNodes.push_back (shared);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::Invalidate
//
////////////////////////////////////////////////////////////////////////////////

void TreeModel::Invalidate (const std::wstring & id)
{
    m_children.erase (id);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::InvalidateAll
//
////////////////////////////////////////////////////////////////////////////////

void TreeModel::InvalidateAll()
{
    m_children.clear();
    m_childChecks.Clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::GetKnownFolderLabels
//
//  A folder's label is its name, or where another known folder has the same
//  name, that name after as many of the folders above it as make the two
//  differ: Casso\Disks beside ADTPro-2.1.0\disks. The comparison ignores
//  case. A folder that differs from another only by its drive, and a drive's
//  root, are labeled with their full paths.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> TreeModel::GetKnownFolderLabels (const std::vector<std::wstring> & paths)
{
    std::vector<std::vector<std::wstring>>  parts  (paths.size());
    std::vector<std::wstring>               labels (paths.size());
    //  The last `count` parts of a folder's path, joined.
    auto  tail = [&parts] (size_t i, size_t count)
    {
        std::wstring  joined;

        for (size_t at = parts[i].size() - (std::min) (count, parts[i].size()); at < parts[i].size(); at++)
        {
            joined += (joined.empty() ? L"" : L"\\") + parts[i][at];
        }

        return joined;
    };



    for (size_t i = 0; i < paths.size(); i++)
    {
        std::wstring  rest  = paths[i];
        size_t        start = 0;

        while (rest.size() > 3 && rest.back() == L'\\')
        {
            rest.pop_back();
        }

        for (size_t slash = rest.find (L'\\'); start <= rest.size(); slash = rest.find (L'\\', start))
        {
            std::wstring  part = rest.substr (start, (slash == std::wstring::npos) ? std::wstring::npos : slash - start);

            if (!part.empty())
            {
                parts[i].push_back (part);
            }

            start = (slash == std::wstring::npos) ? rest.size() + 1 : slash + 1;
        }
    }

    for (size_t i = 0; i < paths.size(); i++)
    {
        size_t  count = 1;
        bool    clash = true;

        while (clash && count < parts[i].size())
        {
            clash = false;

            for (size_t j = 0; j < paths.size() && !clash; j++)
            {
                clash = j != i && _wcsicmp (paths[i].c_str(), paths[j].c_str()) != 0
                     && _wcsicmp (tail (i, count).c_str(), tail (j, count).c_str()) == 0;
            }

            count += clash ? 1 : 0;
        }

        labels[i] = (count < parts[i].size()) ? tail (i, count) : paths[i];
    }

    return labels;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::ListRoot
//
//  Known folders under Casso, each probed for existence; drives under This
//  PC, taken as given.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TreeModel::ListRoot (bool underCasso, std::vector<TreeNode> & outNodes)
{
    const std::vector<std::wstring> & paths  = underCasso ? m_knownFolders : m_drives;
    std::vector<std::wstring>         labels = underCasso ? GetKnownFolderLabels (paths) : paths;
    size_t                            i      = 0;



    outNodes.clear();

    for (i = 0; i < paths.size(); i++)
    {
        const std::wstring &  path   = paths[i];
        TreeNode              node;
        bool                  exists = false;

        if (!underCasso && IsHiddenDrive (path))
        {
            continue;
        }

        exists = !m_directoryProbe || m_directoryProbe (path);

        node.id        = MakeFolderId (underCasso, path);
        node.kind      = underCasso ? TreeNode::Kind::KnownFolder : TreeNode::Kind::Drive;
        node.label     = labels[i];
        node.location  = Location::MakeHostFolder (path);
        node.missing   = !exists;
        node.canExpand = exists;

        outNodes.push_back (node);
    }

    //  A card opens when it is selected, which raises the UAC prompt the
    //  first time, so it has no expander for the tree to read it through.
    for (const StorageCardTreeEntry & card : underCasso ? std::vector<StorageCardTreeEntry>() : m_storageCards)
    {
        TreeNode  node;

        node.id        = kStorageCardTag + card.path;
        node.kind      = TreeNode::Kind::DiskImage;
        node.label     = card.label;
        node.location  = Location::MakeDiskImage (card.path);
        node.canExpand = !card.partitions.empty();

        outNodes.push_back (node);
    }

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::IsHiddenDrive
//
////////////////////////////////////////////////////////////////////////////////

bool TreeModel::IsHiddenDrive (const std::wstring & path) const
{
    for (const StorageCardTreeEntry & card : m_storageCards)
    {
        for (const std::wstring & root : card.hiddenRoots)
        {
            if (_wcsnicmp (root.c_str(), path.c_str(), 2) == 0 && path.size() <= 3)
            {
                return true;
            }
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::ListStorageCard
//
//  An open card's partitions. Each has an expander until it is read, as a
//  partition is read when it is expanded or selected.
//
////////////////////////////////////////////////////////////////////////////////

void TreeModel::ListStorageCard (const std::wstring & path, std::vector<TreeNode> & outNodes) const
{
    outNodes.clear();

    for (const StorageCardTreeEntry & card : m_storageCards)
    {
        if (_wcsicmp (card.path.c_str(), path.c_str()) != 0)
        {
            continue;
        }

        for (const StorageCardTreeEntry::Partition & partition : card.partitions)
        {
            std::wstring  partitionPath = card.path + kSeparator + partition.step;
            TreeNode      node;

            node.id        = MakeImageId (false, partitionPath);
            node.kind      = TreeNode::Kind::DiskImage;
            node.label     = partition.label;
            node.location  = Location::MakeDiskImage (partitionPath);
            node.canExpand = true;

            outNodes.push_back (node);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::HasTreeChildren
//
//  Whether a host folder holds anything the tree shows, a subfolder or a disk
//  image, so it gets an expander only then, as Explorer's tree does. A folder
//  that cannot be read has none. A network path is not looked into, so an
//  unreachable share never holds up the listing; it keeps its expander.
//
////////////////////////////////////////////////////////////////////////////////

bool TreeModel::HasTreeChildren (const std::wstring & path)
{
    HRESULT                       hr      = S_OK;
    std::vector<FileSystemEntry>  entries;
    bool                          found   = PathResolver::IsNetworkPath (path);



    BAIL_OUT_IF (found, S_OK);

    hr = m_fs.EnumerateAllEntries (path, entries);
    CHR (hr);

    for (const FileSystemEntry & entry : entries)
    {
        found = found || (m_hostFolders.IsShown (entry) && (entry.isFolder || HostFolderReader::IsSupportedImage (entry.name)));
    }

Error:
    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::GetFolderExpands
//
//  A folder already listed expands when it has children. A network folder
//  expands without a check. Any other is checked on the worker, and has no
//  expander until the check finishes.
//
////////////////////////////////////////////////////////////////////////////////

bool TreeModel::GetFolderExpands (const std::wstring & id, const HostFolderItem & item)
{
    auto  listed      = m_children.find (id);
    bool  hasChildren = false;



    if (listed != m_children.end())
    {
        return !listed->second.empty();
    }

    if (PathResolver::IsNetworkPath (item.path))
    {
        return true;
    }

    if (!m_childChecks.TryGet (item.path, item.entry.modifiedUnix, hasChildren))
    {
        hasChildren = false;
    }

    return hasChildren;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::ApplyChildChecks
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::pair<std::wstring, bool>> TreeModel::ApplyChildChecks()
{
    std::vector<TreeChildChecks::Result>        results = m_childChecks.TakeResults();
    std::map<std::wstring, bool>                byPath;
    std::vector<std::pair<std::wstring, bool>>  ids;



    for (const TreeChildChecks::Result & result : results)
    {
        byPath[result.path] = result.hasChildren;
    }

    if (byPath.empty())
    {
        return ids;
    }

    for (auto & [parent, nodes] : m_children)
    {
        for (TreeNode & node : nodes)
        {
            auto  found = node.kind == TreeNode::Kind::HostFolder ? byPath.find (node.location.path) : byPath.end();

            if (found != byPath.end() && !m_children.contains (node.id))
            {
                node.canExpand = found->second;
                ids.emplace_back (node.id, node.canExpand);
            }
        }
    }

    return ids;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::ListHostFolder
//
//  Plain files are not nodes; they appear in the file list instead.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TreeModel::ListHostFolder (bool underCasso, const std::wstring & path, std::vector<TreeNode> & outNodes)
{
    HRESULT                       hr      = S_OK;
    std::vector<FileSystemEntry>  entries;
    std::vector<HostFolderItem>   items;
    bool                          network = PathResolver::IsNetworkPath (path);
    bool                          fetched = false;



    outNodes.clear();

    //  Being read: no nodes yet, and none cached, so the next call takes the
    //  listing.
    if (network && m_hostFetch)
    {
        fetched = m_hostFetch (path, entries, hr);
        CBREx (fetched, S_FALSE);   // EHM-ALLOW-SFALSE: still being read; GetChildren keeps nothing for it
    }
    else
    {
        hr = m_fs.EnumerateAllEntries (path, entries);
    }

    CHR (hr);

    m_hostFolders.Classify (path, entries, items);

    for (const HostFolderItem & item : items)
    {
        if (item.kind != HostFolderItem::Kind::File)
        {
            outNodes.push_back (MakeHostNode (underCasso, item));
        }
    }

    std::sort (outNodes.begin(), outNodes.end(), &TreeModel::IsHostNodeBefore);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::MakeHostNode
//
//  An image is read when it is expanded, not when its folder is listed, so a
//  folder of large images opens at once.
//
////////////////////////////////////////////////////////////////////////////////

TreeNode TreeModel::MakeHostNode (bool underCasso, const HostFolderItem & item)
{
    TreeNode  node;



    node.id        = GetHostItemId (underCasso, item);
    node.hidden    = item.entry.isHidden;
    node.label     = item.label;
    node.canExpand = true;

    if (item.kind == HostFolderItem::Kind::Folder)
    {
        node.kind      = TreeNode::Kind::HostFolder;
        node.location  = Location::MakeHostFolder (item.path);
        node.canExpand = GetFolderExpands (node.id, item);
    }
    else if (item.kind == HostFolderItem::Kind::Archive)
    {
        node.kind     = TreeNode::Kind::ShellRoot;
        node.location = Location::MakeShellFolder (item.path, item.entry.name);
        node.archive  = true;
    }
    else
    {
        node.kind     = TreeNode::Kind::DiskImage;
        node.location = Location::MakeDiskImage (item.path);
    }

    return node;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::IsHostNodeBefore
//
//  Archives follow the folders, as in File Explorer's navigation pane.
//
////////////////////////////////////////////////////////////////////////////////

bool TreeModel::IsHostNodeBefore (const TreeNode & a, const TreeNode & b)
{
    auto  getGroup = [] (const TreeNode & node) { return (node.kind == TreeNode::Kind::HostFolder) ? 0 : node.archive ? 1 : 2; };
    int   groupA   = getGroup (a);
    int   groupB   = getGroup (b);



    return (groupA != groupB) ? groupA < groupB : StrCmpLogicalW (a.label.c_str(), b.label.c_str()) < 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::GetHostItemId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeModel::GetHostItemId (bool underCasso, const HostFolderItem & item)
{
    switch (item.kind)
    {
        case HostFolderItem::Kind::Folder:  return MakeFolderId (underCasso, item.path);
        case HostFolderItem::Kind::Archive: return std::wstring (kShellRootTag) + item.path;
        case HostFolderItem::Kind::Image:   return MakeImageId (underCasso, item.path);
        default:                            return std::wstring();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::IsHostListingCurrent
//
//  One read of the folder, without looking into each subfolder for an
//  expander. A closed subfolder whose modified time changed is queued for a
//  check. An open subfolder is watched and read separately.
//
////////////////////////////////////////////////////////////////////////////////

bool TreeModel::IsHostListingCurrent (const std::wstring & id)
{
    //  A node's id, label and whether it is hidden.
    using NodeKey = std::tuple<std::wstring, std::wstring, bool>;



    HRESULT                       hr         = S_OK;
    auto                          cached     = m_children.find (id);
    bool                          underCasso = id.rfind (kCassoRootId, 0) == 0;
    bool                          thisPc     = id.rfind (kThisPcRootId, 0) == 0;
    std::wstring                  path;
    std::vector<FileSystemEntry>  entries;
    std::vector<HostFolderItem>   items;
    std::vector<NodeKey>          before;
    std::vector<NodeKey>          after;
    bool                          current    = false;



    BAIL_OUT_IF (cached == m_children.end() || (!underCasso && !thisPc), S_OK);

    path = id.substr (wcslen (underCasso ? kCassoRootId : kThisPcRootId));
    BAIL_OUT_IF (path.empty() || PathResolver::IsNetworkPath (path), S_OK);

    hr = m_fs.EnumerateAllEntries (path, entries);
    CHR (hr);

    m_hostFolders.Classify (path, entries, items);

    for (const HostFolderItem & item : items)
    {
        std::wstring  itemId = GetHostItemId (underCasso, item);

        if (!itemId.empty())
        {
            after.emplace_back (itemId, item.label, item.entry.isHidden);
        }

        //  A closed subfolder modified since its check is checked again, so
        //  its expander appears or goes away once the check finishes.
        if (item.kind == HostFolderItem::Kind::Folder && !itemId.empty() && !m_children.contains (itemId))
        {
            bool  expands = false;

            m_childChecks.TryGet (item.path, item.entry.modifiedUnix, expands);
        }
    }

    for (const TreeNode & node : cached->second)
    {
        before.emplace_back (node.id, node.label, node.hidden);
    }

    std::sort (before.begin(), before.end());
    std::sort (after.begin(), after.end());

    current = before == after;

Error:
    return current;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::FindNodeAt
//
////////////////////////////////////////////////////////////////////////////////

std::vector<TreeNode>::iterator TreeModel::FindNodeAt (std::vector<TreeNode> & nodes, const std::wstring & path)
{
    return std::find_if (nodes.begin(), nodes.end(), [&path] (const TreeNode & node)
    {
        return CompareStringOrdinal (node.location.path.c_str(), (int) node.location.path.size(), path.c_str(), (int) path.size(), TRUE) == CSTR_EQUAL;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::ApplyHostItem
//
//  A node that matches the item is left alone, with whatever was read about it.
//  A closed subfolder modified since its check is checked again, so its expander
//  appears or goes away once the check finishes.
//
//  Returns whether the nodes changed.
//
////////////////////////////////////////////////////////////////////////////////

bool TreeModel::ApplyHostItem (bool underCasso, const HostFolderItem & item, std::vector<TreeNode> & inOutNodes)
{
    auto          found   = FindNodeAt (inOutNodes, item.path);
    std::wstring  id      = GetHostItemId (underCasso, item);
    bool          expands = false;
    TreeNode      node;



    if (item.kind == HostFolderItem::Kind::File)
    {
        if (found == inOutNodes.end())
        {
            return false;
        }

        inOutNodes.erase (found);
        return true;
    }

    if (found != inOutNodes.end() && found->id == id)
    {
        if (item.kind == HostFolderItem::Kind::Folder && !m_children.contains (id))
        {
            m_childChecks.TryGet (item.path, item.entry.modifiedUnix, expands);
        }

        if (found->label == item.label && found->hidden == item.entry.isHidden)
        {
            return false;
        }

        node        = std::move (*found);
        node.label  = item.label;
        node.hidden = item.entry.isHidden;
    }
    else
    {
        node = MakeHostNode (underCasso, item);
    }

    if (found != inOutNodes.end())
    {
        inOutNodes.erase (found);
    }

    inOutNodes.insert (std::upper_bound (inOutNodes.begin(), inOutNodes.end(), node, &TreeModel::IsHostNodeBefore), node);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::UpdateHostListing
//
//  A folder listed through the shell, or under a connection, has children that
//  aren't made here, so it is read again when a folder, an archive or a disk
//  image in it comes or goes.
//
////////////////////////////////////////////////////////////////////////////////

TreeModel::HostUpdate TreeModel::UpdateHostListing (const std::wstring & id, const FolderChanges & changes)
{
    HRESULT                      hr         = S_OK;
    HostUpdate                   update     = HostUpdate::Unread;
    auto                         cached     = m_children.find (id);
    bool                         underCasso = id.rfind (kCassoRootId, 0) == 0;
    bool                         thisPc     = id.rfind (kThisPcRootId, 0) == 0;
    bool                         changed    = false;
    bool                         isNewNode  = false;
    std::wstring                 folder     = changes.GetDirectory();
    std::vector<HostFolderItem>  items;
    std::vector<std::wstring>    gone;



    BAIL_OUT_IF (cached == m_children.end() || changes.IsUnknown(), S_OK);

    //  The path in the id, so the ids made for new nodes match it in case.
    if (underCasso || thisPc)
    {
        folder = id.substr (wcslen (underCasso ? kCassoRootId : kThisPcRootId));
        BAIL_OUT_IF (folder.empty(), S_OK);
    }

    hr = m_hostFolders.ReadChanged (m_fs, folder, changes, items, gone);
    CHR (hr);

    for (const std::wstring & name : gone)
    {
        auto  found = FindNodeAt (cached->second, HostFolderReader::JoinPath (folder, name));

        if (found == cached->second.end())
        {
            continue;
        }

        BAIL_OUT_IF (!underCasso && !thisPc, S_OK);

        cached->second.erase (found);
        changed = true;
    }

    for (const HostFolderItem & item : items)
    {
        if (underCasso || thisPc)
        {
            changed = ApplyHostItem (underCasso, item, cached->second) || changed;
            continue;
        }

        isNewNode = item.kind != HostFolderItem::Kind::File && FindNodeAt (cached->second, item.path) == cached->second.end() && !changes.IsWrittenOnly (item.entry.name);
        BAIL_OUT_IF (isNewNode, S_OK);
    }

    //  A folder opened before its check finished has no result from it, so its
    //  expander comes from its children, as it does when the folder is listed.
    for (TreeNode & node : cached->second)
    {
        auto  listed = m_children.find (node.id);

        if (node.kind == TreeNode::Kind::HostFolder && listed != m_children.end())
        {
            node.canExpand = !listed->second.empty();
        }
    }

    update = changed ? HostUpdate::Updated : HostUpdate::Current;

Error:
    return update;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::MoveId
//
//  A host folder's id is a root tag then its path. An image's, and a partition's
//  or a directory's in one, has the path after a bar, and a partition group's
//  after two.
//
////////////////////////////////////////////////////////////////////////////////

HostPathMove::Effect TreeModel::MoveId (const HostPathMove & move, std::wstring & inOutId)
{
    HostPathMove::Effect  effect = HostPathMove::Effect::None;
    size_t                start  = std::wstring::npos;
    std::wstring          path;



    if (inOutId.starts_with (kCassoRootId))
    {
        start = wcslen (kCassoRootId);
    }
    else if (inOutId.starts_with (kThisPcRootId))
    {
        start = wcslen (kThisPcRootId);
    }
    else if (inOutId.starts_with (kImagePrefix) || inOutId.starts_with (kDirectoryPrefix) || inOutId.starts_with (kPartitionPrefix) || inOutId.starts_with (kGroupPrefix))
    {
        start = inOutId.find (kSeparator);

        if (start != std::wstring::npos && inOutId.starts_with (kGroupPrefix))
        {
            start = inOutId.find (kSeparator, start + 1);
        }

        start = (start != std::wstring::npos) ? start + 1 : start;
    }

    if (start == std::wstring::npos)
    {
        return effect;
    }

    path   = inOutId.substr (start);
    effect = move.Apply (path);

    if (effect == HostPathMove::Effect::Moved)
    {
        inOutId = inOutId.substr (0, start) + path;
    }

    return effect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::MoveHostItem
//
//  The nodes of an item that the renamed one replaced are dropped. Casso lists a
//  known folder at the path in its settings, so when one is renamed, Casso's
//  node is dropped too. Returns whether it was, so the caller can read it again.
//
////////////////////////////////////////////////////////////////////////////////

bool TreeModel::MoveHostItem (const HostPathMove & move)
{
    std::map<std::wstring, std::vector<TreeNode>>  moved;
    bool                                           isKnown = false;



    for (std::wstring folder : m_knownFolders)
    {
        isKnown = isKnown || move.Apply (folder) != HostPathMove::Effect::None;
    }


    for (auto & [id, nodes] : m_children)
    {
        std::wstring  key = id;

        if (MoveId (move, key) == HostPathMove::Effect::Replaced || (isKnown && id == kCassoRootId))
        {
            continue;
        }

        std::erase_if (nodes, [&move] (TreeNode & node)
        {
            HostPathMove::Effect  effect = MoveId (move, node.id);

            if (effect == HostPathMove::Effect::Moved)
            {
                move.Apply (node.location.path);
            }

            return effect == HostPathMove::Effect::Replaced;
        });

        moved[key] = std::move (nodes);
    }

    m_children = std::move (moved);

    return isKnown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::GetChildren
//
//  The cache answers when it can; otherwise the id says which listing to
//  produce, and the result is kept for next time.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TreeModel::GetChildren (const std::wstring & id, std::vector<TreeNode> & outNodes)
{
    HRESULT       hr         = S_OK;
    auto          cached     = m_children.find (id);
    bool          underCasso = false;
    std::wstring  path;
    std::string   inner;



    outNodes.clear();

    //  A copy's children are the first's, under copy ids of their own.
    if (id.starts_with (kLinkCopyTag))
    {
        hr = GetChildren (StripLinkCopy (id), outNodes);

        for (TreeNode & node : outNodes)
        {
            node.id = kLinkCopyTag + node.id;
        }

        return hr;
    }

    if (cached != m_children.end())
    {
        outNodes = cached->second;

        return S_OK;
    }

    m_fetchCount++;

    if (id == Location::kRecycleBinId)
    {
        //  Nothing under it in the tree: its items show in the list.
    }
    else if (id == kDesktopRootId)
    {
        hr = ListDesktopRoot (outNodes);
    }
    else if (id.rfind (kShellRootTag, 0) == 0)
    {
        hr = ListShellFolders (id.substr (wcslen (kShellRootTag)), outNodes);
    }
    else if (id == kCassoRootId)
    {
        hr = ListRoot (true, outNodes);

        if (m_showDemoDisks)
        {
            outNodes.insert (outNodes.begin(), MakeRootNode (kDemoDisksId));
        }

        if (m_showStockDisks)
        {
            outNodes.insert (outNodes.begin(), MakeRootNode (kStockDisksId));
        }

        if (!m_sampleDisksFolder.empty() && m_fs.DirectoryExists (m_sampleDisksFolder))
        {
            TreeNode  samples;

            samples.id       = kAdtProId + m_sampleDisksFolder;
            samples.kind     = TreeNode::Kind::HostFolder;
            samples.label    = L"Sample disks";
            samples.location = Location::MakeHostFolder (m_sampleDisksFolder);

            outNodes.insert (outNodes.begin() + (m_showStockDisks ? 1 : 0) + (m_showDemoDisks ? 1 : 0), samples);
        }
    }
    else if (id == kStockDisksId || id == kDemoDisksId)
    {
        //  Nothing under it in the tree: the stock disks are in the list.
    }
    else if (id == kDriveTestId)
    {
        //  Nothing under it in the tree: its page has the drives.
    }
    else if (id == kThisPcRootId)
    {
        hr = ListRoot (false, outNodes);
    }
    else if (id.starts_with (kStorageCardTag))
    {
        ListStorageCard (id.substr (wcslen (kStorageCardTag)), outNodes);
    }
    else if (id == kCassoLinkRootId)
    {
        AppendLinkRoots (outNodes, false);
        outNodes.push_back (MakeRootNode (kDriveTestId));

        if (!m_fullSendFolder.empty() && m_fs.DirectoryExists (m_fullSendFolder))
        {
            TreeNode  sent;

            sent.id       = kAdtProId + m_fullSendFolder;
            sent.kind     = TreeNode::Kind::HostFolder;
            sent.label    = L"Full Send";
            sent.location = Location::MakeHostFolder (m_fullSendFolder);
            sent.unseen   = GetUnseenFiles (m_fullSendFolder);
            sent.transferring = std::any_of (m_links.begin(), m_links.end(), [] (const LinkTreeEntry & link) { return link.fullSending; });
            outNodes.push_back (sent);
        }

        TreeNode  add;

        add.id    = kAddLinkId;
        add.kind  = TreeNode::Kind::AddLink;
        add.label = L"Add a CassoLink connection...";
        outNodes.push_back (add);
    }
    else if (id.starts_with (kLinkRootTag))
    {
        //  A link's drives, and a ProDOS drive's top-level folders; deeper
        //  folders are in the list.
        if (id.find (kSeparator) == std::wstring::npos)
        {
            hr = ListLink (GetRootLabel (id), outNodes);
        }
        else
        {
            hr = ListLinkFolders (id, outNodes);
        }
    }
    else if (id.rfind (kCassoRootId, 0) == 0)
    {
        hr = ListHostFolder (true, id.substr (wcslen (kCassoRootId)), outNodes);
    }
    else if (id.rfind (kThisPcRootId, 0) == 0)
    {
        hr = ListHostFolder (false, id.substr (wcslen (kThisPcRootId)), outNodes);
    }
    else if (id.starts_with (kPartitionPrefix) && id.find (kSeparator) != std::wstring::npos)
    {
        //  A partition's children are the volumes in it.
        underCasso = id.substr (wcslen (kPartitionPrefix), id.find (kSeparator) - wcslen (kPartitionPrefix)) == kCassoTag;
        hr         = m_images.ListPartitionVolumes (underCasso, id.substr (id.find (kSeparator) + 1), outNodes);
    }
    else if (id.starts_with (kGroupPrefix) && id.find (kSeparator, id.find (kSeparator) + 1) != std::wstring::npos)
    {
        //  A group's children are the image's partitions of its system.
        size_t  first  = id.find (kSeparator);
        size_t  second = id.find (kSeparator, first + 1);



        underCasso = id.substr (wcslen (kGroupPrefix), first - wcslen (kGroupPrefix)) == kCassoTag;
        hr         = m_images.ListPartitionGroup (underCasso, id.substr (second + 1), (VolumeKind) _wtoi (id.substr (first + 1, second - first - 1).c_str()), outNodes);
    }
    else if (TryParseImageOrDirectoryId (id, underCasso, path, inner))
    {
        //  An image's children are its directories, and a directory's are the
        //  directories inside it.
        hr = inner.empty() ? m_images.ListImage (underCasso, path, outNodes) : m_images.ListDirectory (underCasso, path, inner, outNodes);
    }
    else
    {
        hr = E_INVALIDARG;
    }

    CHR (hr);

    if (hr != S_FALSE)
    {
        m_children[id] = outNodes;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel::ReadImageNode
//
//  The node's children are cached, as for a node that was expanded. A storage
//  card is not a file: its partitions are read through its session when it is
//  opened, so its node is not read here.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TreeModel::ReadImageNode (TreeNode & inOutNode)
{
    HRESULT                hr     = S_OK;
    bool                   isCard = PhysicalCards::IsCardPath (inOutNode.location.path);
    std::vector<TreeNode>  children;



    BAIL_OUT_IF (isCard, S_OK);

    hr = m_images.Describe (IsUnderCasso (inOutNode.id), inOutNode.location.path, inOutNode, children);
    CHR (hr);

    m_children[inOutNode.id] = std::move (children);

Error:
    return hr;
}
