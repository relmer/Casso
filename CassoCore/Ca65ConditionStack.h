#pragma once

#include "Ca65SourceLines.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ConditionStack
//
//  The open .if blocks. Source is assembled while every condition on the stack
//  is true.
//
//  .elseif reverses the block above it and opens another one inside, so one
//  .endif closes a whole chain.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65ConditionStack
{
public:
    void    Open         (const Ca65Position & position, size_t fileDepth, bool isChained);
    void    SetCondition (bool isTrue);

    //  .else and .elseif. False when there is no block, or it has had its .else.
    bool    TryReverse();

    //  .endif. False when there is no block.
    bool    TryClose();

    bool    IsActive   () const { return m_isActive; }
    size_t  GetDepth   () const { return m_blocks.size(); }
    void    CloseAbove (size_t depth);

    //  Closes the blocks opened in a file that has ended, and returns where
    //  they start.
    std::vector<Ca65Position>  CloseFile (size_t fileDepth);

private:
    struct Block
    {
        Ca65Position  position;
        size_t        fileDepth = 0;
        bool          isTrue    = false;
        bool          hasElse   = false;
        bool          isChained = false;    // opened by .elseif
    };

    void  Update();

    std::vector<Block>  m_blocks;
    bool                m_isActive = true;
};
