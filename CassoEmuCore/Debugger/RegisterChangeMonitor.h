#pragma once

#include "Pch.h"

#include "Debugger/IRegisterChangeSink.h"

class BreakpointTable;
class IDebugExpressionContext;
class IDebugTarget;





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterChangeMonitor
//
//  The debugger's listener on the Apple ///'s memory map while a register
//  change breakpoint is enabled. The changes, which come during an
//  instruction, are queued; at the next instruction boundary Poll matches
//  each against the table's register change entries, counts every match,
//  and reports whether one stops. A machine without the registers never
//  calls the listener.
//
////////////////////////////////////////////////////////////////////////////////

class RegisterChangeMonitor : public IRegisterChangeSink
{
public:
    RegisterChangeMonitor (BreakpointTable & table, IDebugTarget & target) : m_table (table), m_target (target) {}

    //  Attaches the listener while the table has an enabled register change
    //  entry, and detaches it otherwise.
    void  Refresh();

    //  At an instruction boundary: true when a queued change stops, with the
    //  entry's id in hitId. The queue is emptied either way.
    bool  Poll (const IDebugExpressionContext & context, int & hitId);

    //  Drops the changes queued while the machine was paused, such as a
    //  register set from the debugger.
    void  Clear() { m_changes.clear(); }

    bool  IsArmed() const { return m_isArmed; }

    //  IRegisterChangeSink
    void  OnRegisterChange (ChangedRegister reg, Byte previous, Byte value) override;

private:
    struct Change
    {
        ChangedRegister  reg      = ChangedRegister::Bank;
        Byte             previous = 0;
        Byte             value    = 0;
    };

    BreakpointTable      & m_table;
    IDebugTarget         & m_target;
    std::vector<Change>    m_changes;
    bool                   m_isArmed = false;
};
