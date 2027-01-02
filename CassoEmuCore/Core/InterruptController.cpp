#include "Pch.h"

#include "InterruptController.h"
#include "StateReader.h"
#include "StateWriter.h"
#include "ICpu.h"
#include "Debugger/Events/ICommEventSink.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptController::InterruptController
//
////////////////////////////////////////////////////////////////////////////////

InterruptController::InterruptController (ICpu * cpu)
    : m_cpu (cpu)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterSource
//
//  Allocates the next free source token. Fails if all 32 source slots are
//  in use. The returned token is the caller's identifier for subsequent
//  Assert / Clear calls.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT InterruptController::RegisterSource (IrqSourceId & outId)
{
    HRESULT     hr = S_OK;



    outId = 0;

    CBREx (m_nextSource < kMaxSources, E_OUTOFMEMORY);

    outId = m_nextSource;
    ++m_nextSource;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Assert
//
//  Sets the source's bit and updates the CPU line. Unregistered or
//  out-of-range tokens are silently ignored — Assert/Clear are
//  best-effort surfaces (level-sensitive); RegisterSource is the only
//  path that returns failure.
//
////////////////////////////////////////////////////////////////////////////////

void InterruptController::Assert (IrqSourceId source)
{
    uint32_t    mask = 0;



    if (source >= m_nextSource)
    {
        return;
    }

    mask = static_cast<uint32_t> (1u) << source;

    SetSources (m_aggregate | mask);

    UpdateLine();
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssertAt
//
//  Assert, with the CPU cycle on which the source pulls the line low. The CPU
//  uses the earliest cycle if another source has the line asserted.
//
////////////////////////////////////////////////////////////////////////////////

void InterruptController::AssertAt (IrqSourceId source, uint64_t cycle)
{
    uint32_t    mask = 0;



    if (source >= m_nextSource)
    {
        return;
    }

    mask = static_cast<uint32_t> (1u) << source;

    SetSources (m_aggregate | mask, cycle);

    if (m_cpu != nullptr)
    {
        m_cpu->AssertInterruptLineAt (CpuInterruptKind::kMaskable, cycle);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Clear
//
////////////////////////////////////////////////////////////////////////////////

void InterruptController::Clear (IrqSourceId source)
{
    uint32_t    mask = 0;



    if (source >= m_nextSource)
    {
        return;
    }

    mask = static_cast<uint32_t> (1u) << source;

    SetSources (m_aggregate & ~mask);

    UpdateLine();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearAt
//
//  Clear, with the first CPU cycle on which the source no longer pulls the line
//  low. The line is released only when no source asserts it, so the cycle that
//  applies is that of the last source to clear.
//
////////////////////////////////////////////////////////////////////////////////

void InterruptController::ClearAt (IrqSourceId source, uint64_t cycle)
{
    uint32_t    mask = 0;



    if (source >= m_nextSource)
    {
        return;
    }

    mask = static_cast<uint32_t> (1u) << source;

    SetSources (m_aggregate & ~mask);

    if (m_cpu != nullptr && m_aggregate == 0)
    {
        m_cpu->ReleaseInterruptLineAt (CpuInterruptKind::kMaskable, cycle);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DescribeSource
//
////////////////////////////////////////////////////////////////////////////////

void InterruptController::DescribeSource (
    IrqSourceId  source,
    IrqDevice    device,
    Byte         slot,
    Byte         number)
{
    if (source < m_labels.size())
    {
        m_labels[source] = { device, slot, number };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRequests
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IoEvent> InterruptController::GetRequests() const
{
    std::vector<IoEvent>  requests;



    for (IrqSourceId source = 0; source < kMaxSources; source++)
    {
        const SourceLabel  & label = m_labels[source];
        IoEvent              event;

        if ((m_aggregate & (1u << source)) != 0)
        {
            event.kind  = IoEventKind::InterruptOn;
            event.chip  = (Byte) label.device;
            event.slot  = label.slot;
            event.reg   = label.number;
            event.value = label.cause;

            requests.push_back (event);
        }
    }

    return requests;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeEvent
//
////////////////////////////////////////////////////////////////////////////////

IoEvent InterruptController::MakeEvent (IrqSourceId source, IoEventKind kind) const
{
    IoEvent  event;



    event.kind = kind;
    event.slot = m_labels[source].slot;
    event.chip = (Byte) m_labels[source].device;
    event.reg  = m_labels[source].number;

    return event;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteMissed
//
//  A timer with a short period can run out thousands of times during one
//  request, so only the first is an entry, and the end of the request has the
//  count.
//
////////////////////////////////////////////////////////////////////////////////

void InterruptController::NoteMissed (IrqSourceId source, uint32_t count)
{
    constexpr uint32_t  kMostCounted = 0xFFFF;



    if (source >= m_nextSource || m_commSink == nullptr || count == 0)
    {
        return;
    }

    if (m_missed[source] == 0)
    {
        m_commSink->OnCommEvent (MakeEvent (source, IoEventKind::InterruptMissed), {});
    }

    m_missed[source] = (uint16_t) std::min (m_missed[source] + count, kMostCounted);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSources
//
//  The sources requesting an interrupt now, with an interrupt log entry for each
//  that was not and each that was. `cycle` is when a request began, or 0 when
//  the source has no cycle for it.
//
////////////////////////////////////////////////////////////////////////////////

void InterruptController::SetSources (uint32_t aggregate, uint64_t cycle)
{
    uint32_t     changed = m_aggregate ^ aggregate;
    IrqSourceId  source  = 0;
    IoEvent      event;



    m_aggregate = aggregate;

    if (m_commSink == nullptr || changed == 0)
    {
        return;
    }

    for (source = 0; source < m_nextSource; source++)
    {
        if (((changed >> source) & 1) != 0)
        {
            event = MakeEvent (source, (((aggregate >> source) & 1) != 0) ? IoEventKind::InterruptOn : IoEventKind::InterruptOff);

            if (event.kind == IoEventKind::InterruptOn)
            {
                event.value = m_labels[source].cause;
                event.cycle = cycle;
            }
            else
            {
                event.length = m_missed[source];
            }

            m_missed[source] = 0;
            m_commSink->OnCommEvent (event, {});
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateLine
//
//  Drives the wired CPU's maskable interrupt line from the current
//  aggregate. Level-sensitive — aggregate=true keeps the line
//  asserted continuously.
//
////////////////////////////////////////////////////////////////////////////////

void InterruptController::UpdateLine()
{
    if (m_cpu == nullptr)
    {
        return;
    }

    m_cpu->SetInterruptLine (CpuInterruptKind::kMaskable, m_aggregate != 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftReset
//
//  Phase 4 / FR-034: clear all per-source assertions and de-assert the
//  wired CPU's maskable line. Source-ID allocations are preserved so
//  peripherals keep their tokens across a reset (audit §10).
//
////////////////////////////////////////////////////////////////////////////////

void InterruptController::SoftReset()
{
    SetSources (0);

    UpdateLine();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PowerCycle
//
//  Phase 4 / FR-035: same effect as SoftReset — there is no DRAM-shaped
//  state on the controller. Provided as a separate entry point so the
//  EmulatorShell power path can be uniform across components.
//
////////////////////////////////////////////////////////////////////////////////

void InterruptController::PowerCycle()
{
    SoftReset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetCause
//
////////////////////////////////////////////////////////////////////////////////

void InterruptController::SetCause (IrqSourceId source, uint8_t cause)
{
    if (source < m_labels.size())
    {
        m_labels[source].cause = cause;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResetSources
//
//  Machine-teardown path: reclaim every source token and clear the
//  aggregate so a rebuilt machine re-registers its IRQ sources from a
//  fresh pool.
//
////////////////////////////////////////////////////////////////////////////////

void InterruptController::ResetSources()
{
    m_aggregate  = 0;
    m_nextSource = 0;
    m_labels     = {};

    UpdateLine();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT InterruptController::SaveState (StateWriter & writer) const
{
    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteUInt32 (m_nextSource);
    writer.WriteUInt32 (m_aggregate);

    return writer.EndSection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
//  Fails with ERROR_INVALID_DATA when the saved machine allocated a different
//  number of sources, or a saved bit holds a source this machine never
//  allocated: the bits would then belong to other devices.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT InterruptController::LoadState (StateReader & reader)
{
    HRESULT   hr          = S_OK;
    uint16_t  version     = 0;
    uint32_t  sourceCount = 0;
    uint32_t  aggregate   = 0;
    uint64_t  validMask   = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadUInt32 (sourceCount);
    reader.ReadUInt32 (aggregate);

    hr = reader.EndSection();
    CHR (hr);

    validMask = (static_cast<uint64_t> (1) << m_nextSource) - 1;

    CBREx (sourceCount == m_nextSource,   HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx ((aggregate & ~validMask) == 0, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    m_aggregate = aggregate;

Error:
    return hr;
}
