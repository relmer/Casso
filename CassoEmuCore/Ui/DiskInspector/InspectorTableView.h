#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/InspectorTables.h"
#include "Ui/DiskInspector/InspectorView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorTableView
//
//  A table of the inspector window: a list with a header row, an optional
//  line of text above it, and its rows from InspectorTables. Selecting a row
//  calls the view's select function with it; a header click calls the sort
//  function with the column, for a table that sorts.
//
////////////////////////////////////////////////////////////////////////////////

class InspectorTableView : public InspectorView
{
public:
    using SelectFn = std::function<void (const TableRow & row)>;
    using SortFn   = std::function<void (int column)>;

    static constexpr int  kCaptionDip        = 22;
    static constexpr int  kSeverityIconDip   = 14;
    static constexpr int  kSeverityColumnDip = 28;      // a severity column, as wide as its icon and a margin

    explicit InspectorTableView (InspectorViewContext & context);

    //  The last column stretches, or with a trailing width, the one before it
    //  stretches and the last is that wide.
    void  SetColumns  (const vector<std::wstring> & titles, int trailingDip = 0);

    //  Each column as wide as its width, or fitted to its cells for 0, and
    //  the stretch column taking the rest.
    void  SetColumns  (const vector<std::wstring> & titles, const vector<int> & widthsDip, size_t stretch);

    //  A column whose cells the view draws, as an icon, in place of their
    //  text; Copy includes the text. None by default.
    void  SetIconColumn (int column) { m_iconColumn = column; }

    //  An icon column in which each row's severity is drawn as the Issues
    //  tab's badge.
    void  SetSeverityColumn (int column) { m_iconColumn = column; m_isSeverityDrawn = true; }
    void  SetRows           (vector<TableRow> rows);
    void  SetCaption        (const std::wstring & caption) { m_caption = caption; }

    //  Rows with a title and no value head a group: a click collapses or
    //  expands the rows under them, and those rows are indented.
    void  SetGrouped  (bool isGrouped) { m_isGrouped = isGrouped; }

    //  A long value wraps onto more lines instead of being cut.
    void  SetWrapsText (bool isWrapped) { m_list.SetWrapsText (isWrapped); }

    //  A line inside the list, under its header, while it has no rows.
    void  SetEmptyText     (const std::wstring & text) { m_emptyText = text; }
    void  SetOnSelect      (SelectFn select) { m_select = std::move (select); }
    void  SetOnActivate    (SelectFn activate);
    void  SetOnSort        (SortFn sort);
    void  SetSortIndicator (int column, bool isDescending) { m_list.SetSortIndicator (column, isDescending); }
    void  SelectRowWhere   (const std::function<bool (const TableRow & row)> & isMatch);

    //  The columns, by title, whose header has a filter chevron, as Casso
    //  Explorer's do: a menu of the column's values, each checked to show
    //  only the rows that have it.
    void  SetFilterColumns (const vector<std::wstring> & titles) { m_filterTitles = std::set<std::wstring> (titles.begin(), titles.end()); }

    //  Every column but the stretch column fitted to its cells at the next
    //  paint, as Casso Explorer's lists fit theirs.
    void  FitColumnsToContent ();

    //  The list has the menu too, so a right-press selects the row under it
    //  and the keyboard's menu opens under the selected row.
    void  SetOnContextMenu  (MenuFn fn) override;
    bool  TryGetContextMenu (const DxuiContextMenuRequest & request, std::vector<DxuiPopupMenuItem> & outItems, POINT & outAt) override;

    void  Tick             (int64_t nowMs) override { m_list.Tick (nowMs); }

    const vector<TableRow> &  GetRows () const { return m_rows; }
    const DxuiListView     &  GetList () const { return m_list; }

    //  The selected row under the header, tab-separated, for Copy (FR-057).
    std::wstring  GetSelectedText () const;

    void  Layout     (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void  Paint      (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse    (const DxuiMouseEvent & ev) override;
    bool  OnKey      (const DxuiKeyEvent & ev) override;
    bool  GetTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx) const override;

    //  The list's cursor: the resize arrows over a header's divider.
    LPCWSTR  GetCursorForPoint (POINT clientPx) const override;

private:
    void  ShowRows          ();
    void  ApplyToggle       ();
    bool  IsFilterable      (size_t column) const;
    bool  IsShownByFilters  (const TableRow & row) const;
    void  UpdateFilterMarks ();
    void  ShowFilterMenu    (int column, RECT chevron);

protected:
    //  The index in the rows last set of the list's row `shown`.
    size_t  GetSourceIndex (size_t shown) const { return shown < m_sourceIndex.size() ? m_sourceIndex[shown] : shown; }

    //  The row a selection of the list's row `index` goes to; that row of
    //  the table by default.
    virtual const TableRow &  GetRowToSelect (int index) const { return m_rows[static_cast<size_t> (index)]; }

    //  The room above the list, for a caption or a subclass's own controls.
    virtual int   GetTopHeightPx () const;
    virtual void  PaintTop       (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const RECT & top);

    //  Where a severity icon in a column of a row goes, empty out of view.
    RECT  GetBadgeRect (int row, size_t column) const;

    DxuiListView            m_list;
    vector<TableRow>        m_rows;
    vector<std::wstring>    m_titles;
    std::wstring            m_caption;
    std::wstring            m_emptyText;
    SelectFn                m_select;
    bool                    m_isGrouped       = false;
    vector<TableRow>        m_allRows;
    std::set<std::wstring>  m_collapsed;
    vector<size_t>          m_sourceIndex;
    std::set<std::wstring>  m_filterTitles;
    std::wstring            m_toggle;
    bool                    m_isSelecting     = false;
    int                     m_iconColumn      = -1;
    bool                    m_isSeverityDrawn = false;

    //  Each filtered column's checked values; a column with none is not
    //  filtered.
    std::map<size_t, std::set<std::wstring>>  m_filters;
};
