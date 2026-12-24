#pragma once

#include "Debugger/IDebugNotificationSink.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebugStopConsole
//
//  Between the session and the debug channel: each event goes on to the
//  channel, and a stop's text, as the status bar has it, goes to the debugger
//  window's console as well. A step, a run to a place and a run that used up
//  its budget add no line.
//
////////////////////////////////////////////////////////////////////////////////

class DebugStopConsole : public IDebugNotificationSink
{
public:
    using Writer = std::function<void (const std::vector<std::string> & lines)>;

    explicit DebugStopConsole (IDebugNotificationSink & next) : m_next (next) {}

    void  SetWriter        (Writer writer)                   { m_writer = std::move (writer); }

    void  OnStopped        (const StopEvent & stop) override;
    void  OnResumed        () override                                { m_next.OnResumed(); }
    void  OnReset          (bool isPowerCycle) override               { m_next.OnReset (isPowerCycle); }
    void  OnMachineChanged (const std::string & machineName) override { m_next.OnMachineChanged (machineName); }
    void  OnModeChanged    (CommandMode mode) override                { m_next.OnModeChanged (mode); }
    void  OnDiskNotice     (const std::string & line) override        { m_next.OnDiskNotice (line); }

private:
    IDebugNotificationSink  & m_next;
    Writer                    m_writer;
};
