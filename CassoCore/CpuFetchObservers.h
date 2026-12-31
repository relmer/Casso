#pragma once

#include "Pch.h"
#include "FetchBuffer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IOpcodeWatcher
//
//  Gets each fetch by a Cpu of an opcode it watches, and the fetch after each
//  one, before the instruction runs: the registers are the ones it starts
//  from. An interrupt the CPU takes reads as opcode $00, BRK's, which is what
//  the 6502 forces into its instruction register to take one.
//
//  With a FetchBuffer, the CPU appends most fetches to it instead, and the
//  watcher processes them later. OnWatchedFetch is then called only where the
//  stack pointer is an interrupt's three bytes below the last watched
//  fetch's, since what the interrupt pushed may be gone later; the watcher
//  processes the buffer first.
//
////////////////////////////////////////////////////////////////////////////////

class IOpcodeWatcher
{
public:
    virtual ~IOpcodeWatcher() = default;

    virtual void      OnWatchedFetch    (Word pc, Byte sp, Byte opcode) = 0;

    //  The buffer has no room for the next fetch: process it and clear it.
    virtual void      OnFetchBufferFull ()                              {}

    //  A key for the memory mapped at pc now, stored with a JSR's fetch.
    virtual uint16_t  GetFetchSource    (Word)                          { return 0; }
};





////////////////////////////////////////////////////////////////////////////////
//
//  IFetchSink
//
//  Gets every opcode a Cpu fetches, before the instruction runs, with the
//  address it came from. Unlike IOpcodeWatcher it takes no table and gets
//  every opcode; an interrupt taken in place of an instruction is no fetch
//  and is not reported.
//
////////////////////////////////////////////////////////////////////////////////

class IFetchSink
{
public:
    virtual ~IFetchSink() = default;

    virtual void  OnFetch (Word pc, Byte opcode) = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ICpuCallSink
//
//  Gets each JSR a Cpu makes to a page it takes, once the return address is
//  on the stack and PC is the target; each RTS and RTI while the return
//  watch is on, with the address returned to; each interrupt taken, before
//  anything is pushed; each JMP from or to a page it takes, with the JMP's
//  address and its target, which PC is at; and each BRK, with its address,
//  before anything is pushed. It is apart from the opcode watch, so it can be
//  on while history, which has the watch, is off.
//
//  For the interrupt log it also gets each CLI, SEI, and PLP that changes the I
//  flag, each BRK before anything is pushed, and each RTI at its end.
//
////////////////////////////////////////////////////////////////////////////////

class ICpuCallSink
{
public:
    virtual ~ICpuCallSink() = default;

    virtual void  OnCall      (Word target)          = 0;
    virtual void  OnReturn    (Word pc)              = 0;
    virtual void  OnInterrupt (Word pc, bool isNmi)  = 0;
    virtual void  OnJump      (Word, Word)           {}

    virtual void  OnIrqMask         (bool isDisabled)                    { UNREFERENCED_PARAMETER (isDisabled); }
    virtual void  OnBreak           (bool wasDisabled)                   { UNREFERENCED_PARAMETER (wasDisabled); }
    virtual void  OnInterruptReturn (bool wasDisabled, bool isDisabled)  { UNREFERENCED_PARAMETER (wasDisabled); UNREFERENCED_PARAMETER (isDisabled); }
};





////////////////////////////////////////////////////////////////////////////////
//
//  CpuFetchObservers
//
//  What a CPU's opcode fetches go to: the opcode watch, the fetch sink and
//  the trace. IsObserved is the one test the fetch path makes per
//  instruction; it is false while none of them is on. The call sink is
//  tested only by JSR, JMP, RTS, RTI, CLI, SEI, PLP, BRK, and an interrupt.
//
////////////////////////////////////////////////////////////////////////////////

class CpuFetchObservers
{
public:
    static constexpr Byte  kInterruptOpcode = 0x00;

    // The opcodes, a 256-entry table, whose fetches the watcher gets, with
    // the fetch after each; null for none. The table is read in place. With
    // a buffer, whose clock is set, the fetches go to it.
    void  SetOpcodeWatch (const bool * opcodes, IOpcodeWatcher * watcher, FetchBuffer * buffer = nullptr);

    // Where every opcode fetch goes; null for nowhere.
    void  SetFetchSink (IFetchSink * sink) { m_fetchSink = sink; Update(); }

    // Set by the trace as it turns on and off.
    void  SetTraceOn (bool isOn) { m_isTraceOn = isOn; Update(); }

    bool  IsObserved() const { return m_isObserved; }

    // Where calls, returns and interrupts go, with the pages whose calls it
    // takes, a 256-entry table read in place; null for nowhere.
    void  SetCallSink (ICpuCallSink * sink, const bool * pages)
    {
        m_callSink        = (pages != nullptr) ? sink : nullptr;
        m_callPages       = (m_callSink != nullptr) ? pages : s_kNoOpcodes.data();
        m_jumpPages       = s_kNoPages.data();
        m_isReturnWatched = false;
    }

    // The pages whose jumps go to the call sink, a 256-entry table read in
    // place: kFromPage for a page with the JMP, kToPage for one with its
    // target. Set after the call sink; null for none.
    static constexpr Byte  kFromPage = 0x01;
    static constexpr Byte  kToPage   = 0x02;

    void  SetJumpPages (const Byte * pages) { m_jumpPages = (pages != nullptr && m_callSink != nullptr) ? pages : s_kNoPages.data(); }

    ICpuCallSink *  GetCallSink () const { return m_callSink; }

    // Whether returns go to the call sink.
    void  SetReturnWatch (bool isOn) { m_isReturnWatched = isOn && m_callSink != nullptr; }

    __forceinline void  ObserveCall (Word target)
    {
        constexpr int  kPageShift = 8;



        if (m_callPages[target >> kPageShift])
        {
            m_callSink->OnCall (target);
        }
    }

    __forceinline void  ObserveJump (Word from, Word target)
    {
        constexpr int  kPageShift = 8;



        if (((m_jumpPages[from >> kPageShift] & kFromPage) | (m_jumpPages[target >> kPageShift] & kToPage)) != 0)
        {
            m_callSink->OnJump (from, target);
        }
    }

    __forceinline void  ObserveReturn (Word pc)
    {
        if (m_isReturnWatched)
        {
            m_callSink->OnReturn (pc);
        }
    }

    // The I flag before a CLI, SEI, or PLP and after it.
    void  ObserveIrqMask (bool wasDisabled, bool isDisabled)
    {
        if (m_callSink != nullptr && wasDisabled != isDisabled)
        {
            m_callSink->OnIrqMask (isDisabled);
        }
    }

    void  ObserveBreak (bool wasDisabled)
    {
        if (m_callSink != nullptr)
        {
            m_callSink->OnBreak (wasDisabled);
        }
    }

    void  ObserveInterruptReturn (bool wasDisabled, bool isDisabled)
    {
        if (m_callSink != nullptr)
        {
            m_callSink->OnInterruptReturn (wasDisabled, isDisabled);
        }
    }

    // Forced inline: these run once per instruction while a fetch is
    // observed, before the trace and after it.
    __forceinline void  ObserveWatch (Byte opcode, Word pc, Byte sp)
    {
        if (m_watchFetch[opcode])
        {
            ReportWatchedFetch (opcode, pc, sp);
        }
    }

    // Whether a store at offset in the stack page is a push by the
    // instruction running now, which writes at or below the stack pointer it
    // started from. Known only with a buffer, whose last fetch is that
    // instruction's when it pushes.
    bool  IsPushAt (Byte offset) const { return m_buffer != nullptr && offset <= m_buffer->GetLastSp(); }

    __forceinline void  ObserveSink (Byte opcode, Word pc)
    {
        if (m_fetchSink != nullptr)
        {
            m_fetchSink->OnFetch (pc, opcode);
        }
    }

    // An interrupt about to be taken in place of the instruction at pc.
    void  ObserveInterrupt (Word pc, Byte sp, bool isNmi)
    {
        if (m_callSink != nullptr)
        {
            m_callSink->OnInterrupt (pc, isNmi);
        }

        if (m_isObserved && m_watchFetch[kInterruptOpcode])
        {
            ReportWatchedFetch (kInterruptOpcode, pc, sp);
        }
    }

private:
    using OpcodeTable = std::array<bool, 0x100>;

    static constexpr Byte  kCallOpcode     = 0x20;     // JSR
    static constexpr int   kInterruptBytes = 3;        // what an interrupt or BRK pushes

    static constexpr OpcodeTable              s_kNoOpcodes = {};
    static constexpr std::array<Byte, 0x100>  s_kNoPages   = {};
    static constexpr OpcodeTable  s_kAllOpcodes = [] { OpcodeTable all {}; all.fill (true); return all; }();

    void  Update             () { m_isObserved = m_isTraceOn || m_watcher != nullptr || m_fetchSink != nullptr; }
    void  ReportWatchedFetch (Byte opcode, Word pc, Byte sp);

    // Whether the stack pointer is where it would be after an interrupt or
    // BRK at the last watched fetch.
    bool  IsAfterInterrupt   (Byte sp) const { return sp == (Byte) (m_buffer->GetLastSp() - kInterruptBytes); }

    // The fetch after a watched opcode is looked up in a table that has
    // every opcode, so the watcher gets the registers that opcode left.
    const bool *  GetTableAfter (Byte opcode) const { return m_watchOpcodes[opcode] ? s_kAllOpcodes.data() : m_watchOpcodes; }

    bool                m_isObserved   = false;

    // The watcher's table, and the one the next fetch is looked up in: the
    // watcher's, or every opcode for the fetch after a watched one.
    const bool        * m_watchOpcodes = nullptr;
    const bool        * m_watchFetch   = s_kNoOpcodes.data();
    IOpcodeWatcher    * m_watcher      = nullptr;
    FetchBuffer       * m_buffer       = nullptr;
    IFetchSink        * m_fetchSink    = nullptr;
    bool                m_isTraceOn    = false;

    ICpuCallSink      * m_callSink        = nullptr;
    const bool        * m_callPages       = s_kNoOpcodes.data();
    const Byte        * m_jumpPages       = s_kNoPages.data();
    bool                m_isReturnWatched = false;
};
