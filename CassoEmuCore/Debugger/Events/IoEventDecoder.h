#pragma once

#include "Pch.h"

#include "Core/IIoAccessSink.h"
#include "Debugger/IoEventLog.h"

class MachineHost;
class MockingboardCard;





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventDecoder
//
//  The entries of the video, sound and memory logs, from the I/O accesses a
//  machine's bus reports: an access to a video switch that changes the
//  video mode, an access to any switch that changes the memory map, a speaker toggle, a write to a Mockingboard's page, the AY
//  register write the card makes of a change on port B's control lines, and
//  a write to the speech chip. A Mockingboard's entries have the card's
//  slot. Each access comes after the device
//  has acted on it, so the mode and the card's ports are read back from the
//  machine.
//
//  Seed takes the video mode, the memory map, each card's page and its control lines from
//  the machine as it is, so the first access is decoded right, on the
//  running machine and on one replaying history from a keyframe alike.
//
////////////////////////////////////////////////////////////////////////////////

class IoEventDecoder
{
public:
    //  A write to port B, the AY write it makes, and the speech chip's write,
    //  whose registers alias the first 6522's.
    static constexpr size_t  kMaxEvents = 3;

    using Events = std::array<IoEvent, kMaxEvents>;

    void    Seed   (MachineHost & machine);

    //  The entries one access makes, at most kMaxEvents, in outEvents; the
    //  count is returned. A speaker toggle, much the commonest, is filled in
    //  here, from the cycle counter Seed took.
    size_t  Decode (MachineHost & machine, Word address, Byte value, bool isWrite, Events & outEvents)
    {
        if (!IoEventLog::IsSpeaker (address))
        {
            return DecodeOther (machine, address, value, isWrite, outEvents);
        }

        FillSpeaker (address, outEvents[0]);
        return 1;
    }

    //  A speaker toggle's entry, in outEvent, which can be the log's entry
    //  itself. Every field is set.
    void    FillSpeaker (Word address, IoEvent & outEvent) const
    {
        outEvent         = IoEvent();
        outEvent.cycle   = *m_cycles;
        outEvent.kind    = IoEventKind::Speaker;
        outEvent.address = address;
    }

    uint64_t  GetCycle () const { return *m_cycles; }

    //  The accesses Decode makes entries of, for the bus's filter: video
    //  switches, the speaker, and writes to the cards' pages as seeded.
    void    GetFilter (IoAccessFilter & outFilter) const;

    static uint16_t  GetVideoModeBits (MachineHost & machine);
    static uint16_t  GetMemoryMapBits (MachineHost & machine);

private:
    static constexpr int   kChipCount   = 2;
    static constexpr int   kSlotCount   = 8;
    static constexpr int   kSlotPages   = 0xC0;     // slot 0's page; slot n's is n pages after it
    static constexpr int   kPageShift   = 8;
    static constexpr Word  kChipSelect  = 0x80;
    static constexpr Byte  kRegMask     = 0x0F;
    static constexpr Byte  kRegOrb      = 0x0;
    static constexpr Word  kPageMask    = 0xFF;
    static constexpr Byte  kAyControl   = 0x03;
    static constexpr Byte  kAyWrite     = 0x02;
    static constexpr Byte  kAyResetLow  = 0x04;

    size_t  DecodeOther   (MachineHost & machine, Word address, Byte value, bool isWrite, Events & outEvents);
    bool    DecodeMap     (MachineHost & machine, Word address, IoEvent & outEvent);
    int     GetBoardSlot  (Word address) const;
    size_t  DecodeBoard   (MachineHost & machine, int slot, Word address, Byte value, uint64_t cycle, Events & outEvents);
    bool    DecodeAyWrite (MockingboardCard & card, int chip, uint64_t cycle, IoEvent & outEvent);

    const uint64_t    m_noCycles  = 0;
    const uint64_t  * m_cycles    = &m_noCycles;
    bool              m_isApple3  = false;
    uint16_t          m_videoBits = 0;
    uint16_t          m_mapBits   = 0;

    //  By slot: whether it has a Mockingboard, and the card's control lines.
    std::array<bool, kSlotCount>                          m_hasBoard    = {};
    std::array<std::array<Byte, kChipCount>, kSlotCount>  m_lastControl = {};
};
