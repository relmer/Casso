#include "Pch.h"

#include "Machines/Apple2/Common/AppleSpeaker.h"
#include "Core/MachineConfig.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/DeviceValueText.h"
#include "Debugger/DiagnosticsSnapshot.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AppleSpeaker
//
////////////////////////////////////////////////////////////////////////////////

AppleSpeaker::AppleSpeaker()
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
////////////////////////////////////////////////////////////////////////////////

Byte AppleSpeaker::Read (Word address)
{
    UNREFERENCED_PARAMETER (address);

    // Toggle speaker state (use +/-1.0 to match audio pipeline expectations)
    m_speakerState = (m_speakerState > 0.0f) ? -0.25f : 0.25f;

    // Record frame-relative timestamp, unless muted
    if (m_pTotalCycles != nullptr && !m_isMuted)
    {
        uint32_t relCycle = static_cast<uint32_t> (*m_pTotalCycles - m_frameCycleStart);
        m_toggleTimestamps.push_back (relCycle);
    }

    return 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Write
//
////////////////////////////////////////////////////////////////////////////////

void AppleSpeaker::Write (Word address, Byte value)
{
    UNREFERENCED_PARAMETER (address);
    UNREFERENCED_PARAMETER (value);

    // Write also toggles (some software uses STA $C030)
    Read (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
////////////////////////////////////////////////////////////////////////////////

void AppleSpeaker::Reset()
{
    m_speakerState = -0.25f;
    m_toggleTimestamps.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftReset
//
//  Phase 4: speaker has no DRAM-shaped state; soft and power resets do
//  the same thing — back to the resting position with no pending toggles.
//
////////////////////////////////////////////////////////////////////////////////

void AppleSpeaker::SoftReset()
{
    Reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Create
//
////////////////////////////////////////////////////////////////////////////////

unique_ptr<MemoryDevice> AppleSpeaker::Create (const DeviceConfig & config, MemoryBus & bus)
{
    UNREFERENCED_PARAMETER (config);
    UNREFERENCED_PARAMETER (bus);

    return make_unique<AppleSpeaker> ();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AppleSpeaker::SaveState (StateWriter & writer) const
{
    writer.BeginSection (kStateTag, kStateVersion);
    writer.WriteBool    (m_speakerState > 0.0f);

    return writer.EndSection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AppleSpeaker::LoadState (StateReader & reader)
{
    HRESULT   hr      = S_OK;
    uint16_t  version = 0;
    bool      isHigh  = false;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadBool (isHigh);

    hr = reader.EndSection();
    CHR (hr);

    m_speakerState = isHigh ? 0.25f : -0.25f;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearTimestamps
//
////////////////////////////////////////////////////////////////////////////////

void AppleSpeaker::ClearTimestamps()
{
    m_lastTimestamps.swap (m_toggleTimestamps);
    m_toggleTimestamps.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetToneHz
//
//  Two toggles make one cycle of the tone, so its rate is half the average rate
//  of the last frame's toggles. 0 with too few to measure.
//
////////////////////////////////////////////////////////////////////////////////

double AppleSpeaker::GetToneHz() const
{
    constexpr size_t          kFewest  = 3;
    constexpr double          kToggles = 2.0;
    const vector<uint32_t>  & toggles  = m_lastTimestamps;
    double                    cycles   = 0.0;



    if (toggles.size() < kFewest)
    {
        return 0.0;
    }

    cycles = (double) (toggles.back() - toggles.front()) / (double) (toggles.size() - 1);

    return (cycles > 0.0) ? kAppleCpuClock / (kToggles * cycles) : 0.0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleSpeaker::GetDiagnostics
//
////////////////////////////////////////////////////////////////////////////////

void AppleSpeaker::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    DiagnosticsGroup  group { "Speaker", {} };



    group.rows.push_back (MakeTextRow ("Tone",  DeviceValueText::FormatTone (GetToneHz())));
    group.rows.push_back (MakeTextRow ("Cone",  (m_speakerState > 0.0f) ? "Out" : "In"));
    group.rows.push_back (MakeFlagRow ("Muted", m_isMuted));

    snapshot.groups.push_back (std::move (group));
}
