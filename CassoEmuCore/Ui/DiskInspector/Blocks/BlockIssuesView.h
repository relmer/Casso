#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/InspectorTableView.h"

class BlockInspectorModel;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockIssue
//
//  A finding of a volume's file system check: the volume, the sentence, and
//  the image's blocks it is about.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockIssue
{
    int               volume = -1;
    std::wstring      text;
    vector<uint32_t>  blocks;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockIssuesView
//
//  Block mode's Issues tab: a row for each finding of each volume, with
//  Repair... over the rows while Repair is available. Selecting a row calls
//  the issue function with the finding's blocks.
//
////////////////////////////////////////////////////////////////////////////////

class BlockIssuesView : public InspectorTableView
{
public:
    using BlocksFn = std::function<void (const vector<uint32_t> & blocks)>;
    using ActionFn = std::function<void ()>;

    BlockIssuesView (InspectorViewContext & context, BlockInspectorModel & model);

    //  Each volume's findings, in the volumes' order: the kinds of damage on
    //  its map, then the counts that differ. Pure.
    static vector<BlockIssue>  BuildIssues (const BlockInspectorModel & model);

    //  The rows built again when the model's maps are read again.
    void  Refresh ();

    void  SetRepair  (bool canRepair, ActionFn onRepair);
    void  SetOnIssue (BlocksFn fn) { m_onIssue = std::move (fn); }

    const vector<BlockIssue> &  GetIssues     () const { return m_issues; }
    const RECT               &  GetRepairRect () const { return m_repairRect; }

    bool  OnMouse (const DxuiMouseEvent & ev) override;

protected:
    int   GetTopHeightPx () const override;
    void  PaintTop       (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const RECT & top) override;

private:
    static constexpr int    kRepairRowDip = 30;
    static constexpr int    kRepairDip    = 90;
    static constexpr float  kFontDip      = 13.0f;

    BlockInspectorModel   & m_model;
    vector<BlockIssue>      m_issues;
    uint32_t                m_generation = 0;
    bool                    m_canRepair  = false;
    ActionFn                m_onRepair;
    BlocksFn                m_onIssue;
    RECT                    m_repairRect = {};
};
