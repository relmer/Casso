#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockContentsTree.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockContentsView
//
//  The Contents tab: BlockContentsTree drawn as a list with columns, each
//  name indented by its depth after an arrow that opens or closes it, and
//  the search box that filters it. The controls are children of the panel
//  that lays them out. A row's cells are built the first time it is drawn.
//
//  Selecting a row calls the select function with the row's item. A click
//  on a row's arrow, a double-click, Enter, and Left and Right open and
//  close a row. SelectItem and
//  SelectForBlock select a row without calling it.
//
////////////////////////////////////////////////////////////////////////////////

class BlockContentsView
{
public:
    using ItemFn   = std::function<void (int item)>;
    using ActionFn = std::function<void ()>;

    void  Create (DxuiPanel & host, BlockInspectorModel * model, const IDxuiTheme * theme, HWND hwnd, IDxuiTextRenderer * text);

    //  The model whose maps the tree is built from, as for the active image
    //  while comparing; the tree is built again at the next Sync.
    void  SetModel (BlockInspectorModel * model) { m_model = model; m_tree.SetModel (model); m_generation = 0; }

    //  The text for the card's row; with none, the file's name.
    void  SetRootLabel (const std::wstring & label) { m_rootLabel = label; }

    void  SetOnSelect (ItemFn fn)   { m_onSelect = std::move (fn); }

    //  The search's text changed.
    void  SetOnQuery  (ActionFn fn) { m_onQuery  = std::move (fn); }

    //  The tree is built again when the model's maps are read again. True
    //  when it was, so every item number from before is stale.
    bool  Sync ();

    //  The tree is built again at the next Sync.
    void  Invalidate () { m_generation = 0; }

    //  An item's row selected and scrolled into view, the rows above it
    //  opened. A search that hides the row is cleared first.
    void  SelectItem (int item);

    //  The row of the item a block is part of, selected. Returns the item.
    int   SelectForBlock (uint32_t block);

    int                        GetSelectedItem () const { return m_selected; }
    BlockContentsTree        & GetTree         ()       { return m_tree; }
    const BlockContentsTree  & GetTree         () const { return m_tree; }

    //  The item's blocks highlighted on the map: a file's, a directory's
    //  with every file's under it, or the blocks the row covers. The card's
    //  row, or the one volume of an image, highlights nothing.
    void  HighlightItem (int item) const;

    //  "Selected: " and the selected item, for the status line.
    std::wstring  GetSelectionLine () const;

    //  Whether a key goes to text being typed in the search box.
    bool  IsTyping (const IDxuiControl * focused) const { return focused == m_search; }

    DxuiTextInput  & GetSearch () { return *m_search; }
    DxuiListView   & GetList   () { return *m_list; }

    //  An item's chevron: none for a leaf, else open or closed.
    DxuiListView::Cell::Twisty  GetTwisty (int item) const;

    //  A press on a row's arrow opens or closes the row. True when it did.
    bool  OnPress (const DxuiMouseEvent & ev);

    //  Right opens the selected row, or selects its first child; Left closes
    //  it, or selects its parent. True for a key that did either.
    bool  OnArrowKey (const DxuiKeyEvent & ev);

    //  The list's width with every column as wide as its title and its
    //  widest value, and room for the scrollbar. It only grows as rows are
    //  opened, until another image is opened, so the column doesn't jump.
    int  MeasureFitWidthPx ();

private:
    void                                 ShowRows       ();
    void                                 OnRowSelected  (int row);
    void                                 OnRowActivated (int row);
    void                                 Toggle         (int item);
    void                                 Choose         (int item);
    const vector<DxuiListView::Cell>   & GetRowCells    (int row);
    std::wstring                         GetCardLabel   () const;

    BlockInspectorModel                 * m_model       = nullptr;
    IDxuiTextRenderer                   * m_text        = nullptr;
    std::wstring                          m_rootLabel;
    BlockContentsTree                     m_tree;
    vector<vector<DxuiListView::Cell>>    m_rowCells;          // each row's cells, built when the row is first drawn
    vector<bool>                          m_rowBuilt;
    DxuiTextInput                       * m_search      = nullptr;
    DxuiListView                        * m_list        = nullptr;
    ItemFn                                m_onSelect;
    ActionFn                              m_onQuery;
    uint32_t                              m_generation  = 0;
    int                                   m_selected    = -1;
    int                                   m_fitWidthPx  = 0;
    bool                                  m_isFitStale  = true;
    bool                                  m_isFilling   = false;
};
