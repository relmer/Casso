#include "Pch.h"

#include "Debugger/CapturedDebugTarget.h"
#include "Machines/Apple2/Common/Z80AddressMap.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget
//
////////////////////////////////////////////////////////////////////////////////

CapturedDebugTarget::CapturedDebugTarget() :
    m_capture (std::make_shared<const DebugViewCapture>())
{
}


CapturedDebugTarget::CapturedDebugTarget (std::shared_ptr<const DebugViewCapture> capture) :
    m_capture (std::move (capture))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget::SetCapture
//
//  Answers from another capture from now on. An empty one is refused, so
//  every read always has a capture to answer from.
//
////////////////////////////////////////////////////////////////////////////////

void CapturedDebugTarget::SetCapture (std::shared_ptr<const DebugViewCapture> capture)
{
    if (capture != nullptr)
    {
        m_capture = std::move (capture);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget::TryPeek
//
//  A byte the machine's peek would not have read reads as zero and returns
//  false. I/O is read only by TryPeekIo, as the machine's is.
//
////////////////////////////////////////////////////////////////////////////////

bool CapturedDebugTarget::TryPeek (Word address, Byte & value) const
{
    bool  isReadable = m_capture->memory.readable[address] && GetRegion (address) != MemoryRegion::Io;



    value = isReadable ? m_capture->memory.bytes[address] : (Byte) 0;
    return isReadable;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget::TryPeekZ80
//
////////////////////////////////////////////////////////////////////////////////

bool CapturedDebugTarget::TryPeekZ80 (Word address, Byte & value) const
{
    Word  apple = 0;



    value = 0;

    if (TryGet6502Address (address, apple))
    {
        return TryPeek (apple, value);
    }

    if (!HasZ80())
    {
        return false;
    }

    value = m_capture->z80->memory[address];
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget::TryGet6502Address
//
////////////////////////////////////////////////////////////////////////////////

bool CapturedDebugTarget::TryGet6502Address (Word z80Address, Word & address) const
{
    address = IsZ80Exclusive() ? Z80AddressMap::ToApple (z80Address) : (Word) 0;
    return IsZ80Exclusive();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget::TryPeekIo
//
//  An I/O byte as the machine's side-effect-free peek read it when the
//  capture was taken.
//
////////////////////////////////////////////////////////////////////////////////

bool CapturedDebugTarget::TryPeekIo (Word address, Byte & value) const
{
    bool  isReadable = m_capture->memory.readable[address] && GetRegion (address) == MemoryRegion::Io;



    value = isReadable ? m_capture->memory.bytes[address] : (Byte) 0;
    return isReadable;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget::GetRegion
//
////////////////////////////////////////////////////////////////////////////////

MemoryRegion CapturedDebugTarget::GetRegion (Word address) const
{
    return m_capture->memory.regions[address / DebugMemoryImage::kPageBytes];
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget::TryGetLastBranch
//
////////////////////////////////////////////////////////////////////////////////

bool CapturedDebugTarget::TryGetLastBranch (Word & from) const
{
    from = m_capture->lastBranch.value_or (0);
    return m_capture->lastBranch.has_value();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget::TryGetLastBranchTarget
//
////////////////////////////////////////////////////////////////////////////////

bool CapturedDebugTarget::TryGetLastBranchTarget (Word & to) const
{
    to = m_capture->lastBranchTo.value_or (0);
    return m_capture->lastBranchTo.has_value();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget::GetTraceWindow
//
//  The part of the asked-for window that the capture holds. The capture
//  holds the window the trace pane showed when it was taken, so a request
//  outside it comes back short.
//
////////////////////////////////////////////////////////////////////////////////

void CapturedDebugTarget::GetTraceWindow (
    size_t                       first,
    size_t                       count,
    std::vector<TraceRecord>   & entries) const
{
    const DebugViewCapture  & capture = *m_capture;
    size_t                    held    = capture.traceFirst + capture.trace.size();
    size_t                    end     = (std::min) (first + count, held);



    entries.clear();

    for (size_t index = (std::max) (first, capture.traceFirst); index < end; index++)
    {
        entries.push_back (capture.trace[index - capture.traceFirst]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget::GetDiskBays
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> CapturedDebugTarget::GetDiskBays() const
{
    std::vector<int>  bays;



    for (const auto & [bay, state] : m_capture->diskStates)
    {
        bays.push_back (bay);
    }

    return bays;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget::TryGetDiskState
//
////////////////////////////////////////////////////////////////////////////////

bool CapturedDebugTarget::TryGetDiskState (int bay, DebugDiskState & state) const
{
    auto  found = std::ranges::find_if (m_capture->diskStates, [bay] (const std::pair<int, DebugDiskState> & entry) { return entry.first == bay; });



    if (found == m_capture->diskStates.end())
    {
        return false;
    }

    state = found->second;
    return true;
}
