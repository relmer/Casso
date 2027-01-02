#pragma once

#include "Pch.h"

#include "Debugger/IoEventLog.h"

class Cpu6502;
class MachineHost;





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptFeed
//
//  The interrupt log's entries of what the CPU does with an interrupt: takes
//  it, jumps from Apple's ROM to the program's handler, and returns from it. The
//  requests are the InterruptController's entries.
//
//  Each handler that hasn't returned is found by the stack pointer the CPU had
//  before it. A keyframe drops them, since a replay from it starts without
//  them, so both make the same entries. The log has the ones before the
//  keyframe.
//
////////////////////////////////////////////////////////////////////////////////

class InterruptFeed
{
public:
    //  `startPages` are the pages whose jumps ProgramStartMonitor takes, or null.
    void          Attach       (MachineHost & machine, const Byte * startPages);

    //  At a keyframe, or after the machine's state is replaced.
    void          Seed         ();

    //  The pages for CpuFetchObservers::SetJumpPages: those of startPages, and
    //  the handler's while the ROM hasn't jumped to it.
    const Byte  * GetJumpPages () const { return m_jumpPages.data(); }

    //  Whether a jump is one of startPages'.
    bool          IsStartJump  (Word from, Word target) const;

    //  Before the CPU pushes anything.
    IoEvent       Take         (Word pc, bool isNmi);
    IoEvent       Break        (bool wasDisabled);

    //  After the RTI.
    IoEvent       Return       (bool wasDisabled, bool isDisabled);

    //  A jump from the ROM to the handler.
    bool          TryTakeJump  (Word from, Word target, IoEvent & outEvent);

    static IoEvent  MakeMask   (bool isDisabled);

private:
    static constexpr size_t  kPageCount   = 0x100;
    static constexpr int     kPageShift   = 8;
    static constexpr Word    kRomFirst    = 0xC100;
    static constexpr Word    kIrqVector   = 0xFFFE;
    static constexpr Word    kNmiVector   = 0xFFFA;
    static constexpr Word    kIrqAddress  = 0x03FE;
    static constexpr Word    kBrkAddress  = 0x03F0;
    static constexpr Word    kNmiJump     = 0x03FB;
    static constexpr Byte    kPushedBytes = 3;

    //  The stack pointer before an interrupt, and the lowest it had been since
    //  the interrupt before that one.
    struct Frame
    {
        Byte  sp       = 0;
        Byte  lowestSp = 0;
    };

    Cpu6502  & GetCpu              () const;
    bool       HasPageThreeVectors () const;
    bool       IsRomVector         () const;
    Word       ReadVector          (Word address) const;
    void       Enter               (Byte sp);
    void       WaitForJump         (Word handler);
    void       SetBeam             (IoEvent & event) const;

    MachineHost                   * m_machine    = nullptr;
    const Byte                    * m_startPages = nullptr;
    std::array<Byte, kPageCount>    m_jumpPages  = {};
    Word                            m_handler    = 0;       // the ROM is to jump to, or 0
    std::vector<Frame>              m_frames;
};
