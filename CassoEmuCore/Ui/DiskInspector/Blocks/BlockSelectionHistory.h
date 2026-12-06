#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelection
//
//  Block mode's one selection: the current block, and the current item,
//  the Contents row the block is part of, as the row's item in
//  BlockContentsTree, or -1 when the row is to be found from the block.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockSelection
{
    uint32_t  block = 0;
    int       item  = -1;

    bool operator== (const BlockSelection & other) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelectionHistory
//
//  The selections gone to, for Back and Forward. Go puts the current
//  selection in the Back history; Replace doesn't, as a step to the next
//  block doesn't.
//
////////////////////////////////////////////////////////////////////////////////

class BlockSelectionHistory
{
public:
    void  Reset     (const BlockSelection & current);
    void  Go        (const BlockSelection & next);
    void  Replace   (const BlockSelection & current) { m_current = current; }
    bool  GoBack    ();
    bool  GoForward ();

    bool                    CanGoBack    () const { return !m_back.empty(); }
    bool                    CanGoForward () const { return !m_forward.empty(); }
    const BlockSelection  & GetCurrent   () const { return m_current; }

    //  Every item is found again from its block, after the items are built
    //  again from new maps.
    void  ForgetItems ();

private:
    BlockSelection          m_current;
    vector<BlockSelection>  m_back;
    vector<BlockSelection>  m_forward;
};
