#include "Pch.h"

#include "Machines/Apple2/Common/HostClock.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Time constants
//
////////////////////////////////////////////////////////////////////////////////

static constexpr int      kEpochYear          = 2000;
static constexpr int64_t  kSecondsPerMinute   = 60;
static constexpr int64_t  kSecondsPerHour     = 3600;
static constexpr int64_t  kSecondsPerDay      = 86400;
static constexpr int      kMillisPerHundredth = 10;





////////////////////////////////////////////////////////////////////////////////
//
//  GetLocalHostTime
//
//  The host's local time. SYSTEMTIME counts weekdays from 0 for Sunday.
//
////////////////////////////////////////////////////////////////////////////////

HostTime HostClock::GetLocalHostTime()
{
    SYSTEMTIME  st     = {};
    HostTime    result;



    GetLocalTime (&st);

    result.year       = st.wYear;
    result.month      = st.wMonth;
    result.day        = st.wDay;
    result.dayOfWeek  = st.wDayOfWeek + 1;
    result.hour       = st.wHour;
    result.minute     = st.wMinute;
    result.second     = st.wSecond;
    result.hundredths = st.wMilliseconds / kMillisPerHundredth;

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToSeconds
//
//  Whole seconds from 2000-01-01 00:00:00 to `time`. The hundredths and the
//  day of week are ignored.
//
////////////////////////////////////////////////////////////////////////////////

int64_t HostClock::ToSeconds (const HostTime & time)
{
    std::chrono::year_month_day  date (std::chrono::year  (time.year),
                                       std::chrono::month (static_cast<unsigned> (time.month)),
                                       std::chrono::day   (static_cast<unsigned> (time.day)));
    std::chrono::year_month_day  epoch (std::chrono::year (kEpochYear), std::chrono::January, std::chrono::day (1));
    int64_t                      days = (std::chrono::sys_days (date) - std::chrono::sys_days (epoch)).count();



    return days * kSecondsPerDay
           + time.hour   * kSecondsPerHour
           + time.minute * kSecondsPerMinute
           + time.second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FromSeconds
//
//  The calendar time `seconds` after 2000-01-01 00:00:00, with the day of
//  week derived from the date. Seconds before the epoch are valid.
//
////////////////////////////////////////////////////////////////////////////////

HostTime HostClock::FromSeconds (int64_t seconds, int hundredths)
{
    int64_t                      days      = seconds / kSecondsPerDay;
    int64_t                      remainder = seconds % kSecondsPerDay;
    HostTime                     result;
    std::chrono::year_month_day  epoch (std::chrono::year (kEpochYear), std::chrono::January, std::chrono::day (1));
    std::chrono::sys_days        sysDays;
    std::chrono::year_month_day  date;



    if (remainder < 0)
    {
        remainder += kSecondsPerDay;
        days--;
    }

    sysDays = std::chrono::sys_days (epoch) + std::chrono::days (days);
    date    = std::chrono::year_month_day (sysDays);

    result.year       = static_cast<int> (date.year());
    result.month      = static_cast<int> (static_cast<unsigned> (date.month()));
    result.day        = static_cast<int> (static_cast<unsigned> (date.day()));
    result.dayOfWeek  = static_cast<int> (std::chrono::weekday (sysDays).c_encoding()) + 1;
    result.hour       = static_cast<int> (remainder / kSecondsPerHour);
    result.minute     = static_cast<int> ((remainder % kSecondsPerHour) / kSecondsPerMinute);
    result.second     = static_cast<int> (remainder % kSecondsPerMinute);
    result.hundredths = hundredths;

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Format
//
////////////////////////////////////////////////////////////////////////////////

std::string HostClock::Format (const HostTime & time)
{
    return std::format ("{:04}-{:02}-{:02} {:02}:{:02}:{:02}", time.year, time.month, time.day, time.hour, time.minute, time.second);
}
