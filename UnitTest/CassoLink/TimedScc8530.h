#pragma once

#include "Pch.h"

#include "Devices/IAciaEndpoint.h"
#include "Devices/Scc8530.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TimedScc8530
//
//  A IIgs's 8530 at $C038 to $C03B and its speed register at $C036, for a CPU
//  with no machine around it. Tick moves the chip's clock by a CPU
//  instruction's cycles. Channel A is the printer port, port 1, and channel B
//  the modem port, port 2.
//
//  Each channel has a line with a rate, SetLineBaud. A byte sent at another
//  rate is counted as garbled. With kAnyBaud, the line follows the channel.
//
////////////////////////////////////////////////////////////////////////////////

class TimedScc8530
{
public:
    static constexpr Word      kSpeedRegister = 0xC036;
    static constexpr Word      kBCommand      = 0xC038;
    static constexpr Word      kACommand      = 0xC039;
    static constexpr Word      kAData         = 0xC03B;
    static constexpr int       kA             = 0;
    static constexpr int       kB             = 1;
    static constexpr uint32_t  kAnyBaud       = 0;
    static constexpr uint32_t  kCpuHz         = 1'020'484;
    static constexpr Byte      kNoClocks      = 0x08;     // write register 11 after a reset

    TimedScc8530()
    {
        m_chip.SetCpuClockHz (kCpuHz);

        for (int channel : { kA, kB })
        {
            m_lines[channel].chip = this;
            m_lines[channel].at   = channel;
            GetChannel (channel).SetEndpoint (&m_lines[channel]);
        }
    }

    ~TimedScc8530()
    {
        GetChannel (kA).SetEndpoint (nullptr);
        GetChannel (kB).SetEndpoint (nullptr);
    }

    Word  GetStart () const { return kSpeedRegister; }
    Word  GetEnd   () const { return kAData; }

    Byte  Read (Word address)
    {
        return (address >= m_chip.GetStart()) ? m_chip.Read (address) : m_speed;
    }

    void  Write (Word address, Byte value)
    {
        if (address >= m_chip.GetStart())
        {
            m_chip.Write (address, value);
        }
        else if (address == kSpeedRegister)
        {
            m_speed = value;
            m_speedWrites.push_back (value);
        }
    }

    void  Tick (uint32_t cycles)
    {
        GetChannel (kA).Tick (cycles);
        GetChannel (kB).Tick (cycles);
    }

    void  SetSpeed    (Byte value)    { m_speed = value; }
    void  SetLineBaud (uint32_t baud) { m_lineBaud = baud; }

    Byte                       GetSpeed       () const { return m_speed; }
    const std::vector<Byte> &  GetSpeedWrites () const { return m_speedWrites; }

    //  The bytes arrive at the channel's rate as the clock moves.
    void  Receive (int channel, std::initializer_list<Byte> bytes)
    {
        std::vector<Byte>  copy = bytes;



        GetChannel (channel).EnqueueReceivedBytes (copy.data(), copy.size());
    }

    //  Moves the clock until the channel has a byte to read.
    void  RunUntilReceived (int channel)
    {
        RunUntil ([this, channel] () { return GetChannel (channel).HasUnreadByte(); });
    }

    //  Moves the clock until the channel has sent all it was given.
    void  RunUntilSent (int channel)
    {
        RunUntil ([this, channel] () { return (GetChannel (channel).GetErrors() & Scc8530Channel::kRr1AllSent) != 0; });
    }

    const std::vector<Byte> &  GetSent     (int channel) const        { return m_lines[channel].sent; }
    int                        GetGarbled  (int channel) const        { return m_lines[channel].garbled; }
    Byte                       GetRegister (int channel, int index)   { return GetChannel (channel).GetWriteRegister (index); }
    uint32_t                   GetBaud     (int channel)              { return (uint32_t) std::lround (GetChannel (channel).GetTransmitBaud()); }

private:
    static constexpr uint32_t  kStepCycles = 10;
    static constexpr uint32_t  kMostCycles = 100'000;

    struct Line : public IAciaEndpoint
    {
        void  OnByteTransmitted (Byte value) override
        {
            bool  isOnRate = chip->m_lineBaud == kAnyBaud || chip->GetBaud (at) == chip->m_lineBaud;



            if (isOnRate)
            {
                sent.push_back (value);
            }
            else
            {
                garbled++;
            }
        }

        TimedScc8530       * chip    = nullptr;
        int                  at      = 0;
        int                  garbled = 0;
        std::vector<Byte>    sent;
    };

    Scc8530Channel &  GetChannel (int channel) { return (channel == kA) ? m_chip.GetChannelA() : m_chip.GetChannelB(); }

    void  RunUntil (const std::function<bool()> & isDone)
    {
        for (uint32_t spent = 0; !isDone() && spent < kMostCycles; spent += kStepCycles)
        {
            Tick (kStepCycles);
        }
    }

    Scc8530                m_chip     { kBCommand, Scc8530Clocks { .rtxcHz = 3'686'400, .isRtxcCrystal = true, .pclkHz = 3'579'545 } };
    std::array<Line, 2>    m_lines;
    uint32_t               m_lineBaud = kAnyBaud;
    Byte                   m_speed    = 0x80;
    std::vector<Byte>      m_speedWrites;
};
