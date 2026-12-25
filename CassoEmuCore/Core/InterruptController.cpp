#include "Pch.h"

#include "InterruptController.h"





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

    m_aggregate |= mask;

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

    m_aggregate |= mask;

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

    m_aggregate &= ~mask;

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

    m_aggregate &= ~mask;

    if (m_cpu != nullptr && m_aggregate == 0)
    {
        m_cpu->ReleaseInterruptLineAt (CpuInterruptKind::kMaskable, cycle);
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
    m_aggregate = 0;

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

    UpdateLine();
}
