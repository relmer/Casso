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
        m_space.clear();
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
    const DebugSpaceImage  * image      = m_space.empty() ? nullptr : FindSpace (m_space, address);
    bool                     isReadable = m_capture->memory.readable[address] && GetRegion (address) != MemoryRegion::Io;



    if (image != nullptr)
    {
        value = image->bytes[(size_t) address - image->space.first];
        return true;
    }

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
    const DebugSpaceImage  * image = m_space.empty() ? nullptr : FindSpace (m_space, address);



    return (image != nullptr) ? image->region : m_capture->memory.regions[address / DebugMemoryImage::kPageBytes];
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget::FindSpace
//
//  The copied range of a space that covers an address, or null for none.
//
////////////////////////////////////////////////////////////////////////////////

const DebugSpaceImage * CapturedDebugTarget::FindSpace (const std::string & word, Word address) const
{
    auto  found = std::ranges::find_if (m_capture->spaces, [&word, address] (const DebugSpaceImage & each)
    {
        return each.space.word == word && address >= each.space.first && address <= each.space.last;
    });



    return (found != m_capture->spaces.end()) ? &*found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget::GetMemorySpaces
//
////////////////////////////////////////////////////////////////////////////////

void CapturedDebugTarget::GetMemorySpaces (std::vector<DebugMemorySpace> & spaces) const
{
    spaces.clear();

    for (const DebugSpaceImage & image : m_capture->spaces)
    {
        spaces.push_back (image.space);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget::TrySelectMemorySpace
//
//  A word the capture doesn't list selects the current view and returns
//  false, as on the machine.
//
////////////////////////////////////////////////////////////////////////////////

bool CapturedDebugTarget::TrySelectMemorySpace (const std::string & word)
{
    bool  isListed = std::ranges::any_of (m_capture->spaces, [&word] (const DebugSpaceImage & each) { return each.space.word == word; });



    m_space = isListed ? word : std::string();
    return isListed || word.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget::TryPeek
//
//  An address in a given space.
//
////////////////////////////////////////////////////////////////////////////////

bool CapturedDebugTarget::TryPeek (const DebugAddress & address, Byte & value) const
{
    const DebugSpaceImage  * image = nullptr;



    if (address.IsCurrentView())
    {
        return TryPeek (address.GetAddress(), value);
    }

    image = FindSpace (address.GetWord(), address.GetAddress());
    value = (image != nullptr) ? image->bytes[(size_t) address.GetAddress() - image->space.first] : (Byte) 0;

    return image != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget::TryGetRegion
//
////////////////////////////////////////////////////////////////////////////////

bool CapturedDebugTarget::TryGetRegion (const DebugAddress & address, MemoryRegion & region) const
{
    const DebugSpaceImage  * image = nullptr;



    if (address.IsCurrentView())
    {
        region = GetRegion (address.GetAddress());
        return true;
    }

    image  = FindSpace (address.GetWord(), address.GetAddress());
    region = (image != nullptr) ? image->region : MemoryRegion::MainRam;

    return image != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget::ResolveCurrentView
//
////////////////////////////////////////////////////////////////////////////////

DebugAddress CapturedDebugTarget::ResolveCurrentView (Word address) const
{
    size_t        block  = address / DebugViewCapture::kViewBlockBytes;
    Word          offset = (Word) (address % DebugViewCapture::kViewBlockBytes);
    DebugAddress  first;



    if (block >= m_capture->currentView.size())
    {
        return DebugAddress (address);
    }

    first = m_capture->currentView[block];
    return DebugAddress::MakeInSpace (first, (Word) (first.GetAddress() + offset));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget::ResolveSelectedView
//
////////////////////////////////////////////////////////////////////////////////

DebugAddress CapturedDebugTarget::ResolveSelectedView (Word address) const
{
    DebugAddress  selected;
    HRESULT       hr       = S_OK;



    if (m_space.empty() || FindSpace (m_space, address) == nullptr)
    {
        return ResolveCurrentView (address);
    }

    hr = DebugAddress::Parse (m_space + DebugAddress::kColon + '0', DebugAddress::kColon, selected);

    return SUCCEEDED (hr) ? DebugAddress::MakeInSpace (selected, address) : ResolveCurrentView (address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget::GetDisassemblyMachine
//
//  The inline calls, and at a stop the access the capture has for the PC,
//  unless the selected bank has other memory at the PC.
//
////////////////////////////////////////////////////////////////////////////////

const IDisassemblyMachine * CapturedDebugTarget::GetDisassemblyMachine (bool isAtStop, char separator) const
{
    Word  pc = m_capture->registers.pc;



    if (!m_capture->hasInlineCalls)
    {
        return nullptr;
    }

    m_disassemblyMachine.SetSeparator (separator);
    m_disassemblyMachine.ClearStop();

    if (isAtStop && m_capture->stopAccess.has_value() && ResolveSelectedView (pc) == ResolveCurrentView (pc))
    {
        m_disassemblyMachine.SetStopAccess (pc, *m_capture->stopAccess);
    }

    return &m_disassemblyMachine;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CapturedDebugTarget::TryGetStopAccess
//
////////////////////////////////////////////////////////////////////////////////

bool CapturedDebugTarget::TryGetStopAccess (DebugAddress & outAccess) const
{
    outAccess = m_capture->stopAccess.value_or (DebugAddress());
    return m_capture->stopAccess.has_value();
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
