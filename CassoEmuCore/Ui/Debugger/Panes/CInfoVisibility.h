#pragma once

#include "Pch.h"
#include "Ui/Debugger/DebuggerViewSnapshot.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CInfoVisibility
//
//  When a pane that applies to llvm-mos programs is visible. The pane is
//  visible while a snapshot has C debug info, which comes from an llvm-mos ELF
//  file; it is hidden with no C debug info, as with no debug file or with a
//  cc65 one. A pane closed while it is visible stays closed until the next ELF
//  file loads, which is a snapshot whose C debug info is not the one before.
//
////////////////////////////////////////////////////////////////////////////////

class CInfoVisibility
{
public:
    //  Takes the snapshot's C debug info, and returns whether the pane's
    //  visibility changed.
    bool  Apply (const DebuggerViewSnapshot & snapshot);

    bool  IsShown () const { return m_info != nullptr && !m_isClosed; }
    bool  HasInfo () const { return m_info != nullptr; }

    //  The user closes or opens the pane. Opening has an effect only while
    //  C debug info is loaded.
    void  Close ()  { m_isClosed = true; }
    void  Open  ()  { m_isClosed = false; }

private:
    std::shared_ptr<const CDebugInfo>  m_info;
    bool                               m_isClosed = false;
};
