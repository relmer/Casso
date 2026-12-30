#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalPaneVisibility
//
//  When a pane that applies to Apple Pascal programs is visible: while a
//  Pascal interpreter is in memory. A pane closed while it is visible stays
//  closed until the next Pascal program starts.
//
////////////////////////////////////////////////////////////////////////////////

class PascalPaneVisibility
{
public:
    //  Takes a snapshot's hasPascal, and returns whether the pane's visibility
    //  changed.
    bool  Apply (bool hasProgram)
    {
        bool  wasShown = IsShown();



        m_isClosed   = m_isClosed && hasProgram;
        m_hasProgram = hasProgram;
        return IsShown() != wasShown;
    }

    bool  IsShown    () const { return m_hasProgram && !m_isClosed; }
    bool  HasProgram () const { return m_hasProgram; }

    //  The user closes or opens the pane. Opening has an effect only while a
    //  Pascal program is in memory.
    void  Close ()  { m_isClosed = true; }
    void  Open  ()  { m_isClosed = false; }

private:
    bool  m_hasProgram = false;
    bool  m_isClosed   = false;
};
