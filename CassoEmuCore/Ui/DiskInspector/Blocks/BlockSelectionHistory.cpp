#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockSelectionHistory.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelectionHistory::Reset
//
////////////////////////////////////////////////////////////////////////////////

void BlockSelectionHistory::Reset (const BlockSelection & current)
{
    m_current = current;
    m_back.clear();
    m_forward.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelectionHistory::Go
//
//  The same selection again changes nothing.
//
////////////////////////////////////////////////////////////////////////////////

void BlockSelectionHistory::Go (const BlockSelection & next)
{
    if (next == m_current)
    {
        return;
    }

    m_back.push_back (m_current);
    m_forward.clear();
    m_current = next;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelectionHistory::GoBack
//
////////////////////////////////////////////////////////////////////////////////

bool BlockSelectionHistory::GoBack()
{
    if (m_back.empty())
    {
        return false;
    }

    m_forward.push_back (m_current);
    m_current = m_back.back();
    m_back.pop_back();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelectionHistory::GoForward
//
////////////////////////////////////////////////////////////////////////////////

bool BlockSelectionHistory::GoForward()
{
    if (m_forward.empty())
    {
        return false;
    }

    m_back.push_back (m_current);
    m_current = m_forward.back();
    m_forward.pop_back();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockSelectionHistory::ForgetItems
//
////////////////////////////////////////////////////////////////////////////////

void BlockSelectionHistory::ForgetItems()
{
    m_current.item = -1;

    for (vector<BlockSelection> * list : { &m_back, &m_forward })
    {
        for (BlockSelection & selection : *list)
        {
            selection.item = -1;
        }
    }
}
