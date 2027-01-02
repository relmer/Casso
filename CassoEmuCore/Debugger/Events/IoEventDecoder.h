#pragma once

#include "Pch.h"

#include "Core/IIoAccessSink.h"
#include "Debugger/Events/IIoEventWriter.h"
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
    void    Seed (MachineHost & machine);

    //  Adds the entries one access makes to writer. A speaker toggle, much the
    //  commonest, is filled in here, from the cycle counter Seed took.
    void    Decode (MachineHost & machine, Word address, Byte value, bool isWrite, IIoEventWriter & writer)
    {
        IoEvent  * event = nullptr;



        if (!IoEventLog::IsSpeaker (address))
        {
            DecodeOther (machine, address, value, isWrite, writer);
            return;
        }

        event = writer.AddEvent (IoEventKind::Speaker, *m_cycles);

        if (event != nullptr)
        {
            FillSpeaker (address, *event);
        }
    }

    //  A speaker toggle's entry, in outEvent, which can be the log's entry
    //  itself. Every field is set. outEvent is constructed in place: assigning
    //  an IoEvent() builds it on the stack in small stores and copies it with
    //  wide loads, which stall the processor.
    void    FillSpeaker (Word address, IoEvent & outEvent) const
    {
        std::construct_at (&outEvent);

        outEvent.cycle   = *m_cycles;
        outEvent.kind    = IoEventKind::Speaker;
        outEvent.address = address;
        outEvent.block   = *m_pc;
        outEvent.code    = ReadCode (*m_pc);
    }

    //  The bytes at an instruction's address, read without side effects; 0 for
    //  a byte that can't be.
    static std::array<Byte, 3>  ReadCode (MachineHost & machine, Word address);

    uint64_t  GetCycle () const { return *m_cycles; }

    //  The reads a program times itself by are found from the reads before
    //  them, which a replay from a keyframe doesn't have, so they are
    //  dropped at every keyframe.
    void  ForgetReads ();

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
    static constexpr int   kIoShift     = 12;
    static constexpr Word  kIoNibble    = 0xC;     // $C000-$CFFF, I/O and card ROM
    static constexpr Byte  kAyControl   = 0x03;
    static constexpr Byte  kAyWrite     = 0x02;
    static constexpr Byte  kAyResetLow  = 0x04;

    //  A second read of a display switch this soon after the first, by the
    //  same instruction, is a loop.
    static constexpr uint64_t  kLoopCycles = 65;

    IoEvent *  AddVideo      (MachineHost & machine, IoEventKind kind, Word address, Byte value, bool isWrite, IIoEventWriter & writer) const;
    IoEvent *  AddBoard      (IoEventKind kind, int slot, Word address, Byte value, IIoEventWriter & writer) const;
    int        GetBoardSlot  (Word address) const;
    void       DecodeOther   (MachineHost & machine, Word address, Byte value, bool isWrite, IIoEventWriter & writer);
    void       DecodeVblRead (MachineHost & machine, Word address, Byte value, IIoEventWriter & writer);
    void       DecodeBusRead (MachineHost & machine, Word address, Byte value, bool isChange, IIoEventWriter & writer);
    void       DecodeMap     (MachineHost & machine, Word address, IIoEventWriter & writer);
    void       DecodeBoard   (MachineHost & machine, int slot, Word address, Byte value, IIoEventWriter & writer);
    void       DecodeAyWrite (MockingboardCard & card, int chip, IIoEventWriter & writer);

    //  The bytes of an instruction in one page of RAM or the main ROM are read
    //  here, since a program can toggle a switch every few cycles.
    std::array<Byte, 3>  ReadCode (Word address) const
    {
        const Byte  * page   = (m_pages != nullptr) ? m_pages[address >> kPageShift] : nullptr;
        size_t        offset = address & kPageMask;

        if (page == nullptr || (address >> kIoShift) == kIoNibble || offset + 2 > kPageMask)
        {
            return (m_machine != nullptr) ? ReadCode (*m_machine, address) : std::array<Byte, 3> {};
        }

        return { page[offset], page[offset + 1], page[offset + 2] };
    }

    const uint64_t    m_noCycles  = 0;
    const uint64_t  * m_cycles    = &m_noCycles;
    const Word        m_noPc      = 0;
    const Word      * m_pc        = &m_noPc;     // the instruction the CPU is at
    Byte * const    * m_pages     = nullptr;     // the bus's read pages
    MachineHost     * m_machine   = nullptr;
    bool              m_isApple3  = false;
    uint16_t          m_videoBits = 0;
    uint16_t          m_mapBits   = 0;

    //  The VBL switch's bit at its last read; and the last read of a display
    //  switch, and whether the loop it is in has an entry.
    std::optional<Byte>  m_vblBit;
    Word                 m_busPc         = 0;
    uint64_t             m_busCycle      = 0;
    bool                 m_hasBusRead    = false;
    bool                 m_isBusReported = false;

    //  By slot: whether it has a Mockingboard, and the card's control lines.
    std::array<bool, kSlotCount>                          m_hasBoard    = {};
    std::array<std::array<Byte, kChipCount>, kSlotCount>  m_lastControl = {};
};
