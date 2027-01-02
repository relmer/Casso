#include "Pch.h"

#include "Shell/MachineZ80Calls.h"

#include "Debugger/DebugMemoryView.h"
#include "Debugger/DebugZ80.h"
#include "IZ80DebugInfo.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineZ80Calls::Attach
//
////////////////////////////////////////////////////////////////////////////////

void MachineZ80Calls::Attach (MachineHost & machine)
{
    DebugZ80  z80 = DebugZ80::Find (machine);



    Detach();

    if (z80.cpu == nullptr)
    {
        return;
    }

    m_machine = &machine;

    m_recorder.SetPeek  ([&machine] (Word address)
    {
        DebugZ80  each = DebugZ80::Find (machine);



        return (each.cpu != nullptr) ? each.cpu->PeekMemory (address) : (Byte) 0;
    });

    m_recorder.SetClock ([&machine] { return machine.GetCpu()->GetHistoryCycles(); });

    if (z80.isExclusive)
    {
        m_recorder.SetHostLocator ([&machine] { return machine.GetCpu()->GetPC(); }, [&machine]
        {
            DebugMemoryView  view (machine);
            const EmuCpu   * cpu = machine.GetCpu();



            return CallStackRecorder::FindStoreInProgress (cpu->GetCpu6502()->GetInstructionSet(), cpu->GetPC(), [&view] (Word address)
            {
                Byte  value = 0;



                view.TryPeek (address, value);
                return value;
            });
        });
    }
    else
    {
        m_recorder.SetHostLocator (nullptr, nullptr);
    }

    machine.GetRunner().SetZ80Watcher (&m_recorder);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineZ80Calls::Detach
//
////////////////////////////////////////////////////////////////////////////////

void MachineZ80Calls::Detach()
{
    if (m_machine != nullptr && m_machine->GetRunner().GetZ80Watcher() == &m_recorder)
    {
        m_machine->GetRunner().SetZ80Watcher (nullptr);
    }

    m_machine = nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineZ80Calls::Begin
//
////////////////////////////////////////////////////////////////////////////////

void MachineZ80Calls::Begin (MachineHost & machine, CallBreakKind bottom)
{
    DebugZ80  z80 = DebugZ80::Find (machine);



    m_recorder.End();

    if (z80.cpu != nullptr)
    {
        m_recorder.Begin (z80.cpu->GetRegisters().pc, bottom);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineZ80Calls::End
//
////////////////////////////////////////////////////////////////////////////////

void MachineZ80Calls::End()
{
    m_recorder.End();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineZ80Calls::OnReset
//
////////////////////////////////////////////////////////////////////////////////

void MachineZ80Calls::OnReset (MachineHost & machine, bool isPowerCycle)
{
    Begin (machine, isPowerCycle ? CallBreakKind::PowerOn : CallBreakKind::Reset);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineZ80Calls::Settle
//
////////////////////////////////////////////////////////////////////////////////

void MachineZ80Calls::Settle (MachineHost & machine)
{
    DebugZ80      z80 = DebugZ80::Find (machine);
    Z80Registers  registers;



    if (z80.cpu != nullptr)
    {
        registers = z80.cpu->GetRegisters();
        m_recorder.Settle (registers.pc, registers.sp);
    }
}
