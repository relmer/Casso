#pragma once

#include "../UnitTest/Pch.h"

//  The headers most debugger tests include. A debugger test includes about a
//  hundred and fifty project headers, and the project compiled three times as
//  slowly per file as UnitTest until they were precompiled.
#include "Debugger/DebugSession.h"
#include "Debugger/Handlers/ExecutionHandlers.h"
#include "Debugger/Handlers/MemoryHandlers.h"
#include "Debugger/Handlers/SymbolHandlers.h"
#include "Debugger/IDebugNotificationSink.h"
#include "Debugger/IRunDriver.h"
#include "Debugger/MachineDebugTarget.h"
#include "Ui/Debugger/DebuggerWindow.h"

#include "DebuggerTests/MockDebugTarget.h"
#include "EmuTests/TestMachine.h"
#include "UiTests/InMemoryFileSystem.h"
