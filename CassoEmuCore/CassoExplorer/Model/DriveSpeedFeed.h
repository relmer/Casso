#pragma once

#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedFeed
//
//  A speed test's readings and its end, added on the link's thread and taken
//  on the window's. Each is taken once.
//
////////////////////////////////////////////////////////////////////////////////

class DriveSpeedFeed
{
public:
    void  AddReading (int64_t timeMs, double rpm);
    void  Finish     (HRESULT hr, const CassoLinkStatus & status);

    //  The readings added since the last take, oldest first.
    std::vector<SpeedReading>  TakeReadings();

    //  True once, after Finish and once the readings are taken, with its result and Status.
    bool  TryTakeEnd (HRESULT & outHr, CassoLinkStatus & outStatus);

private:
    mutable std::mutex         m_lock;
    std::vector<SpeedReading>  m_readings;
    CassoLinkStatus            m_status;
    HRESULT                    m_hr         = S_OK;
    bool                       m_isFinished = false;
};
