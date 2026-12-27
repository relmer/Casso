#include "Pch.h"

#include "Shell/MachineClockPanel.h"
#include "Core/MachineConfig.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Devices/Acia6551.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Common/AppleGamePort.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Common/AppleMouse.h"
#include "Machines/Apple2/Common/AppleSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleSpeaker.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/LanguageCard.h"
#include "Machines/Apple2/Common/MockingboardCard.h"
#include "Machines/Apple2/Common/NoSlotClock.h"
#include "Machines/Apple2/Common/PrinterCard.h"
#include "Machines/Apple2/Common/SiriusJoyport.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"
#include "Machines/Apple2/Common/ThunderClockCard.h"
#include "Machines/Apple2/Common/UthernetCard.h"
#include "Machines/Apple3/Apple3System.h"
#include "Shell/MachineConnectors.h"
#include "Shell/MachineParts.h"
#include "Shell/MachineTape.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineClockPanel::MachineClockPanel
//
////////////////////////////////////////////////////////////////////////////////

MachineClockPanel::MachineClockPanel (
    const MachineParts       & parts,
    const MachineConfig      & config,
    const MachineConnectors  & connectors,
    const MachineTape        & tape) :
    m_parts           (parts),
    m_config          (config),
    m_connectors      (connectors),
    m_tape            (tape),
    m_hardDisks       (parts.refs, StorageDiagnostics::Kind::HardDisks),
    m_floppies35      (parts.refs, StorageDiagnostics::Kind::Floppies35),
    m_controllers     (parts.refs, StorageDiagnostics::Kind::Controllers),
    m_memoryExpansion (parts.refs, StorageDiagnostics::Kind::MemoryExpansion)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineClockPanel::GetProviders
//
//  A 6551 that is a port by itself, as each of the //c's is, has a panel; a
//  card's is in the card's panel. The language card has a panel where no
//  MMU panel covers it, on the ][ and ][+, and the Joyport while it is
//  attached. A second Disk II or Mockingboard has a separate panel.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<const IDiagnosticsProvider *> MachineClockPanel::GetProviders() const
{
    const MachineRefs                        & refs      = m_parts.refs;
    bool                                       isApple3  = m_parts.apple3 != nullptr;
    std::vector<const IDiagnosticsProvider *>  providers = { this };
    const IDiagnosticsProvider               * devices[] =
    {
        isApple3 ? nullptr : refs.keyboard,
        refs.gamePort,
        m_parts.mouse.get(),
        (m_parts.joyport != nullptr && m_parts.joyport->IsAttached()) ? m_parts.joyport.get() : nullptr,
        refs.softSwitches,
        m_parts.mmu.get(),
        (m_parts.mmu == nullptr) ? refs.languageCard : nullptr,
        m_memoryExpansion.HasDevices() ? &m_memoryExpansion : nullptr,
        m_parts.accelerator.get(),
        refs.noSlotClock,
        refs.thunderClocks.empty() ? nullptr : refs.thunderClocks.front(),
        isApple3 ? nullptr : refs.speaker,
        isApple3 ? nullptr : refs.diskController,
        m_hardDisks.HasDevices()   ? &m_hardDisks   : nullptr,
        m_floppies35.HasDevices()  ? &m_floppies35  : nullptr,
        m_controllers.HasDevices() ? &m_controllers : nullptr,
        refs.mockingboard,
        refs.superSerialCard,
        refs.uthernet,
    };



    for (const IDiagnosticsProvider * device : devices)
    {
        if (device != nullptr)
        {
            providers.push_back (device);
        }
    }

    if (isApple3)
    {
        m_parts.apple3->GetDiagnosticsProviders (providers);
    }

    for (const Disk2Controller * controller : refs.diskControllers)
    {
        if (controller != refs.diskController)
        {
            providers.push_back (controller);
        }
    }

    for (const MockingboardCard * card : refs.mockingboards)
    {
        if (card != refs.mockingboard)
        {
            providers.push_back (card);
        }
    }

    for (const PrinterCard * card : m_connectors.GetParallelCards())
    {
        if (card != nullptr)
        {
            providers.push_back (card);
        }
    }

    //  The Apple ///'s 6551 is among its providers above.
    for (const Acia6551 * acia : refs.serialChips)
    {
        if (!isApple3 && !acia->GetDiagnosticsId().empty())
        {
            providers.push_back (acia);
        }
    }

    if (refs.cassettePort != nullptr)
    {
        providers.push_back (&m_tape.GetDiagnostics());
    }

    return providers;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineClockPanel::GetDiagnostics
//
////////////////////////////////////////////////////////////////////////////////

void MachineClockPanel::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    static constexpr const char * kSpeeds[] = { "authentic", "double", "maximum" };
    const EmuCpu                * cpu       = m_parts.cpu.get();
    const VideoTiming           * timing    = m_parts.videoTiming.get();
    DiagnosticsGroup              cpuGroup  { "CPU", {} };
    DiagnosticsGroup              video     { "Video", {} };



    cpuGroup.rows.push_back (MakeTextRow ("Cycles", std::format ("{}", (cpu != nullptr) ? cpu->GetTotalCycles() : 0)));
    cpuGroup.rows.push_back (MakeTextRow ("Clock",  std::format ("{} Hz", m_config.clockSpeed)));
    cpuGroup.rows.push_back (MakeTextRow ("Speed",  kSpeeds[(size_t) m_speedMode]));
    snapshot.groups.push_back (std::move (cpuGroup));

    if (timing != nullptr)
    {
        video.rows.push_back (MakeTextRow ("Scanline",       std::format ("{}", timing->GetCurrentScanline())));
        video.rows.push_back (MakeTextRow ("Cycle in line",  std::format ("{}", timing->GetHorizontalPos())));
        video.rows.push_back (MakeTextRow ("Cycle in frame", std::format ("{}", timing->GetCycleInFrame())));
        snapshot.groups.push_back (std::move (video));
    }
}
