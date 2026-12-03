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
//  Block mode's Differences tab while comparing: the comparison's rows as a
//  tree in a bordered list, under a row of pills, one for each kind with
//  its count, a click turning the kind off or on, and the Dates and
//  Location options after them, on the next row when they don't fit. A row opens and closes as a Contents row does: a click on its
//  arrow, a double-click, Enter, and Left and Right. Selecting a row, or
//  stepping to one, calls the pair function with the blocks it selects in
//  each image.
//
////////////////////////////////////////////////////////////////////////////////

class BlockDifferencesView : public InspectorTableView
{
public:
    using ChangedFn = std::function<void ()>;
    using PairFn    = std::function<void (const BlockDifferenceItem & item)>;

    BlockDifferencesView (InspectorViewContext & context, BlockInspectorModel & model);

    //  Builds the items again from the model, keeping the hidden kinds, the
    //  open rows and the selected row.
    void  Refresh ();

    void  SetOnPair (PairFn fn) { m_onPair = std::move (fn); }

    //  Dates or Location was turned on or off, which changes the rows.
    void  SetOnOptionsChanged (ChangedFn fn) { m_onOptionsChanged = std::move (fn); }

    //  The first row selected, as when a comparison opens.
    void  SelectFirst ();

    //  The next or the previous field or block, in list order, from the
    //  selected item. The count's text, as "2 of 5 differences".
    void          Step           (bool isForward);
    size_t        GetStepCount   () const { return m_steps.size(); }
    std::wstring  FormatPosition () const;

    //  Opens or closes an item, and Right and Left on the selected one.
    void  Toggle     (int item);
    bool  OnArrowKey (const DxuiKeyEvent & ev);

    const vector<BlockDifferenceItem> &  GetItems    () const { return m_items; }
    int                                  GetSelected () const { return m_selected; }

    bool  OnMouse (const DxuiMouseEvent & ev) override;
    bool  OnKey   (const DxuiKeyEvent & ev) override;
    void  Paint   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

protected:
    int   GetTopHeightPx () const override;
    void  PaintTop       (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const RECT & top) override;

private:
    static constexpr int     kDatesOption    = 0;
    static constexpr int     kLocationOption = 1;
    static constexpr size_t  kIndentSpaces   = 4;

    void  ShowRows  ();
    void  Choose    (int item, bool isCalled);
    void  Reveal    (int item);
    void  FlowPills (IDxuiTextRenderer & text);
    bool  OnPress   (const DxuiMouseEvent & ev);

    BlockInspectorModel                   & m_model;
    vector<BlockDifferenceItem>             m_items;
    vector<int>                             m_rows;          // the items on screen, in order
    vector<int>                             m_steps;
    vector<BlockDifferenceText::KindCount>  m_kinds;
    SideNames                               m_names;
    std::set<VolumeDifferenceKind>          m_hidden;
    std::set<std::wstring>                  m_collapsed;     // the keys of the rows the user closed, hidden ones too
    int                                     m_selected     = -1;
    bool                                    m_isChoosing   = false;
    InspectorPillRows                       m_pills;
    int                                     m_topHeightPx  = 0;
    IDxuiTextRenderer                     * m_text         = nullptr;
    PairFn                                  m_onPair;
    ChangedFn                               m_onOptionsChanged;
};
