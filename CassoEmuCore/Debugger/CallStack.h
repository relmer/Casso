#pragma once

#include "Debugger/DebugAddress.h"
#include "Debugger/Reply.h"
#include "Debugger/Reverse/CallerLink.h"
#include "FetchBuffer.h"

class Microcode;





//  A byte of the machine's address space as the CPU sees it, read without
//  side effects.
using CallStackPeek = std::function<Byte (Word)>;





////////////////////////////////////////////////////////////////////////////////
//
//  StackWalker
//
//  The walk mechanism (R-035): the stack page from SP+1 up to $01FF, read as
//  words. A word W is a return address when the opcode at W-2 is JSR, since
//  JSR pushes the address of its own third byte. With a debug file loaded,
//  a candidate is kept only when that JSR targets a routine entry. A word
//  found skips the scan past both its bytes.
//
//  Every frame it finds is labeled guessed, innermost first.
//
////////////////////////////////////////////////////////////////////////////////

class StackWalker
{
public:
    static std::vector<CallStackFrame>  Walk (Byte sp, const CallStackPeek & peek, const std::set<Word> * routineEntries);
};





struct CallRecord;





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackRecorder
//
//  The recorded mechanism (R-035): a shadow stack kept from the instructions
//  as they execute, only while the debugger is attached (FR-064, FR-068).
//  JSR, BRK and interrupt dispatch push a frame; RTS and RTI pop one.
//
//  IT SEES EACH INSTRUCTION BEFORE IT EXECUTES, AND JUDGES IT AFTER. The
//  instruction about to run is held until the next one arrives, or until
//  Settle is called with the registers after it ran, and only then is its
//  effect on the stack known. An interrupt is dispatched in place of the
//  instruction held, which is how it is told apart: the stack pointer drops
//  by three and the address pushed is the held instruction's own.
//
//  A FRAME ENDS BY THE STACK-POINTER RULE OF R-033: once the stack pointer is
//  back at its level before the call and a return or a jump has just run.
//
//  Each frame has the stack page it was pushed on. The Apple ///
//  can move the stack, so the rule compares a frame's level only with the
//  stack pointer on that page. An instruction that moves the stack page
//  doesn't change any frame, and a frame that ends on one page ends the frames
//  pushed on other pages after it.
//
//  Each way the record can be defeated is kept as a break (FR-069), placed
//  above the frames it leaves unverified: TXS, a pull into a frame's return
//  address, a frame ended by a jump, a return to an address other than the
//  one pushed, a stack pointer that wraps, a reset, and the point at which
//  recording began -- or power-on, below which nothing ran, or where history
//  starts for a record rebuilt from it or begun again after a move through
//  it, or where recording began again after a move when no rebuild replaced
//  that record. A store into a frame's return address marks that frame
//  where it happens. A break is dropped once the frames beneath it have
//  returned, since the chain it cast doubt on is gone. A return a few bytes
//  past the address pushed is the inline-parameter idiom and is noted, not
//  broken.
//
////////////////////////////////////////////////////////////////////////////////

class CallStackRecorder
{
public:
    //  A break and the number of frames beneath it.
    struct Break
    {
        CallStackBreak  info;
        size_t          depth = 0;
        Word            sp    = 0;    // before the instruction, for the Z80's SP loads
    };

    //  How far past the pushed address a return may land and still be read
    //  as returning past inline parameters.
    static constexpr Word  kInlineParameterLimit = 8;

    void    SetPeek       (CallStackPeek peek) { m_peek = std::move (peek); }

    //  The address of the instruction making a bus write now. Asked only when
    //  a write reaches a frame's return address.
    void    SetWriterLocator (std::function<Word ()> locate) { m_locateWriter = std::move (locate); }

    //  A key for the memory mapped at an address now, stored with each call
    //  made (CallStackFrame::source).
    void    SetSourceLocator (std::function<uint16_t (Word)> locate) { m_locateSource = std::move (locate); }

    //  The bank an address is in now, stored with each call made for its target
    //  (CallStackFrame::targetSpace).
    void    SetSpaceLocator  (std::function<DebugAddress (Word)> locate) { m_locateSpace = std::move (locate); }

    //  The machine's cycle count, which dates the start of the record and
    //  each call in it.
    void    SetClock      (std::function<uint64_t ()> clock) { m_clock = std::move (clock); }

    //  The memory mapped at the stack page now, which the Apple /// can move.
    //  Without one the stack is page $01.
    void    SetStackLocator (std::function<DebugAddress ()> locate) { m_locateStack = std::move (locate); }

    //  RC0's address while llvm-mos debug info is loaded, and the registers
    //  now: each call made then stores RS0 and the registers
    //  (CallStackFrame::softStackPointer).
    void    SetSoftStackLocator (std::function<std::optional<Word> ()> locate)  { m_locateRc0 = std::move (locate); }
    void    SetRegisterReader   (std::function<Cpu6502Registers ()> read)       { m_readRegisters = std::move (read); }

    //  Recording starts at the instruction at pc, with nothing known about
    //  the calls already on the stack -- unless the machine has not run an
    //  instruction since power-on, when there are none. The second form
    //  gives the break at the bottom of the chain itself.
    void    Begin         (Word pc, Byte opcode, bool isPowerOn = false);
    void    Begin         (Word pc, Byte opcode, CallBreakKind bottom);
    void    End           ();
    bool    IsActive      () const { return m_active; }

    void    OnInstruction (Word pc, Byte sp, Byte opcode);

    //  A CPU's buffered fetches, oldest first, each as OnInstruction takes
    //  one, with its cycle count and a JSR's source given.
    void    OnFetches     (std::span<const WatchedFetch> fetches);
    void    Settle        (Word pc, Byte sp);
    void    OnReset       (Word pc, Byte opcode, bool isPowerCycle = false);

    //  A write to the stack page. One that changes a byte of a frame's return
    //  address marks that frame with the instruction that wrote it.
    void    OnStackWrite  (Word address, Byte value, std::optional<Byte> previous);

    //  Marks, in a 256-entry table, every opcode an instruction of which can
    //  change the record: the calls, returns, jumps, pushes and pulls, and
    //  every load of the stack pointer. An instruction of any other opcode
    //  leaves the stack pointer where it was, so the record may skip it
    //  provided it sees the instruction after each marked one and each
    //  interrupt.
    static void  MarkOpcodes (bool * opcodes);

    //  A jump from a card's firmware to $0801, which starts the boot sector it
    //  read. The code that started the boot never gets control back, so its
    //  calls are over, though the stack pointer is where they left it.
    static bool  IsDiskBoot (Word from, Byte opcode, Word to) { return to == kBootAddress && opcode == kJmp && from >= kCardFirst && from <= kCardLast; }

    //  The store running while a bus write is made, given the PC the CPU
    //  has reached by then; the PC itself where no store fits.
    static Word  FindStoreInProgress (const Microcode * set, Word pc, const CallStackPeek & peek);

    //  Outermost first.
    const std::vector<CallStackFrame>    & GetFrames     () const { return m_frames; }
    const std::vector<Break>             & GetBreaks     () const { return m_breaks; }
    const std::optional<CallStackFrame>  & GetLastReturn () const { return m_lastReturn; }

    //  The break at the bottom of the chain: where recording began or began
    //  again, power-on, a reset, or where history starts for a record rebuilt
    //  from it or begun again after a move through it. Empty while the record
    //  is off.
    std::optional<CallStackBreak>  GetBottom () const;

    //  The bottom becomes of kind to when it is of kind from.
    void    RelabelBottom (CallBreakKind from, CallBreakKind to);

    //  A bottom placed while the program was already running, so calls it
    //  made before may still be on the stack.
    static bool  IsMidRunBottom (CallBreakKind kind);

    //  The bottom of the chain, of any kind.
    static bool  IsBottom       (CallBreakKind kind);

    //  A copy of the record's data, which a call stack can be built from on
    //  any thread.
    CallRecord  GetRecord () const;

    //  Takes a copy's data as this record's, nothing held: for a recorder
    //  that is only given a copy and runs no instruction, or one given a
    //  record rebuilt up to the next instruction.
    void        SetRecord (const CallRecord & record);

    //  True when no call made at or after cycle encloses the code now
    //  running: the record holds no frame and began no later than cycle, or
    //  its innermost call was made before cycle.
    bool    HasNoCallSince (uint64_t cycle) const;

    //  The frames the code now running is still inside of by the stack-
    //  pointer rule, outermost first, for step back out.
    void    GetCallerLinks (std::vector<CallerLink> & outLinks) const;

private:
    //  More frames than the stack page could hold drop the outermost, so a
    //  program whose stack wraps forever does not grow the record forever.
    static constexpr size_t  kMaxFrames = 256;

    static constexpr Word  kBootAddress = 0x0801;
    static constexpr Word  kCardFirst   = 0xC100;
    static constexpr Word  kCardLast    = 0xCFFF;
    static constexpr Byte  kJmp         = 0x4C;

    struct Pending
    {
        Word          pc     = 0;
        Byte          sp     = 0;
        Byte          opcode = 0;
        uint64_t      cycle  = 0;    // the cycle count the instruction began at
        DebugAddress  stack;         // the stack page's memory as the instruction began

        //  The source of a JSR the fetch came with, when it came with one.
        std::optional<uint16_t>  source;
    };

    Pending  MakePending (const WatchedFetch & fetch, const DebugAddress & stack) const;

    bool  TryApplyPlain     (const WatchedFetch & held, Word pc, Byte sp);
    bool  TryReturnPlain    (Word pc, Byte sp);
    void  MakeFrames        (const DebugAddress & stack);
    void  Apply             (const Pending & held, Word pc, Byte sp);
    bool  TryApplyInterrupt (const Pending & held, Word pc, Byte sp);
    void  Push              (CallFrameKind kind, const Pending & held, Word target);
    void  Return            (const Pending & held, Word pc, Byte sp);
    void  Jump              (const Pending & held, Byte sp);
    void  StartAtBoot       (const Pending & held);
    void  Pull              (const Pending & held, Byte sp);
    void  ReloadStack       (const Pending & held, Byte sp);
    void  SettleOnStack     (Word pc, Byte sp, const DebugAddress & stack);
    void  PopFrame          ();
    void  PopFrames         (size_t index);
    void  MarkRisenFrames   (Byte sp, const DebugAddress & stack);
    void  AddBreak          (CallBreakKind kind, const Pending & held);
    Word  PeekWord          (Word address) const;
    void  AddSoftStack      (CallStackFrame & frame) const;

    DebugAddress  GetStack       () const;
    size_t        FindInnermost  (const DebugAddress & stack) const;

    static int   GetStackDelta     (Byte opcode);
    static Word  GetExpectedReturn (const CallStackFrame & frame);

    CallStackPeek                          m_peek;
    std::function<Word ()>                 m_locateWriter;
    std::function<uint16_t (Word)>         m_locateSource;
    std::function<DebugAddress (Word)>     m_locateSpace;
    std::function<uint64_t ()>             m_clock;
    std::function<DebugAddress ()>         m_locateStack;
    std::function<std::optional<Word> ()>  m_locateRc0;
    std::function<Cpu6502Registers ()>     m_readRegisters;
    bool                                   m_active     = false;
    uint64_t                               m_startCycle = 0;
    std::optional<Pending>                 m_pending;
    std::vector<CallStackFrame>            m_frames;

    //  While OnFetches runs, the calls above m_frames that have no frame yet,
    //  each followed by the fetch at its target. Most return before the
    //  fetches end, and never need one.
    std::vector<const WatchedFetch *>  m_openCalls;
    std::vector<Break>                 m_breaks;
    std::optional<CallStackFrame>      m_lastReturn;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CallRecord
//
//  A Z80CallStackRecorder's data. The last instruction is the one that passed
//  control to the 6502, while the 6502 runs on a machine with a SoftCard or a
//  Z-RAM.
//
////////////////////////////////////////////////////////////////////////////////

struct Z80CallRecord
{
    //  The 6502's store that started the Z80, and the first address it ran.
    struct Start
    {
        Word  store = 0;
        Word  pc    = 0;
    };

    bool                                   isActive     = false;
    std::vector<CallStackFrame>            frames;
    std::vector<CallStackRecorder::Break>  breaks;
    std::optional<CallStackFrame>          lastReturn;
    std::optional<Start>                   start;
    bool                                   hasRun       = false;
    Word                                   lastPc       = 0;
    Word                                   hostPc       = 0;    // where the 6502 goes on from
    uint64_t                               lastCycle    = 0;
    uint64_t                               lastPosition = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecord
//
//  A call record's data apart from its recorder, copied on the machine's
//  thread and read on any other. startCycle is the cycle count the record
//  dates from.
//
////////////////////////////////////////////////////////////////////////////////

struct CallRecord
{
    bool                                   isActive   = false;
    std::vector<CallStackFrame>            frames;
    std::vector<CallStackRecorder::Break>  breaks;
    std::optional<CallStackFrame>          lastReturn;
    uint64_t                               startCycle = 0;
    Z80CallRecord                          z80;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CallStack
//
//  The chain as CALLS and the pane show it, innermost first, for one of the
//  three mechanisms (FR-068): recorded frames and their breaks; the walk from
//  SP; or hybrid, the recorded frames with the walk below the point where
//  recording began. Every frame below a break is unverified.
//
////////////////////////////////////////////////////////////////////////////////

class CallStack
{
public:
    static CallStackData  Build (CallStackMechanism          mechanism,
                                 const CallStackRecorder   & recorder,
                                 Byte                        sp,
                                 const CallStackPeek       & peek,
                                 const std::set<Word>      * routineEntries);
    static CallStackData  Build (CallStackMechanism          mechanism,
                                 const CallRecord          & record,
                                 Byte                        sp,
                                 const CallStackPeek       & peek,
                                 const std::set<Word>      * routineEntries);

    //  The Z80's, by the same rules, from its record and its memory.
    static CallStackData  BuildZ80 (CallStackMechanism     mechanism,
                                    const Z80CallRecord  & record,
                                    Word                   sp,
                                    const CallStackPeek  & peek);

    //  Upper case, as CALLS MODE takes them.
    static const char *  GetMechanismName (CallStackMechanism mechanism);

    //  JSR, BRK, IRQ or NMI; the Z80's CALL, RST, INT or NMI; or switch.
    static const char *  GetKindName      (const CallStackFrame & frame);

    //  The processor whose code the frame's target is in.
    static DebugProcessor  GetTargetProcessor (const CallStackFrame & frame);

    //  The protocol's names: txs, pulledReturn and so on.
    static const char *  GetBreakKindName (CallBreakKind kind);

    //  A break as one line, naming the instruction, its address and what it
    //  did: "TXS at $0812".
    static std::string   DescribeBreak    (const CallStackBreak & chainBreak);

private:
    static void          AddRecorded      (const std::vector<CallStackFrame> & frames, const std::vector<CallStackRecorder::Break> & breaks, CallStackData & data);
    static bool          IsWalkedBelow    (CallStackMechanism mechanism, const std::vector<CallStackRecorder::Break> & breaks);
    static std::string   DescribeZ80Break (const CallStackBreak & chainBreak);
    static const char *  GetMnemonic      (Byte opcode);
    static const char *  GetZ80Mnemonic   (Byte opcode);
};
