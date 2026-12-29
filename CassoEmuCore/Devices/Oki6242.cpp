#include "Pch.h"

#include "Devices/Oki6242.h"





//  The bits that each time register has. The others read 0.
static constexpr Byte  s_kRegisterBits[Oki6242::kTimeRegisterCount] = { 0xF, 0x7, 0xF, 0x7, 0xF, 0x7, 0xF, 0x3, 0xF, 0x1, 0xF, 0xF, 0x7 };

static constexpr int   s_kBase             = 10;
static constexpr int   s_kDaysPerWeek      = 7;
static constexpr int   s_kHoursPerHalfDay  = 12;
static constexpr int   s_kMonthsPerYear    = 12;
static constexpr int   s_kYearsPerCentury  = 100;
static constexpr int   s_kSecondsPerMinute = 60;





////////////////////////////////////////////////////////////////////////////////
//
//  Oki6242::Oki6242
//
////////////////////////////////////////////////////////////////////////////////

Oki6242::Oki6242 (TimeSource timeSource)
    : m_timeSource (std::move (timeSource))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Oki6242::Read
//
////////////////////////////////////////////////////////////////////////////////

Byte Oki6242::Read (int reg)
{
    Byte  value = 0;



    m_writeCount = 0;

    if (reg < kTimeRegisterCount)
    {
        value = (IsFrozen() ? m_frozen : Encode (GetTime()))[(size_t) reg];
    }
    else if (reg == kControlD)
    {
        value = m_isHeld ? kHold : 0;
    }
    else if (reg == kControlE)
    {
        value = m_controlE;
    }
    else
    {
        value = m_controlF;
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Oki6242::Write
//
////////////////////////////////////////////////////////////////////////////////

void Oki6242::Write (int reg, Byte value)
{
    m_writeCount = (reg == m_writeReg) ? m_writeCount + 1 : 1;
    m_writeReg   = reg;

    if (m_writeCount == kWritesToStore)
    {
        m_writeCount = 0;
        Store (reg, value & kNibble);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Oki6242::PowerCycle
//
////////////////////////////////////////////////////////////////////////////////

void Oki6242::PowerCycle()
{
    m_writeCount = 0;

    StoreControlD (0);
    StoreControlF ((Byte) (m_controlF & ~kRest));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Oki6242::Store
//
////////////////////////////////////////////////////////////////////////////////

void Oki6242::Store (int reg, Byte value)
{
    bool  wasFrozen = IsFrozen();
    Byte  bits      = 0;



    if (reg < kTimeRegisterCount)
    {
        bits = s_kRegisterBits[reg];

        // The PM bit is 0 in 24-hour mode.
        if (reg == kHourTens && (m_controlF & k24Hour) != 0)
        {
            bits &= ~kPm;
        }

        Freeze();
        m_frozen[(size_t) reg] = value & bits;
        m_isTimeSet            = true;

        if (!wasFrozen)
        {
            Unfreeze();
        }
    }
    else if (reg == kControlD)
    {
        StoreControlD (value);
    }
    else if (reg == kControlE)
    {
        m_controlE = value;
    }
    else
    {
        StoreControlF (value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Oki6242::StoreControlD
//
////////////////////////////////////////////////////////////////////////////////

void Oki6242::StoreControlD (Byte value)
{
    Freeze();

    if ((value & kAdjust) != 0)
    {
        Adjust();
    }

    m_isHeld = (value & kHold) != 0;

    Unfreeze();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Oki6242::StoreControlF
//
//  The 24-hour bit changes only while REST is set, before or by this write,
//  and the hour registers change with it. The chip doesn't count seconds
//  while STOP or REST is set, so the clock continues from the time it was
//  stopped at.
//
////////////////////////////////////////////////////////////////////////////////

void Oki6242::StoreControlF (Byte value)
{
    HostTime  time;



    Freeze();

    if (((value | m_controlF) & kRest) == 0)
    {
        value = (Byte) ((value & ~k24Hour) | (m_controlF & k24Hour));
    }

    if (((value ^ m_controlF) & k24Hour) != 0)
    {
        time       = Decode (m_frozen);
        m_controlF = value;
        m_frozen   = Encode (time);
    }
    else
    {
        m_controlF = value;
    }

    m_isTimeSet = m_isTimeSet || (value & (kRest | kStop)) != 0;

    Unfreeze();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Oki6242::Adjust
//
//  Sets the seconds to 0, and adds a minute when they were 30 or more.
//
////////////////////////////////////////////////////////////////////////////////

void Oki6242::Adjust()
{
    HostTime  time      = Decode (m_frozen);
    int       roundedUp = (time.second >= s_kSecondsPerMinute / 2) ? s_kSecondsPerMinute : 0;



    m_frozen    = Encode (AddSeconds (time, roundedUp - time.second));
    m_isTimeSet = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Oki6242::Freeze
//
//  Copies the time into the registers, unless they are frozen already.
//
////////////////////////////////////////////////////////////////////////////////

void Oki6242::Freeze()
{
    if (!IsFrozen())
    {
        m_frozen    = Encode (GetTime());
        m_isTimeSet = false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Oki6242::Unfreeze
//
//  Continues the clock from the registers if a program set them, unless
//  HOLD, STOP, or REST is set.
//
////////////////////////////////////////////////////////////////////////////////

void Oki6242::Unfreeze()
{
    if (!IsFrozen() && m_isTimeSet)
    {
        SetTime (m_frozen);
        m_isTimeSet = false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Oki6242::GetTime
//
////////////////////////////////////////////////////////////////////////////////

HostTime Oki6242::GetTime() const
{
    HostTime  time = HostClock::FromSeconds (HostClock::ToSeconds (m_timeSource()) + m_offsetSeconds, 0);



    time.dayOfWeek = (time.dayOfWeek - 1 + m_weekdayOffset) % s_kDaysPerWeek + 1;

    return time;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Oki6242::AddSeconds
//
//  The weekday changes by the number of days that the date does, whether or
//  not it is the date's weekday.
//
////////////////////////////////////////////////////////////////////////////////

HostTime Oki6242::AddSeconds (const HostTime & time, int64_t seconds) const
{
    HostTime  before = HostClock::FromSeconds (HostClock::ToSeconds (time), 0);
    HostTime  after  = HostClock::FromSeconds (HostClock::ToSeconds (time) + seconds, 0);



    after.dayOfWeek = (time.dayOfWeek - 1 + after.dayOfWeek - before.dayOfWeek + s_kDaysPerWeek) % s_kDaysPerWeek + 1;

    return after;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Oki6242::SetTime
//
//  The chip counts the weekday separately from the date, so a program can set
//  any weekday.
//
////////////////////////////////////////////////////////////////////////////////

void Oki6242::SetTime (const Registers & registers)
{
    int64_t   seconds = HostClock::ToSeconds (Decode (registers));
    HostTime  time    = HostClock::FromSeconds (seconds, 0);



    m_offsetSeconds = seconds - HostClock::ToSeconds (m_timeSource());
    m_weekdayOffset = (registers[kWeekday] - (time.dayOfWeek - 1) + s_kDaysPerWeek) % s_kDaysPerWeek;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Oki6242::Encode
//
////////////////////////////////////////////////////////////////////////////////

Oki6242::Registers Oki6242::Encode (const HostTime & time) const
{
    Registers  registers = {};
    bool       is24Hour  = (m_controlF & k24Hour) != 0;
    int        hour      = time.hour;
    auto       put       = [&registers] (Register reg, int value)
    {
        registers[reg]     = (Byte) (value % s_kBase);
        registers[reg + 1] = (Byte) (value / s_kBase);
    };



    if (!is24Hour)
    {
        hour = (hour % s_kHoursPerHalfDay == 0) ? s_kHoursPerHalfDay : hour % s_kHoursPerHalfDay;
    }

    put (kSeconds, time.second);
    put (kMinutes, time.minute);
    put (kHours,   hour);
    put (kDay,     time.day);
    put (kMonth,   time.month);
    put (kYear,    time.year % s_kYearsPerCentury);

    if (!is24Hour && time.hour >= s_kHoursPerHalfDay)
    {
        registers[kHourTens] |= kPm;
    }

    registers[kWeekday] = (Byte) (time.dayOfWeek - 1);

    return registers;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Oki6242::Decode
//
//  A day that its month doesn't have is valid for HostClock. A month outside
//  1 to 12 is not.
//
////////////////////////////////////////////////////////////////////////////////

HostTime Oki6242::Decode (const Registers & registers) const
{
    auto      get  = [&registers] (Register reg) { return registers[reg] + s_kBase * registers[reg + 1]; };
    HostTime  time;
    bool      isPm = (registers[kHourTens] & kPm) != 0;



    time.second    = get (kSeconds);
    time.minute    = get (kMinutes);
    time.day       = get (kDay);
    time.month     = std::clamp (get (kMonth), 1, s_kMonthsPerYear);
    time.year      = kYearBase + get (kYear);
    time.hour      = registers[kHours] + s_kBase * (registers[kHourTens] & ~kPm);
    time.dayOfWeek = registers[kWeekday] + 1;

    if ((m_controlF & k24Hour) == 0)
    {
        time.hour = time.hour % s_kHoursPerHalfDay + (isPm ? s_kHoursPerHalfDay : 0);
    }

    return time;
}
