#include "Pch.h"

#include "Debugger/Events/InterruptFeed.h"

#include "Cpu6502.h"
#include "Debugger/Events/DosCallDecoder.h"
#include "Debugger/Events/IoEventDecoder.h"
#include "Machines/Apple2/Common/VideoTiming.h"
#include "Machines/Apple3/Apple3System.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptFeed::Attach
//
////////////////////////////////////////////////////////////////////////////////

void InterruptFeed::Attach (MachineHost & machine, const Byte * startPages)
{
    m_machine    = &machine;
    m_startPages = startPages;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptFeed::GetCpu
//
////////////////////////////////////////////////////////////////////////////////

Cpu6502 & InterruptFeed::GetCpu() const
{
    return *m_machine->GetCpu()->GetCpu6502();
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptFeed::HasPageThreeVectors
//
//  Whether the machine has the Apple II's vectors on page $03 for the ROM to
//  jump through. An Apple /// has them in Apple II emulation only.
//
////////////////////////////////////////////////////////////////////////////////

bool InterruptFeed::HasPageThreeVectors() const
{
    Apple3System  * apple3 = m_machine->GetApple3();



    return apple3 == nullptr || apple3->GetVideo().IsEmulationMode();
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptFeed::ReadVector
//
//  An Apple ///'s vectors are on the page with its VIAs' registers, which has
//  no memory mapped for DosCallDecoder::ReadWord.
//
////////////////////////////////////////////////////////////////////////////////

Word InterruptFeed::ReadVector (Word address) const
{
    Apple3System  * apple3 = m_machine->GetApple3();
    Byte            low    = 0;
    Byte            high   = 0;



    if (apple3 == nullptr)
    {
        return DosCallDecoder::ReadWord (*m_machine, address);
    }

    (void) apple3->GetMmu().TryPeekIo (address,                         low);
    (void) apple3->GetMmu().TryPeekIo (static_cast<Word> (address + 1), high);

    return static_cast<Word> (low | (high << 8));
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptFeed::IsRomVector
//
//  Whether an IRQ goes to Apple's ROM, which jumps through $03FE for one its
//  firmware doesn't finish.
//
////////////////////////////////////////////////////////////////////////////////

bool InterruptFeed::IsRomVector() const
{
    return HasPageThreeVectors() && (IoEventDecoder::GetMemoryMapBits (*m_machine) & IoEventLog::kMapLcRead) == 0 && ReadVector (kIrqVector) >= kRomFirst;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptFeed::Seed
//
//  With interrupts disabled, the machine can be in the ROM's part of an
//  interrupt.
//
////////////////////////////////////////////////////////////////////////////////

void InterruptFeed::Seed()
{
    constexpr Byte  kIrqMaskBit = 0x04;
    bool            isDisabled  = (GetCpu().GetP() & kIrqMaskBit) != 0;



    m_frames.clear();
    m_machine->GetInterruptController().ForgetMissed();

    WaitForJump ((isDisabled && IsRomVector()) ? DosCallDecoder::ReadWord (*m_machine, kIrqAddress) : 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptFeed::WaitForJump
//
////////////////////////////////////////////////////////////////////////////////

void InterruptFeed::WaitForJump (Word handler)
{
    for (size_t page = 0; page < kPageCount; page++)
    {
        m_jumpPages[page] = (m_startPages != nullptr) ? m_startPages[page] : 0;
    }

    if (handler != 0)
    {
        m_jumpPages[handler >> kPageShift] |= CpuFetchObservers::kToPage;
    }

    m_handler = handler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptFeed::IsStartJump
//
////////////////////////////////////////////////////////////////////////////////

bool InterruptFeed::IsStartJump (Word from, Word target) const
{
    return m_startPages != nullptr && ((m_startPages[from >> kPageShift] & CpuFetchObservers::kFromPage) | (m_startPages[target >> kPageShift] & CpuFetchObservers::kToPage)) != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptFeed::Enter
//
//  A frame whose bytes are off the stack is of a handler that ended without an
//  RTI.
//
////////////////////////////////////////////////////////////////////////////////

void InterruptFeed::Enter (Byte sp)
{
    Cpu6502  & cpu = GetCpu();



    while (!m_frames.empty() && sp + kPushedBytes > m_frames.back().sp)
    {
        m_frames.pop_back();
    }

    m_frames.push_back ({ sp, cpu.GetLowestSp() });
    cpu.SetLowestSp    (sp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptFeed::SetBeam
//
////////////////////////////////////////////////////////////////////////////////

void InterruptFeed::SetBeam (IoEvent & event) const
{
    const VideoTiming  * timing = m_machine->GetVideoTiming();



    if (timing != nullptr)
    {
        event.scanline     = timing->GetCurrentScanline();
        event.cycleInLine  = timing->GetHorizontalPos();
        event.cycleInFrame = event.scanline * VideoTiming::kCyclesPerScanline + event.cycleInLine;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptFeed::Take
//
//  The CPU has not read its vector yet, so the entry has the one mapped now.
//  Apple's NMI vector is the JMP a program puts at $03FB.
//
////////////////////////////////////////////////////////////////////////////////

IoEvent InterruptFeed::Take (Word pc, bool isNmi)
{
    constexpr Byte  kIrqMaskBit = 0x04;
    constexpr Byte  kJmp        = 0x4C;
    Cpu6502       & cpu         = GetCpu();
    IoEvent         entry;



    entry.kind     = IoEventKind::InterruptTaken;
    entry.address  = pc;
    entry.value    = isNmi ? 1 : 0;
    entry.code     = IoEventDecoder::ReadCode (*m_machine, pc);
    entry.turnedOn = ReadVector (isNmi ? kNmiVector : kIrqVector);
    entry.reg      = cpu.GetSP();
    entry.chip     = (Byte) std::popcount (m_machine->GetInterruptController().GetAssertedSources());
    entry.length   = IoEventDecoder::GetMemoryMapBits (*m_machine);
    entry.control  = (cpu.GetP() & kIrqMaskBit) != 0 ? 1 : 0;
    entry.lines    = 1;

    SetBeam (entry);

    if (isNmi && entry.turnedOn == kNmiJump && DosCallDecoder::Read (*m_machine, kNmiJump) == kJmp)
    {
        entry.turnedOff = DosCallDecoder::ReadWord (*m_machine, kNmiJump + 1);
    }
    else if (!isNmi && HasPageThreeVectors() && (entry.length & IoEventLog::kMapLcRead) == 0)
    {
        entry.turnedOff = DosCallDecoder::ReadWord (*m_machine, kIrqAddress);
        WaitForJump (IsRomVector() ? entry.turnedOff : 0);
    }

    Enter (cpu.GetSP());

    return entry;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptFeed::Break
//
////////////////////////////////////////////////////////////////////////////////

IoEvent InterruptFeed::Break (bool wasDisabled)
{
    Cpu6502  & cpu = GetCpu();
    IoEvent    entry;



    entry.kind     = IoEventKind::InterruptBreak;
    entry.address  = *cpu.GetInstructionStartPtr();
    entry.code     = IoEventDecoder::ReadCode (*m_machine, entry.address);
    entry.turnedOn = ReadVector (kIrqVector);
    entry.reg      = cpu.GetSP();
    entry.length   = IoEventDecoder::GetMemoryMapBits (*m_machine);
    entry.control  = wasDisabled ? 1 : 0;
    entry.lines    = 1;

    SetBeam (entry);

    if (IsRomVector())
    {
        entry.turnedOff = DosCallDecoder::ReadWord (*m_machine, kBrkAddress);
        WaitForJump (entry.turnedOff);
    }

    Enter (cpu.GetSP());

    return entry;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptFeed::TryTakeJump
//
//  The entry is stamped with the cycle the jump starts at.
//
////////////////////////////////////////////////////////////////////////////////

bool InterruptFeed::TryTakeJump (Word from, Word target, IoEvent & outEvent)
{
    constexpr Byte      kJmpAbsolute = 0x4C;
    constexpr uint16_t  kAbsolute    = 3;
    constexpr uint16_t  kIndirect    = 5;
    constexpr uint16_t  kCmosExtra   = 1;
    Cpu6502           & cpu          = GetCpu();



    if (m_handler == 0 || target != m_handler || from < kRomFirst)
    {
        return false;
    }

    std::construct_at (&outEvent);

    outEvent.kind    = IoEventKind::InterruptHandler;
    outEvent.address = target;
    outEvent.code    = IoEventDecoder::ReadCode (*m_machine, target);
    outEvent.reg     = cpu.GetSP();
    outEvent.length  = (DosCallDecoder::Read (*m_machine, from) == kJmpAbsolute) ? kAbsolute : (uint16_t) (kIndirect + (cpu.IsCmos() ? kCmosExtra : 0));
    outEvent.control = 1;
    outEvent.lines   = 1;

    SetBeam     (outEvent);
    WaitForJump (0);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptFeed::Return
//
//  A handler the ROM calls returns to the ROM with an RTI too. After that one
//  the stack pointer is lower than it was before the interrupt.
//
////////////////////////////////////////////////////////////////////////////////

IoEvent InterruptFeed::Return (bool wasDisabled, bool isDisabled)
{
    Cpu6502  & cpu    = GetCpu();
    Byte       sp     = cpu.GetSP();
    Byte       lowest = cpu.GetLowestSp();
    IoEvent    entry;



    entry.kind    = IoEventKind::InterruptReturn;
    entry.address = cpu.GetPC();
    entry.reg     = sp;
    entry.control = wasDisabled ? 1 : 0;
    entry.lines   = isDisabled  ? 1 : 0;

    while (!m_frames.empty() && sp >= m_frames.back().sp)
    {
        entry.length = (sp == m_frames.back().sp) ? (uint16_t) (sp - std::min (sp, lowest)) : 0;
        lowest       = std::min (lowest, m_frames.back().lowestSp);

        m_frames.pop_back();
        cpu.SetLowestSp (lowest);
    }

    return entry;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptFeed::MakeMask
//
////////////////////////////////////////////////////////////////////////////////

IoEvent InterruptFeed::MakeMask (bool isDisabled)
{
    IoEvent  entry;



    entry.kind    = IoEventKind::InterruptMask;
    entry.value   = isDisabled ? 1 : 0;
    entry.control = isDisabled ? 0 : 1;
    entry.lines   = isDisabled ? 1 : 0;

    return entry;
}
