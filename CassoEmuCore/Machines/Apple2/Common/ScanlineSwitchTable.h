#pragma once

#include "Pch.h"
#include "Machines/Apple2/Common/VideoTiming.h"

class StateReader;
class StateWriter;





////////////////////////////////////////////////////////////////////////////////
//
//  ScanlineSwitchTable
//
//  The display switches in effect on each displayed line of the frame, so a
//  program that changes them partway down the screen gets each line drawn in
//  the mode the beam drew it in. The switches are packed into one byte.
//
//  A line's state is the one in effect on its first displayed cycle. A line
//  takes 65 cycles, the first 25 of them horizontal blanking. A switch
//  access takes effect on the cycle after it, so one on a line's last
//  blanking cycle applies to that line, and one a cycle later applies from
//  the next line.
//
//  Lines are stamped lazily: a change of state, or Advance, writes the state
//  until then into every line the beam has started since the last update.
//
////////////////////////////////////////////////////////////////////////////////

class ScanlineSwitchTable
{
public:
    static constexpr Byte  kGraphics    = 0x01;
    static constexpr Byte  kMixed       = 0x02;
    static constexpr Byte  kPage2       = 0x04;   // the displayed page: clear while 80STORE is on
    static constexpr Byte  kHires       = 0x08;
    static constexpr Byte  k80Col       = 0x10;
    static constexpr Byte  kDoubleHires = 0x20;   // AN3 off
    static constexpr Byte  kAltCharSet  = 0x40;

    static constexpr int   kLineCount   = static_cast<int> (VideoTiming::kVblankStartScanline);

    void      Reset           (Byte state);
    void      SetState        (Byte newState, uint32_t cycleInFrame, uint64_t absoluteCycle);
    void      Advance         (uint32_t cycleInFrame, uint64_t absoluteCycle);

    Byte      GetCurrentState () const { return m_current; }
    Byte      GetLineState    (int line) const;
    bool      IsUniform       () const;
    uint32_t  GetSignature    () const;

    //  The fields, inside the section the caller has open.
    void      SaveState       (StateWriter & writer) const;
    HRESULT   LoadState       (StateReader & reader);

private:
    static constexpr Byte      kUnusedBits            = 0x80;
    static constexpr uint32_t  kBlankingCyclesPerLine = 25;

    //  An instruction on the //c Plus can take fewer of the machine's cycles
    //  than its bus-cycle estimate, so the next access can appear to be this
    //  much earlier than the last one.
    static constexpr uint64_t  kMaxBackstep           = 8;

    static int  CountLinesStarted (uint32_t cycleInFrame);

    void  StampLines (int firstLine, int endLine);

    std::array<Byte, kLineCount>  m_lines             = {};
    Byte                          m_current           = 0;
    bool                          m_hasTime           = false;
    uint32_t                      m_lastCycleInFrame  = 0;
    uint64_t                      m_lastAbsoluteCycle = 0;
};