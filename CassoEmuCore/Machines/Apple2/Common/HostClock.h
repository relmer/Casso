#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HostTime
//
//  A calendar time. dayOfWeek is 1 for Sunday through 7 for Saturday.
//
////////////////////////////////////////////////////////////////////////////////

struct HostTime
{
    int  year       = 2000;
    int  month      = 1;
    int  day        = 1;
    int  dayOfWeek  = 7;
    int  hour       = 0;
    int  minute     = 0;
    int  second     = 0;
    int  hundredths = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  HostClock
//
//  The host's local time, and conversion between a HostTime and seconds since
//  2000-01-01 00:00:00.
//
////////////////////////////////////////////////////////////////////////////////

class HostClock
{
public:
    static HostTime  GetLocalHostTime();
    static int64_t   ToSeconds       (const HostTime & time);
    static HostTime  FromSeconds     (int64_t seconds, int hundredths);

    //  2026-12-26 12:34:56.
    static std::string  Format       (const HostTime & time);
};
