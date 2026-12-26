#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/TestMachine.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "Core/MachineConfig.h"
#include "Core/ThreadOwnership.h"
#include "Devices/ISerialChannel.h"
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
//  parked at its next read. So a run is the same each time. The disk store's
//  token moves with the turn, since each thread uses the machine in its turn.
//
//  With the program in its wait for a byte and none on the line, the polls
//  left in a round of 256 are added to its counter in one step rather than
//  run, and whole rounds are added to its counts of the silence the same way.
//  The round that ends a gap between heartbeats runs as assembled, and so does
//  each one with a key pressed. The machine's cycle counter doesn't count the
//  polls passed over, and the drive doesn't turn during them.
//
//  The line is to one serial port, on a card or built in. With kNoPort the
//  line is only the clock, for a cassette or a network link, whose streams
//  call WaitIdle. The machine then runs every poll.
//
////////////////////////////////////////////////////////////////////////////////

class VirtualTimeLine : public IByteStream
{
public:
    static constexpr int       kPort        = 2;
    static constexpr int       kNoPort      = 0;
    static constexpr uint64_t  kUsPerMs     = 1000;
    static constexpr uint64_t  kStepUs      = 250;
    static constexpr uint64_t  kFastStepUs  = 1000;    // a step at a multiple of 1 MHz, which has more cycles in it, or with no serial port
    static constexpr uint64_t  kPollCycles  = 16;      // gbwait's loop on the 6551
    static constexpr Byte      kLastPoll    = 0xFF;    // tmo before the poll that ends a round
    static constexpr uint64_t  kRoundCycles = 256 * kPollCycles + 84;   // a round's polls, and gbround's count of it
    static constexpr Word      kKeyboard    = 0xC000;
    static constexpr Byte      kKeyDown     = 0x80;

    //  A write the PC made: its length, its first bytes, and its time.
    struct LineWrite
    {
        size_t             count = 0;
        std::vector<Byte>  head;
        uint64_t           ms    = 0;
    };

    //  A line to the machine's serial port `port`: a Super Serial Card's slot,
    //  or a //c's port 1 or 2.
    explicit VirtualTimeLine (TestMachine & machine, int port = kPort) : m_machine (machine)
    {
        InProcessByteStream::CreatePair (m_machineEnd, m_end);
        AssertSucceeded (LinkProgram::GetProgramSymbols (LinkChip::Acia, m_symbols));

        if (port != kNoPort)
        {
            AssertSucceeded (m_machine.GetConnectors().AttachSerialStream (port, m_machineEnd));
            m_port = FindChip (m_machine, port);
        }

        m_waitAddress   = m_symbols.at ("gbwait");
        m_pollAddress   = m_symbols.at ("tmo");
        m_waitedAddress = m_symbols.at ("waited");
        m_elAddress     = m_symbols.at ("el");
        m_gapAddress    = m_symbols.at ("gap");
        m_quietAddress  = m_symbols.at ("quietn");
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

    //  The PC's end opened at `baud`, with what arrived earlier dropped, as a
    //  port just opened has nothing in it. A byte sent at one speed and
    //  received at another is then read as a UART reads it. A line that was
    //  never opened at a speed is always at the chip's.
    void  OpenAt (DWORD baud)
    {
        if (baud != m_pcBaud)
        {
            DropReceived();
        }

        m_pcBaud = baud;
    }

    //  The fastest speed the PC's cable passes. At a faster one each byte
    //  arrives damaged, both ways.
    void  SetCableBaud (DWORD baud) { m_cableBaud = baud; }

    DWORD  GetPcBaud() const { return m_pcBaud; }

    //  The speed of the Apple's port.
    DWORD  GetPortBaud() const
    {
        return (DWORD) std::lround (kCharacterBits * (double) m_machine.GetConfig().clockSpeed / m_port->GetTransmitCharacterCycles());
    }

    //  The bytes a UART at `to` baud reads of those sent at `from`: at the
    //  first low level after a high one it starts a byte, and reads each bit
    //  at its middle.
    static std::vector<Byte>  Resample (std::span<const Byte> bytes, DWORD from, DWORD to)
    {
        std::vector<Byte>  result;
        std::vector<bool>  levels;
        double             ratio  = (double) from / (double) to;
        double             at     = 0.0;



        for (Byte value : bytes)
        {
            levels.push_back (false);

            for (int bit = 0; bit < 8; bit++)
            {
                levels.push_back (((value >> bit) & 1) != 0);
            }

            levels.push_back (true);
        }

        while ((size_t) at < levels.size())
        {
            size_t  start = (size_t) std::ceil (at - 1e-6);
            Byte    value = 0;



            while (start < levels.size() && (levels[start] || (start > 0 && !levels[start - 1])))
            {
                start++;
            }

            if (start >= levels.size())
            {
                break;
            }

            for (int bit = 0; bit < 8; bit++)
            {
                size_t  middle = (size_t) ((double) start + ratio * (bit + 1.5));

                value |= (middle >= levels.size() || levels[middle]) ? (Byte) (1 << bit) : 0;
            }

            result.push_back (value);
            at = (double) start + ratio * 9.5;
        }

        return result;
    }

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

    //  What the machine has sent so far, dropped.
    void  DropReceived()
    {
        std::vector<Byte>  bytes (m_end->GetReadableCount());
        size_t             count = 0;



        if (!bytes.empty())
        {
            AssertSucceeded (m_end->Read (bytes.data(), bytes.size(), 0, count));
        }
    }

    //  Where each byte the PC writes from here on is added, or nullptr.
    void  RecordTo (std::vector<Byte> * written) { m_written = written; }

    int                             GetFaultsApplied () const { return m_applied; }
    const std::vector<LineWrite> &  GetWrites        () const { return m_writes; }
    uint64_t                        GetNowUs         () const { return m_nowUs; }
    double                          GetGuestCycles   () const { return m_guestCycles; }

    //  The PC's end of the serial line with no clock, for a modem between the
    //  Apple and the session, and the 6551 at the Apple's end, or nullptr with
    //  kNoPort.
    std::shared_ptr<InProcessByteStream>  GetEnd  () const { return m_end; }
    ISerialChannel                      * GetChip () const { return m_port; }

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

        GetOwnership().Release();
        m_changed.notify_all();
        m_changed.wait (guard, [this] () { return !m_isRunning; });
        GetOwnership().Claim();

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

    //  The PC gone, as when its program ends: the session's reads and writes
    //  fail, its waits take no time, and its thread is not parked, so the
    //  session can be stopped. Only Advance runs the machine, until Connect.
    void  Cut()
    {
        std::lock_guard<std::mutex>  guard (m_lock);



        m_isCut     = true;
        m_isRunning = true;
        m_changed.notify_all();
    }

    //  The PC there again after Cut, once the session is stopped.
    void  Connect()
    {
        std::lock_guard<std::mutex>  guard (m_lock);



        m_isCut     = false;
        m_isRunning = false;
    }

    //  Moves the clock with no reader, as the PC's work between a read and a
    //  write does.
    void  Advance (uint64_t us)
    {
        for (uint64_t left = us; left != 0;)
        {
            uint64_t  step = (std::min) (left, GetStepUs());



            RunStep (step);
            left -= step;
        }
    }

    //  A wait of the session's with no line open, or on another line whose
    //  stream takes its time from this clock.
    void  WaitIdle (uint64_t us)
    {
        for (uint64_t left = us; left != 0 && !m_isCut;)
        {
            uint64_t  step = (std::min) (left, GetStepUs());



            ParkWhenDone();
            RunStep (step);
            left -= step;
        }
    }

    HRESULT  Write (const Byte * data, size_t count) override
    {
        HRESULT                   hr       = S_OK;
        size_t                    half     = count / 2;
        bool                      isFaulty = false;
        bool                      isLate   = false;
        std::optional<LinkFault>  fault;
        std::vector<Byte>         received;



        CBREx (!m_isCut, HRESULT_FROM_WIN32 (ERROR_BROKEN_PIPE));

        if (IsMismatched())
        {
            received = Receive (std::span<const Byte> (data, count), m_pcBaud, GetPortBaud());
            data     = received.data();
            count    = received.size();
            half     = count / 2;
        }

        if (m_wasRead)
        {
            Advance (m_replyMs * kUsPerMs);
        }

        m_wasRead = false;
        m_writes.push_back (LineWrite { count, std::vector<Byte> (data, data + (std::min) (count, kHeadBytes)), GetTickMs() });

        if (m_written != nullptr)
        {
            m_written->insert (m_written->end(), data, data + count);
        }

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
        HRESULT            hr       = S_OK;
        uint64_t           deadline = m_nowUs + (std::max) ((uint64_t) timeoutMs * kUsPerMs, kStepUs);
        std::vector<Byte>  received;



        outRead = 0;
        ParkWhenDone();

        while (!IsClosed() && (m_nowUs < m_readsAtUs || m_end->GetReadableCount() == 0) && m_nowUs < deadline)
        {
            RunStep ((std::min) (deadline - m_nowUs, GetStepUs()));
            ParkWhenDone();
        }

        CBREx (!m_isCut, HRESULT_FROM_WIN32 (ERROR_BROKEN_PIPE));
        BAIL_OUT_IF (m_nowUs < m_readsAtUs, S_OK);

        hr = m_end->Read (buffer, capacity, 0, outRead);
        CHR (hr);

        if (outRead != 0 && IsMismatched())
        {
            received = Receive (std::span<const Byte> (buffer, outRead), GetPortBaud(), m_pcBaud);
            outRead  = (std::min) (capacity, received.size());
            std::copy_n (received.begin(), outRead, buffer);
        }

        m_wasRead = m_wasRead || outRead != 0;

    Error:
        return hr;
    }

    size_t    GetReadableCount () override            { return m_nowUs < m_readsAtUs ? 0 : m_end->GetReadableCount(); }
    bool      IsClosed         () const override      { return m_isCut || m_end->IsClosed(); }
    void      Close            () override            { }
    uint64_t  GetTickMs        () override            { return m_nowUs / kUsPerMs; }
    uint64_t  GetTickUs        () override            { return m_nowUs; }
    bool      IsClockedByReads () const override      { return true; }

    //  A pause can be the session's first call, before any read.
    void  Pause (uint64_t us) override
    {
        ParkWhenDone();
        Advance (m_isCut ? 0 : us);
    }

private:
    static constexpr double  kCharacterBits = 10.0;
    static constexpr size_t  kHeadBytes     = 8;
    static constexpr size_t  kCommandAt     = 3;

    bool  IsMismatched() const
    {
        return m_pcBaud != 0 && m_port != nullptr && (m_pcBaud != GetPortBaud() || (m_cableBaud != 0 && m_pcBaud > m_cableBaud));
    }

    //  What arrives of bytes sent at `from` and read at `to`. A cable too slow
    //  for the speed damages each one.
    static std::vector<Byte>  Receive (std::span<const Byte> bytes, DWORD from, DWORD to)
    {
        std::vector<Byte>  damaged;



        if (from != to)
        {
            return Resample (bytes, from, to);
        }

        for (Byte value : bytes)
        {
            damaged.push_back ((Byte) ((value << 1) & 0x7E));
        }

        return damaged;
    }

    //  The 6551 of the card in slot `port`, or of a //c's port. The machine's
    //  chips are in the order of its cards.
    static ISerialChannel *  FindChip (TestMachine & machine, int port)
    {
        const std::vector<ISerialChannel *>  & chips = machine.GetRefs().serialChips;
        size_t                                 at    = 0;
        bool                                   found = false;



        for (const SlotConfig & slot : machine.GetConfig().slots)
        {
            bool  isCard = slot.device == kpszSuperSerialCardDevice && slot.enabled;

            found = found || (isCard && slot.slot == port);
            at   += (isCard && !found) ? 1 : 0;
        }

        return chips.at (found ? at : (size_t) port - 1);
    }

    //  Parks the session's thread once RunUntil's condition is true or its
    //  time is over, until the next RunUntil.
    void  ParkWhenDone()
    {
        std::unique_lock<std::mutex>  guard (m_lock);



        if (m_isReleased || m_isCut)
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
            if (GetOwnership().IsHeldByCurrentThread())
            {
                GetOwnership().Release();
            }

            m_changed.notify_all();
            m_changed.wait (guard, [this] () { return m_isRunning; });
        }

        if (!m_isReleased && !m_isCut)
        {
            GetOwnership().Claim();
        }
    }

    ThreadOwnership &  GetOwnership() { return m_machine.GetDiskStore().GetThreadOwnership(); }

    uint64_t  GetStepUs() const { return m_multiple > 1.0 || m_port == nullptr ? kFastStepUs : kStepUs; }

    void  RunStep (uint64_t us)
    {
        double  multiple = GetMultiple();
        double  cycles   = (double) us * m_clockHz * multiple / 1'000'000.0;



        m_nowUs += us;

        if (!m_end->IsClosed())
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
        while (m_owed > 0.0 && m_port != nullptr)
        {
            m_owed -= (double) PassPolls();
            m_owed -= (double) m_machine.GetRunner().StepOne();
        }

        //  Cards with a processor run up to the Apple's time.
        m_owed -= (double) m_machine.GetRunner().RunCycles ((uint64_t) (std::max) (m_owed, 1.0));
    }

    //  The polls left in the wait's round added to its counter, up to the
    //  cycles owed, and the cycles they take. None when a byte is on its way
    //  in either direction.
    uint64_t  PassPolls()
    {
        uint64_t  rounds = 0;
        uint64_t  polls  = 0;
        Byte      count  = 0;



        if (!m_skipsPolls || m_port == nullptr || m_machine.GetCpu()->GetPC() != m_waitAddress || !IsLineQuiet())
        {
            return 0;
        }

        rounds = PassRounds();
        count  = m_machine.GetCpu()->ReadByte (m_pollAddress);
        polls  = (std::min) ((uint64_t) (kLastPoll - count), ((uint64_t) m_owed - rounds * kRoundCycles) / kPollCycles);

        m_machine.GetCpu()->WriteByte (m_pollAddress, (Byte) (count + polls));

        return rounds * kRoundCycles + polls * kPollCycles;
    }

    //  The whole rounds in the cycles owed added to the program's counts, up to
    //  the one before the gap's last, and how many there were.
    uint64_t  PassRounds()
    {
        static constexpr uint64_t  kMostCounted = 0xFFFF;

        uint64_t  elapsed = ReadWord (m_elAddress);
        uint64_t  gap     = ReadWord (m_gapAddress);
        uint64_t  quiet   = ReadWord (m_quietAddress);
        uint64_t  rounds  = (uint64_t) m_owed / kRoundCycles;



        if (rounds == 0 || elapsed + 1 >= gap || quiet + rounds >= kMostCounted || (m_machine.GetCpu()->ReadByte (kKeyboard) & kKeyDown) != 0)
        {
            return 0;
        }

        rounds = (std::min) (rounds, gap - elapsed - 1);

        WriteWord (m_elAddress,    (Word) (elapsed + rounds));
        WriteWord (m_quietAddress, (Word) (quiet + rounds));

        return rounds;
    }

    Word  ReadWord (Word address)
    {
        return (Word) (m_machine.GetCpu()->ReadByte (address) | (m_machine.GetCpu()->ReadByte ((Word) (address + 1)) << 8));
    }

    void  WriteWord (Word address, Word value)
    {
        m_machine.GetCpu()->WriteByte (address,              (Byte) (value & 0xFF));
        m_machine.GetCpu()->WriteByte ((Word) (address + 1), (Byte) (value >> 8));
    }

    //  Whether the wait has gone on for a round with no byte, by which time
    //  the last byte sent has left the port, and none is on its way.
    bool  IsLineQuiet()
    {
        return m_machine.GetCpu()->ReadByte (m_waitedAddress) != 0 && !m_port->HasUnreadByte()
            && m_port->GetQueuedReceiveCount() == 0 && m_machineEnd->GetReadableCount() == 0;
    }

    TestMachine                           & m_machine;
    ISerialChannel                        * m_port          = nullptr;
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
    DWORD                                   m_pcBaud        = 0;
    DWORD                                   m_cableBaud     = 0;
    DWORD                                   m_replyMs       = 0;
    DWORD                                   m_splitMs       = 0;
    DWORD                                   m_lateMs        = 0;
    Byte                                    m_faultCommand  = 0;
    int                                     m_applied       = 0;
    Word                                    m_waitAddress   = 0;
    Word                                    m_pollAddress   = 0;
    Word                                    m_waitedAddress = 0;
    Word                                    m_elAddress     = 0;
    Word                                    m_gapAddress    = 0;
    Word                                    m_quietAddress  = 0;
    uint64_t                                m_nowUs         = kUsPerMs * kUsPerMs;
    uint64_t                                m_readsAtUs     = 0;
    uint64_t                                m_limitUs       = 0;
    std::optional<LinkFault>                m_fault;
    std::vector<LineWrite>                  m_writes;
    std::vector<Byte>                     * m_written       = nullptr;
    FloppyTurboGovernor                     m_governor;
    std::mutex                              m_lock;
    std::condition_variable                 m_changed;
    std::function<bool()>                   m_isDone;
    bool                                    m_isRunning     = false;
    bool                                    m_isMet         = false;
    bool                                    m_isReleased    = false;
    std::atomic<bool>                       m_isCut         = false;
};
