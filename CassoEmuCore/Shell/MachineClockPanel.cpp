#include "Pch.h"

#include "Shell/MachineClockPanel.h"
#include "Core/MachineConfig.h"
#include "Debugger/DeviceEventText.h"
#include "Debugger/DeviceValueText.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Debugger/IoEventLog.h"
#include "Devices/ISerialChannel.h"
#include "Machines/Apple2/Apple2c/ZRam.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2e/PremiumSoftCard.h"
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
#include "Machines/Apple2/Common/Z80Card.h"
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
        refs.softCard,
        m_parts.premiumSoftCard.get(),
        m_parts.zram.get(),
        (m_parts.accelerator != nullptr) ? m_parts.accelerator->GetDiagnosticsProvider() : nullptr,
        refs.noSlotClock,
        refs.thunderClocks.empty() ? nullptr : refs.thunderClocks.front(),
        isApple3 ? nullptr : refs.speaker,
        isApple3 ? nullptr : refs.diskController,
        m_hardDisks.HasDevices()   ? &m_hardDisks   : nullptr,
        m_floppies35.HasDevices()  ? &m_floppies35  : nullptr,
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
    for (const ISerialChannel * port : refs.serialChips)
    {
        if (!isApple3 && port->GetDiagnosticsProvider() != nullptr)
        {
            providers.push_back (port->GetDiagnosticsProvider());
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
    uint64_t                      cycles    = (cpu != nullptr) ? cpu->GetTotalCycles() : 0;
    DiagnosticsGroup              video     { "Video", {} };



    cpuGroup.rows.push_back (MakeTextRow ("Cycles",              std::format ("{}", cycles)));
    cpuGroup.rows.push_back (MakeTextRow ("Time since power-on", DeviceValueText::FormatElapsed (cycles, m_config.clockSpeed)));
    cpuGroup.rows.push_back (MakeTextRow ("Clock",               std::format ("{} Hz", m_config.clockSpeed)));
    cpuGroup.rows.push_back (MakeTextRow ("Speed",               kSpeeds[(size_t) m_speedMode]));
    cpuGroup.rows.push_back (MakeTextRow ("Measured speed",      MeasureSpeed (cycles)));
    cpuGroup.rows.push_back (MakeTextRow ("Interrupt requests",  FormatRequests()));
    snapshot.groups.push_back (std::move (cpuGroup));

    if (timing != nullptr)
    {
        video.rows.push_back (MakeTextRow ("Beam",           GetBeamText (*timing)));
        video.rows.push_back (MakeTextRow ("Scanline",       std::format ("{}", timing->GetCurrentScanline())));
        video.rows.push_back (MakeTextRow ("Cycle in line",  std::format ("{}", timing->GetHorizontalPos())));
        video.rows.push_back (MakeTextRow ("Cycle in frame", std::format ("{}", timing->GetCycleInFrame())));
        snapshot.groups.push_back (std::move (video));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineClockPanel::GetBeamText
//
//  A line begins with its horizontal blanking.
//
////////////////////////////////////////////////////////////////////////////////

const char * MachineClockPanel::GetBeamText (const VideoTiming & timing)
{
    if (timing.IsInVblank())
    {
        return "in vertical blanking";
    }

    return (timing.GetHorizontalPos() < VideoTiming::kBlankCyclesPerLine) ? "in horizontal blanking" : "in the picture";
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineClockPanel::FormatRequests
//
//  The devices that request an interrupt now.
//
////////////////////////////////////////////////////////////////////////////////

std::string MachineClockPanel::FormatRequests() const
{
    std::string  text;



    for (const IoEvent & request : m_parts.interruptController.GetRequests())
    {
        text += text.empty() ? "" : ", ";
        text += DeviceEventText::GetSource (request);

        if (request.slot != 0)
        {
            text += std::format (", slot {}", request.slot);
        }
    }

    return text.empty() ? std::string ("none") : text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineClockPanel::FormatSpeed
//
////////////////////////////////////////////////////////////////////////////////

std::string MachineClockPanel::FormatSpeed (uint64_t cycles, double seconds, double clockHz)
{
    constexpr double  kPercent = 100.0;



    return (seconds > 0.0 && clockHz > 0.0) ? std::format ("{:.0f}%", (double) cycles / seconds / clockHz * kPercent) : std::string ("measuring");
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineClockPanel::MeasureSpeed
//
//  The panel is built many times a second, so a sample is an interval of at
//  least a quarter second. One longer than two seconds has time when the panel
//  was closed, and one whose cycles go back crossed a move in history. Neither
//  is measured.
//
////////////////////////////////////////////////////////////////////////////////

std::string MachineClockPanel::MeasureSpeed (uint64_t cycles) const
{
    constexpr double                       kShortest = 0.25;
    constexpr double                       kLongest  = 2.0;
    std::chrono::steady_clock::time_point  now       = std::chrono::steady_clock::now();
    double                                 seconds   = std::chrono::duration<double> (now - m_sampleTime).count();
    bool                                   isBroken  = seconds > kLongest || cycles < m_sampleCycle;



    if (isBroken)
    {
        m_speedText = FormatSpeed (0, 0.0, 0.0);
    }
    else if (seconds >= kShortest)
    {
        m_speedText = FormatSpeed (cycles - m_sampleCycle, seconds, m_config.clockSpeed);
    }
    else
    {
        return m_speedText;
    }

    m_sampleTime  = now;
    m_sampleCycle = cycles;

    return m_speedText;
}
