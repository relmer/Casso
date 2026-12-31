#pragma once

#include "Debugger/DebugAddress.h"

struct CallStackFrame;
struct PascalPosition;





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineKind
//
//  How a routine was entered: Top is the code outside any call. Procedure is a
//  Pascal procedure, whose p-code an interpreter runs.
//
////////////////////////////////////////////////////////////////////////////////

enum class RoutineKind : Byte
{
    Top,
    Call,
    Brk,
    Interrupt,
    Procedure,
};





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile
//
//  The cycles of each routine behind PROFILE's routines and call tree. A JSR,
//  a BRK or an interrupt starts a routine at the address the next instruction
//  runs from, and the routine ends when the stack pointer rises back to its
//  value before the call, so RTS, RTI and a return address pulled off the
//  stack all end it. A disk that boots ends every one, since the code that
//  started the boot never gets control back. Each instruction's cycles are the self cycles of the
//  call tree node running it; a node is a routine under its caller, so a
//  routine called from two places has two nodes.
//
//  The last kFrameCount video frames have their cycles by routine, a few
//  routines each and the rest together; or, with SetFramesCoverAll, every
//  frame since the reset, in at most kFrameCount bars, two bars becoming one
//  each time there are too many.
//
////////////////////////////////////////////////////////////////////////////////

class RoutineProfile
{
public:
    struct Routine
    {
        Word          address = 0;
        RoutineKind   kind    = RoutineKind::Top;
        DebugAddress  space;                      // the bank address is in; the current view on a machine without banks

        //  A Procedure's, which has no address.
        std::shared_ptr<const PascalPosition>  procedure;
    };

    struct Node
    {
        size_t      routine = 0;
        int         parent  = -1;
        uint64_t    self    = 0;
        uint64_t    calls   = 0;
    };

    struct Share
    {
        size_t      routine = 0;
        uint64_t    cycles  = 0;
    };

    struct Frame
    {
        uint64_t            index  = 0;     // the first frame of the bar, in spans of GetFrameCycles
        std::vector<Share>  shares;
        uint64_t            other  = 0;
        uint64_t            count  = 1;     // the frames the bar covers
    };

    //  A finished profile in flat arrays, without what it takes to record
    //  more, for storing it.
    struct Packed
    {
        std::vector<Routine>                        routines;
        std::vector<Node>                           nodes;
        std::vector<Frame>                          frames;
        std::vector<std::pair<uint32_t, uint64_t>>  topCycles;
        uint64_t                                    bucket = 1;

        size_t  GetSize () const;
    };

    //  A frame is an NTSC frame: 65 cycles a scanline, 262 scanlines.
    static constexpr size_t    kMaxNodes       = 8192;
    static constexpr size_t    kMaxDepth       = 256;
    static constexpr size_t    kFrameCount     = 600;
    static constexpr size_t    kSharesPerFrame = 16;
    static constexpr uint64_t  kCyclesPerFrame = 17030;
    static constexpr uint64_t  kMinFrameCycles = 16;
    static constexpr Byte      kJsr            = 0x20;
    static constexpr Byte      kBrk            = 0x00;
    static constexpr Byte      kTxs            = 0x9A;

    RoutineProfile ();

    //  One instruction: where it ran, in its bank on a machine with banks, its
    //  opcode, what it took, the stack pointer after it, and the cycle count
    //  when it started.
    void  Record      (const DebugAddress & pc, Byte opcode, uint64_t cycles, Byte spAfter, uint64_t startCycle, uint64_t cyclesPerFrame);

    //  An interrupt is taken in place of the instruction at pc, and the
    //  next instruction starts its routine.
    void  OnInterrupt (const DebugAddress & pc);

    //  The calls open where counting starts, outermost first, with the stack
    //  pointer there: each is entered under the one before it, and ends when
    //  the stack rises to its level, so its cycles are not Top level's.
    void  Seed        (const std::vector<CallStackFrame> & frames, Byte sp);

    void  Reset       ();

    //  For PascalProfileObserver, which follows the calls of a Pascal program: the
    //  node of a procedure under its caller's, with a call counted when isCall,
    //  and cycles added to a node. Top level's node is 0.
    int   Enter       (int caller, const PascalPosition & procedure, bool isCall);
    void  AddCycles   (int node, const DebugAddress & pc, uint64_t cycles, uint64_t startCycle, uint64_t cyclesPerFrame);

    //  Every frame since the reset is in a bar, of more than one frame once
    //  there are too many, in place of only the last kFrameCount.
    void  SetFramesCoverAll (bool isAll) { m_isAllFrames = isAll; }

    //  The cycles to a frame, for the next Reset on: kCyclesPerFrame, or for
    //  a period of fewer than half of kFrameCount of those, the shortest span
    //  that has no more than kFrameCount to the period.
    void             SetFrameCycles    (uint64_t cycles) { m_frameCycles = cycles; }
    uint64_t         GetFrameCycles    () const          { return m_frameCycles; }
    static uint64_t  GetFrameCyclesFor (uint64_t periodCycles);

    //  A profile of what ran after this one's added to it: its routines, its
    //  call tree, joined by each node's chain of callers, and its frames.
    void    Merge     (const RoutineProfile & later) { Merge (later.Pack()); }
    void    Merge     (const Packed & later);
    Packed  Pack      () const;

    const std::vector<Routine>  & GetRoutines () const { return m_routines; }
    const std::vector<Node>     & GetNodes    () const { return m_nodes; }
    const std::deque<Frame>     & GetFrames   () const { return m_frames; }

    //  The cycles at each address while no call is running, which is Top
    //  level's self, each address by ProfileTable::GetKey.
    const std::unordered_map<uint32_t, uint64_t> &  GetTopCycles () const { return m_topCycles; }

    //  Each node's total: its own cycles and those of every node under it.
    std::vector<uint64_t>  GetNodeTotals    () const;

    //  Each routine's total, counted once per call chain, so a routine that
    //  calls itself is not counted again inside itself.
    std::vector<uint64_t>  GetRoutineTotals () const;

private:
    //  returnDepth is m_depth at the frame's return point.
    struct Active
    {
        int      node        = 0;
        int64_t  returnDepth = 0;
    };

    struct Pending
    {
        RoutineKind  kind     = RoutineKind::Call;
        Byte         returnSp = 0;
    };

    size_t  FindRoutine   (const DebugAddress & at, RoutineKind kind);
    size_t  FindProcedure (const PascalPosition & procedure);
    int     FindChild     (int parent, size_t routine);
    void    Begin         (const DebugAddress & pc);
    void    EndReturned   ();
    void    AddToFrame    (size_t routine, uint64_t cycles, uint64_t startCycle, uint64_t cyclesPerFrame);
    void    AddShare      (size_t routine, uint64_t cycles, uint64_t index);

    static int64_t  GetSpDrop (Byte from, Byte to);

    //  The frames joined into bars of bucket frames each, in order.
    static void  Rebucket    (std::deque<Frame> & frames, uint64_t bucket);
    static void  AddShares   (Frame & into, const Frame & from, const std::vector<size_t> & routines);

    std::vector<Routine>                                 m_routines;
    std::unordered_map<uint64_t, size_t>                 m_routineIndex;
    std::map<std::tuple<std::string, int, int>, size_t>  m_procedureIndex;   // by the segment's hash and number, and the procedure's number
    std::vector<Node>                                    m_nodes;
    std::unordered_map<uint64_t, int>                    m_children;
    std::vector<Active>                                  m_stack;
    std::optional<Pending>                               m_pending;
    std::deque<Frame>                                    m_frames;
    Byte                                                 m_lastSp         = 0xFF;
    Word                                                 m_lastPc         = 0;
    Byte                                                 m_lastOpcode     = 0;
    int64_t                                 m_depth       = 0;      // the stack's fall since the start, unwrapped, so a deep frame is not taken for a return
    std::unordered_map<uint32_t, uint64_t>  m_topCycles;
    bool                                    m_isAllFrames = false;
    uint64_t                                m_frameCycles = kCyclesPerFrame;
    uint64_t                                m_bucket      = 1;      // frames a bar covers, with m_isAllFrames
};
