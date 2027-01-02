#include "Pch.h"

#include "CassoLink/LinkThroughput.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkThroughput::GetRate
//
////////////////////////////////////////////////////////////////////////////////

double LinkThroughput::GetRate (uint64_t bytes) const
{
    if (elapsedMs == 0)
    {
        return 0.0;
    }

    return ((double) bytes / kBytesPerKilobyte) / ((double) elapsedMs / kMsPerSecond);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkThroughput::GetLineBusy
//
//  The bytes each way are added together, since the protocol sends one way at
//  a time.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<double> LinkThroughput::GetLineBusy() const
{
    double  lineMs = 0.0;



    if (baud == 0 || elapsedMs == 0)
    {
        return std::nullopt;
    }

    lineMs = (double) (sentBytes + receivedBytes) * kBitsPerByte * kMsPerSecond / (double) baud;
    return lineMs / (double) elapsedMs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkThroughput::Describe
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkThroughput::Describe() const
{
    std::optional<double>  busy = GetLineBusy();
    std::string            text;



    text = std::format ("{} bytes to the computer ({:.2f} KB/s), {} bytes from it ({:.2f} KB/s), {:.3f} s",
                        sentBytes, GetSentRate(), receivedBytes, GetReceivedRate(), (double) elapsedMs / kMsPerSecond);

    if (busy.has_value())
    {
        text += std::format (", line busy {:.1f}% at {} baud", *busy * kPercent, baud);
    }

    return text;
}