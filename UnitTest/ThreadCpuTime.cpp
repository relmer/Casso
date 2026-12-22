#include "Pch.h"

#include "ThreadCpuTime.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ThreadCpuTime::GetMs
//
//  Windows counts the times in clock ticks of about 16 ms, so a difference
//  between two readings can be off by a tick, or by two or three when other
//  threads interrupt this one often.
//
////////////////////////////////////////////////////////////////////////////////

double ThreadCpuTime::GetMs()
{
    constexpr double  kUnitsPerMs = 10000.0;
    FILETIME          created     = {};
    FILETIME          exited      = {};
    FILETIME          kernel      = {};
    FILETIME          user        = {};
    ULARGE_INTEGER    total       = {};
    BOOL              isRead      = FALSE;



    isRead = GetThreadTimes (GetCurrentThread(), &created, &exited, &kernel, &user);
    Assert::IsTrue (isRead != FALSE, L"GetThreadTimes failed");

    total.LowPart   = user.dwLowDateTime;
    total.HighPart  = user.dwHighDateTime;
    total.QuadPart += ((ULONGLONG) kernel.dwHighDateTime << 32) | kernel.dwLowDateTime;

    return (double) total.QuadPart / kUnitsPerMs;
}
