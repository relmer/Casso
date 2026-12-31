#include "Pch.h"

#include "Debugger/RegisterChangeMonitor.h"

#include "Debugger/BreakpointTable.h"
#include "Debugger/IDebugTarget.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterChangeMonitor::Refresh
//
//  The target is given the listener every time, so a machine built since the
//  last call has it as well.
//
////////////////////////////////////////////////////////////////////////////////

void RegisterChangeMonitor::Refresh()
{
    m_isArmed = m_table.HasRegisterChange();

    if (!m_isArmed)
    {
        m_changes.clear();
    }

    m_target.SetRegisterChangeSink (m_isArmed ? this : nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterChangeMonitor::Poll
//
//  Every change is matched, so every entry it matches counts its hit; the
//  first that stops is reported.
//
////////////////////////////////////////////////////////////////////////////////

bool RegisterChangeMonitor::Poll (const IDebugExpressionContext & context, int & hitId)
{
    bool  isHit = false;
    int   id    = -1;



    for (const Change & change : m_changes)
    {
        if (m_table.TryMatchRegisterChange (change.reg, change.previous, change.value, context, id) && !isHit)
        {
            hitId = id;
            isHit = true;
        }
    }

    m_changes.clear();
    return isHit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterChangeMonitor::OnRegisterChange
//
////////////////////////////////////////////////////////////////////////////////

void RegisterChangeMonitor::OnRegisterChange (ChangedRegister reg, Byte previous, Byte value)
{
    if (m_isArmed)
    {
        m_changes.push_back ({ reg, previous, value });
    }
}
