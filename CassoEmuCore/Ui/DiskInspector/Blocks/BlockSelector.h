#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockInspectorInterfaces.h"
#include "Ui/DiskInspector/Blocks/BlockSelectionHistory.h"

class BlockContentsView;
class BlockInspectorModel;
class BlockMapView;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelector
//
//  Block mode's one selection: the current block and the Contents row it
//  is part of. A row, a map cell, a link in the header line's path, and a
//  block number in the fields or the hex view each set both, highlight the
//  row's blocks on the map, and go in the Back history. Back and Forward
//  step through the history. The refresh function draws the selection.
//
////////////////////////////////////////////////////////////////////////////////

class BlockSelector : public IBlockNavigation
{
public:
    using RefreshFn = std::function<void ()>;

    void  Init (BlockInspectorModel * model, BlockContentsView * contents, BlockMapView * map, const IBlockJobs * jobs, RefreshFn refresh);

    //  The first row is current, with the model's block, and the history is
    //  started again, as for an image just opened or maps read again.
    void  Start ();

    //  A row and its first block; for a row whose first block is past the
    //  image's end, the current block doesn't change.
    void  SelectItem (int item);

    //  A click on the map: the block and its row, with the map left where
    //  it is unless the row covers several blocks.
    void  SelectMapBlock (uint32_t block);

    //  The block scrolled to in the hex view, with its row, in place of the
    //  current history entry.
    void  FollowBlock (uint32_t block);

    //  The model's block, after a link in the hex view moved it, with its
    //  row.
    void  SelectModelBlock ();

    //  A part of the header line's path, by its index from the top.
    void  SelectPathPart (size_t index);

    //  An issue's blocks highlighted, and its first block current with its
    //  row.
    void  SelectBlocks (const vector<uint32_t> & blocks);

    int   GetCurrentItem () const { return m_history.GetCurrent().item; }

    //  Every item is found again from its block, after Contents is built
    //  again.
    void  ForgetItems () { m_history.ForgetItems(); }

    bool  CanGoBack        () const override { return m_history.CanGoBack(); }
    bool  CanGoForward     () const override { return m_history.CanGoForward(); }
    bool  HasCard          () const override;
    int   GetCurrentVolume () const override;
    bool  IsAtLevel        (BlockLevel level) const override;
    void  ShowLevel        (BlockLevel level) override;
    void  SelectBlock      (uint32_t block) override;
    void  GoToBlock        (uint32_t block) override { SelectBlock (block); }
    void  Step             (int64_t delta) override;
    void  GoBack           () override;
    void  GoForward        () override;

private:
    bool  IsReady       () const;
    void  Select        (const BlockSelection & selection, bool isRecorded);
    void  ShowSelection ();

    BlockInspectorModel    * m_model          = nullptr;
    BlockContentsView      * m_contents       = nullptr;
    BlockMapView           * m_map            = nullptr;
    const IBlockJobs       * m_jobs           = nullptr;
    RefreshFn                m_refresh;
    BlockSelectionHistory    m_history;
    bool                     m_isMapSelecting = false;
    vector<uint32_t>         m_highlight;                // blocks highlighted in place of the row's   // a click on the map is selecting its row, so the map stays where it is
};
