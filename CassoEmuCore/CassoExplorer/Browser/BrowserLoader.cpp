#include "Pch.h"

#include "CassoExplorer/Browser/BrowserLoader.h"
#include "CassoExplorer/Browser/BrowserArchives.h"
#include "CassoExplorer/Browser/BrowserHostInterfaces.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Model/CassoImagesListing.h"
#include "CassoExplorer/Model/DiskMessageText.h"
#include "CassoExplorer/Model/StockDisksListing.h"
#include "CassoExplorer/Model/ISearchSources.h"
#include "CassoExplorer/Model/SearchExpression.h"
#include "CassoExplorer/Model/SearchQuery.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "Core/PathResolver.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/A2retroNetConfig.h"
#include "Devices/Disk/ImageClassifier.h"
#include "Devices/Disk/Partitions/PartitionAccess.h"
#include "Devices/Disk/Partitions/PhysicalCards.h"
#include "Devices/Tape/TapeImageLoader.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "CassoExplorer/Browser/BrowserRowPaths.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::BrowserLoader
//
////////////////////////////////////////////////////////////////////////////////

BrowserLoader::BrowserLoader (const BrowserParts & parts, const BrowserArchives & archives, IBrowserLoaderHost & host)
    : m_parts    (parts),
      m_archives (archives),
      m_host     (host)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::ReloadAfterNavigation
//
////////////////////////////////////////////////////////////////////////////////

void BrowserLoader::ReloadAfterNavigation()
{
    HRESULT  hr = m_host.Refresh();



    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::LoadHostFolder
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BrowserLoader::LoadHostFolder (const std::wstring & path)
{
    HRESULT                                    hr       = S_OK;
    size_t                                     index    = 0;
    std::unordered_map<std::wstring, int64_t>  loadedAt;
    std::vector<HostFolderItem>                items;



    //  Windows lists an empty card reader's drive from its cache, with the
    //  files of the card taken out.
    if (!m_parts.tree.IsDriveReadable (path))
    {
        m_parts.list.listError = L"Insert a disk into " + path.substr (0, 2) + L".";
        return HRESULT_FROM_WIN32 (ERROR_NOT_READY);
    }

    //  A network folder is read on a thread of its own; meanwhile the list has
    //  a working message, as for a shell folder, and fills when it arrives.
    if (PathResolver::IsNetworkPath (path) && m_hostListings.HasLister())
    {
        if (!m_hostListings.TryTake (CassoExplorerBrowser::s_kHostListKey + path, path, m_parts.list.hostEntries, hr))
        {
            m_parts.list.listError = CassoExplorerBrowser::s_kWorkingText;
            return S_OK;
        }
    }
    else
    {
        hr = m_parts.fs.EnumerateAllEntries (path, m_parts.list.hostEntries);
    }

    if (FAILED (hr))
    {
        m_parts.list.listError = L"This folder could not be read.";
        return hr;
    }

    m_parts.hostFolders.Classify (path, m_parts.list.hostEntries, items);

    m_parts.list.hostEntries.clear();

    for (const HostFolderItem & item : items)
    {
        m_parts.list.hostEntries.push_back (item.entry);
    }

    //  When Casso last loaded each image, for the Last used column.
    if (m_parts.sources.recentLoads)
    {
        for (const DiskMru::Entry & recent : m_parts.sources.recentLoads())
        {
            loadedAt.emplace (CassoImagesListing::MakePathKey (recent.path.wstring()), recent.lastLoadedUnix);
        }
    }

    for (index = 0; index < items.size(); index++)
    {
        const FileSystemEntry &  entry = items[index].entry;

        m_parts.list.rows.push_back (CatalogModel::FromHostEntry (entry, items[index].kind == HostFolderItem::Kind::Image, index));
        m_parts.list.rows.back().isArchive = items[index].kind == HostFolderItem::Kind::Archive;

        //  An image's form factor and formatted size, from its first bytes, and
        //  read once while its length and time stay the same.
        if (!entry.isFolder && ImageClassifier::IsImageExtension (std::filesystem::path (entry.name).extension().wstring()))
        {
            m_parts.list.rows.back().imageClass = m_parts.imageClasses.Get (m_parts.fileIo,
                                                                               TextEncoding::WideToUtf8 (BrowserRowPaths::JoinPath (path, entry.name)),
                                                                               entry.sizeBytes,
                                                                               entry.modifiedUnix);

            auto  loaded = loadedAt.find (CassoImagesListing::MakePathKey (BrowserRowPaths::JoinPath (path, entry.name)));

            m_parts.list.rows.back().lastUsedUnix = (loaded != loadedAt.end()) ? loaded->second : 0;
        }

        //  A folder is listed by the name in its desktop.ini, as in the tree.
        if (items[index].label != entry.name)
        {
            m_parts.list.rows.back().label = items[index].label;
        }

        //  The shell's own type name, as Explorer's Type column shows.
        if (m_parts.sources.shellIcons != nullptr)
        {
            std::wstring  typeName = m_parts.sources.shellIcons->GetTypeName (BrowserRowPaths::JoinPath (path, entry.name), entry.isFolder);

            //  A disk image has Casso's type for it, by its sector order.
            if (!typeName.empty() && CatalogModel::GetDiskImageTypeName (entry.name).empty())
            {
                m_parts.list.rows.back().typeText = std::move (typeName);
            }
        }
    }

    m_host.QueueVolumeFacts (path);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::LoadShellFolder
//
//  What the shell lists in a folder that is not on a disk. An item that is a
//  file or folder on one keeps its path, so it opens and previews as it does
//  in its own folder, and a disk image among them opens as an image.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BrowserLoader::LoadShellFolder (const std::wstring & id)
{
    HRESULT                                        hr = S_OK;
    std::vector<IShellItemVerbs::ShellFolderItem>  items;



    if (m_parts.sources.shellVerbs == nullptr)
    {
        m_parts.list.listError = L"This folder could not be read.";
        return E_NOTIMPL;
    }

    //  A slow folder, Network above all, reads on a thread of its own; the
    //  list says so meanwhile, as Explorer's does, and fills when it arrives.
    //  A path inside an archive on a local drive is read at once: the read is
    //  quick, and a placeholder would only flash.
    if (m_archives.IsLocalArchivePath (id))
    {
        hr = m_parts.sources.shellVerbs->ListShellFolder (id, items);
    }
    else if (!m_parts.shellListings.TryTake (CassoExplorerBrowser::s_kListKey + id, id, items, hr)
             && !m_parts.shellListings.TryGetLatest (CassoExplorerBrowser::s_kListKey + id, items))
    {
        m_parts.list.listError = CassoExplorerBrowser::s_kWorkingText;
        return S_OK;
    }

    if (FAILED (hr))
    {
        m_parts.list.listError = PathResolver::IsNetworkPath (id) ? id.substr (id.find_last_of (L"\\/") + 1) + L" is unavailable."
                                                       : std::wstring (L"This folder could not be read.");
        return hr;
    }

    //  An archive the shell lists nothing in gets the reason, damaged or locked,
    //  in place of an empty folder.
    if (items.empty() && m_archives.IsLocalArchivePath (id) && m_parts.fs.Exists (id))
    {
        m_parts.list.listError = m_archives.DescribeEmptyArchive (id);
    }

    //  Where Up goes: a folder on a disk opens as one.
    {
        IShellItemVerbs::ShellFolderItem  parent;
        HRESULT                           hrUp = m_parts.sources.shellVerbs->GetShellParent (id, parent);

        if (hrUp == S_OK)
        {
            m_parts.list.shellParent = parent.path.empty() ? Location::MakeShellFolder (parent.id, parent.name) : Location::MakeHostFolder (parent.path);
        }
    }

    //  Home's folders come from the same read as the tree's, which finds them
    //  on this thread where the listing's thread stops short of them.
    if (id == IShellItemVerbs::kHomeId)
    {
        std::vector<IShellItemVerbs::ShellFolderItem>  folders;
        HRESULT                                        hrFolders = m_parts.sources.shellVerbs->ListPinnedFolders (folders);

        std::erase_if (items, [] (const IShellItemVerbs::ShellFolderItem & item) { return item.homeGroup == 1; });

        for (size_t at = 0; SUCCEEDED (hrFolders) && at < folders.size(); at++)
        {
            folders[at].homeGroup  = 1;
            folders[at].homePinned = folders[at].isPinned;
            items.push_back (folders[at]);
        }
    }

    for (size_t index = 0; index < items.size(); index++)
    {
        CatalogRow  row;

        row.name         = items[index].name;
        row.typeText     = items[index].typeText;
        row.sizeBytes    = items[index].sizeBytes;
        row.modifiedUnix = items[index].modifiedUnix;
        row.hasModified  = items[index].hasModified;
        row.modifiedIsWallClock = items[index].modifiedLocal;
        row.isDirectory  = items[index].isFolder;
        //  A folder that is a file too has no folder on the disk to open as one.
        row.hostPath     = (items[index].isFolder && items[index].isFile) ? std::wstring() : items[index].path;
        row.shellId      = items[index].id;
        row.homeGroup     = items[index].homeGroup;
        row.homeOrder     = items[index].homeOrder;
        row.homePinned    = items[index].homePinned;
        row.isShared      = items[index].isShared;
        row.accessedUnix  = items[index].accessedUnix;
        row.activityUnix  = items[index].activityUnix;
        row.folderDisplay = items[index].folderDisplay;
        row.sharedBy      = items[index].sharedBy;
        row.activity      = items[index].activity;
        row.sharedUnix    = items[index].sharedUnix;
        row.folderPath   = items[index].folder;
        row.folderShown  = items[index].folderShown;
        row.searchRank   = items[index].searchRank;
        row.imagePath    = items[index].imagePath;
        row.imageCatalogIndex = items[index].catalogIndex;
        row.imageDirectory    = items[index].imageDirectory;
        row.isDiskImage  = !row.hostPath.empty() && HostFolderReader::IsShellImage (items[index]);

        //  An image in a ZIP has no path on the disk, and opens by the ZIP's.
        if (row.hostPath.empty() && HostFolderReader::IsShellImage (items[index]) && m_archives.IsLocalArchivePath (id))
        {
            row.containerPath = MakeContainerPath (id, row.name);
            row.isDiskImage   = !row.containerPath.empty();
        }

        //  A disk Disk list found inside a container opens by its path through
        //  the containers.
        if (!items[index].containerPath.empty())
        {
            row.containerPath = items[index].containerPath;
            row.isDiskImage   = true;
        }

        row.collection = items[index].collection;

        //  An image the shell lists with no file on the disk, as one inside a
        //  zip, has its kind's type text.
        row.typeText     = (!row.isDirectory && !CatalogModel::GetDiskImageTypeName (row.name).empty()) ? CatalogModel::GetDiskImageTypeName (row.name) : row.typeText;
        row.sourceIndex  = index;
        row.shellOrder   = items[index].shellOrder;
        row.iconId       = items[index].iconId;

        //  Home's folder reports no size for some files that have one.
        if (row.homeGroup != 0 && !row.isDirectory && !row.hostPath.empty() && row.sizeBytes == 0)
        {
            std::error_code  ignored;
            uintmax_t        bytes = std::filesystem::file_size (row.hostPath, ignored);

            row.sizeBytes = ignored ? 0 : (uint64_t) bytes;
        }

        //  Nor a date for some.
        if (row.homeGroup != 0 && !row.hasModified && !row.hostPath.empty())
        {
            WIN32_FILE_ATTRIBUTE_DATA  data = {};

            if (GetFileAttributesExW (row.hostPath.c_str(), GetFileExInfoStandard, &data))
            {
                static constexpr int64_t  s_kTicksPerSecond   = 10000000;
                static constexpr int64_t  s_kUnixEpochSeconds = 11644473600;

                row.modifiedUnix = (int64_t) (((uint64_t) data.ftLastWriteTime.dwHighDateTime << 32) | data.ftLastWriteTime.dwLowDateTime) / s_kTicksPerSecond - s_kUnixEpochSeconds;
                row.hasModified  = true;
            }
        }

        m_parts.list.rows.push_back (std::move (row));
    }

    AddStockDiskMatches (id);

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::AddStockDiskMatches
//
//  A search from Casso's root covers its stock disks too. They have no
//  folder for the shell to search, so each one the query matches is listed
//  after the shell's results, unless one of those is the same file.
//
////////////////////////////////////////////////////////////////////////////////

void BrowserLoader::AddStockDiskMatches (const std::wstring & id)
{
    std::wstring                      scope;
    std::wstring                      query;
    bool                              parsed  = SearchQuery::TryParseId (id, scope, query);
    std::vector<std::wstring>         scopes  = parsed ? SearchQuery::SplitScopes (scope) : std::vector<std::wstring>();
    bool                              covered = std::find (scopes.begin(), scopes.end(), SearchQuery::kStockDisks) != scopes.end();
    SearchExpression::MatchOptions    options;
    SearchExpression                  expression;
    NullSearchSources                 sources;
    std::vector<CatalogRow>           stock;
    std::set<std::wstring>            listed;



    if (!covered)
    {
        return;
    }

    //  A stock disk has no file to read until it is downloaded, so only its
    //  name, path and size are tested.
    options.contents = false;
    expression       = SearchExpression::Parse (query, options);

    for (const CatalogRow & row : m_parts.list.rows)
    {
        listed.insert (CassoImagesListing::MakePathKey (row.hostPath));
    }

    StockDisksListing::Build (m_parts.sources.stockDisks, stock);

    for (CatalogRow & row : stock)
    {
        SearchExpression::FileFacts  facts;

        facts.name      = row.name;
        facts.path      = row.hostPath;
        facts.hasSize   = row.stockDownloaded;
        facts.sizeBytes = row.sizeBytes;

        if (!expression.Matches (facts, sources) || (!row.hostPath.empty() && !listed.insert (CassoImagesListing::MakePathKey (row.hostPath)).second))
        {
            continue;
        }

        row.folderShown = L"Stock disks";
        row.sourceIndex = m_parts.list.rows.size();
        m_parts.list.rows.push_back (std::move (row));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::LoadRecycleBin
//
//  What the Recycle Bin holds on every drive, with where each item was
//  deleted from and when.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BrowserLoader::LoadRecycleBin()
{
    HRESULT                                     hr = S_OK;
    std::vector<IShellItemVerbs::RecycledItem>  items;



    BAIL_OUT_IF (m_parts.sources.shellVerbs == nullptr, S_OK);

    hr = m_parts.sources.shellVerbs->ListRecycled (items);

    if (FAILED (hr))
    {
        m_parts.list.listError = L"The Recycle Bin could not be read.";
        return hr;
    }

    for (size_t index = 0; index < items.size(); index++)
    {
        CatalogRow  row;

        row.name           = items[index].name;
        row.typeText       = items[index].typeText;
        row.sizeBytes      = items[index].sizeBytes;
        row.modifiedUnix   = items[index].modifiedUnix;
        row.hasModified    = items[index].hasModified;
        row.isDirectory    = items[index].isFolder;
        row.recycledId     = items[index].id;
        row.originalFolder = items[index].originalFolder;
        row.deletedUnix    = items[index].deletedUnix;
        row.hasDeleted     = items[index].hasDeleted;
        row.sourceIndex    = index;

        m_parts.list.rows.push_back (std::move (row));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::GetSelectedRecycledIds
//
////////////////////////////////////////////////////////////////////////////////

void BrowserLoader::GetSelectedRecycledIds (std::vector<std::wstring> & outIds) const
{
    outIds.clear();

    for (int row : m_parts.list.selectedRows)
    {
        if (row >= 0 && (size_t) row < m_parts.list.rows.size() && !m_parts.list.rows[(size_t) row].recycledId.empty())
        {
            outIds.push_back (m_parts.list.rows[(size_t) row].recycledId);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::TryGetRowEntry
//
////////////////////////////////////////////////////////////////////////////////

bool BrowserLoader::TryGetRowEntry (int row, FileEntry & outEntry) const
{
    if (!IsVolumeLocation() || row < 0 || (size_t) row >= m_parts.list.rows.size() || m_parts.list.rows[(size_t) row].sourceIndex >= m_parts.list.listing.entries.size())
    {
        return false;
    }

    outEntry = m_parts.list.listing.entries[m_parts.list.rows[(size_t) row].sourceIndex];

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::GetAllRecycledIds
//
////////////////////////////////////////////////////////////////////////////////

void BrowserLoader::GetAllRecycledIds (std::vector<std::wstring> & outIds) const
{
    outIds.clear();

    for (const CatalogRow & row : m_parts.list.rows)
    {
        if (!row.recycledId.empty())
        {
            outIds.push_back (row.recycledId);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::GetImageProblem
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BrowserLoader::GetImageProblem (const std::wstring & imagePath)
{
    ImageContents               contents;
    HRESULT                     hr   = S_OK;
    WIN32_FILE_ATTRIBUTE_DATA   file = {};
    uint64_t                    time = 0;
    uint64_t                    size = 0;
    std::wstring                problem;



    //  A recording is decoded when it is opened, not for its row: decoding
    //  one takes seconds, and a folder of music has hundreds.
    if (TapeImageLoader::IsTapeFileExtension (imagePath))
    {
        return std::wstring();
    }

    if (CanListImage (imagePath))
    {
        return std::wstring();
    }

    //  Each file is read once until it changes: the rows that ask for this are
    //  built again whenever the list is filled.
    if (GetFileAttributesExW (imagePath.c_str(), GetFileExInfoStandard, &file))
    {
        auto  found = m_imageProblems.end();

        time  = ((uint64_t) file.ftLastWriteTime.dwHighDateTime << 32) | file.ftLastWriteTime.dwLowDateTime;
        size  = ((uint64_t) file.nFileSizeHigh << 32) | file.nFileSizeLow;
        found = m_imageProblems.find (imagePath);

        if (found != m_imageProblems.end() && found->second.time == time && found->second.size == size)
        {
            return found->second.problem;
        }
    }

    hr = m_parts.catalog.Describe (imagePath, std::string(), contents);

    if (FAILED (hr) && contents.result.message.find (s_kNoFileSystem) == std::string::npos)
    {
        problem = contents.error;
    }

    m_imageProblems[imagePath] = ImageProblem { time, size, problem };

    return problem;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::LoadRoot
//
//  The Casso root's known folders and This PC's drives, as folder rows.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BrowserLoader::LoadRoot (const std::wstring & id)
{
    HRESULT       hr    = S_OK;
    size_t        index = 0;
    std::wstring  link;
    int           slot  = 0;
    int           drive = 0;



    //  Opening a link's root starts it, unless the user disconnected it or it is
    //  an ADTPro server, which its button starts; until Casso's program runs on
    //  the Apple, the list has the link's state in place of drives.
    if (m_parts.sources.links != nullptr && TreeModel::TryParseLinkId (id, link, slot, drive) && !m_parts.sources.links->IsStarted (TextEncoding::WideToNarrow (link))
        && !m_parts.sources.links->IsHeld (TextEncoding::WideToNarrow (link)) && !IsAdtProServer (TextEncoding::WideToNarrow (link)))
    {
        hr = m_parts.sources.links->StartIfFree (TextEncoding::WideToNarrow (link));
        IGNORE_RETURN_VALUE (hr, S_OK);

        m_parts.tree.SetLinks (m_parts.sources.links->BuildTreeEntries());
    }

    //  A picker's stock disks and demo disks, which have no folder.
    if (id == TreeModel::kStockDisksId || id == TreeModel::kDemoDisksId)
    {
        std::vector<CatalogRow>  stock;

        m_parts.list.rootChildren.clear();
        StockDisksListing::Build ((id == TreeModel::kStockDisksId) ? m_parts.sources.stockDisks : m_parts.sources.demoDisks, stock);

        for (CatalogRow & row : stock)
        {
            row.sourceIndex = m_parts.list.rows.size();
            m_parts.list.rows.push_back (std::move (row));
        }

        BAIL_OUT_IF (true, S_OK);
    }

    //  The Casso node lists its folders' images; its folders are in the tree.
    if (id == TreeModel::kCassoRootId)
    {
        hr = LoadCassoImages();
        CHR (hr);

        BAIL_OUT_IF (true, S_OK);
    }

    hr = m_parts.tree.GetChildren (id, m_parts.list.rootChildren);
    CHR (hr);

    if (m_parts.list.rootChildren.empty() && TreeModel::TryParseLinkId (id, link, slot, drive))
    {
        m_parts.tree.GetLinkStatus (link, m_parts.list.listError);
    }

    for (index = 0; index < m_parts.list.rootChildren.size(); index++)
    {
        FileSystemEntry  entry;

        m_nodes[m_parts.list.rootChildren[index].id] = m_parts.list.rootChildren[index];

        entry.name     = m_parts.list.rootChildren[index].label;
        entry.isFolder = true;

        m_parts.list.rows.push_back (CatalogModel::FromHostEntry (entry, false, index));
        m_parts.list.rows.back().hostPath  = m_parts.list.rootChildren[index].location.path;
        m_parts.list.rows.back().isMissing = m_parts.list.rootChildren[index].missing;

        if (m_parts.list.rootChildren[index].kind == TreeNode::Kind::CassoLinkConnection)
        {
            m_parts.list.rows.back().typeText = L"CassoLink connection";
            m_parts.list.rows.back().offline  = m_parts.list.rootChildren[index].offline;
        }
        else if (m_parts.list.rootChildren[index].kind == TreeNode::Kind::AppleDrive)
        {
            //  Sorted by name, a linked Apple's drives are in the Apple's order.
            m_parts.list.rows.back().typeText   = L"Apple II disk drive";
            m_parts.list.rows.back().shellOrder = (int) index + 1;
        }

        //  A drive's tile has its name, its type and how full it is.
        if (m_parts.list.rootChildren[index].kind == TreeNode::Kind::Drive && m_parts.sources.shellIcons != nullptr)
        {
            IShellIcons::DriveInfo  drive;

            if (m_parts.sources.shellIcons->GetDriveInfo (m_parts.list.rootChildren[index].location.path, drive))
            {
                CatalogRow &  row = m_parts.list.rows.back();

                row.name      = drive.name.empty() ? row.name : drive.name;
                row.typeText  = drive.typeName.empty() ? row.typeText : drive.typeName;
                row.isDrive   = true;
                row.sizeBytes = drive.totalBytes;
                row.freeBytes = drive.freeBytes;

                //  A drive with no media has a size of 0, and isn't read.
                if (drive.totalBytes > 0 && m_parts.fs.Exists (m_parts.list.rootChildren[index].location.path + A2retroNetConfig::kpszWideFileName))
                {
                    row.typeText = L"A2Pico card";
                }
            }
        }
    }

    if (id == TreeModel::kCassoLinkRootId)
    {
        std::erase_if (m_parts.list.rows, [this] (const CatalogRow & row)
        {
            return row.sourceIndex < m_parts.list.rootChildren.size() && m_parts.list.rootChildren[row.sourceIndex].kind == TreeNode::Kind::AddLink;
        });

        AddCassoLinkItems();
    }

    if (m_parts.sources.links != nullptr && TreeModel::TryParseLinkId (id, link, slot, drive) && drive == 0 && IsAdtProServer (TextEncoding::WideToNarrow (link)))
    {
        AddAdtProHelpItem();
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::GetCassoImagesId
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BrowserLoader::GetCassoImagesId (std::vector<TreeNode> & outNodes, std::wstring & outId)
{
    HRESULT  hr = S_OK;



    outId.clear();

    hr = m_parts.tree.GetChildren (TreeModel::kCassoRootId, outNodes);
    CHR (hr);

    for (const TreeNode & node : outNodes)
    {
        if (!node.missing && node.location.kind == Location::Kind::HostFolder && !node.location.path.empty())
        {
            outId += node.location.path + L"\n";
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::StartCassoImages
//
//  A read that finished and wasn't taken is the one the next visit takes,
//  so it isn't started again.
//
////////////////////////////////////////////////////////////////////////////////

void BrowserLoader::StartCassoImages()
{
    HRESULT                  hr      = S_OK;
    HRESULT                  hrList  = S_OK;
    std::vector<TreeNode>    nodes;
    std::vector<CatalogRow>  rows;
    std::wstring             id;
    bool                     arrived = false;



    if (!m_cassoImages.HasLister() || !m_cassoImages.HasTarget() || m_cassoImages.IsReadOrReading (s_kCassoImagesKey))
    {
        return;
    }

    hr = GetCassoImagesId (nodes, id);

    if (SUCCEEDED (hr))
    {
        arrived = m_cassoImages.TryTake (s_kCassoImagesKey, id, rows, hrList);
        IGNORE_RETURN_VALUE (arrived, false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::LoadCassoImages
//
//  The images of the Casso node's folders, as CassoImagesListing builds
//  them. The root's children are left empty, so a row opens its own file
//  rather than a folder of the root.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BrowserLoader::LoadCassoImages()
{
    HRESULT                      hr     = S_OK;
    HRESULT                      hrList = S_OK;
    std::vector<TreeNode>        nodes;
    std::vector<std::wstring>    folders;
    std::vector<DiskMru::Entry>  recent;
    std::vector<CatalogRow>      rows;
    std::vector<CatalogRow>      stock;
    std::set<std::wstring>       listed;
    std::wstring                 id;



    m_parts.list.rootChildren.clear();

    hr = GetCassoImagesId (nodes, id);
    CHR (hr);

    for (size_t start = 0, end = id.find (L'\n'); end != std::wstring::npos; start = end + 1, end = id.find (L'\n', start))
    {
        folders.push_back (id.substr (start, end - start));
    }

    if (m_parts.sources.recentLoads)
    {
        recent = m_parts.sources.recentLoads();
    }

    //  Without a window to post to, the images are read here, through the
    //  browser's file system.
    if (m_cassoImages.HasLister() && m_cassoImages.HasTarget())
    {
        if (!m_cassoImages.TryTake (s_kCassoImagesKey, id, rows, hrList))
        {
            m_cassoImages.TryGetLatest (s_kCassoImagesKey, rows);
        }

        //  The read on the thread has no load times; they are set here.
        CassoImagesListing::SetLoadTimes (recent, rows);
    }
    else
    {
        CassoImagesListing::Build (m_parts.fs, m_parts.fileIo, m_parts.imageClasses, folders, recent, rows);
    }

    for (const CatalogRow & row : rows)
    {
        listed.insert (CassoImagesListing::MakePathKey (row.hostPath));
    }

    //  A picker's stock and demo disks are listed too, under their node's label.
    for (const TreeNode & node : nodes)
    {
        if (node.id != TreeModel::kStockDisksId && node.id != TreeModel::kDemoDisksId)
        {
            continue;
        }

        StockDisksListing::Build ((node.id == TreeModel::kStockDisksId) ? m_parts.sources.stockDisks : m_parts.sources.demoDisks, stock);

        for (CatalogRow & row : stock)
        {
            if (!row.hostPath.empty() && !listed.insert (CassoImagesListing::MakePathKey (row.hostPath)).second)
            {
                continue;
            }

            for (const DiskMru::Entry & entry : recent)
            {
                if (CassoImagesListing::MakePathKey (entry.path.wstring()) == CassoImagesListing::MakePathKey (row.hostPath))
                {
                    row.lastUsedUnix = entry.lastLoadedUnix;
                }
            }

            row.folderShown = node.label;
            rows.push_back (std::move (row));
        }
    }

    for (CatalogRow & row : rows)
    {
        row.sourceIndex = m_parts.list.rows.size();
        m_parts.list.rows.push_back (std::move (row));
    }

    m_host.QueueVolumeFacts (std::wstring());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::RevisitLink
//
//  A Disk II has no signal for a changed disk, so a machine's drives, or a
//  drive, are read again when the list goes to them, and on a refresh; a
//  reload as a read arrives is the same visit. A visit within
//  kLinkRevisitMs of the last read lists what that read found, so moving
//  between tabs does not spin the drives each time.
//
////////////////////////////////////////////////////////////////////////////////

void BrowserLoader::RevisitLink (const Location & location)
{
    std::wstring   link;
    int            slot    = 0;
    int            drive   = 0;
    bool           parsed  = m_parts.sources.links != nullptr && TreeModel::TryParseLinkId (location.path, link, slot, drive);
    std::string    name    = TextEncoding::WideToNarrow (link);
    VolumeListing  listing;
    VolumeKind     kind    = VolumeKind::Unknown;
    HRESULT        result  = S_OK;
    std::string    message;
    bool           visit   = parsed && location != m_linkVisit;
    ULONGLONG      now     = GetTickCount64();
    auto           readAt  = m_linkReadAt.find (location.path);
    bool           recent  = readAt != m_linkReadAt.end() && now - readAt->second < kLinkRevisitMs;
    int            drives  = 0;



    m_linkVisit = parsed ? location : Location();

    if (!visit || recent)
    {
        return;
    }

    //  The first visit, before the link has started, reads the drive too.
    m_linkReadAt[location.path] = now;

    if (!m_parts.sources.links->IsStarted (name))
    {
        return;
    }

    //  The block drives follow the 5.25-inch pair, so a disk put in a 3.5-inch
    //  drive or a UniDisk is listed on the next visit too.
    drives = CassoLinkSessionTypes::kDriveCount + (int) m_parts.sources.links->GetBlockDevices (name).size();

    for (int each = 1; each <= drives; each++)
    {
        if ((drive == 0 || drive == each) && !m_parts.sources.links->IsWritingDisk (name, each))
        {
            m_parts.sources.links->Invalidate (name, each);

            if (drive == 0)
            {
                m_parts.sources.links->TryGetListing (name, each, std::string(), listing, kind, result, message);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::AddCassoLinkItems
//
//  CassoLink.dsk and the help, after the machines. Each has the path it is
//  written to when it is opened or dragged, in the temporary folder.
//
////////////////////////////////////////////////////////////////////////////////

void BrowserLoader::AddCassoLinkItems()
{
    wchar_t           temp[MAX_PATH] = {};
    DWORD             length         = GetTempPathW (MAX_PATH, temp);
    FileSystemEntry   add;



    add.name = L"Add a CassoLink connection...";
    m_parts.list.rows.push_back (CatalogModel::FromHostEntry (add, false, m_parts.list.rootChildren.size() + m_parts.list.rows.size()));
    m_parts.list.rows.back().cassoLinkItem = CatalogRow::CassoLinkItem::AddMachine;
    m_parts.list.rows.back().isDirectory   = true;            // no size, and listed with the machines
    m_parts.list.rows.back().typeText.clear();

    for (CatalogRow::CassoLinkItem item : { CatalogRow::CassoLinkItem::BootDisk, CatalogRow::CassoLinkItem::Help })
    {
        FileSystemEntry  entry;
        bool             disk = item == CatalogRow::CassoLinkItem::BootDisk;

        entry.name = disk ? L"CassoLink.dsk" : L"What's CassoLink.md";
        m_parts.list.rows.push_back (CatalogModel::FromHostEntry (entry, disk, m_parts.list.rootChildren.size() + m_parts.list.rows.size()));
        m_parts.list.rows.back().cassoLinkItem = item;
        m_parts.list.rows.back().sizeBytes     = disk ? NibbleFormat::kImageByteSize : wcslen (GetCassoLinkHelp());
        m_parts.list.rows.back().hostPath      = (length > 0) ? std::wstring (temp) + entry.name : std::wstring();

        if (!disk && m_parts.sources.shellIcons != nullptr && !m_parts.sources.shellIcons->GetTypeName (m_parts.list.rows.back().hostPath, false).empty())
        {
            m_parts.list.rows.back().typeText = m_parts.sources.shellIcons->GetTypeName (m_parts.list.rows.back().hostPath, false);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::IsAdtProServer
//
////////////////////////////////////////////////////////////////////////////////

bool BrowserLoader::IsAdtProServer (const std::string & name) const
{
    const std::vector<CassoLinkSettings> &  links = m_parts.sources.links->GetLinks();



    return std::any_of (links.begin(), links.end(), [&name] (const CassoLinkSettings & settings)
    {
        return settings.name == name && settings.transport == LinkTransport::AdtProServer;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::AddAdtProHelpItem
//
//  The server's help, after its folder, a virtual file written to the
//  temporary folder only when it is opened or dragged; nothing is written
//  to the user's Documents for it.
//
////////////////////////////////////////////////////////////////////////////////

void BrowserLoader::AddAdtProHelpItem()
{
    wchar_t           temp[MAX_PATH] = {};
    DWORD             length         = GetTempPathW (MAX_PATH, temp);
    FileSystemEntry   entry;



    entry.name = L"What's an ADTPro-compatible server.md";
    m_parts.list.rows.push_back (CatalogModel::FromHostEntry (entry, false, m_parts.list.rootChildren.size() + m_parts.list.rows.size()));
    m_parts.list.rows.back().cassoLinkItem = CatalogRow::CassoLinkItem::AdtProHelp;
    m_parts.list.rows.back().sizeBytes     = wcslen (GetAdtProHelp());
    m_parts.list.rows.back().hostPath      = (length > 0) ? std::wstring (temp) + entry.name : std::wstring();

    if (m_parts.sources.shellIcons != nullptr && !m_parts.sources.shellIcons->GetTypeName (m_parts.list.rows.back().hostPath, false).empty())
    {
        m_parts.list.rows.back().typeText = m_parts.sources.shellIcons->GetTypeName (m_parts.list.rows.back().hostPath, false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::GetHelpText
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * BrowserLoader::GetHelpText (CatalogRow::CassoLinkItem item)
{
    return (item == CatalogRow::CassoLinkItem::AdtProHelp) ? GetAdtProHelp() : GetCassoLinkHelp();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::PrepareCassoLinkItems
//
//  The boot disk is the universal one, at 115,200 baud on a serial port; a
//  Wi-Fi modem's disk, which dials this PC, is saved from its connection's
//  menu.
//
////////////////////////////////////////////////////////////////////////////////

bool BrowserLoader::PrepareCassoLinkItems()
{
    HRESULT            hr    = S_OK;
    std::vector<Byte>  bytes;
    std::string        help;



    for (int row : m_parts.list.selectedRows)
    {
        const CatalogRow *  item  = (row >= 0 && (size_t) row < m_parts.list.rows.size()) ? &m_parts.list.rows[(size_t) row] : nullptr;
        bool                named = false;

        if (item == nullptr || item->cassoLinkItem == CatalogRow::CassoLinkItem::None || item->cassoLinkItem == CatalogRow::CassoLinkItem::AddMachine)
        {
            continue;
        }

        named = !item->hostPath.empty();
        CBREx (named, E_UNEXPECTED);

        if (item->cassoLinkItem == CatalogRow::CassoLinkItem::BootDisk)
        {
            hr = LinkProgram::BuildUniversalBootDisk (LinkShimOptions(), bytes);
            CHR (hr);
        }
        else
        {
            help  = TextEncoding::WideToNarrow (GetHelpText (item->cassoLinkItem));
            bytes = std::vector<Byte> (help.begin(), help.end());
        }

        hr = m_parts.operations.GetFileIo().WriteAllBytes (TextEncoding::WideToNarrow (item->hostPath), bytes);
        CHR (hr);
    }

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::TryGetSelectedCassoLinkPaths
//
////////////////////////////////////////////////////////////////////////////////

bool BrowserLoader::TryGetSelectedCassoLinkPaths (std::vector<std::wstring> & outPaths) const
{
    outPaths.clear();

    for (int row : m_parts.list.selectedRows)
    {
        bool  item = row >= 0 && (size_t) row < m_parts.list.rows.size() && m_parts.list.rows[(size_t) row].cassoLinkItem != CatalogRow::CassoLinkItem::None
                  && m_parts.list.rows[(size_t) row].cassoLinkItem != CatalogRow::CassoLinkItem::AddMachine;

        if (!item)
        {
            outPaths.clear();
            return false;
        }

        outPaths.push_back (m_parts.list.rows[(size_t) row].hostPath);
    }

    return !outPaths.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::GetAdtProHelp
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * BrowserLoader::GetAdtProHelp()
{
    return L"# What's an ADTPro-compatible server?\r\n"
           L"\r\n"
           L"[ADTPro](https://adtpro.com) is a program for an Apple II that sends and receives whole disks as "
           L"image files, over a serial cable or a network. This connection serves the standard ADTPro client "
           L"on the Apple as ADTPro's server does, from the folder listed under it.\r\n"
           L"\r\n"
           L"## Using it\r\n"
           L"\r\n"
           L"1. Start ADTPro on the Apple, set to this connection's speed.\r\n"
           L"2. Use ADTPro's menu on the Apple as with ADTPro's server:\r\n"
           L"   - **Send** puts a disk from the Apple into the folder as an image.\r\n"
           L"   - **Receive** writes an image from the folder onto a disk in the Apple.\r\n"
           L"   - **Dir** lists the folder, and **CD** moves into a folder inside it.\r\n"
           L"   - **VSDrive** serves Virtual.po and Virtual2.po from the folder as drives the Apple can open.\r\n"
           L"\r\n"
           L"## Notes\r\n"
           L"\r\n"
           L"- Files dropped onto the folder in Casso Explorer land there, ready for **Receive**.\r\n"
           L"- The connection is open while Casso Explorer runs, so the PC is there when the Apple starts ADTPro.\r\n"
           L"- A request for a file or folder outside the folder fails, so the Apple cannot read or write "
           L"anything else on this PC.\r\n"
           L"- A CassoLink connection can do more: browse catalogs, copy single files, and read or write whole "
           L"disks from Casso Explorer. Boot CassoLink.dsk on the Apple for it.\r\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::GetCassoLinkHelp
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * BrowserLoader::GetCassoLinkHelp()
{
    return L"# What's CassoLink?\r\n"
           L"\r\n"
           L"CassoLink moves files and whole disks between **Casso Explorer** and an **Apple II**: a real one on a "
           L"serial cable or a Wi-Fi modem, or one running in Casso.\r\n"
           L"\r\n"
           L"## Connecting an Apple\r\n"
           L"\r\n"
           L"1. **Add the connection.** Choose *Add a CassoLink connection* from See more (**...**), or from the CassoLink "
           L"folder, and pick how the Apple is connected:\r\n"
           L"   - **Serial**: a null modem cable from the Apple //c's port 2, or a Super Serial Card, to a COM port "
           L"or a USB serial adapter.\r\n"
           L"   - **Wi-Fi modem**: a serial Wi-Fi modem on the Apple's port 2.\r\n"
           L"   - **Uthernet II**: the card in a ][+ or //e on this PC's network. Booted from CassoLink.dsk, the Apple "
           L"gets an address by DHCP and is listed under CassoLink without being added.\r\n"
           L"   - **Emulated**: an Apple running in Casso, with its serial port on TCP. A running Casso is listed "
           L"under CassoLink without being added.\r\n"
           L"2. **Start CassoLink on the Apple**, either way:\r\n"
           L"   - Boot **CassoLink.dsk** from the CassoLink folder: drag it into Casso, or write it to a floppy. "
           L"The //c's serial ports, a Super Serial Card in any slot and an Uthernet II are all detected, and the "
           L"link is made on the first one this PC connects to. For a Wi-Fi modem, save the disk from the "
           L"connection's menu instead, so it dials this PC.\r\n"
           L"   - With no disk, on a serial cable: at the Apple's prompt, type `IN#2` (on a Super Serial Card, "
           L"`IN#` and its slot), then press Return; type "
           L"`Ctrl+A 14B`, then press Return; then choose *Bootstrap the Apple* from the connection's menu. The rest "
           L"is typed in over the cable.\r\n"
           L"   - With no disk, on a ][+ or //e: connect this PC's sound output to the Apple's cassette input, and "
           L"choose *Bootstrap from the cassette input* from the connection's menu.\r\n"
           L"3. **Click the connection** under CassoLink. Its drives are listed once the connection is made.\r\n"
           L"\r\n"
           L"## Once connected\r\n"
           L"\r\n"
           L"- Open a drive to browse its catalog, and select a file to preview it.\r\n"
           L"- Drag files to and from a drive to copy them.\r\n"
           L"- Drag a drive to a folder to make an image of the whole disk, or drag an image onto a drive to write "
           L"it to the disk.\r\n"
           L"- After changing the disk in a drive, open the drive again, or press F5, to read the new disk.\r\n"
           L"- Choose *Write CassoLink to disk* from a drive's menu to make a boot disk on the Apple itself.\r\n"
           L"\r\n"
           L"## Full Send\r\n"
           L"\r\n"
           L"Press F on the Apple to archive a stack of floppies, then Space to begin. Each new disk is saved to the "
           L"Full Send folder under CassoLink.\r\n"
           L"\r\n"
           L"To recognize a disk already sent without reading all of it, CassoLink compares a few tracks, which can "
           L"match on different disks. When a disk matches, it isn't read, and the Apple asks whether to send it "
           L"anyway. Casso Explorer's status lists the image it matches. If you send it, its whole contents are compared, and an "
           L"exact copy is discarded and counted as a duplicate.\r\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::LoadImage
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BrowserLoader::LoadImage (const std::wstring & path, const std::string & directory, int system)
{
    ImageContents  contents;
    HRESULT        hrReadOnly = S_OK;
    bool           onCard     = PhysicalCards::IsOnCard (path);
    bool           cached     = !onCard && directory.empty() && m_parts.model.TryGetCachedCatalog (path, m_parts.list.listing, m_parts.list.kind);



    if (PhysicalCards::IsCardPath (path))
    {
        return LoadCard (path);
    }

    if (!cached)
    {
        HRESULT  hrDescribe = m_parts.catalog.Describe (path, directory, contents);

        IGNORE_RETURN_VALUE (hrDescribe, S_OK);

        m_parts.list.listing = std::move (contents.listing);
        m_parts.list.kind    = contents.kind;

        if (!contents.result.Succeeded() && AddPartitionRows (path, contents.layout, contents.partitions, system))
        {
            return S_OK;
        }

        if (!contents.result.Succeeded())
        {
            m_parts.list.listError = contents.error;
            return contents.result.hr;
        }

        //  The cache holds an image's catalog, which is its volume directory,
        //  so a subdirectory's listing is read fresh each time. A card is read
        //  anew each time it is opened, so its catalog is not cached.
        if (directory.empty() && !onCard)
        {
            m_parts.model.CacheCatalog (path, m_parts.list.listing, m_parts.list.kind);
        }
    }

    m_parts.list.isImage = true;
    CatalogModel::FromListing (m_parts.list.listing, m_parts.list.kind, m_parts.list.rows);

    //  A read-only file refuses every write the runner would make, so the
    //  verbs that write are offered grayed rather than failing at the end.
    m_parts.list.writeProtected = false;

    if (!onCard)
    {
        hrReadOnly = m_parts.fs.GetReadOnlyAttribute (path.substr (0, path.find (L'|')), m_parts.list.writeProtected);
        IGNORE_RETURN_VALUE (hrReadOnly, S_OK);
    }

    //  A damaged volume Casso opens read-only is write-protected the same way.
    m_parts.list.writeProtected = m_parts.list.writeProtected || m_parts.list.listing.isReadOnly;

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::LoadCard
//
//  The partitions of a storage card. The message for a failure contains the
//  drive's model and size, as the card's path means nothing to the user.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BrowserLoader::LoadCard (const std::wstring & path)
{
    HRESULT                      hr        = S_OK;
    PartitionLayoutKind          kind      = PartitionLayoutKind::None;
    int                          drive     = 0;
    int                          partition = 0;
    HRESULT                      hrDrives  = E_NOTIMPL;
    uint64_t                     done      = 0;
    uint64_t                     total     = 0;
    std::wstring                 name;
    std::vector<PhysicalDrive>   drives;
    std::vector<PartitionEntry>  entries;



    PhysicalCards::ParsePath (TextEncoding::WideToUtf8 (path), drive, partition);

    name = std::format (L"physical drive {}", drive);

    if (m_parts.sources.cards != nullptr)
    {
        hrDrives = m_parts.sources.cards->ListRemovableDrives (drives);
    }

    if (SUCCEEDED (hrDrives))
    {
        for (const PhysicalDrive & each : drives)
        {
            name = each.number == drive ? PhysicalCards::FormatDrive (each) : name;
        }
    }

    //  A card being initialized is not opened until the write ends, and its
    //  list is the write's progress instead.
    if (m_parts.sources.cards != nullptr && m_parts.sources.cards->TryGetWork (drive, done, total))
    {
        m_parts.list.listError = total == 0 ? std::format (L"Initializing {}...", name)
                                 : std::format (L"Initializing {}: {} of {} written.", name,
                                                TextEncoding::NarrowToWide (PartitionAccess::FormatSize (done)),
                                                TextEncoding::NarrowToWide (PartitionAccess::FormatSize (total)));
        return HRESULT_FROM_WIN32 (ERROR_BUSY);
    }

    hr = ListPartitions (path, kind, entries);

    if (hr == HRESULT_FROM_WIN32 (ERROR_CANCELLED))
    {
        m_parts.list.listError = std::format (L"Opening {} requires administrator access.", name);
    }
    else if (hr == HRESULT_FROM_WIN32 (ERROR_NOT_READY) && m_parts.sources.cards != nullptr && !m_parts.sources.cardOpenAllowed)
    {
        //  A tab restored at launch is not opened, so no administrator prompt
        //  is raised until the user opens the card.
        m_parts.list.listError = std::format (L"Press F5 to open {}.", name);
    }
    else if (FAILED (hr))
    {
        m_parts.list.listError = std::format (L"Unable to open {}.", name);
    }
    else if (!AddPartitionRows (path, kind, entries))
    {
        hr          = HRESULT_FROM_WIN32 (ERROR_NOT_FOUND);
        m_parts.list.listError = std::format (L"No Apple partitions were found on {}.", name);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::AddPartitionRows
//
//  The partitions of an image that has no catalog, one row for each, or with
//  a `system`, each of that VolumeKind. False for an image with no
//  partitions.
//
////////////////////////////////////////////////////////////////////////////////

bool BrowserLoader::AddPartitionRows (const std::wstring & path, PartitionLayoutKind layout, const std::vector<PartitionEntry> & entries, int system)
{
    HRESULT  hrReadOnly = S_OK;



    if (entries.empty())
    {
        return false;
    }

    for (const PartitionEntry & entry : entries)
    {
        if (system != 0 && (int) entry.partition.volumeKind != system)
        {
            continue;
        }

        CatalogRow  row;
        bool        isVolume = !entry.partition.damaged && !PhysicalCards::IsOnCard (path) && (entry.partition.volumeKind != VolumeKind::Unknown || entry.partition.isHfs);

        row.name          = DiskImageCatalog::GetPartitionLabel (path, entry, false);
        row.typeText      = TextEncoding::NarrowToWide (PartitionLayout::GetLayoutName (layout)) + (entry.partition.damaged ? L" partition (damaged)" : L" partition");
        row.sizeBytes     = entry.byteCount;
        row.isDiskImage   = true;
        row.isPartition   = true;
        row.hasVolume     = isVolume;
        row.containerPath = path + L"|" + TextEncoding::NarrowToWide (entry.step);
        row.sourceIndex   = m_parts.list.rows.size();

        //  A partition with a volume Casso reads is listed as that volume.
        if (isVolume)
        {
            row.name     = TextEncoding::NarrowToWide (PartitionAccess::GetVolumeLabel (entry));
            row.typeText = TextEncoding::NarrowToWide (std::string (VolumeImage::GetSystemName (entry.partition.isHfs ? VolumeKind::Hfs : entry.partition.volumeKind))) + L" volume in " + DiskImageCatalog::GetPartitionLabel (path, entry, false);
        }

        //  A Sider partition's name is its volume's name, so the type is the
        //  operating system alone.
        if (isVolume && layout == PartitionLayoutKind::Sider)
        {
            row.typeText = TextEncoding::NarrowToWide (std::string (VolumeImage::GetSystemName (entry.partition.volumeKind))) + L" volume";
        }

        m_parts.list.rows.push_back (std::move (row));
    }

    m_parts.list.isPartitionList = true;
    m_parts.list.writeProtected            = false;

    if (!PhysicalCards::IsOnCard (path))
    {
        hrReadOnly = m_parts.fs.GetReadOnlyAttribute (path.substr (0, path.find (L'|')), m_parts.list.writeProtected);
        IGNORE_RETURN_VALUE (hrReadOnly, S_OK);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::LoadPartition
//
//  The volume in a partition of an image, a row that opens it, or for a
//  partition with no file system Casso reads, the partitions inside it, such
//  as an 800K UniDOS disk's two volumes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BrowserLoader::LoadPartition (const std::wstring & path)
{
    HRESULT                      hr         = S_OK;
    HRESULT                      hrReadOnly = S_OK;
    size_t                       bar        = path.rfind (L'|');
    std::string                  step       = TextEncoding::WideToNarrow (path.substr (bar + 1));
    PartitionLayoutKind          kind       = PartitionLayoutKind::None;
    std::vector<PartitionEntry>  entries;
    const PartitionEntry       * found      = nullptr;
    CatalogRow                   row;



    CBREx (bar != std::wstring::npos, E_INVALIDARG);

    hr = ListPartitions (path.substr (0, bar), kind, entries);
    CHRF (hr, m_parts.list.listError = std::format (L"Unable to open {}.", path.substr (bar + 1)));

    for (const PartitionEntry & entry : entries)
    {
        found = (found == nullptr && entry.step == step) ? &entry : found;
    }

    if (found == nullptr)
    {
        m_parts.list.listError = std::format (L"Unable to open {}.", path.substr (bar + 1));
    }

    CBRF (found != nullptr, hr = HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    if (found->partition.damaged)
    {
        m_parts.list.listError = DiskImageCatalog::DescribeDamagedPartition (path.substr (0, bar), *found);
    }

    CBRF (!found->partition.damaged, hr = HRESULT_FROM_WIN32 (ERROR_FILE_CORRUPT));

    if (found->partition.volumeKind == VolumeKind::Unknown && !found->partition.isHfs)
    {
        PartitionLayoutKind          innerLayout = PartitionLayoutKind::None;
        std::vector<PartitionEntry>  inner;
        HRESULT                      hrInner     = m_parts.catalog.ListPartitions (path, innerLayout, inner);

        BAIL_OUT_IF (SUCCEEDED (hrInner) && AddPartitionRows (path, innerLayout, inner), S_OK);
    }

    row.name          = TextEncoding::NarrowToWide (PartitionAccess::GetVolumeLabel (*found));
    row.typeText      = TextEncoding::NarrowToWide (std::string (VolumeImage::GetSystemName (found->partition.isHfs ? VolumeKind::Hfs : found->partition.volumeKind))) + L" volume";
    row.sizeBytes     = found->byteCount;
    row.isDiskImage   = true;
    row.containerPath = path;
    row.sourceIndex   = 0;

    m_parts.list.rows.push_back (std::move (row));

    m_parts.list.isPartitionList = true;
    m_parts.list.writeProtected            = false;

    hrReadOnly = m_parts.fs.GetReadOnlyAttribute (path.substr (0, path.find (L'|')), m_parts.list.writeProtected);
    IGNORE_RETURN_VALUE (hrReadOnly, S_OK);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::ListPartitions
//
//  A card's partitions are read through its session. A card that is not open
//  is opened, which raises the UAC prompt when the broker isn't running, over
//  the window in front when it is one of this program's. Before opening is
//  allowed, the listing fails with ERROR_NOT_READY.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BrowserLoader::ListPartitions (const std::wstring & path, PartitionLayoutKind & outKind, std::vector<PartitionEntry> & outEntries)
{
    HRESULT  hr        = S_OK;
    int      drive     = 0;
    int      partition = 0;



    if (PhysicalCards::ParsePath (TextEncoding::WideToUtf8 (path), drive, partition) == PhysicalCards::PathKind::Card)
    {
        CBREx (m_parts.sources.cards != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_READY));

        if (!m_parts.sources.cards->IsOpen (drive))
        {
            HWND   front   = GetForegroundWindow();
            DWORD  process = 0;

            CBREx (m_parts.sources.cardOpenAllowed, HRESULT_FROM_WIN32 (ERROR_NOT_READY));

            GetWindowThreadProcessId (front, &process);

            hr = m_parts.sources.cards->Open (drive, process == GetCurrentProcessId() ? front : nullptr);
            CHR (hr);
        }

        hr = m_parts.sources.cards->ListPartitions (drive, outKind, outEntries);
        CHR (hr);
    }
    else
    {
        hr = m_parts.catalog.ListPartitions (path, outKind, outEntries);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::LoadAppleDrive
//
//  A drive of a linked Apple, read over the link: the list has a working
//  message until the listing arrives, when the window refreshes it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BrowserLoader::LoadAppleDrive (const Location & location)
{
    HRESULT               hr      = S_OK;
    std::wstring          link;
    std::string           message;
    int                   slot    = 0;
    int                   drive   = 0;
    bool                  parsed  = TreeModel::TryParseLinkId (location.path, link, slot, drive) && drive != 0;
    LinkTreeEntry::Drive  row;



    if (m_parts.sources.links == nullptr || !parsed)
    {
        m_parts.list.listError = DiskMessageText::FormatLinkError (HRESULT_FROM_WIN32 (ERROR_INVALID_DRIVE), std::string());
        return HRESULT_FROM_WIN32 (ERROR_INVALID_DRIVE);
    }

    //  A Sider's whole drive lists its partitions, as the tree does.
    if (m_parts.tree.TryGetLinkDrive (location.path, row) && row.isWholeDrive && row.partition == 0)
    {
        return LoadRoot (location.path);
    }

    if (m_parts.sources.links->IsWritingDisk (TextEncoding::WideToNarrow (link), drive))
    {
        m_parts.list.listError = L"The disk is not available because an image is being written to it. Try again after the write finishes.";
        return S_OK;
    }

    if (!m_parts.sources.links->TryGetListing (TextEncoding::WideToNarrow (link), drive, location.innerPath, m_parts.list.listing, m_parts.list.kind, hr, message, &m_parts.list.listingKept))
    {
        m_parts.list.listError = CassoExplorerBrowser::s_kWorkingText;
        return S_OK;
    }

    if (FAILED (hr))
    {
        m_parts.list.listError = DiskMessageText::FormatLinkError (hr, message);
        return hr;
    }

    m_parts.list.isAppleDrive = true;
    CatalogModel::FromListing (m_parts.list.listing, m_parts.list.kind, m_parts.list.rows);

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::LeaveMissingLocation
//
////////////////////////////////////////////////////////////////////////////////

bool BrowserLoader::LeaveMissingLocation()
{
    Location      location = GetLocation();
    std::wstring  path     = location.path.substr (0, location.path.find (L'|'));
    size_t        slash    = 0;
    int           drive    = 0;
    int           part     = 0;
    bool          isOpen   = false;
    uint64_t      done     = 0;
    uint64_t      total    = 0;



    if (location.kind != Location::Kind::HostFolder && location.kind != Location::Kind::DiskImage &&
        location.kind != Location::Kind::DiskDirectory)
    {
        return false;
    }

    //  A tab on a card that is not open, such as one restored at launch, is
    //  not moved, and a tab on one of its partitions moves to the card, so no
    //  administrator prompt is raised. A card taken out of its drive is left
    //  for This PC. A card being initialized is closed until the write
    //  ends, and is not left.
    if (PhysicalCards::ParsePath (TextEncoding::WideToUtf8 (path), drive, part) != PhysicalCards::PathKind::None)
    {
        isOpen = m_parts.sources.cards != nullptr &&
                 (m_parts.sources.cards->IsOpen (drive) || m_parts.sources.cards->TryGetWork (drive, done, total));

        if (isOpen)
        {
            return false;
        }

        if (!IsCardInDrive (drive))
        {
            m_host.NavigateToLocation (Location::MakeRoot (TreeModel::kThisPcRootId));
            return true;
        }

        if (path == location.path)
        {
            return false;
        }

        m_host.NavigateToLocation (Location::MakeDiskImage (path));
        return true;
    }

    if (path.empty() || m_parts.fs.Exists (path) || m_parts.tree.IsDirectory (path))
    {
        return false;
    }

    do
    {
        slash = path.find_last_of (L'\\');

        if (slash == std::wstring::npos)
        {
            return false;
        }

        //  A drive's root keeps its backslash.
        path = (slash <= 2) ? path.substr (0, slash + 1) : path.substr (0, slash);
    }
    while (!m_parts.tree.IsDirectory (path) && path.size() > 3);

    if (!m_parts.tree.IsDirectory (path))
    {
        return false;
    }

    m_host.NavigateToLocation (Location::MakeHostFolder (path));

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::IsCardInDrive
//
//  Read without administrator access. A drive with no card in it has no
//  blocks, and is not listed.
//
////////////////////////////////////////////////////////////////////////////////

bool BrowserLoader::IsCardInDrive (int number)
{
    HRESULT                     hr      = S_OK;
    bool                        inDrive = false;
    std::vector<PhysicalDrive>  drives;



    BAIL_OUT_IF (m_parts.sources.cards == nullptr, S_OK);

    hr = m_parts.sources.cards->ListRemovableDrives (drives);
    CHR (hr);

    for (const PhysicalDrive & drive : drives)
    {
        inDrive = inDrive || drive.number == number;
    }

Error:
    return inDrive;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::TryGetImageLocation
//
//  A disk image row on the disk, by its path, whatever its contents.
//
////////////////////////////////////////////////////////////////////////////////

bool BrowserLoader::TryGetImageLocation (int row, Location & outLocation) const
{
    Location      location = GetLocation();
    std::wstring  path;



    if (row < 0 || row >= (int) m_parts.list.rows.size() || !m_parts.list.rows[(size_t) row].isDiskImage)
    {
        return false;
    }

    path = (location.kind == Location::Kind::HostFolder)  ? BrowserRowPaths::JoinPath (location.path, m_parts.list.rows[(size_t) row].name)
         : (location.kind == Location::Kind::ShellFolder) ? GetImagePath (m_parts.list.rows[(size_t) row])
                                                          : std::wstring();

    if (path.empty())
    {
        return false;
    }

    outLocation = Location::MakeDiskImage (path);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::IsOnMissingDrive
//
//  A tab on a drive that is not attached now is left closed rather than
//  opened on an error. Only a drive letter is checked: a query to a network
//  share could take as long as the network takes to answer.
//
////////////////////////////////////////////////////////////////////////////////

bool BrowserLoader::IsOnMissingDrive (const Location & location) const
{
    bool  hostPath = location.kind == Location::Kind::HostFolder
                  || location.kind == Location::Kind::DiskImage
                  || location.kind == Location::Kind::DiskDirectory
                  || location.kind == Location::Kind::Partition;



    return hostPath && location.path.size() >= 2 && location.path[1] == L':'
        && !m_parts.fs.DirectoryExists (location.path.substr (0, 2) + L"\\");
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::MakeContainerPath
//
//  An image's ContainerPath text from the shell's id for the ZIP folder it is
//  listed in, such as `C:\Disks\set.zip\games`: the first ZIP on the disk in
//  the id is the host file, and each ZIP inside it starts another step.
//  Empty when no part of the id is a ZIP on the disk.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BrowserLoader::MakeContainerPath (const std::wstring & folderId, const std::wstring & name) const
{
    static constexpr std::wstring_view  kZip = L".zip";



    std::wstring  host;
    std::wstring  member;
    std::wstring  text;
    size_t        at    = 0;
    bool          found = false;



    auto isZip = [] (const std::wstring & part)
    {
        return part.size() > kZip.size() && _wcsicmp (part.c_str() + part.size() - kZip.size(), kZip.data()) == 0;
    };

    while (!found && at != std::wstring::npos)
    {
        at   = folderId.find (L'\\', at + 1);
        host = folderId.substr (0, at);

        found = isZip (host) && m_parts.fs.Exists (host);
    }

    if (!found)
    {
        return std::wstring();
    }

    text = host;

    for (size_t start = host.size() + 1; start < folderId.size();)
    {
        size_t        slash = folderId.find (L'\\', start);
        std::wstring  part  = folderId.substr (start, (slash == std::wstring::npos) ? std::wstring::npos : slash - start);

        member += (member.empty() ? L"" : L"/") + part;

        if (isZip (part))
        {
            text  += L"|" + member;
            member.clear();
        }

        start = (slash == std::wstring::npos) ? folderId.size() : slash + 1;
    }

    return text + L"|" + member + (member.empty() ? L"" : L"/") + name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BrowserLoader::CanListImage
//
//  Whether an image has a catalog to open, read once and cached; an image
//  with no file system has nothing to open into. An image with no catalog
//  is read again only once its file changes, as toolbar painting asks on
//  every frame.
//
////////////////////////////////////////////////////////////////////////////////

bool BrowserLoader::CanListImage (const std::wstring & imagePath)
{
    VolumeListing                 listing;
    VolumeKind                    kind   = VolumeKind::Unknown;
    DiskOperations::Result        result;
    WIN32_FILE_ATTRIBUTE_DATA     file   = {};
    uint64_t                      time   = 0;
    uint64_t                      size   = 0;
    bool                          listed = m_parts.model.TryGetCachedCatalog (imagePath, listing, kind);



    if (listed)
    {
        return true;
    }

    //  A file inside an image has no attributes of its own, so its answer is
    //  kept by the time and size of the image file it is in: a write to the
    //  image reads it again.
    for (std::filesystem::path at = imagePath; !at.empty(); at = at.parent_path())
    {
        if (GetFileAttributesExW (at.c_str(), GetFileExInfoStandard, &file))
        {
            time = ((uint64_t) file.ftLastWriteTime.dwHighDateTime << 32) | file.ftLastWriteTime.dwLowDateTime;
            size = ((uint64_t) file.nFileSizeHigh << 32) | file.nFileSizeLow;
            break;
        }

        if (at == at.parent_path())
        {
            break;
        }
    }

    if (auto found = m_unlistable.find (imagePath); found != m_unlistable.end() && found->second.time == time && found->second.size == size)
    {
        return false;
    }

    if (auto found = m_blockListable.find (imagePath); found != m_blockListable.end() && found->second.time == time && found->second.size == size)
    {
        return true;
    }

    //  A large block image whose volume opens is listable, so its catalog,
    //  which on a hard disk can take seconds, isn't read here.
    {
        DiskOperations::ListingVolume  opened;

        result = m_parts.operations.OpenForListing (TextEncoding::WideToNarrow (imagePath), opened);

        if (result.Succeeded() && opened.store != nullptr)
        {
            m_blockListable[imagePath] = ImageProblem { time, size, std::wstring() };
            return true;
        }
    }

    result = m_parts.operations.List (TextEncoding::WideToNarrow (imagePath), listing, kind);
    listed = result.Succeeded();

    if (listed)
    {
        m_parts.model.CacheCatalog (imagePath, listing, kind);
        m_unlistable.erase (imagePath);
    }
    else
    {
        m_unlistable[imagePath] = ImageProblem { time, size, std::wstring() };
    }

    return listed;
}
