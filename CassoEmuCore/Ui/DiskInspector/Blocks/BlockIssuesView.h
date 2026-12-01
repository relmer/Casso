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
//  Block mode's Issues tab: a row for each finding of each volume.
//  Selecting a row calls the issue function with the finding's blocks.
//
////////////////////////////////////////////////////////////////////////////////

class BlockIssuesView : public InspectorTableView
{
public:
    using BlocksFn = std::function<void (const vector<uint32_t> & blocks)>;

    BlockIssuesView (InspectorViewContext & context, BlockInspectorModel & model);

    //  Each volume's findings, in the volumes' order: the kinds of damage on
    //  its map, then the counts that differ. Pure.
    static vector<BlockIssue>  BuildIssues (const BlockInspectorModel & model);

    //  The rows built again when the model's maps are read again.
    void  Refresh ();

    void  SetOnIssue (BlocksFn fn) { m_onIssue = std::move (fn); }

    const vector<BlockIssue> &  GetIssues () const { return m_issues; }

    bool  OnMouse (const DxuiMouseEvent & ev) override;

private:
    BlockInspectorModel   & m_model;
    vector<BlockIssue>      m_issues;
    uint32_t                m_generation = 0;
    BlocksFn                m_onIssue;
};
