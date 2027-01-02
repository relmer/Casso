#include "Pch.h"

#include "Shell/MachineObserverWiring.h"
#include "Devices/ISerialChannel.h"
#include "Devices/BlockDevice/IBlockDeviceEventSink.h"
#include "Devices/Floppy35/IFloppy35EventSink.h"
#include "Machines/Apple2/Apple2c/ZRam.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleGamePort.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Common/AppleMouse.h"
#include "Machines/Apple2/Common/CassettePort.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/MockingboardCard.h"
#include "Machines/Apple2/Common/NoSlotClock.h"
#include "Machines/Apple2/Common/PrinterCard.h"
#include "Machines/Apple2/Common/ThunderClockCard.h"
#include "Machines/Apple2/Common/UthernetCard.h"
#include "Machines/Apple3/Apple3AnalogInputs.h"
#include "Machines/Apple3/Apple3Mmu.h"
#include "Machines/Apple3/Apple3Sound.h"
#include "Machines/Apple3/Apple3System.h"
#include "Machines/Apple3/Apple3SystemVias.h"
#include "Shell/MachineParts.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineObserverWiring::AttachObservers
//
//  The //e soft-switch bank reports the switches the keyboard doesn't have
//  (80COL, 80STORE, ALTCHARSET); a ][ or ][+ doesn't have the bank.
//
////////////////////////////////////////////////////////////////////////////////

void MachineObserverWiring::AttachObservers (const MachineObservers & observers, ObserverSlot slot)
{
    MachineRefs  & refs = m_parts.refs;



    for (Disk2Controller * controller : refs.diskControllers)
    {
        controller->SetEventSink (slot, observers.disk);
    }

    if (refs.keyboard != nullptr)
    {
        refs.keyboard->SetInputEventSink (slot, observers.input);
    }

    if (refs.iieSoftSwitches != nullptr)
    {
        refs.iieSoftSwitches->SetInputEventSink (slot, observers.input);
    }

    if (refs.gamePort != nullptr)
    {
        refs.gamePort->SetInputEventSink (slot, observers.input);
    }

    if (refs.apple3Analog != nullptr)
    {
        refs.apple3Analog->SetInputEventSink (slot, observers.input);
    }

    if (m_parts.memoryBus != nullptr)
    {
        m_parts.memoryBus->SetIoAccessSink (slot,
                                            (observers.ioFilter != nullptr) ? observers.io : nullptr,
                                            (observers.ioFilter != nullptr) ? *observers.ioFilter : IoAccessFilter());
    }

    if (slot == ObserverSlot::History)
    {
        AttachCommEventSink (observers.comm);
    }

    for (IBlockDeviceEventSource * source : refs.blockDeviceSources)
    {
        source->SetBlockDeviceEventSink (observers.blockDevice, slot);
    }

    for (IFloppy35EventSource * source : refs.floppy35Sources)
    {
        source->SetFloppy35EventSink (observers.floppy35, slot);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineObserverWiring::AttachCommEventSink
//
//  Each serial chip, numbered as the input journal numbers it, the network
//  card, the interrupt controller, the printer cards, the mouse, the clocks,
//  the cassette port, and the Apple ///'s memory registers and sound.
//
////////////////////////////////////////////////////////////////////////////////

void MachineObserverWiring::AttachCommEventSink (ICommEventSink * sink)
{
    m_commSink = sink;

    for (ISerialChannel * port : m_parts.refs.serialChips)
    {
        port->SetCommEventSink (sink);
    }

    if (m_parts.refs.uthernet != nullptr)
    {
        m_parts.refs.uthernet->SetCommEventSink (sink);
    }

    for (PrinterCard * card : m_parts.refs.printerCards)
    {
        card->SetCommEventSink (sink);
    }

    for (ThunderClockCard * card : m_parts.refs.thunderClocks)
    {
        card->SetCommEventSink (sink);
    }

    if (m_parts.zram != nullptr)
    {
        m_parts.zram->SetCommEventSink (sink);
    }

    if (m_parts.refs.noSlotClock != nullptr)
    {
        m_parts.refs.noSlotClock->SetCommEventSink (sink);
    }

    if (m_parts.refs.cassettePort != nullptr)
    {
        m_parts.refs.cassettePort->SetCommEventSink (sink);
    }

    if (m_parts.mouse != nullptr)
    {
        m_parts.mouse->SetCommEventSink (sink);
    }

    if (m_parts.apple3 != nullptr)
    {
        m_parts.apple3->GetMmu().SetCommEventSink   (sink);
        m_parts.apple3->GetSound().SetCommEventSink (sink);
    }

    DescribeInterruptSources();
    m_parts.interruptController.SetCommEventSink (sink);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineObserverWiring::DescribeInterruptSources
//
//  What each interrupt source is, for the interrupt log. A machine's sources are
//  registered as it is built, before this.
//
////////////////////////////////////////////////////////////////////////////////

void MachineObserverWiring::DescribeInterruptSources()
{
    constexpr int          kChips     = 2;
    MachineRefs          & refs       = m_parts.refs;
    InterruptController  & controller = m_parts.interruptController;
    Byte                   port       = 0;
    int                    chip       = 0;



    for (ISerialChannel * channel : refs.serialChips)
    {
        port = channel->GetCommPort();

        if ((port & ISerialChannel::kCommPortBuiltIn) != 0)
        {
            controller.DescribeSource (channel->GetIrqSource(), IrqDevice::Serial, 0, (Byte) (port & ~ISerialChannel::kCommPortBuiltIn));
        }
        else
        {
            controller.DescribeSource (channel->GetIrqSource(), IrqDevice::Serial, port, 0);
        }
    }

    for (MockingboardCard * card : refs.mockingboards)
    {
        for (chip = 0; chip < kChips; chip++)
        {
            controller.DescribeSource (card->GetVia (chip).GetIrqSource(), IrqDevice::Mockingboard, (Byte) card->GetSlot(), (Byte) (chip + 1));
        }
    }

    if (m_parts.mouse != nullptr)
    {
        controller.DescribeSource (m_parts.mouse->GetMovementSource(), IrqDevice::MouseMovement, 0, 0);
        controller.DescribeSource (m_parts.mouse->GetVblSource(),      IrqDevice::MouseVbl,      0, 0);
    }

    if (refs.uthernet != nullptr)
    {
        controller.DescribeSource (refs.uthernet->GetIrqSource(), IrqDevice::Network, (Byte) refs.uthernet->GetSlot(), 0);
    }

    if (m_parts.apple3 != nullptr)
    {
        controller.DescribeSource (m_parts.apple3->GetVias().GetD().GetIrqSource(), IrqDevice::SystemVia, 0, 1);
        controller.DescribeSource (m_parts.apple3->GetVias().GetE().GetIrqSource(), IrqDevice::SystemVia, 0, 2);
    }
}
