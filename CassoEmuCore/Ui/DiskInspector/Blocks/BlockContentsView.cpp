#include "Pch.h"

#include "CassoExplorer/Window/ExplorerTextStyles.h"
#include "CassoExplorer/Window/Managers/ExplorerLayout.h"
#include "Core/UnicodeSymbols.h"
#include "Ui/DiskInspector/Blocks/BlockContentsView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsView::Create
//
//  The search box as Casso Explorer has it: its text face, its magnifier
//  and its clear button. The list as Casso Explorer's Details view.
//
////////////////////////////////////////////////////////////////////////////////

void BlockContentsView::Create (DxuiPanel & host, BlockInspectorModel * model, const IDxuiTheme * theme, HWND hwnd, IDxuiTextRenderer * text)
{
    static constexpr int  kNameDip   = 240;
    static constexpr int  kTypeDip   = 130;     // a boot loader, as "Apple Pascal loader", or a file system
    static constexpr int  kColumnDip = 78;



    vector<DxuiListView::Column>  columns;
    vector<std::wstring>          titles  = BlockContentsTree::GetColumnTitles();
    size_t                        i       = 0;
    int                           width   = 0;



    m_model  = model;
    m_text   = text;
    m_search = host.CreateChild<DxuiTextInput>();
    m_list   = host.CreateChild<DxuiListView>();

    m_tree.SetModel (model);

    m_search->SetTheme          (theme);
    m_search->SetHwnd           (hwnd);
    m_search->SetTextRenderer   (text);
    m_search->SetFont           (DxuiTextRenderer::IsFontFamilyInstalled (DxuiAddressBar::kVariableTextFace) ? DxuiAddressBar::kVariableTextFace : DxuiTheme::GetUiFace(),
                                 DxuiAddressBar::kFontDip);
    m_search->SetExplorerChrome (true);
    m_search->SetTrailingGlyph  (s_kpszMdl2Search, DxuiTextRenderer::IsFontFamilyInstalled (DxuiToolbar::kFluentIconFace) ? DxuiToolbar::kFluentIconFace : DxuiToolbar::kMdl2IconFace);
    m_search->SetClearGlyph     (s_kpszMdl2Cancel);
    m_search->SetPlaceholder    (L"Search");
    m_search->SetOnChange       ([this] (const std::wstring & value)
    {
        if (!m_isFilling)
        {
            m_tree.SetQuery (value);
            ShowRows();

            if (m_onQuery)
            {
                m_onQuery();
            }
        }
    });

    for (i = 0; i < titles.size(); i++)
    {
        width = (i == BlockContentsTree::kName) ? kNameDip : (i == BlockContentsTree::kType) ? kTypeDip : kColumnDip;

        columns.push_back ({ titles[i], width, false, BlockContentsTree::IsNumberColumn (i) ? DxuiTextHAlign::Right : DxuiTextHAlign::Left });
    }

    m_list->SetTheme                   (theme);
    m_list->SetOwnerWindow             (hwnd);
    m_list->SetShowHeader              (true);
    m_list->SetHorizontalScrollEnabled (true);
    m_list->SetExplorerDetails         (true);
    m_list->SetRowHeightPxFn           (&ExplorerLayout::GetListRowHeightPx);
    m_list->SetActivateOnDoubleClick   (true);
    m_list->SetAlwaysShowSelection     (true);
    m_list->SetColumns                 (std::move (columns));
    m_list->SetOnSelectionChanged      ([this] (int row) { OnRowSelected (row); });
    m_list->SetOnActivateRow           ([this] (int row) { OnRowActivated (row); });
    m_list->SetOnTreeToggled           ([this] (int row, bool) { OnRowActivated (row); });

    ExplorerTextStyles::Apply (*m_list, ExplorerTextStyles::kProse);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsView::Sync
//
////////////////////////////////////////////////////////////////////////////////

bool BlockContentsView::Sync()
{
    uint32_t  generation = m_model != nullptr ? m_model->GetMapGeneration() : 0;



    if (m_model == nullptr || !m_model->IsOpen() || generation == m_generation)
    {
        return false;
    }

    m_generation = generation;
    m_selected   = -1;
    m_fitWidthPx = 0;

    m_tree.Build (GetCardLabel());

    m_isFilling = true;
    m_search->SetText (std::wstring());
    m_isFilling = false;

    ShowRows();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsView::ShowRows
//
//  The list is given the tree's rows again, and the selected item's row is
//  selected in it.
//
////////////////////////////////////////////////////////////////////////////////

void BlockContentsView::ShowRows()
{
    size_t  count = m_tree.GetRows().size();
    int     row   = m_tree.FindRow (m_selected);



    m_rowCells.assign (count, {});
    m_rowBuilt.assign (count, false);
    m_isFitStale = true;

    m_isFilling = true;
    m_list->SetRowSource     ((int) count, [this] (int at) -> const vector<DxuiListView::Cell> & { return GetRowCells (at); });
    m_list->SetRowNameSource ([this] (int at) { return (at >= 0 && (size_t) at < m_tree.GetRows().size()) ? m_tree.GetItem (m_tree.GetRows()[(size_t) at]).name : std::wstring(); });
    m_list->SetSelectedRow   (row);
    m_isFilling = false;

    //  Each column is as wide as its title and its widest value.
    for (size_t column = 0; column < m_list->GetColumnCount(); column++)
    {
        m_list->AutoFitColumnToContent (column);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsView::MeasureFitWidthPx
//
////////////////////////////////////////////////////////////////////////////////

int BlockContentsView::MeasureFitWidthPx()
{
    int  width = 0;



    if (m_text == nullptr || m_list == nullptr || !m_isFitStale || m_tree.GetRows().empty())
    {
        return m_fitWidthPx;
    }

    for (size_t column = 0; column < m_list->GetColumnCount(); column++)
    {
        width += m_list->MeasureColumnContentPx (*m_text, column);
    }

    m_fitWidthPx = std::max (m_fitWidthPx, width + m_list->GetScrollbarWidthPx());
    m_isFitStale = false;

    return m_fitWidthPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsView::GetRowCells
//
////////////////////////////////////////////////////////////////////////////////

const vector<DxuiListView::Cell> & BlockContentsView::GetRowCells (int row)
{
    static const vector<DxuiListView::Cell>  s_kNone;



    vector<std::wstring>  texts;
    int                   item  = -1;
    DxuiListView::Cell  * name  = nullptr;



    if (row < 0 || (size_t) row >= m_rowCells.size())
    {
        return s_kNone;
    }

    if (!m_rowBuilt[(size_t) row])
    {
        item  = m_tree.GetRows()[(size_t) row];
        texts = m_tree.BuildCells (item);

        for (const std::wstring & text : texts)
        {
            m_rowCells[(size_t) row].push_back ({ text });
        }

        name            = &m_rowCells[(size_t) row][BlockContentsTree::kName];
        name->treeDepth = m_tree.GetItem (item).depth;
        name->twisty    = GetTwisty (item);

        m_rowBuilt[(size_t) row] = true;
    }

    return m_rowCells[(size_t) row];
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsView::GetTwisty
//
//  While searching, every row on screen is open.
//
////////////////////////////////////////////////////////////////////////////////

DxuiListView::Cell::Twisty BlockContentsView::GetTwisty (int item) const
{
    if (!m_tree.IsExpandable (item))
    {
        return DxuiListView::Cell::Twisty::None;
    }

    if (m_tree.GetItem (item).isExpanded || !m_tree.GetQuery().empty())
    {
        return DxuiListView::Cell::Twisty::Expanded;
    }

    return DxuiListView::Cell::Twisty::Collapsed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsView::OnRowSelected
//
////////////////////////////////////////////////////////////////////////////////

void BlockContentsView::OnRowSelected (int row)
{
    if (m_isFilling || row < 0 || (size_t) row >= m_tree.GetRows().size())
    {
        return;
    }

    m_selected = m_tree.GetRows()[(size_t) row];

    if (m_onSelect)
    {
        m_onSelect (m_selected);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsView::OnRowActivated
//
//  A double-click, Enter, or the list's chevron or arrow keys open a row that
//  is closed and close one that is open. During a search every row is drawn open, so no row is opened
//  or closed then.
//
////////////////////////////////////////////////////////////////////////////////

void BlockContentsView::OnRowActivated (int row)
{
    int  item = -1;



    if (row < 0 || (size_t) row >= m_tree.GetRows().size() || !m_tree.GetQuery().empty())
    {
        return;
    }

    Toggle (m_tree.GetRows()[(size_t) row]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsView::SelectItem
//
////////////////////////////////////////////////////////////////////////////////

void BlockContentsView::SelectItem (int item)
{
    int  row = -1;



    if (!m_tree.IsItem (item))
    {
        return;
    }

    m_selected = item;

    if (!m_tree.GetQuery().empty() && m_tree.FindRow (item) < 0)
    {
        m_isFilling = true;
        m_search->SetText (std::wstring());
        m_isFilling = false;

        m_tree.SetQuery (std::wstring());
    }

    if (m_tree.GetQuery().empty())
    {
        m_tree.Reveal (item);
    }

    ShowRows();

    row = m_tree.FindRow (item);

    if (row >= 0)
    {
        m_list->EnsureVisible (row);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsView::SelectForBlock
//
////////////////////////////////////////////////////////////////////////////////

int BlockContentsView::SelectForBlock (uint32_t block)
{
    int  item = m_tree.FindItemForBlock (block);



    SelectItem (item);

    return item;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsView::HighlightItem
//
////////////////////////////////////////////////////////////////////////////////

void BlockContentsView::HighlightItem (int item) const
{
    const BlockContentsItem  * it = m_tree.IsItem (item) ? &m_tree.GetItem (item) : nullptr;



    if (m_model == nullptr || it == nullptr || it->kind == BlockContentsItem::Kind::Card || (it->kind == BlockContentsItem::Kind::Volume && !m_tree.HasCard()))
    {
        if (m_model != nullptr)
        {
            m_model->ClearHighlight();
        }

        return;
    }

    if (it->kind == BlockContentsItem::Kind::File)
    {
        m_model->HighlightFiles (it->volume, { it->entry });
    }
    else if (it->kind == BlockContentsItem::Kind::Directory)
    {
        m_model->HighlightFiles (it->volume, BlockContentsTree::GetDescendants (m_model->GetVolumeMap (it->volume), it->entry));
    }
    else
    {
        m_model->HighlightBlocks (m_tree.GetBlocks (item));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsView::GetSelectionLine
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockContentsView::GetSelectionLine() const
{
    if (m_model == nullptr || !m_model->IsOpen() || !m_tree.IsItem (m_selected))
    {
        return std::wstring();
    }

    return L"Selected: " + m_tree.FormatItem (m_selected);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsView::GetCardLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockContentsView::GetCardLabel() const
{
    if (m_model == nullptr || !m_model->IsOpen())
    {
        return std::wstring();
    }

    return m_rootLabel.empty() ? fs::path (m_model->GetFile().GetPath()).filename().wstring() : m_rootLabel;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsView::Toggle
//
//  An open row closed, or a closed one opened.
//
////////////////////////////////////////////////////////////////////////////////

void BlockContentsView::Toggle (int item)
{
    if (m_tree.IsExpandable (item))
    {
        m_tree.SetExpanded (item, !m_tree.GetItem (item).isExpanded);
        ShowRows();
    }
}
