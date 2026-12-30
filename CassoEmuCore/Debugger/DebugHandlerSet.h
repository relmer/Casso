#pragma once

#include "Debugger/Handlers/BasicHandlers.h"
#include "Debugger/Handlers/PascalHandlers.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/Handlers/CallStackHandlers.h"
#include "Debugger/Handlers/ConfigHandlers.h"
#include "Debugger/Handlers/DataDirectiveHandlers.h"
#include "Debugger/Handlers/ExecutionHandlers.h"
#include "Debugger/Handlers/LogHandlers.h"
#include "Debugger/Handlers/MachineHandlers.h"
#include "Debugger/Handlers/MemoryHandlers.h"
#include "Debugger/Handlers/MonitorHandlers.h"
#include "Debugger/Handlers/RegisterHandlers.h"
#include "Debugger/Handlers/StateFileHandlers.h"
#include "Debugger/Handlers/SymbolHandlers.h"
#include "Debugger/Handlers/TraceHandlers.h"
#include "Debugger/Handlers/WatchHandlers.h"

class DebugSession;





////////////////////////////////////////////////////////////////////////////////
//
//  DebugHandlerSet
//
//  Every AppleWin-mode command family, owned together and attached to a
//  session in one call, so batch mode, the channel and the window offer the
//  same commands. The execution family is also attached as the session's
//  instruction observer.
//
////////////////////////////////////////////////////////////////////////////////

class DebugHandlerSet
{
public:
    void  Attach (DebugSession & session);

    const ExecutionHandlers  & GetExecution () const { return m_execution; }
    ExecutionHandlers        & GetExecution ()       { return m_execution; }

private:
    RegisterHandlers       m_registers;
    BreakpointHandlers     m_breakpoints;
    MemoryHandlers         m_memory;
    DataDirectiveHandlers  m_data;
    ExecutionHandlers      m_execution;
    WatchHandlers          m_watches;
    ConfigHandlers         m_config;
    SymbolHandlers         m_symbols;
    MonitorHandlers        m_monitor;
    CallStackHandlers      m_callStack;
    TraceHandlers          m_trace;
    LogHandlers            m_logs;
    StateFileHandlers      m_stateFiles;
    MachineHandlers        m_machine;
    BasicHandlers          m_basic;
    PascalHandlers         m_pascal;
};
