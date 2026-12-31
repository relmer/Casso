#include "Pch.h"

#include "Apple3TimeBase.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"





static constexpr uint32_t  s_kFastCycleTicks = 1;
static constexpr uint32_t  s_kSlowCycleTicks = 2;
static constexpr uint32_t  s_kMaxTableCycles = 8;





////////////////////////////////////////////////////////////////////////////////
//
//  RamTickTable
//
//  The ticks a run of RAM cycles costs at 2 MHz, by whether the line is
//  displayed, the tick of the line the run starts on, and its cycles.
//
////////////////////////////////////////////////////////////////////////////////

struct RamTickTable
{
    Byte  ticks[2][Apple3TimeBase::kTicksPerLine][s_kMaxTableCycles + 1];
};





////////////////////////////////////////////////////////////////////////////////
//
//  BuildRamTickTable
//
//  A run can go on into the next line. The start of every line is blanked,
//  for longer than the longest run here, so the next line's ticks are the same
//  whether that line is displayed or not.
//
////////////////////////////////////////////////////////////////////////////////

static constexpr RamTickTable BuildRamTickTable()
{
    RamTickTable  table       = {};
    uint32_t      tick        = 0;
    uint32_t      state       = 0;
    bool          isDisplayed = false;



    for (uint32_t displayedLine = 0; displayedLine < 2; displayedLine++)
    {
        for (uint32_t start = 0; start < Apple3TimeBase::kTicksPerLine; start++)
        {
            tick = start;

            for (uint32_t cycles = 1; cycles <= s_kMaxTableCycles; cycles++)
            {
                state       = (tick % Apple3TimeBase::kTicksPerLine) / Apple3TimeBase::kTicksPerState;
                isDisplayed = displayedLine != 0 && state >= Apple3TimeBase::kFirstDisplayedState;
                tick       += (isDisplayed || Apple3TimeBase::IsRefreshState (state)) ? s_kSlowCycleTicks : s_kFastCycleTicks;

                table.ticks[displayedLine][start][cycles] = (Byte) (tick - start);
            }
        }
    }

    return table;
}





static constexpr RamTickTable  s_kRamTicks = BuildRamTickTable();

static_assert (s_kMaxTableCycles * s_kSlowCycleTicks < Apple3TimeBase::kFirstDisplayedState * Apple3TimeBase::kTicksPerState);





////////////////////////////////////////////////////////////////////////////////
//
//  IsDisplayActive
//
//  The DSPLY signal at the current tick: the unblanked part of the display
//  while the screen is on, or a refresh state.
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3TimeBase::IsDisplayActive() const
{
    uint32_t  state       = m_tickInLine / kTicksPerState;
    bool      isDisplayed = m_isScreenOn && m_line < kDisplayedLines && state >= kFirstDisplayedState;



    return isDisplayed || IsRefreshState (state);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChargeCycle
//
//  Advances time by one CPU cycle and returns its cost in ticks. The 1 MHz
//  rule is applied at the tick the cycle starts on.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Apple3TimeBase::ChargeCycle (Apple3Access access)
{
    bool      isRamDuringDisplay = access == Apple3Access::Ram && IsDisplayActive();
    bool      isSlow             = m_isOneMhz || access == Apple3Access::Fspace || isRamDuringDisplay;
    uint32_t  ticks              = isSlow ? s_kSlowCycleTicks : s_kFastCycleTicks;



    Advance (ticks);

    return ticks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChargeCycles
//
//  ChargeCycle for each of an instruction's cycles. Only a RAM cycle at 2 MHz
//  has a cost that depends on the tick, and the table has those for a run as
//  long as an instruction.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Apple3TimeBase::ChargeCycles (uint32_t cycles, Apple3Access access)
{
    bool      isRam           = access == Apple3Access::Ram && !m_isOneMhz;
    bool      isSlow          = access == Apple3Access::Fspace || m_isOneMhz;
    bool      isDisplayedLine = m_isScreenOn && m_line < kDisplayedLines;
    uint32_t  ticks           = 0;



    if (isRam && cycles > s_kMaxTableCycles)
    {
        for (uint32_t i = 0; i < cycles; i++)
        {
            ticks += ChargeCycle (access);
        }

        return ticks;
    }

    ticks = isRam ? s_kRamTicks.ticks[isDisplayedLine ? 1 : 0][m_tickInLine][cycles]
                  : cycles * (isSlow ? s_kSlowCycleTicks : s_kFastCycleTicks);

    Advance (ticks);

    return ticks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetMasterClocks
//
//  Master clock periods since power on. Every tick is seven periods but the
//  last of the line, which is nine, so the line is 912.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t Apple3TimeBase::GetMasterClocks() const
{
    return m_lines * kMasterPerLine + (uint64_t) m_tickInLine * kMasterPerTick;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTicksAtMaster
//
//  The line's last tick ends with the line, so the last two master clocks of a
//  line are in no tick of it.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t Apple3TimeBase::GetTicksAtMaster (uint64_t master) const
{
    uint64_t  lineMaster = m_lines * kMasterPerLine;
    uint64_t  ahead      = (master > lineMaster) ? master - lineMaster : 0;
    uint64_t  inLine     = (ahead % kMasterPerLine + kMasterPerTick - 1) / kMasterPerTick;



    return m_ticks - m_tickInLine + (ahead / kMasterPerLine) * kTicksPerLine + std::min<uint64_t> (inLine, kTicksPerLine);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTicksAtNextMillisecond
//
////////////////////////////////////////////////////////////////////////////////

uint64_t Apple3TimeBase::GetTicksAtNextMillisecond() const
{
    uint64_t  next   = GetMilliseconds() + 1;
    uint64_t  master = (next * kMasterClockHz + kMsPerSecond - 1) / kMsPerSecond;



    return GetTicksAtMaster (master);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTicksAtBlankChange
//
////////////////////////////////////////////////////////////////////////////////

uint64_t Apple3TimeBase::GetTicksAtBlankChange() const
{
    uint32_t  changeLine = (m_line < kDisplayedLines) ? kDisplayedLines : kLinesPerFrame;



    return m_ticks - m_tickInLine + (uint64_t) (changeLine - m_line) * kTicksPerLine;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetBlankingEnds
//
////////////////////////////////////////////////////////////////////////////////

uint64_t Apple3TimeBase::GetBlankingEnds() const
{
    uint64_t  frames = (m_lines - m_line) / kLinesPerFrame;



    return frames * kDisplayedLines + std::min (GetFirstUndrawnLine(), kDisplayedLines);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetTicksAtBlankingEnd
//
////////////////////////////////////////////////////////////////////////////////

uint64_t Apple3TimeBase::GetTicksAtBlankingEnd (uint32_t count) const
{
    uint64_t  end  = GetBlankingEnds() + count - 1;
    uint64_t  line = end / kDisplayedLines * kLinesPerFrame + end % kDisplayedLines;



    return m_ticks - m_tickInLine + (line - m_lines) * kTicksPerLine + kFirstDisplayedState * kTicksPerState;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple3TimeBase::SaveState (StateWriter & writer) const
{
    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteUInt64 (m_ticks);
    writer.WriteUInt64 (m_lines);
    writer.WriteUInt32 (m_line);
    writer.WriteUInt32 (m_tickInLine);
    writer.WriteBool   (m_isOneMhz);
    writer.WriteBool   (m_isScreenOn);

    return writer.EndSection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple3TimeBase::LoadState (StateReader & reader)
{
    HRESULT   hr      = S_OK;
    uint16_t  version = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadUInt64 (m_ticks);
    reader.ReadUInt64 (m_lines);
    reader.ReadUInt32 (m_line);
    reader.ReadUInt32 (m_tickInLine);
    reader.ReadBool   (m_isOneMhz);
    reader.ReadBool   (m_isScreenOn);

    hr = reader.EndSection();
    CHR (hr);

    CBREx (m_line < kLinesPerFrame && m_tickInLine < kTicksPerLine, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}
