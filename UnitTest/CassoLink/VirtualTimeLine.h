#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/TestMachine.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "Seams/FaultInjectingByteStream.h"
#include "Seams/IByteStreamFactory.h"
#include "Seams/InProcessByteStream.h"
#include "Shell/FloppyTurboGovernor.h"





////////////////////////////////////////////////////////////////////////////////
//
//  VirtualTimeLine
//
//  The PC's end of a line to an emulated Apple, with one virtual clock for
//  both. The clock is the PC's time in microseconds. It moves only when the
//  PC reads, pauses, or waits, and with each step the machine runs the cycles
//  that an Apple of the chosen speed runs in that time. The speed is a
//  multiple of 1 MHz and can change during a run, or follow the floppy drive
//  as Casso's fast floppies do.
//
//  A test drives the line from its thread, and the session runs on another,
//  one at a time: RunUntil lets the session's thread go on until a condition
//  is true or a virtual time has passed, and at any other time that thread is
//  parked at its next read. So a run is the same each time.
//
//  With the program in its wait for a byte and none on the line, the polls
//  left in a round of 256 are added to its counter in one step rather than
//  run. The end of each round runs as assembled, with its measure of the
//  silence and its check for a key. The machine's cycle counter doesn't count
//  the polls passed over, and the drive doesn't turn during them.
//
////////////////////////////////////////////////////////////////////////////////

class VirtualTimeLine : public IByteStream
{
public:
    static constexpr int       kPort       = 2;
    static constexpr uint64_t  kUsPerMs    = 1000;
    static constexpr uint64_t  kStepUs     = 250;
    static constexpr uint64_t  kPollCycles = 16;      // gbwait's loop on the 6551
    static constexpr Byte      kLastPoll   = 0xFF;    // tmo before the poll that ends a round

    //  A write the PC made: its length, its first bytes, and its time.
    struct LineWrite
    {
        size_t             count = 0;
        std::vector<Byte>  head;
        uint64_t           ms    = 0;
    };

    //  A line to the machine's serial port 2.
    explicit VirtualTimeLine (TestMachine & machine) : m_machine (machine)
    {
        InProcessByteStream::CreatePair (m_machineEnd, m_end);
        AssertSucceeded (m_machine.AttachSerialStream (kPort, m_machineEnd));
        AssertSucceeded (LinkProgram::GetProgramSymbols (LinkChip::Acia, m_symbols));

        m_port          = m_machine.GetRefs().serialChips.back();
        m_waitAddress   = m_symbols.at ("gbwait");
        m_pollAddress   = m_symbols.at ("tmo");
        m_waitedAddress = m_symbols.at ("waited");
        m_clockHz       = (double) m_machine.GetConfig().clockSpeed;
    }

    //  The Apple's speed as a multiple of 1 MHz. With `followsFloppy`, it is
    //  the speed only while the floppy drive is in use, and otherwise 1.
    void  SetSpeed (double multiple, bool followsFloppy = false) { m_multiple = multiple; m_followsFloppy = followsFloppy; }

    //  The PC's time before each write that follows a read, and between the
    //  two halves of each write.
    void  SetDelays (DWORD replyMs, DWORD splitMs) { m_replyMs = replyMs; m_splitMs = splitMs; }

    //  Whether each poll of a wait is run, to check that a run is the same
    //  with the polls passed over.
    void  SetSkipsPolls (bool skips) { m_skipsPolls = skips; }

    //  The next packet of `command` damaged, by the text of a LinkFault.
    void  Damage (Byte command, const char * text)
    {
        LinkFault  parsed;



        AssertSucceeded (LinkFault::ParseOne (text, parsed));
        m_fault        = parsed;
        m_faultCommand = command;
        m_lateMs       = 0;
    }

    //  The reply to the next packet of `command` not found by a read until
    //  `ms` after the packet.
    void  DelayReply (Byte command, DWORD ms)
    {
        m_fault.reset();
        m_faultCommand = command;
        m_lateMs       = ms;
    }

    int                             GetFaultsApplied () const { return m_applied; }
    const std::vector<LineWrite> &  GetWrites        () const { return m_writes; }
    uint64_t                        GetNowUs         () const { return m_nowUs; }
    double                          GetGuestCycles   () const { return m_guestCycles; }

    //  Whether the program has the PC as there: a byte has arrived, and it is
    //  not silent.
    bool  IsPcThere()
    {
        Byte  state = m_machine.GetCpu()->ReadByte (m_symbols.at ("pcflag"));



        return state == m_symbols.at ("PCHERE") || state == m_symbols.at ("PCROW");
    }

    //  Runs the session's thread until `isDone` is true, for at most `limitMs`
    //  of virtual time, and returns whether it became true. Called on the
    //  test's thread.
    bool  RunUntil (std::function<bool()> isDone, uint64_t limitMs)
    {
        std::unique_lock<std::mutex>  guard (m_lock);



        m_isDone    = std::move (isDone);
        m_limitUs   = m_nowUs + limitMs * kUsPerMs;
        m_isRunning = true;
        m_isMet     = false;

        m_changed.notify_all();
        m_changed.wait (guard, [this] () { return !m_isRunning; });

        return m_isMet;
    }

    //  Ends the line, with the session's thread no longer parked, so the
    //  session can be stopped.
    void  Release()
    {
        std::lock_guard<std::mutex>  guard (m_lock);



        m_isReleased = true;
        m_isRunning  = true;
        m_end->Close();
        m_changed.notify_all();
    }

    //  Moves the clock with no reader, as the PC's work between a read and a
    //  write does.
    void  Advance (uint64_t us)
    {
        for (uint64_t left = us; left != 0;)
        {
            uint64_t  step = (std::min) (left, kStepUs);



            RunStep (step);
            left -= step;
        }
    }

    //  A wait of the session's with no line open.
    void  WaitIdle (uint64_t us)
    {
        for (uint64_t spent = 0; spent < us; spent += kStepUs)
        {
            ParkWhenDone();
            RunStep (kStepUs);
        }
    }

    HRESULT  Write (const Byte * data, size_t count) override
    {
        HRESULT                   hr       = S_OK;
        size_t                    half     = count / 2;
        bool                      isFaulty = false;
        bool                      isLate   = false;
        std::optional<LinkFault>  fault;



        if (m_wasRead)
        {
            Advance (m_replyMs * kUsPerMs);
        }

        m_wasRead = false;
        m_writes.push_back (LineWrite { count, std::vector<Byte> (data, data + (std::min) (count, kHeadBytes)), GetTickMs() });

        isFaulty = (m_fault || m_lateMs != 0) && count > kCommandAt && data[0] == CassoLinkCodec::kStart && data[kCommandAt] == m_faultCommand;
        isLate   = isFaulty && m_lateMs != 0;

        if (isLate)
        {
            m_readsAtUs = m_nowUs + m_lateMs * kUsPerMs;
            m_lateMs    = 0;
        }

        if (isFaulty)
        {
            m_applied++;
            fault.swap (m_fault);
        }

        if (fault)
        {
            hr = FaultInjectingByteStream (*m_end, *fault, nullptr).Write (data, count);
        }
        else if (m_splitMs == 0 || half == 0)
        {
            hr = m_end->Write (data, count);
        }
        else
        {
            hr = m_end->Write (data, half);
            CHR (hr);

            Advance (m_splitMs * kUsPerMs);

            hr = m_end->Write (data + half, count - half);
        }

        CHR (hr);

    Error:
        return hr;
    }

    //  A read with nothing on the line moves the clock at least one step, so
    //  a caller that polls with no timeout goes on.
    HRESULT  Read (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override
    {
        HRESULT   hr       = S_OK;
        uint64_t  deadline = m_nowUs + (std::max) ((uint64_t) timeoutMs * kUsPerMs, kStepUs);



        outRead = 0;
        ParkWhenDone();

        while (!IsClosed() && (m_nowUs < m_readsAtUs || m_end->GetReadableCount() == 0) && m_nowUs < deadline)
        {
            RunStep ((std::min) (deadline - m_nowUs, kStepUs));
            ParkWhenDone();
        }

        BAIL_OUT_IF (m_nowUs < m_readsAtUs, S_OK);

        hr = m_end->Read (buffer, capacity, 0, outRead);
        CHR (hr);

        m_wasRead = m_wasRead || outRead != 0;

    Error:
        return hr;
    }

    size_t    GetReadableCount () override            { return m_nowUs < m_readsAtUs ? 0 : m_end->GetReadableCount(); }
    bool      IsClosed         () const override      { return m_end->IsClosed(); }
    void      Close            () override            { }
    uint64_t  GetTickMs        () override            { return m_nowUs / kUsPerMs; }
    uint64_t  GetTickUs        () override            { return m_nowUs; }
    bool      IsClockedByReads () const override      { return true; }
    void      Pause            (uint64_t us) override { Advance (us); }

private:
    static constexpr size_t  kHeadBytes = 8;
    static constexpr size_t  kCommandAt = 3;

    //  Parks the session's thread once RunUntil's condition is true or its
    //  time is over, until the next RunUntil.
    void  ParkWhenDone()
    {
        std::unique_lock<std::mutex>  guard (m_lock);



        if (m_isReleased)
        {
            return;
        }

        if (m_isRunning)
        {
            m_isMet     = m_isDone();
            m_isRunning = !m_isMet && m_nowUs < m_limitUs;
        }

        if (!m_isRunning)
        {
            m_changed.notify_all();
            m_changed.wait (guard, [this] () { return m_isRunning; });
        }
    }

    void  RunStep (uint64_t us)
    {
        double  multiple = GetMultiple();
        double  cycles   = (double) us * m_clockHz * multiple / 1'000'000.0;



        m_nowUs += us;

        if (!IsClosed())
        {
            m_owed        += cycles;
            m_guestCycles += cycles;
            RunOwed();
        }
    }

    //  Fast floppies run the Apple at the speed only while a drive is in use.
    double  GetMultiple()
    {
        MachineRefs  & refs        = m_machine.GetRefs();
        uint64_t       now         = 0;
        bool           hadActivity = false;



        if (!m_followsFloppy)
        {
            return m_multiple;
        }

        now         = (uint64_t) m_guestCycles;
        hadActivity = FloppyTurboGovernor::ConsumeActivity (refs.diskControllers, refs.floppy35Drives);
        m_governor.Observe (hadActivity, now);

        return m_governor.ShouldRunAtMaximum (true, now, m_clockHz) ? m_multiple : 1.0;
    }

    //  The cycles the Apple has yet to run. The last instruction can run past
    //  them, and the next step is shorter by that.
    void  RunOwed()
    {
        while (m_owed > 0.0)
        {
            m_owed -= (double) PassPolls();
            m_owed -= (double) m_machine.StepOne();
        }

        //  Cards with a processor run up to the Apple's time.
        m_owed -= (double) m_machine.RunCycles (1);
    }

    //  The polls left in the wait's round added to its counter, up to the
    //  cycles owed, and the cycles they take. None when a byte is on its way
    //  in either direction.
    uint64_t  PassPolls()
    {
        uint64_t  polls = 0;
        Byte      count = 0;



        if (!m_skipsPolls || m_machine.GetCpu()->GetPC() != m_waitAddress || !IsLineQuiet())
        {
            return 0;
        }

        count = m_machine.GetCpu()->ReadByte (m_pollAddress);
        polls = (std::min) ((uint64_t) (kLastPoll - count), (uint64_t) m_owed / kPollCycles);

        m_machine.GetCpu()->WriteByte (m_pollAddress, (Byte) (count + polls));

        return polls * kPollCycles;
    }

    //  Whether the wait has gone on for a round with no byte, by which time
    //  the last byte sent has left the port, and none is on its way.
    bool  IsLineQuiet()
    {
        return m_machine.GetCpu()->ReadByte (m_waitedAddress) != 0 && (m_port->GetStatus() & Acia6551::kStatusRxFull) == 0
            && m_port->GetQueuedReceiveCount() == 0 && m_machineEnd->GetReadableCount() == 0;
    }

    TestMachine                           & m_machine;
    Acia6551                              * m_port          = nullptr;
    std::shared_ptr<InProcessByteStream>    m_machineEnd;
    std::shared_ptr<InProcessByteStream>    m_end;
    std::unordered_map<std::string, Word>   m_symbols;
    double                                  m_clockHz       = 0.0;
    double                                  m_multiple      = 1.0;
    double                                  m_owed          = 0.0;
    double                                  m_guestCycles   = 0.0;
    bool                                    m_followsFloppy = false;
    bool                                    m_skipsPolls    = true;
    bool                                    m_wasRead       = false;
    DWORD                                   m_replyMs       = 0;
    DWORD                                   m_splitMs       = 0;
    DWORD                                   m_lateMs        = 0;
    Byte                                    m_faultCommand  = 0;
    int                                     m_applied       = 0;
    Word                                    m_waitAddress   = 0;
    Word                                    m_pollAddress   = 0;
    Word                                    m_waitedAddress = 0;
    uint64_t                                m_nowUs         = kUsPerMs * kUsPerMs;
    uint64_t                                m_readsAtUs     = 0;
    uint64_t                                m_limitUs       = 0;
    std::optional<LinkFault>                m_fault;
    std::vector<LineWrite>                  m_writes;
    FloppyTurboGovernor                     m_governor;
    std::mutex                              m_lock;
    std::condition_variable                 m_changed;
    std::function<bool()>                   m_isDone;
    bool                                    m_isRunning     = false;
    bool                                    m_isMet         = false;
    bool                                    m_isReleased    = false;
};
