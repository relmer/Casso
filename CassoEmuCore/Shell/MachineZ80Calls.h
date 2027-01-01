#pragma once

#include "Pch.h"

#include "Debugger/Z80CallStackRecorder.h"

class MachineHost;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineZ80Calls
//
//  A Z80CallStackRecorder on a machine's Z80, for a record made with no debug
//  session: LiveCallRecord's and ScratchCallReplayer's. On a machine with no Z80
//  it does nothing and the record is not active.
//
////////////////////////////////////////////////////////////////////////////////

class MachineZ80Calls
{
public:
    //  Begins getting the machine's Z80 instructions. Detach ends that and doesn't
    //  clear the record. Another watcher set since Attach is not removed.
    void  Attach    (MachineHost & machine);
    void  Detach    ();

    void  Begin     (MachineHost & machine, CallBreakKind bottom);
    void  End       ();
    void  OnReset   (MachineHost & machine, bool isPowerCycle);
    void  Settle    (MachineHost & machine);
    void  SetRecord (const Z80CallRecord & record)  { m_recorder.SetRecord (record); }

    const Z80CallRecord  & GetRecord () const       { return m_recorder.GetRecord(); }

private:
    Z80CallStackRecorder    m_recorder;
    MachineHost           * m_machine = nullptr;
};
