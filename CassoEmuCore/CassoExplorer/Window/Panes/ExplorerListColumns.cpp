#include "Pch.h"

#include "CassoExplorer/Window/Managers/ExplorerLayout.h"
#include "CassoExplorer/Model/IconSizeSteps.h"
#include "CassoExplorer/Browser/BrowserRowPaths.h"

#include "CassoExplorer/Window/Panes/ExplorerListColumns.h"
#include "CassoExplorer/CassoExplorerWindow.h"
#include "CassoExplorer/Model/CassoImagesListing.h"
#include "CassoExplorer/Model/CollectionQuery.h"
#include "CassoExplorer/Model/SearchQuery.h"
#include "Core/PathResolver.h"
#include "Core/TextEncoding.h"
#include "CassoExplorer/Browser/BrowserCells.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Window/Panes/ExplorerListPane.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoExplorer/Window/Panes/ExplorerToolbars.h"
#include "CassoExplorer/Model/FolderOptions.h"
#include "CassoExplorer/Window/Panes/ExplorerTreePane.h"
#include "CassoExplorer/ChooseDetailsDialog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::ExplorerListColumns
//
////////////////////////////////////////////////////////////////////////////////

ExplorerListColumns::ExplorerListColumns (ExplorerListPane & pane, ExplorerContext & context)
    : m_pane   (pane),
      m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::ShowChosenColumns
//
//  Every column the user chose made visible, for the location in the list.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListColumns::ShowChosenColumns()
{
    const Location &  location = m_context.browser.GetLocation();



    for (size_t c = 0; c < m_chosen.size(); c++)
    {
        m_pane.GetListView()->SetColumnVisible (c, IsListColumnShown (c, m_chosen[c], location.kind, SearchQuery::IsId (location.path), IsResultsList (location)));

        //  File Explorer's filters, on a folder's or a disk's list.
        m_pane.GetListView()->SetColumnFilter (c, BrowserColumnFilters::GetFilterField (c) != RowGrouping::Field::None && location.kind != Location::Kind::Root,
                                               m_context.browser.GetColumnFilters().IsFiltering (BrowserColumnFilters::GetFilterField (c)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::SetChosen
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListColumns::SetChosen (size_t column, bool chosen)
{
    if (column >= m_chosen.size())
    {
        m_chosen.resize (column + 1, true);
    }

    m_chosen[column] = chosen;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::SetView
//
//  Chosen for this folder alone, as Explorer remembers it.
//
//  A view chosen for the folder on display, and written to the preferences
//  for it.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListColumns::SetView (DxuiListView::View view)
{
    if (m_context.browser.IsHomeLocation())
    {
        return;
    }

    m_view    = view;
    m_iconDip = 0;
    m_viewKey = GetFolderViewKey (nullptr);

    m_context.prefs.folderViews.Remember (m_viewKey, m_view);
    m_pane.GetListView()->SetItemIconDip (0);
    m_pane.GetListView()->SetView (m_view);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::StepIconSize
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListColumns::StepIconSize (int notches)
{
    if (m_view == DxuiListView::View::Home)
    {
        return false;
    }

    IconSizeSteps::Size  current { m_view, m_iconDip };
    IconSizeSteps::Size  next    = current;
    UINT                 dpi     = GetDpiForWindow (m_context.window.GetHwnd());



    for (int at = 0; at < std::abs (notches); at++)
    {
        next = IconSizeSteps::Step (next, notches > 0, dpi);
    }

    if (next == current)
    {
        return false;
    }

    m_view    = next.view;
    m_iconDip = next.iconDip;
    m_viewKey = GetFolderViewKey (nullptr);

    m_context.prefs.folderViews.Remember (m_viewKey, m_view, m_iconDip);
    m_pane.GetListView()->SetItemIconDip (m_iconDip);
    m_pane.GetListView()->SetView (m_view);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::IsCassoImageList
//
//  The Casso node's list of its folders' images.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListColumns::IsCassoImageList (const Location & location)
{
    return location.kind == Location::Kind::Root && location.path == TreeModel::kCassoRootId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::IsUnderCassoNode
//
//  The stock and demo disks, and a folder in or below one of the Casso
//  node's folders.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListColumns::IsUnderCassoNode (const Location & location) const
{
    HRESULT                hr      = S_OK;
    std::vector<TreeNode>  nodes;
    std::wstring           path;
    std::wstring           folder;
    bool                   isUnder = false;



    if (location.kind == Location::Kind::Root)
    {
        return location.path == TreeModel::kStockDisksId || location.path == TreeModel::kDemoDisksId;
    }

    if (location.kind != Location::Kind::HostFolder)
    {
        return false;
    }

    hr = m_context.browser.GetTreeModel().GetChildren (TreeModel::kCassoRootId, nodes);

    if (FAILED (hr))
    {
        return false;
    }

    path = CassoImagesListing::MakePathKey (location.path);

    for (const TreeNode & node : nodes)
    {
        if (node.location.kind != Location::Kind::HostFolder || node.location.path.empty())
        {
            continue;
        }

        folder = CassoImagesListing::MakePathKey (node.location.path);

        while (!folder.empty() && folder.back() == L'\\')
        {
            folder.pop_back();
        }

        isUnder = isUnder || path == folder || (path.starts_with (folder) && path.size() > folder.size() && path[folder.size()] == L'\\');
    }

    return isUnder;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::IsResultsList
//
//  A list of files from several folders, which has the Folder column and
//  Disk list's columns: Disk list's and Find duplicates' results, and the
//  Casso node's images.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListColumns::IsResultsList (const Location & location)
{
    return CollectionQuery::IsId (location.path) || IsCassoImageList (location);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::IsListColumnShown
//
//  Whether a list column is visible: the user's choice from the header's
//  menu, and the catalog's two columns only inside a disk image or on a
//  linked drive. Disk list's and Find duplicates' results are `results`.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListColumns::IsListColumnShown (size_t column, bool chosen, Location::Kind kind, bool searching, bool results)
{
    bool  catalog     = column == (size_t) CatalogModel::Column::Address || column == (size_t) CatalogModel::Column::Locked;
    bool  recycled    = column == (size_t) CatalogModel::Column::OriginalLocation || column == (size_t) CatalogModel::Column::DateDeleted;
    bool  insideImage = kind == Location::Kind::DiskImage || kind == Location::Kind::DiskDirectory || kind == Location::Kind::AppleDrive || kind == Location::Kind::Partition;
    bool  inBin       = kind == Location::Kind::RecycleBin;



    if (column == (size_t) CatalogModel::Column::Name)
    {
        return true;
    }

    //  An image's file system and volume name are in an ordinary folder too.
    if (column == (size_t) CatalogModel::Column::FileSystem || column == (size_t) CatalogModel::Column::VolumeName)
    {
        return chosen && (results || kind == Location::Kind::HostFolder);
    }

    if (CatalogModel::IsCollectionColumn (column))
    {
        return chosen && results;
    }

    //  The fork lengths, the total and the access flags, inside a disk image
    //  or on a linked drive, once chosen.
    if (CatalogModel::IsHiddenUntilChosen (column))
    {
        return chosen && insideImage;
    }

    //  A shell property, for the items of a folder on the PC.
    if (column >= CatalogModel::kColumnCount)
    {
        return chosen && (kind == Location::Kind::HostFolder || kind == Location::Kind::ShellFolder);
    }

    if (recycled)
    {
        return inBin;
    }

    //  Search results have the folder each is in, as Explorer's do, and so
    //  do Disk list's.
    if (column == (size_t) CatalogModel::Column::Folder)
    {
        return (searching || results) && chosen;
    }

    return chosen && (insideImage || !catalog);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::IsListColumnOffered
//
//  Whether the header's menu lists a column for the folder on display: one
//  that applies there, whatever the user chose.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListColumns::IsListColumnOffered (size_t column, Location::Kind kind, bool searching, bool results)
{
    return IsListColumnShown (column, true, kind, searching, results);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::ApplyColumnOrder
//
//  The order the user dragged the headers into, with any column it predates
//  at the end; in the Recycle Bin, Explorer's order for it.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListColumns::ApplyColumnOrder()
{
    using Column = CatalogModel::Column;

    std::vector<size_t>  order;
    size_t               count = m_listColumns.size();



    const std::vector<Column> &  defaults = CatalogModel::GetDefaultOrder();



    if (m_context.browser.GetLocation().kind == Location::Kind::RecycleBin)
    {
        for (Column column : { Column::Name, Column::OriginalLocation, Column::DateDeleted, Column::Size, Column::Type, Column::Modified, Column::Address, Column::Locked, Column::Folder })
        {
            order.push_back ((size_t) column);
        }
    }
    else
    {
        for (int id : m_folderOrder)
        {
            size_t  column = 0;

            if (CatalogModel::TryGetColumn (id, column) && column < count && std::find (order.begin(), order.end(), column) == order.end())
            {
                order.push_back (column);
            }
        }
    }

    //  A fixed column the order predates goes after the one before it in the
    //  default order, so one added later lands beside the columns it's like.
    for (size_t at = 0; at < defaults.size(); at++)
    {
        size_t  column = (size_t) defaults[at];
        auto    after  = order.begin();

        if (std::find (order.begin(), order.end(), column) != order.end())
        {
            continue;
        }

        for (size_t before = at; before > 0; before--)
        {
            auto  found = std::find (order.begin(), order.end(), (size_t) defaults[before - 1]);

            if (found != order.end())
            {
                after = found + 1;
                break;
            }
        }

        order.insert (after, column);
    }

    for (size_t column = 0; column < count; column++)
    {
        if (std::find (order.begin(), order.end(), column) == order.end())
        {
            order.push_back (column);
        }
    }

    m_pane.GetListView()->SetColumnOrder (order);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::GetFolderViewKey
//
//  A host folder by its path, a place inside a disk image by the image and
//  the directory, and a root by its id.
//
//  The folder the list shows, as FolderViews keys it, and its type when
//  asked for, which a host folder costs a read of its desktop.ini.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ExplorerListColumns::GetFolderViewKey (FolderViews::FolderType * outType) const
{
    Location                 location = m_context.browser.GetLocation();
    FolderViews::FolderType  type     = FolderViews::FolderType::Generic;



    switch (location.kind)
    {
        case Location::Kind::None:
            return std::wstring();

        case Location::Kind::Root:
            if (outType != nullptr)
            {
                *outType = (location.path == TreeModel::kThisPcRootId) ? FolderViews::FolderType::Drives : type;
            }

            return location.path;

        case Location::Kind::HostFolder:
            //  A network folder's desktop.ini is not read, so an unreachable
            //  share never stops the window; it takes the generic view.
            if (outType != nullptr)
            {
                *outType = PathResolver::IsNetworkPath (location.path) ? type : FolderViews::ReadFolderType (location.path);
            }

            return location.path;

        default:
            break;
    }

    //  Every search shares one view, Content unless chosen otherwise, as
    //  File Explorer's results do.
    if (SearchQuery::IsId (location.path))
    {
        if (outType != nullptr)
        {
            *outType = FolderViews::FolderType::SearchResults;
        }

        return SearchQuery::kPrefix;
    }

    //  Disk list's results share one view, and Find duplicates' another.
    if (CollectionQuery::IsId (location.path))
    {
        if (outType != nullptr)
        {
            *outType = FolderViews::FolderType::CollectionResults;
        }

        return location.path.substr (0, location.path.find (L'|'));
    }

    return location.path + L"|" + TextEncoding::NarrowToWide (location.innerPath);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::ApplyFolderView
//
//  The list in the view of the folder it now shows, when that folder is
//  not the one the view was last set for.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListColumns::ApplyFolderView()
{
    FolderViews::FolderType  type       = FolderViews::FolderType::Generic;
    std::wstring             key        = GetFolderViewKey (nullptr);
    bool                     searching  = SearchQuery::IsId (m_context.browser.GetLocation().path);
    size_t                   sortColumn = 0;
    FolderViewEntry          entry;



    if (key == m_viewKey && (m_view == DxuiListView::View::Home) == m_context.browser.GetRowOrder().IsHomeSectioned() && !(m_context.browser.IsHomeLocation() && m_view != DxuiListView::View::Home && m_view != DxuiListView::View::Details))
    {
        return;
    }

    GetFolderViewKey (&type);

    if (m_context.browser.IsHomeLocation())
    {
        m_viewKey = key;
        m_view    = m_context.browser.GetRowOrder().IsHomeSectioned() ? DxuiListView::View::Home : DxuiListView::View::Details;
        m_iconDip = 0;
        m_pane.GetListView()->SetItemIconDip (0);
        m_pane.GetListView()->SetView (m_view);
        m_pane.SizeListIcons();

        return;
    }

    m_viewKey = key;
    m_view    = m_context.prefs.folderViews.GetView (key, type);

    //  Results from Home's and This PC's searches are in Content view, as File Explorer's are.
    if (m_context.browser.GetLocation().path.starts_with (SearchQuery::MakeId (SearchQuery::kEverywhere, std::wstring()))
     || m_context.browser.GetLocation().path.starts_with (SearchQuery::MakeId (SearchQuery::kThisPc, std::wstring())))
    {
        m_view = DxuiListView::View::Content;
    }

    m_iconDip = m_context.prefs.folderViews.GetEntry (key, type).iconDip;
    m_pane.GetListView()->SetItemIconDip (m_iconDip);
    m_pane.GetListView()->SetView (m_view);
    m_context.toolbars.ShowViewOnButton();
    m_pane.SizeListIcons();

    //  Each folder keeps its own sort and grouping, as Explorer's do; one
    //  never given either opens by name and ungrouped.
    entry = m_context.prefs.folderViews.GetEntry (key, type);

    if (searching && entry.sortColumn == (int) CatalogModel::kRelevance)
    {
        sortColumn = (size_t) CatalogModel::kRelevance;
    }
    else if (!CatalogModel::TryGetColumn (entry.sortColumn, sortColumn) || (sortColumn >= CatalogModel::kColumnCount && !m_context.browser.GetRowOrder().IsPropertyColumn ((int) sortColumn)))
    {
        sortColumn = 0;
    }

    //  The groupings File Explorer opens these with, until the user chooses
    //  otherwise: Network's in Tiles too.
    if (!IsFolderViewSaved (key))
    {
        GroupChoices::Folder  folder = GetGroupFolder();

        if (folder == GroupChoices::Folder::Network)
        {
            entry.groupBy         = (int) GetPropertyField (L"System.Category");
            entry.groupDescending = true;
            m_view                = DxuiListView::View::Tiles;
            m_pane.GetListView()->SetView (m_view);
            m_context.toolbars.ShowViewOnButton();
            m_pane.SizeListIcons();
        }
        else if (folder == GroupChoices::Folder::Drives)
        {
            entry.groupBy = (int) RowGrouping::Field::Type;
        }
        else if (folder == GroupChoices::Folder::Results && CollectionQuery::IsDuplicatesId (m_context.browser.GetLocation().path))
        {
            //  Each duplicate set is a group.
            entry.groupBy = (int) RowGrouping::Field::DuplicateSet;
        }
        else if (IsCassoImageList (m_context.browser.GetLocation()))
        {
            //  The Casso node's images open with the one Casso loaded last first.
            sortColumn           = (size_t) CatalogModel::Column::LastUsed;
            entry.sortDescending = true;
        }
        else if (searching)
        {
            //  Search results open by relevance, as File Explorer's do.
            sortColumn           = (size_t) CatalogModel::kRelevance;
            entry.sortDescending = true;
        }
        else if (IsDownloadsFolder() || (m_context.browser.GetLocation().kind == Location::Kind::HostFolder && m_context.browser.GetTreeModel().IsLinkFolder (m_context.browser.GetLocation().path)))
        {
            entry.groupBy         = (int) RowGrouping::Field::DateModified;
            entry.groupDescending = true;
            sortColumn            = (size_t) CatalogModel::Column::Modified;
            entry.sortDescending  = true;
        }
    }

    if (entry.groupBy >= RowGrouping::kFirstPropertyField + (int) m_context.prefs.propertyColumns.size())
    {
        entry.groupBy = 0;
    }

    m_context.browser.GetRowOrder().SetSortAndGroup ((CatalogModel::Column) sortColumn, entry.sortDescending,
                                                      (RowGrouping::Field) entry.groupBy, entry.groupDescending);

    if (entry.columnWidthsDip.empty() && entry.addedColumnWidthsDip.empty())
    {
        ApplyColumnWidths (m_context.prefs.columnWidthsDip, m_context.prefs.addedColumnWidthsDip);
    }
    else
    {
        ApplyColumnWidths (entry.columnWidthsDip, entry.addedColumnWidthsDip);
    }

    //  Its own column order and choice of columns, or the latest ones.
    m_folderOrder = entry.columnOrder.empty() ? m_context.prefs.columnOrder : entry.columnOrder;

    if (entry.columnsChosen)
    {
        ApplyChoiceIds (entry.hiddenColumns, entry.shownColumns);
    }
    else
    {
        ApplyChoiceIds (m_context.prefs.hiddenColumns, m_context.prefs.shownColumns);

        //  The Folder column distinguishes Disk list's and Find duplicates' rows.
        if (IsResultsList (m_context.browser.GetLocation()) && m_chosen.size() > (size_t) CatalogModel::Column::Folder)
        {
            m_chosen[(size_t) CatalogModel::Column::Folder] = true;
        }

        //  The Casso node's images, with what each is and when Casso last loaded
        //  it, and in a picker, the images of every folder under the node.
        if ((IsCassoImageList (m_context.browser.GetLocation()) || (m_context.IsPicker() && IsUnderCassoNode (m_context.browser.GetLocation()))) && m_chosen.size() > (size_t) CatalogModel::Column::LastUsed)
        {
            for (CatalogModel::Column column : { CatalogModel::Column::FormFactor, CatalogModel::Column::FormattedSize, CatalogModel::Column::LastUsed })
            {
                m_chosen[(size_t) column] = true;
            }

            if (m_context.IsPicker())
            {
                ApplyPickerImageColumns (entry.columnOrder.empty());
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::ApplyPickerImageColumns
//
//  A picker's first view of the Casso node's images: when Casso last loaded
//  each, then what it is before the file's dates and size. A 140K disk and
//  an 800K disk differ in the first columns.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListColumns::ApplyPickerImageColumns (bool isOrderDefault)
{
    static constexpr CatalogModel::Column  s_kShown[]  = { CatalogModel::Column::LastUsed,   CatalogModel::Column::Name,       CatalogModel::Column::FormFactor,
                                                           CatalogModel::Column::FormattedSize, CatalogModel::Column::FileSystem, CatalogModel::Column::VolumeName,
                                                           CatalogModel::Column::Folder };
    static constexpr CatalogModel::Column  s_kHidden[] = { CatalogModel::Column::Modified, CatalogModel::Column::Type, CatalogModel::Column::Size };



    for (CatalogModel::Column column : s_kShown)
    {
        m_chosen[(size_t) column] = true;
    }

    for (CatalogModel::Column column : s_kHidden)
    {
        m_chosen[(size_t) column] = false;
    }

    if (!isOrderDefault)
    {
        return;
    }

    m_folderOrder.clear();

    for (CatalogModel::Column column : s_kShown)
    {
        m_folderOrder.push_back (CatalogModel::GetColumnId ((size_t) column));
    }

    for (CatalogModel::Column column : CatalogModel::GetDefaultOrder())
    {
        if (std::find (std::begin (s_kShown), std::end (s_kShown), column) == std::end (s_kShown))
        {
            m_folderOrder.push_back (CatalogModel::GetColumnId ((size_t) column));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::GetChoiceIds
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListColumns::GetChoiceIds (std::vector<int> & outHidden, std::vector<int> & outShown) const
{
    outHidden.clear();
    outShown.clear();

    for (size_t column = 0; column < m_chosen.size(); column++)
    {
        if (!m_chosen[column])
        {
            outHidden.push_back (CatalogModel::GetColumnId (column));
        }
        else if (CatalogModel::IsHiddenUntilChosen (column))
        {
            outShown.push_back (CatalogModel::GetColumnId (column));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::ApplyChoiceIds
//
//  Every column is chosen except those in the first list, and those hidden
//  until chosen whose ids aren't in the second. Name can't be hidden.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListColumns::ApplyChoiceIds (const std::vector<int> & hidden, const std::vector<int> & shown)
{
    size_t  column = 0;



    m_chosen.assign (m_listColumns.size(), true);

    for (size_t at = 0; at < m_chosen.size(); at++)
    {
        m_chosen[at] = !CatalogModel::IsHiddenUntilChosen (at);
    }

    for (int id : shown)
    {
        if (CatalogModel::TryGetColumn (id, column) && column < m_chosen.size())
        {
            m_chosen[column] = true;
        }
    }

    for (int id : hidden)
    {
        if (CatalogModel::TryGetColumn (id, column) && column > (size_t) CatalogModel::Column::Name && column < m_chosen.size())
        {
            m_chosen[column] = false;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::ToColumnIds
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> ExplorerListColumns::ToColumnIds (const std::vector<size_t> & columns)
{
    std::vector<int>  ids;



    for (size_t column : columns)
    {
        ids.push_back (CatalogModel::GetColumnId (column));
    }

    return ids;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::SetColumnWidth
//
//  A width at its column's id, in the added widths from
//  CatalogModel::kFirstAddedColumnId on.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListColumns::SetColumnWidth (std::vector<int> & widthsDip, std::vector<int> & addedWidthsDip, size_t column, int widthDip)
{
    int                 id     = CatalogModel::GetColumnId (column);
    bool                added  = id >= CatalogModel::kFirstAddedColumnId;
    std::vector<int>  & widths = added ? addedWidthsDip : widthsDip;
    size_t              at     = (size_t) (added ? id - CatalogModel::kFirstAddedColumnId : id);



    if (at >= widths.size())
    {
        widths.resize (at + 1, 0);
    }

    widths[at] = widthDip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::IsFolderViewSaved
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListColumns::IsFolderViewSaved (const std::wstring & key) const
{
    for (const FolderViewEntry & entry : m_context.prefs.folderViews.GetEntries())
    {
        if (entry.key == key)
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::HasFolderColumnWidths
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListColumns::HasFolderColumnWidths() const
{
    FolderViewEntry  entry;



    if (m_viewKey.empty())
    {
        return false;
    }

    entry = m_context.prefs.folderViews.GetEntry (m_viewKey, FolderViews::FolderType::Generic);

    return !entry.columnWidthsDip.empty() || !entry.addedColumnWidthsDip.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::RememberFolderSort
//
//  Kept only when the user sorts or groups, so a folder merely visited keeps
//  following the defaults.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListColumns::RememberFolderSort()
{
    FolderViewEntry  entry;



    if (m_viewKey.empty() || !m_context.browser.GetBrowserModel().HasTabs())
    {
        return;
    }

    const BrowserModel::Tab &  tab = m_context.browser.GetBrowserModel().GetActiveTab();

    entry                 = m_context.prefs.folderViews.GetEntry (m_viewKey, FolderViews::FolderType::Generic);
    entry.view            = m_view;
    entry.sortColumn      = (tab.sortColumn == CatalogModel::kRelevance) ? (int) CatalogModel::kRelevance : CatalogModel::GetColumnId ((size_t) tab.sortColumn);
    entry.sortDescending  = tab.sortDescending;
    entry.groupBy         = (int) tab.groupBy;
    entry.groupDescending = tab.groupDescending;

    m_context.prefs.folderViews.Remember (entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::ReadFolderOptions
//
//  Explorer's options for hidden items, read again. When one has changed,
//  the tree is listed again under them, and true is returned so the caller
//  relists the folder.
//
//  Explorer's folder options read again; true when one changed.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListColumns::ReadFolderOptions()
{
    FolderOptions  options = FolderOptions::ReadFromShell();



    if (options == m_context.explorerOptions)
    {
        return false;
    }

    //  The pane's options Casso Explorer still follows change with them.
    m_context.explorerOptions = options;
    m_pane.GetListView()->SetRowHeightPxFn (options.compactView ? &ExplorerLayout::GetCompactRowPx : &ExplorerLayout::GetListRowHeightPx);
    m_context.browser.SetFolderOptions (options);
    m_context.treePane.ApplyNavPaneOptions();
    m_context.browser.GetTreeModel().InvalidateAll();
    m_context.treePane.RefreshTree();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::ApplyStoredColumnWidths
//
//  The widths from the last run, where there are any. A stored zero means the
//  column was never given a width of its own and still fits itself.
//
//  The file list's column widths from the last run.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListColumns::ApplyStoredColumnWidths()
{
    ApplyColumnWidths (m_context.prefs.columnWidthsDip, m_context.prefs.addedColumnWidthsDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::ApplyColumnWidths
//
//  A column with no width here goes back to fitting itself, so one folder's
//  widths do not stay on in the next.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListColumns::ApplyColumnWidths (const std::vector<int> & widthsDip, const std::vector<int> & addedWidthsDip)
{
    size_t  c = 0;



    for (c = 0; c < m_pane.GetListView()->GetColumnCount(); c++)
    {
        int                       id     = CatalogModel::GetColumnId (c);
        bool                      added  = id >= CatalogModel::kFirstAddedColumnId;
        const std::vector<int>  & widths = added ? addedWidthsDip : widthsDip;
        size_t                    at     = (size_t) (added ? id - CatalogModel::kFirstAddedColumnId : id);
        int                       dip    = (at < widths.size()) ? widths[at] : 0;

        //  At the DPI the list holds now, which it rescales from when its
        //  DPI changes; the window's may not have caught up yet.
        m_pane.GetListView()->SetColumnOverrideWidthPx (c, (dip > 0) ? MulDiv (dip, (int) m_pane.GetListView()->GetDpi(), (int) DxuiDpiScaler::kBaseDpi) : -1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::RememberFolderColumns
//
//  The order and the choice of columns the folder shows now, kept for it.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListColumns::RememberFolderColumns()
{
    FolderViewEntry  entry;



    if (m_viewKey.empty())
    {
        return;
    }

    entry               = m_context.prefs.folderViews.GetEntry (m_viewKey, FolderViews::FolderType::Generic);
    entry.view          = m_view;
    entry.columnOrder   = m_folderOrder;
    entry.columnsChosen = true;

    GetChoiceIds (entry.hiddenColumns, entry.shownColumns);

    m_context.prefs.folderViews.Remember (entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::RememberFolderColumnWidths
//
//  The folder starts from the widths it showed, so the columns the user did
//  not touch keep what they had.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListColumns::RememberFolderColumnWidths (int column, int widthDip)
{
    FolderViewEntry  entry;



    if (m_viewKey.empty() || column < 0)
    {
        return;
    }

    entry      = m_context.prefs.folderViews.GetEntry (m_viewKey, FolderViews::FolderType::Generic);
    entry.view = m_view;

    if (entry.columnWidthsDip.empty() && entry.addedColumnWidthsDip.empty())
    {
        entry.columnWidthsDip      = m_context.prefs.columnWidthsDip;
        entry.addedColumnWidthsDip = m_context.prefs.addedColumnWidthsDip;
    }

    SetColumnWidth (entry.columnWidthsDip, entry.addedColumnWidthsDip, (size_t) column, widthDip);

    m_context.prefs.folderViews.Remember (entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::LoadPropertyColumns
//
//  A property missing from the shell's property system gets a column
//  titled by its canonical name, so the indexes of the columns after it
//  stay the same.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListColumns::LoadPropertyColumns()
{
    std::vector<std::wstring> &  names = m_context.prefs.propertyColumns;



    //  A file edited outside Casso Explorer may list more properties than the
    //  ids below the added columns allow.
    if (names.size() > CatalogModel::kMaxPropertyColumns)
    {
        names.resize (CatalogModel::kMaxPropertyColumns);
    }

    m_listColumns = BrowserCells::GetColumns();

    for (const std::wstring & name : names)
    {
        Win32PropertyColumns::Property  property;
        DxuiListView::Column            column;

        if (!Win32PropertyColumns::TryDescribe (name, property))
        {
            property.title = name;
        }

        column.title    = property.title;
        column.widthDip = property.widthDip;
        column.align    = property.rightAligned ? DxuiTextHAlign::Right : DxuiTextHAlign::Left;

        m_listColumns.push_back (std::move (column));
    }

    m_pane.GetListView()->SetColumns (m_listColumns);
    m_chosen.resize (m_listColumns.size(), true);
    m_pane.GetPropertyValues().SetProperties (names);

    //  A sort by a property reads the values it lacks at once.
    m_context.browser.GetRowOrder().SetPropertyColumns (names.size(), [this] (size_t row, size_t property)
    {
        const std::vector<CatalogRow> &  rows = m_context.browser.GetRows();
        CatalogModel::PropertyKey        key;
        std::wstring                     path;

        //  A shell item with no file, as a device in Network, goes by its id.
        if (row < rows.size() && (BrowserRowPaths::TryGetRowPath (m_context.browser.GetRowListing(), (int) row, path) || !(path = rows[row].shellId).empty()))
        {
            Win32PropertyColumns::Values  values = m_pane.GetPropertyValues().ReadNow (path, ExplorerListPane::GetPropertyStamp (rows[row]));

            if (property < values.size())
            {
                key = values[property];
            }
        }

        return key;
    },
    [this] (size_t row, size_t property)
    {
        const std::vector<CatalogRow> &  rows = m_context.browser.GetRows();
        CatalogModel::PropertyKey        key;
        std::wstring                     path;
        Win32PropertyColumns::Values     values;

        //  Grouping never waits: a device or a large folder can take seconds,
        //  so what isn't read yet is queued, and the rows regroup as it arrives.
        if (row < rows.size() && (BrowserRowPaths::TryGetRowPath (m_context.browser.GetRowListing(), (int) row, path) || !(path = rows[row].shellId).empty())
            && m_pane.GetPropertyValues().TryGet (path, ExplorerListPane::GetPropertyStamp (rows[row]), values) && property < values.size())
        {
            key = values[property];
        }

        return key;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::GetPropertyField
//
//  A property grouped by needn't be a column on display, so one the list has
//  no column for gets a column hidden in every folder.
//
////////////////////////////////////////////////////////////////////////////////

RowGrouping::Field ExplorerListColumns::GetPropertyField (const std::wstring & canonicalName)
{
    std::vector<std::wstring> &   names  = m_context.prefs.propertyColumns;
    auto                          found  = std::find (names.begin(), names.end(), canonicalName);
    size_t                        column = m_listColumns.size();
    std::vector<FolderViewEntry>  entries;



    if (found != names.end())
    {
        return RowGrouping::MakePropertyField ((size_t) (found - names.begin()));
    }

    if (names.size() >= CatalogModel::kMaxPropertyColumns)
    {
        return RowGrouping::Field::None;
    }

    entries = m_context.prefs.folderViews.GetEntries();

    for (FolderViewEntry & entry : entries)
    {
        if (entry.columnsChosen)
        {
            entry.hiddenColumns.push_back (CatalogModel::GetColumnId (column));
        }
    }

    m_context.prefs.folderViews.SetEntries (std::move (entries));
    m_context.prefs.hiddenColumns.push_back (CatalogModel::GetColumnId (column));

    names.push_back (canonicalName);
    LoadPropertyColumns();
    SetChosen (column, false);

    return RowGrouping::MakePropertyField (names.size() - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::IsDownloadsFolder
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerListColumns::IsDownloadsFolder() const
{
    const Location &  location  = m_context.browser.GetLocation();
    PWSTR             known     = nullptr;
    bool              downloads = false;
    HRESULT           hr        = SHGetKnownFolderPath (FOLDERID_Downloads, 0, nullptr, &known);



    if (SUCCEEDED (hr) && location.kind == Location::Kind::HostFolder)
    {
        downloads = _wcsicmp (known, location.path.c_str()) == 0;
    }

    CoTaskMemFree (known);

    return downloads;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::GetGroupFolder
//
////////////////////////////////////////////////////////////////////////////////

GroupChoices::Folder ExplorerListColumns::GetGroupFolder() const
{
    const Location &         location           = m_context.browser.GetLocation();
    FolderViews::FolderType  type               = FolderViews::FolderType::Generic;
    wchar_t                  oneDrive[MAX_PATH] = {};



    if (location.kind == Location::Kind::RecycleBin)
    {
        return GroupChoices::Folder::RecycleBin;
    }

    GetFolderViewKey (&type);

    switch (type)
    {
        case FolderViews::FolderType::Drives:        return GroupChoices::Folder::Drives;
        case FolderViews::FolderType::SearchResults: return GroupChoices::Folder::Search;
        case FolderViews::FolderType::CollectionResults: return GroupChoices::Folder::Results;
        case FolderViews::FolderType::Documents:     return GroupChoices::Folder::Documents;
        case FolderViews::FolderType::Pictures:      return GroupChoices::Folder::Pictures;
        case FolderViews::FolderType::Music:         return GroupChoices::Folder::Music;
        case FolderViews::FolderType::Videos:        return GroupChoices::Folder::Videos;
        default:                                     break;
    }

    if (m_context.browser.IsHomeLocation())
    {
        return GroupChoices::Folder::Home;
    }

    if (location.path.find (L"E88865EA-0E1C-4E20-9AA6-EDCD0212C87C") != std::wstring::npos)
    {
        return GroupChoices::Folder::Gallery;
    }

    if (location.path.find (L"F02C1A0D-BE21-4350-88B0-7367FC96EF3C") != std::wstring::npos)
    {
        return GroupChoices::Folder::Network;
    }

    if (location.kind == Location::Kind::ShellFolder && (location.path.ends_with (L".zip") || location.path.find (L".zip\\") != std::wstring::npos))
    {
        return GroupChoices::Folder::Zip;
    }

    if (location.kind != Location::Kind::HostFolder)
    {
        return GroupChoices::Folder::Generic;
    }

    if (IsDownloadsFolder())
    {
        return GroupChoices::Folder::Documents;
    }

    if (GetEnvironmentVariableW (L"OneDrive", oneDrive, MAX_PATH) != 0 && _wcsnicmp (location.path.c_str(), oneDrive, wcslen (oneDrive)) == 0)
    {
        return GroupChoices::Folder::OneDrive;
    }

    return GroupChoices::Folder::Generic;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerListColumns::ChooseDetails
//
//  File Explorer's Choose Details, for the folder on display. A property
//  added becomes a column after the last, hidden in every other folder with
//  a saved choice of columns, as in File Explorer, where a folder's columns
//  apply to it alone. The shell's properties for the fixed columns aren't
//  listed a second time.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerListColumns::ChooseDetails()
{
    static constexpr const wchar_t *  s_kOwnColumns[] = { L"System.ItemNameDisplay", L"System.DateModified", L"System.ItemTypeText", L"System.Size",
                                                          L"System.Recycle.DeletedFrom", L"System.Recycle.DateDeleted", L"System.ItemFolderPathDisplay" };
    const Location &                         location  = m_context.browser.GetLocation();
    bool                                     searching = SearchQuery::IsId (location.path);
    bool                                     results   = IsResultsList (location);
    std::vector<ChooseDetailsModel::Column>  columns;
    std::vector<std::wstring>                names     = m_context.prefs.propertyColumns;
    ChooseDetailsModel                       model;
    ChooseDetailsModel::Result               result;
    std::vector<FolderViewEntry>             entries;
    size_t                                   first     = m_listColumns.size();



    for (size_t c = 0; c < m_listColumns.size(); c++)
    {
        ChooseDetailsModel::Column  column;

        column.title    = m_listColumns[c].title;
        column.offered  = IsListColumnOffered (c, location.kind, searching, results);
        column.chosen   = c < m_chosen.size() && m_chosen[c];
        column.fixed    = c == (size_t) CatalogModel::Column::Name;

        columns.push_back (std::move (column));
    }

    names.insert (names.end(), std::begin (s_kOwnColumns), std::end (s_kOwnColumns));
    model.Build (columns, m_pane.GetListView()->GetColumnOrder(), names, Win32PropertyColumns::ListViewable());

    if (!ChooseDetailsDialog::Run (m_context.window.GetHwnd(), m_context.theme, model, { L"Choose details", L"Select the details you want to display for the items in this folder." }))
    {
        return;
    }

    result = model.GetResult();

    //  The properties stop at the ids the added columns start at.
    if (result.added.size() > CatalogModel::kMaxPropertyColumns - m_context.prefs.propertyColumns.size())
    {
        result.added.resize (CatalogModel::kMaxPropertyColumns - m_context.prefs.propertyColumns.size());
    }

    if (!result.added.empty())
    {
        entries = m_context.prefs.folderViews.GetEntries();

        for (FolderViewEntry & entry : entries)
        {
            for (size_t added = 0; entry.columnsChosen && entry.key != m_viewKey && added < result.added.size(); added++)
            {
                entry.hiddenColumns.push_back (CatalogModel::GetColumnId (first + added));
            }
        }

        m_context.prefs.folderViews.SetEntries (std::move (entries));
        m_context.prefs.propertyColumns.insert (m_context.prefs.propertyColumns.end(), result.added.begin(), result.added.end());
        LoadPropertyColumns();
    }

    //  This folder's choice, and the default for folders without a saved one.
    m_chosen      = result.chosen;
    m_folderOrder.clear();
    m_chosen.resize (m_listColumns.size(), true);

    for (int column : result.order)
    {
        if (column >= 0 && (size_t) column < m_listColumns.size())
        {
            m_folderOrder.push_back (CatalogModel::GetColumnId ((size_t) column));
        }
    }

    m_context.prefs.columnOrder = m_folderOrder;

    GetChoiceIds (m_context.prefs.hiddenColumns, m_context.prefs.shownColumns);

    RememberFolderColumns();

    //  The folder's view applied again, with its new columns, each fitted to
    //  its values on screen once they are read.
    m_viewKey.clear();
    m_pane.FillList();
    m_context.toolbars.SetCommandBarDropDowns();

    for (size_t added = 0; added < result.added.size(); added++)
    {
        m_pane.FitColumnOnceRead (first + added);
    }
}
