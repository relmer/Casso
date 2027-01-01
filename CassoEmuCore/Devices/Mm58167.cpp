#include "Pch.h"

#include "Devices/Mm58167.h"
#include "Core/StateReader.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Core/StateWriter.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Shell/HostInputGate.h"





static constexpr int64_t  s_kMsPerDay           = 86400000;
static constexpr int64_t  s_kMsPerHour          = 3600000;
static constexpr int64_t  s_kMsPerMinute        = 60000;
static constexpr int64_t  s_kMsPerSecond        = 1000;
static constexpr int64_t  s_kMsPerTenth         = 100;
static constexpr int64_t  s_kUnixEpochFileTime  = 116444736000000000;
static constexpr int64_t  s_kFileTimePerMs      = 10000;
static constexpr int      s_kDaysPerWeek        = 7;
static constexpr int      s_kMonthsPerYear      = 12;
static constexpr int64_t  s_kCalendarCycleDays  = 365 * s_kDaysPerWeek;
static constexpr Byte     s_kDontCareNibble     = 0x0C;
static constexpr uint16_t s_kFirstWithTimes     = 2;
static constexpr uint16_t s_kFirstWithMachine   = 3;
static constexpr int      s_kMonthDays[s_kMonthsPerYear] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };





////////////////////////////////////////////////////////////////////////////////
//
//  Mm58167
//
////////////////////////////////////////////////////////////////////////////////

Mm58167::Mm58167()
{
    m_counters[kWeekday] = 1;
    m_counters[kDay]     = 1;
    m_counters[kMonth]   = 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTimeSource
//
////////////////////////////////////////////////////////////////////////////////

void Mm58167::SetTimeSource (TimeSource source)
{
    m_source     = std::move (source);
    m_lastMs     = GetNow();
    m_lastHostMs = m_lastMs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetMachineTime
//
////////////////////////////////////////////////////////////////////////////////

void Mm58167::SetMachineTime (MachineTime machineTime)
{
    m_machineTime  = std::move (machineTime);
    m_hasMachineMs = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PowerOn
//
////////////////////////////////////////////////////////////////////////////////

void Mm58167::PowerOn()
{
    int64_t    now  = GetNow();
    LocalTime  time = SplitLocalTime (now);
    Byte       day  = 0;
    Byte       mon  = 0;



    m_counters[kThousandths] = (Byte) ((time.millisecond % 10) << 4);
    m_counters[kHundredths]  = (Byte) ((((time.millisecond / 100) % 10) << 4) | ((time.millisecond / 10) % 10));
    m_counters[kSeconds]     = (Byte) ToBcd (time.second);
    m_counters[kMinutes]     = (Byte) ToBcd (time.minute);
    m_counters[kHours]       = (Byte) ToBcd (time.hour);
    m_counters[kWeekday]     = (Byte) time.weekday;
    m_counters[kDay]         = (Byte) ToBcd (time.day);
    m_counters[kMonth]       = (Byte) ToBcd (time.month);

    m_latches = {};
    EncodeSosYear ((Byte) ToBcd (time.year % 100), day, mon);
    m_latches[kDayLatch   - kFirstLatch] = day;
    m_latches[kMonthLatch - kFirstLatch] = mon;

    m_interruptStatus  = 0;
    m_interruptControl = 0;
    m_standby          = 0;
    m_status           = false;
    m_lastMs           = now;
    m_lastHostMs       = now;
    m_hasMachineMs     = m_machineTime != nullptr;
    m_machineMs        = m_hasMachineMs ? m_machineTime() : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
//  A counter read advances the counters first. Reading the status bit or
//  the interrupt status clears it.
//
////////////////////////////////////////////////////////////////////////////////

Byte Mm58167::Read (Byte reg)
{
    Byte  value = 0;



    reg &= (Byte) (kRegisterCount - 1);

    if (reg < kCounterCount)
    {
        Advance();
    }

    value = Peek (reg);

    if (reg == kStatus)
    {
        m_status = false;
    }
    else if (reg == kInterruptStatus)
    {
        m_interruptStatus = 0;
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Peek
//
////////////////////////////////////////////////////////////////////////////////

Byte Mm58167::Peek (Byte reg) const
{
    Byte  value = 0;



    reg &= (Byte) (kRegisterCount - 1);

    if (reg < kCounterCount)
    {
        value = m_counters[reg];
    }
    else if (reg < kInterruptStatus)
    {
        value = m_latches[(size_t) (reg - kFirstLatch)];
    }
    else if (reg == kInterruptStatus)
    {
        value = m_interruptStatus;
    }
    else if (reg == kInterruptControl)
    {
        value = m_interruptControl;
    }
    else if (reg == kStatus)
    {
        value = m_status ? 1 : 0;
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Write
//
//  A counter write and an enabled interrupt take effect from now; the
//  thousandths counter has only its upper nibble. The counter and RAM resets
//  clear the counters or latches whose bits are set, a reset day, weekday or
//  month counter to 1. GO clears the counters from the thousandths to the
//  seconds.
//
////////////////////////////////////////////////////////////////////////////////

void Mm58167::Write (Byte reg, Byte value)
{
    reg &= (Byte) (kRegisterCount - 1);

    if (reg < kCounterCount || reg == kCounterReset || reg == kGo || reg == kInterruptControl)
    {
        Advance();
    }

    if (reg < kCounterCount)
    {
        m_counters[reg] = (reg == kThousandths) ? (Byte) (value & 0xF0) : value;
    }
    else if (reg < kInterruptStatus)
    {
        m_latches[(size_t) (reg - kFirstLatch)] = value;
    }
    else if (reg == kInterruptControl)
    {
        m_interruptControl = value;
    }
    else if (reg == kCounterReset)
    {
        for (int i = 0; i < kCounterCount; i++)
        {
            if ((value & (1 << i)) != 0)
            {
                m_counters[(size_t) i] = (i >= kWeekday) ? 1 : 0;
            }
        }
    }
    else if (reg == kRamReset)
    {
        for (int i = 0; i < kCounterCount; i++)
        {
            if ((value & (1 << i)) != 0)
            {
                m_latches[(size_t) i] = 0;
            }
        }
    }
    else if (reg == kGo)
    {
        m_counters[kThousandths] = 0;
        m_counters[kHundredths]  = 0;
        m_counters[kSeconds]     = 0;
    }
    else if (reg == kStandby)
    {
        m_standby = (Byte) (value & 0x01);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SplitLocalTime
//
////////////////////////////////////////////////////////////////////////////////

Mm58167::LocalTime Mm58167::SplitLocalTime (int64_t localMs)
{
    using namespace std::chrono;

    LocalTime         time;
    sys_days          day   = floor<days> (sys_time<milliseconds> (milliseconds (localMs)));
    year_month_day    date  { day };
    int64_t           inDay = localMs - duration_cast<milliseconds> (day.time_since_epoch()).count();



    time.year        = (int) date.year();
    time.month       = (int) (unsigned) date.month();
    time.day         = (int) (unsigned) date.day();
    time.weekday     = (int) weekday (day).c_encoding() + 1;
    time.hour        = (int) (inDay / s_kMsPerHour);
    time.minute      = (int) ((inDay / s_kMsPerMinute) % 60);
    time.second      = (int) ((inDay / s_kMsPerSecond) % 60);
    time.millisecond = (int) (inDay % s_kMsPerSecond);

    return time;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EncodeSosYear
//
//  The upper nibble of each latch and the day latch's lower nibble are $C
//  or more, which the comparison ignores.
//
////////////////////////////////////////////////////////////////////////////////

void Mm58167::EncodeSosYear (Byte bcdYear, Byte & outDayLatch, Byte & outMonthLatch)
{
    outMonthLatch = (Byte) ((bcdYear >> 2) | 0xC0);
    outDayLatch   = (Byte) (bcdYear | 0xFC);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Advance
//
//  Adds the milliseconds since the last access, rippling from the
//  thousandths to the months, and sets the interrupt status bits that are
//  enabled for each unit that rolled over.
//
////////////////////////////////////////////////////////////////////////////////

void Mm58167::Advance()
{
    int64_t                           elapsed = TakeElapsed();
    std::array<Byte, kCounterCount>   before  = m_counters;
    int64_t                           inDay   = 0;
    int64_t                           total   = 0;
    Byte                              rolled  = 0;



    if (elapsed <= 0)
    {
        return;
    }

    inDay = (int64_t) (m_counters[kThousandths] >> 4)
          + (int64_t) (m_counters[kHundredths] & 0x0F) * 10
          + (int64_t) (m_counters[kHundredths] >> 4) * s_kMsPerTenth
          + (int64_t) FromBcd (m_counters[kSeconds]) * s_kMsPerSecond
          + (int64_t) FromBcd (m_counters[kMinutes]) * s_kMsPerMinute
          + (int64_t) FromBcd (m_counters[kHours])   * s_kMsPerHour;
    total = inDay + elapsed;

    rolled |= (total / s_kMsPerTenth  != inDay / s_kMsPerTenth)  ? kIrqTenth  : 0;
    rolled |= (total / s_kMsPerSecond != inDay / s_kMsPerSecond) ? kIrqSecond : 0;
    rolled |= (total / s_kMsPerMinute != inDay / s_kMsPerMinute) ? kIrqMinute : 0;
    rolled |= (total / s_kMsPerHour   != inDay / s_kMsPerHour)   ? kIrqHour   : 0;

    AdvanceDays (total / s_kMsPerDay, rolled);

    total %= s_kMsPerDay;

    m_counters[kThousandths] = (Byte) ((total % 10) << 4);
    m_counters[kHundredths]  = (Byte) ((((total / s_kMsPerTenth) % 10) << 4) | ((total / 10) % 10));
    m_counters[kSeconds]     = (Byte) ToBcd ((int) ((total / s_kMsPerSecond) % 60));
    m_counters[kMinutes]     = (Byte) ToBcd ((int) ((total / s_kMsPerMinute) % 60));
    m_counters[kHours]       = (Byte) ToBcd ((int) (total / s_kMsPerHour));

    if (m_counters != before)
    {
        m_status = true;
        CheckCompare();
    }

    m_interruptStatus |= (Byte) (rolled & m_interruptControl);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sync
//
////////////////////////////////////////////////////////////////////////////////

void Mm58167::Sync()
{
    bool  isDue = m_interruptControl != 0 && m_machineTime != nullptr && (!m_hasMachineMs || m_machineTime() != m_machineMs);



    if (isDue)
    {
        Advance();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AdvanceDays
//
//  February is 28 days, as on the chip. The calendar and the week repeat
//  every seven years of 365 days, so a long absence advances by the rest.
//
////////////////////////////////////////////////////////////////////////////////

void Mm58167::AdvanceDays (int64_t days, Byte & outRolled)
{
    int  weekday = m_counters[kWeekday] & 0x0F;
    int  day     = FromBcd (m_counters[kDay]);
    int  month   = FromBcd (m_counters[kMonth]);



    if (days <= 0)
    {
        return;
    }

    outRolled |= kIrqDay;

    if (days > s_kCalendarCycleDays)
    {
        days = s_kCalendarCycleDays + days % s_kCalendarCycleDays;
    }

    for (int64_t i = 0; i < days; i++)
    {
        weekday = (weekday % s_kDaysPerWeek) + 1;
        outRolled |= (weekday == 1) ? kIrqWeek : 0;

        if (++day > GetMonthDays (month))
        {
            day        = 1;
            month      = (month % s_kMonthsPerYear) + 1;
            outRolled |= kIrqMonth;
        }
    }

    m_counters[kWeekday] = (Byte) weekday;
    m_counters[kDay]     = (Byte) ToBcd (day);
    m_counters[kMonth]   = (Byte) ToBcd (month);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CheckCompare
//
//  Each counter nibble against its latch nibble, a latch nibble of $C or
//  more matching anything.
//
////////////////////////////////////////////////////////////////////////////////

void Mm58167::CheckCompare()
{
    bool  isMatch = true;



    for (int i = 0; i < kCounterCount && isMatch; i++)
    {
        for (int shift = 0; shift <= 4 && isMatch; shift += 4)
        {
            Byte  latch   = (Byte) ((m_latches[(size_t) i]  >> shift) & 0x0F);
            Byte  counter = (Byte) ((m_counters[(size_t) i] >> shift) & 0x0F);



            isMatch = latch >= s_kDontCareNibble || latch == counter;
        }
    }

    if (isMatch)
    {
        m_interruptStatus |= (Byte) (kIrqCompare & m_interruptControl);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetMonthDays
//
////////////////////////////////////////////////////////////////////////////////

int Mm58167::GetMonthDays (int month)
{
    return (month >= 1 && month <= s_kMonthsPerYear) ? s_kMonthDays[month - 1] : 31;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TakeElapsed
//
//  The milliseconds the counters advance by. The machine's time since the last
//  call comes first, within the limit of the last host time, and then the new
//  host time, so the result does not depend on how often this is called
//  between two host times. A host clock that was set back moves the time the
//  counters last ran to, and not the counters.
//
////////////////////////////////////////////////////////////////////////////////

int64_t Mm58167::TakeElapsed()
{
    int64_t   before    = m_lastMs;
    int64_t   time      = m_lastMs;
    int64_t   lastHost  = m_lastHostMs;
    int64_t   host      = 0;
    int64_t   elapsed   = 0;
    uint64_t  machineMs = 0;



    if (!m_machineTime)
    {
        m_lastMs = GetNow();
        return m_lastMs - before;
    }

    machineMs = m_machineTime();

    if (m_hasMachineMs && machineMs > m_machineMs)
    {
        time = std::max (time, std::min (time + (int64_t) (machineMs - m_machineMs), lastHost + kMostApartMs));
    }

    m_machineMs    = machineMs;
    m_hasMachineMs = true;

    host    = GetNow();
    elapsed = time - before;

    if (host < lastHost)
    {
        time -= lastHost - host;
    }
    else if (time < host - kMostApartMs)
    {
        elapsed += host - time;
        time     = host;
    }

    m_lastMs     = time;
    m_lastHostMs = host;

    return elapsed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetNow
//
//  The host's time. While the host input gate is closed, during a replay or
//  behind live, it is the time from the journal. With a journal attached, a
//  ClockTime entry is added when the time changes.
//
////////////////////////////////////////////////////////////////////////////////

int64_t Mm58167::GetNow()
{
    int64_t  now = 0;



    if (m_gate != nullptr && m_gate->IsHeld())
    {
        return m_sampledMs;
    }

    now = ReadSource();

    if (m_inputJournal != nullptr && now != m_sampledMs)
    {
        m_inputJournal->RecordObserved (m_inputJournal->GetCycle(), InputKind::ClockTime, 0, 0, (uint64_t) now);
    }

    m_sampledMs = now;

    return now;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadSource
//
//  The host's local time when there is no time source.
//
////////////////////////////////////////////////////////////////////////////////

int64_t Mm58167::ReadSource() const
{
    SYSTEMTIME      local = {};
    FILETIME        file  = {};
    ULARGE_INTEGER  value = {};



    if (m_source)
    {
        return m_source();
    }

    GetLocalTime (&local);
    SystemTimeToFileTime (&local, &file);

    value.LowPart  = file.dwLowDateTime;
    value.HighPart = file.dwHighDateTime;

    return ((int64_t) value.QuadPart - s_kUnixEpochFileTime) / s_kFileTimePerMs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetInputJournal
//
////////////////////////////////////////////////////////////////////////////////

void Mm58167::SetInputJournal (InputJournal * journal, HostInputGate * gate)
{
    m_inputJournal = journal;
    m_gate         = gate;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyInput
//
//  Replay: a sampled host time goes back as the time the counters run on.
//
////////////////////////////////////////////////////////////////////////////////

bool Mm58167::ApplyInput (const InputRecord & record)
{
    bool  isApplied = record.kind == InputKind::ClockTime;



    if (isApplied)
    {
        m_sampledMs = (int64_t) record.data;
    }

    return isApplied;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
//  The counters, and the time they were last advanced to. A load runs them
//  on from there by the time since, on the host's clock or the journal's.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Mm58167::SaveState (StateWriter & writer) const
{
    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteBytes (m_counters.data(), m_counters.size());
    writer.WriteBytes (m_latches.data(),  m_latches.size());
    writer.WriteByte  (m_interruptStatus);
    writer.WriteByte  (m_interruptControl);
    writer.WriteByte  (m_standby);
    writer.WriteBool  (m_status);
    writer.WriteUInt64 ((uint64_t) m_lastMs);
    writer.WriteUInt64 ((uint64_t) m_sampledMs);
    writer.WriteUInt64 ((uint64_t) m_lastHostMs);
    writer.WriteUInt64 (m_machineMs);
    writer.WriteBool   (m_hasMachineMs);

    return writer.EndSection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Mm58167::LoadState (StateReader & reader)
{
    HRESULT   hr        = S_OK;
    uint16_t  version   = 0;
    uint64_t  lastMs    = 0;
    uint64_t  sampledMs = 0;
    uint64_t  hostMs    = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadBytes (m_counters.data(), m_counters.size());
    reader.ReadBytes (m_latches.data(),  m_latches.size());
    reader.ReadByte  (m_interruptStatus);
    reader.ReadByte  (m_interruptControl);
    reader.ReadByte  (m_standby);
    reader.ReadBool  (m_status);

    // From version 2, the time the counters were last advanced to and the
    // last sampled host time, so a replay from a keyframe runs on the times
    // the recording did. Before it, the counters run on from the load.
    if (version >= s_kFirstWithTimes)
    {
        reader.ReadUInt64 (lastMs);
        reader.ReadUInt64 (sampledMs);
        m_lastMs    = (int64_t) lastMs;
        m_sampledMs = (int64_t) sampledMs;
    }
    else
    {
        m_lastMs = GetNow();
    }

    // From version 3, the host's and the machine's times the counters were
    // last advanced to.
    m_hasMachineMs = false;
    m_lastHostMs   = m_sampledMs;

    if (version >= s_kFirstWithMachine)
    {
        reader.ReadUInt64 (hostMs);
        m_lastHostMs = (int64_t) hostMs;
        reader.ReadUInt64 (m_machineMs);
        reader.ReadBool   (m_hasMachineMs);
    }

    hr = reader.EndSection();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Mm58167::GetDiagnostics
//
//  Each counter and latch as the BCD it holds, the time as text, the status
//  flag, and the interrupt status and control. Read through Peek, so the
//  status flag stays set.
//
////////////////////////////////////////////////////////////////////////////////

void Mm58167::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    using P = IDiagnosticsProvider;

    static constexpr std::array<const char *, kCounterCount>  kCounterNames = { "Thousandths", "Hundredths", "Seconds", "Minutes", "Hours", "Weekday", "Day", "Month" };
    static constexpr std::array<const char *, 8>              kIrqBits      = { "Month", "Week", "Day", "Hour", "Minute", "Second", "Tenth", "Compare" };
    constexpr int                                             kNibbleBits   = 4;
    constexpr Byte                                            kNibbleMask   = 0x0F;
    DiagnosticsGroup                                          counters      { "Counters", {} };
    DiagnosticsGroup                                          latches       { "Latches", {} };
    DiagnosticsGroup                                          interrupts    { "Interrupts", {} };
    Byte                                                      thousandths   = (Byte) (Peek (kThousandths) >> kNibbleBits);
    Byte                                                      hundredths    = Peek (kHundredths);
    std::string                                               time;



    for (int index = 0; index < kCounterCount; index++)
    {
        counters.rows.push_back (P::MakeHexRow (kCounterNames[(size_t) index], Peek ((Byte) index), P::kByteDigits));
        latches.rows.push_back  (P::MakeHexRow (std::format ("{} latch", kCounterNames[(size_t) index]), Peek ((Byte) (kFirstLatch + index)), P::kByteDigits));
    }

    time = std::format ("{:02X}:{:02X}:{:02X}.{:X}{:X}{:X}",
                        Peek (kHours), Peek (kMinutes), Peek (kSeconds),
                        hundredths >> kNibbleBits, hundredths & kNibbleMask, thousandths);

    counters.rows.push_back (P::MakeTextRow ("Time", time));
    counters.rows.push_back (P::MakeFlagRow ("Status", Peek (kStatus) != 0));

    interrupts.rows.push_back (P::MakeByteRow ("Interrupt status",  Peek (kInterruptStatus),  kIrqBits));
    interrupts.rows.push_back (P::MakeByteRow ("Interrupt control", Peek (kInterruptControl), kIrqBits));
    interrupts.rows.push_back (P::MakeFlagRow ("Interrupt output",  IsInterruptAsserted()));

    snapshot.groups.push_back (std::move (counters));
    snapshot.groups.push_back (std::move (latches));
    snapshot.groups.push_back (std::move (interrupts));
}
