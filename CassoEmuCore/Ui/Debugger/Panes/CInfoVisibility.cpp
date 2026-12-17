#include "Pch.h"

#include "Ui/Debugger/Panes/CInfoVisibility.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CInfoVisibility::Apply
//
//  A different C debug info than the last is a new ELF load, which opens a
//  pane the user closed.
//
////////////////////////////////////////////////////////////////////////////////

bool CInfoVisibility::Apply (const DebuggerViewSnapshot & snapshot)
{
    bool  wasShown = IsShown();



    if (snapshot.cInfo != m_info)
    {
        m_info = snapshot.cInfo;

        if (m_info != nullptr)
        {
            m_isClosed = false;
        }
    }

    return IsShown() != wasShown;
}
