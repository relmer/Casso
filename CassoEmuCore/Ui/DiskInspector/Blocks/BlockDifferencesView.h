#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockDifferenceText.h"
#include "Ui/DiskInspector/InspectorPillRows.h"
#include "Ui/DiskInspector/InspectorTableView.h"

class BlockInspectorModel;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDifferencesView
//
//  Block mode's Differences list while comparing: a row for each block that
//  is different, under a row of filter pills, one for each kind with its
//  count, and a row with the Dates option: while it is on, a block whose
//  only differences are dates isn't different. With no blocks that differ,
//  "No blocks differ" is drawn in place of the pills. Selecting a row calls
//  the view's select function with the row.
//
////////////////////////////////////////////////////////////////////////////////

class BlockDifferencesView : public InspectorTableView
{
public:
    using ChangedFn = std::function<void ()>;

    BlockDifferencesView (InspectorViewContext & context, BlockInspectorModel & model);

    //  Builds the rows again from the model, keeping the filter and sort.
    void  Refresh ();

    //  The block a row refers to, or false.
    bool  TryGetBlock (const TableRow & row, uint32_t & outBlock) const;

    //  Selects the row of a block, without calling the select function.
    void  SelectBlock (uint32_t block);

    //  Ignore Dates was turned on or off, which changes the blocks that are
    //  different.
    void  SetOnIgnoreChanged (ChangedFn fn) { m_onIgnoreChanged = std::move (fn); }

    bool  OnMouse (const DxuiMouseEvent & ev) override;

protected:
    int   GetTopHeightPx () const override;
    void  PaintTop       (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const RECT & top) override;

private:
    void  OnSort    (int column);
    void  FlowPills (IDxuiTextRenderer & text);

    BlockInspectorModel                   & m_model;
    vector<BlockDifferenceItem>             m_items;
    vector<std::pair<std::wstring, int>>    m_kinds;
    std::set<std::wstring>                  m_hidden;
    int                                     m_sortColumn   = -1;
    bool                                    m_isDescending = false;
    InspectorPillRows                       m_pills;
    int                                     m_topHeightPx  = 0;
    ChangedFn                               m_onIgnoreChanged;
};
