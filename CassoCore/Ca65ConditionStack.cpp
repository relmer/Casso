#include "Pch.h"

#include "Ca65ConditionStack.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ConditionStack::Open
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ConditionStack::Open (const Ca65Position & position, size_t fileDepth, bool isChained)
{
    Block  block;



    block.position  = position;
    block.fileDepth = fileDepth;
    block.isChained = isChained;

    m_blocks.push_back (block);
    Update();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ConditionStack::SetCondition
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ConditionStack::SetCondition (bool isTrue)
{
    m_blocks.back().isTrue = isTrue;
    Update();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ConditionStack::TryReverse
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65ConditionStack::TryReverse()
{
    bool  canReverse = !m_blocks.empty() && !m_blocks.back().hasElse;



    if (canReverse)
    {
        m_blocks.back().isTrue  = !m_blocks.back().isTrue;
        m_blocks.back().hasElse = true;
        Update();
    }

    return canReverse;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ConditionStack::TryClose
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65ConditionStack::TryClose()
{
    bool  hasBlock  = !m_blocks.empty();
    bool  isChained = hasBlock;



    while (isChained && !m_blocks.empty())
    {
        isChained = m_blocks.back().isChained;
        m_blocks.pop_back();
    }

    Update();

    return hasBlock;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ConditionStack::CloseAbove
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ConditionStack::CloseAbove (size_t depth)
{
    if (m_blocks.size() > depth)
    {
        m_blocks.resize (depth);
        Update();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ConditionStack::CloseFile
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Ca65Position> Ca65ConditionStack::CloseFile (size_t fileDepth)
{
    std::vector<Ca65Position>  positions;



    while (!m_blocks.empty() && m_blocks.back().fileDepth >= fileDepth)
    {
        if (!m_blocks.back().isChained)
        {
            positions.push_back (m_blocks.back().position);
        }

        m_blocks.pop_back();
    }

    Update();

    return positions;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ConditionStack::Update
//
////////////////////////////////////////////////////////////////////////////////

void Ca65ConditionStack::Update()
{
    m_isActive = true;

    for (const Block & block : m_blocks)
    {
        m_isActive = m_isActive && block.isTrue;
    }
}
