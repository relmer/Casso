#include "Pch.h"

#include "CpuFetchObservers.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CpuFetchObservers::SetOpcodeWatch
//
////////////////////////////////////////////////////////////////////////////////

void CpuFetchObservers::SetOpcodeWatch (
    const bool      * opcodes,
    IOpcodeWatcher  * watcher,
    FetchBuffer     * buffer)
{
    bool  isOn = opcodes != nullptr && watcher != nullptr;



    m_watchOpcodes = isOn ? opcodes : nullptr;
    m_watcher      = isOn ? watcher : nullptr;
    m_buffer       = isOn ? buffer  : nullptr;
    m_watchFetch   = isOn ? opcodes : s_kNoOpcodes.data();

    Update();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CpuFetchObservers::ReportWatchedFetch
//
//  With a buffer, the watcher is called only for a JSR, for the key of the
//  memory it is in; for the fetch after an interrupt or BRK; and when the
//  buffer is full. Out of line, since inlined into Cpu::StepOne the append
//  slowed every instruction, watched or not.
//
////////////////////////////////////////////////////////////////////////////////

void CpuFetchObservers::ReportWatchedFetch (Byte opcode, Word pc, Byte sp)
{
    m_watchFetch = GetTableAfter (opcode);

    if (m_buffer == nullptr)
    {
        m_watcher->OnWatchedFetch (pc, sp, opcode);
        return;
    }

    if (IsAfterInterrupt (sp))
    {
        m_buffer->SetLastSp (sp);
        m_watcher->OnWatchedFetch (pc, sp, opcode);
        return;
    }

    if (m_buffer->IsFull())
    {
        m_watcher->OnFetchBufferFull();
    }

    m_buffer->Append (pc, sp, opcode, (opcode == kCallOpcode) ? m_watcher->GetFetchSource (pc) : (uint16_t) 0);
}
