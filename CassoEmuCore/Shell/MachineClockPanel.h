#pragma once

#include "Pch.h"

#include "Debugger/IDiagnosticsProvider.h"
#include "Shell/StorageDiagnostics.h"
#include "Ui/UiCommandTypes.h"

class MachineConnectors;
struct MachineConfig;
struct MachineParts;
class MachineTape;
class VideoTiming;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineClockPanel
//
//  The clock panel: the cycle counters, the video beam, and the speed the
//  CPU thread runs at, which it sets here since the machine doesn't pace
//  itself. And the list of every panel the machine's devices publish.
//
////////////////////////////////////////////////////////////////////////////////

class MachineClockPanel : public IDiagnosticsProvider
{
public:
    MachineClockPanel (const MachineParts      & parts,
                       const MachineConfig     & config,
                       const MachineConnectors & connectors,
                       const MachineTape       & tape);

    MachineClockPanel (const MachineClockPanel &)             = delete;
    MachineClockPanel & operator= (const MachineClockPanel &) = delete;

    void  SetSpeedMode (SpeedMode mode) noexcept { m_speedMode = mode; }

    //  The devices of the machine that publish debugger panels, the clock
    //  first. Only what the machine has: a ][ doesn't list an MMU, and an
    //  empty slot doesn't list a card.
    std::vector<const IDiagnosticsProvider *>  GetProviders() const;

    std::string  GetDiagnosticsId    () const override { return "clock"; }
    std::string  GetDiagnosticsTitle () const override { return "CPU timing"; }
    void         GetDiagnostics      (DiagnosticsSnapshot & snapshot) const override;

    //  The speed as a percent of the machine's clock, from the cycles run in a
    //  length of time.
    static std::string  FormatSpeed (uint64_t cycles, double seconds, double clockHz);

private:
    std::string  MeasureSpeed    (uint64_t cycles) const;
    std::string  FormatRequests  () const;

    static const char *  GetBeamText (const VideoTiming & timing);

    const MachineParts       & m_parts;
    const MachineConfig      & m_config;
    const MachineConnectors  & m_connectors;
    const MachineTape        & m_tape;
    SpeedMode                  m_speedMode = SpeedMode::Authentic;
    StorageDiagnostics         m_hardDisks;
    StorageDiagnostics         m_floppies35;
    StorageDiagnostics         m_controllers;
    StorageDiagnostics         m_memoryExpansion;

    //  The last time MeasureSpeed took a sample, and the speed since the one
    //  before it.
    mutable uint64_t                               m_sampleCycle = 0;
    mutable std::chrono::steady_clock::time_point  m_sampleTime;
    mutable std::string                            m_speedText;
};
