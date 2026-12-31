#pragma once

#include "Debugger/DebuggerController.h"
#include "EmuTests/TestMachine.h"
#include "InMemoryPipeTransport.h"
#include "Shell/CpuManager.h"
#include "Ui/Debugger/DebuggerViewState.h"
#include "UiTests/InMemoryFileSystem.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ControllerRig
//
//  The debugger as the window sees it: a controller over a real machine, with
//  every handler, so a command runs as it does when typed into the console.
//  The panes read real memory, and a transport lets a channel client share
//  the session with the window.
//
//  The machine holds LDA #$41 / STA $0400 / RTS at $0300, with the PC on it.
//
//  The machine, the controller, and the view state are on the heap, so a test with
//  the rig on its stack is inside code analysis's 16 KB stack limit.
//
////////////////////////////////////////////////////////////////////////////////

class ControllerRig
{
public:
    std::unique_ptr<TestMachine>         machineOwner;
    TestMachine                        & machine;
    CpuManager                           cpuManager;
    InMemoryPipeTransport                transport;
    InMemoryFileSystem                   files;
    std::unique_ptr<DebuggerController>  controllerOwner;
    DebuggerController                 & controller;
    std::unique_ptr<DebuggerViewState>   viewOwner;     // on the heap, since many tests have a rig and snapshots on the stack
    DebuggerViewState                  & view;



    explicit ControllerRig (const std::string & machineName = "Apple2e", TestMachine::Slots slots = TestMachine::Slots::Empty) :
        machineOwner    (std::make_unique<TestMachine> (machineName, slots)),
        machine         (*machineOwner),
        controllerOwner (std::make_unique<DebuggerController> (machine, Paused (cpuManager), transport, files, nullptr, 1)),
        controller      (*controllerOwner),
        viewOwner       (std::make_unique<DebuggerViewState>()),
        view            (*viewOwner)
    {
        machine.GetMemoryBus().WriteByte (0x0300, 0xA9);
        machine.GetMemoryBus().WriteByte (0x0301, 0x41);
        machine.GetMemoryBus().WriteByte (0x0302, 0x8D);
        machine.GetMemoryBus().WriteByte (0x0303, 0x00);
        machine.GetMemoryBus().WriteByte (0x0304, 0x04);
        machine.GetMemoryBus().WriteByte (0x0305, 0x60);

        Cpu6502Registers  r = controller.GetSession().GetTarget().GetRegisters();

        r.pc = 0x0300;
        controller.GetSession().GetTarget().SetRegisters (r);
    }



    static CpuManager & Paused (CpuManager & cpu)
    {
        cpu.SetPaused (true);
        return cpu;
    }



    //  A line typed into the console in the given dialect, run as the console
    //  runs it, so the window's own names answer as they do there.
    Reply Run (const std::string & line, CommandMode mode = CommandMode::AppleWin)
    {
        return view.GetCommands().ExecuteWindowLine (controller.GetSession(), line, mode);
    }
};