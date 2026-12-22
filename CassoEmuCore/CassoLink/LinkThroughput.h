#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkThroughput
//
//  The bytes on a link's line each way over a span of time, and the line's
//  speed, 0 for a link with none, as over Ethernet.
//
////////////////////////////////////////////////////////////////////////////////

struct LinkThroughput
{
    static constexpr double  kBitsPerByte       = 10.0;   // a start bit, 8 data bits and a stop bit
    static constexpr double  kBytesPerKilobyte  = 1024.0;
    static constexpr double  kMsPerSecond       = 1000.0;
    static constexpr double  kPercent           = 100.0;

    uint64_t  sentBytes     = 0;   // to the Apple
    uint64_t  receivedBytes = 0;   // from the Apple
    uint64_t  elapsedMs     = 0;
    DWORD     baud          = 0;

    //  KB/s each way, 0 when no time has passed.
    double                 GetSentRate     () const { return GetRate (sentBytes); }
    double                 GetReceivedRate () const { return GetRate (receivedBytes); }

    //  The time the line needs for the bytes over the elapsed time, 1.0 for a
    //  line in use throughout. Over 1.0 is an emulated Apple that runs faster
    //  than real time.
    std::optional<double>  GetLineBusy     () const;

    //  The figures as text for the session's log.
    std::string            Describe        () const;

private:
    double  GetRate (uint64_t bytes) const;
};