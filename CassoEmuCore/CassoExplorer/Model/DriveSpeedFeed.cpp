#include "Pch.h"

#include "CassoExplorer/Model/DriveSpeedFeed.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedFeed::AddReading
//
////////////////////////////////////////////////////////////////////////////////

void DriveSpeedFeed::AddReading (int64_t timeMs, double rpm)
{
    std::lock_guard<std::mutex>  lock (m_lock);



    m_readings.push_back (SpeedReading { timeMs, rpm });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedFeed::Finish
//
////////////////////////////////////////////////////////////////////////////////

void DriveSpeedFeed::Finish (HRESULT hr, const CassoLinkStatus & status)
{
    std::lock_guard<std::mutex>  lock (m_lock);



    m_hr         = hr;
    m_status     = status;
    m_isFinished = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedFeed::TakeReadings
//
////////////////////////////////////////////////////////////////////////////////

std::vector<SpeedReading> DriveSpeedFeed::TakeReadings()
{
    std::lock_guard<std::mutex>  lock (m_lock);



    return std::exchange (m_readings, {});
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSpeedFeed::TryTakeEnd
//
//  False while readings remain, so every reading of a run is taken before
//  its end.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveSpeedFeed::TryTakeEnd (HRESULT & outHr, CassoLinkStatus & outStatus)
{
    std::lock_guard<std::mutex>  lock (m_lock);
    bool                         isEnd = m_isFinished && m_readings.empty();



    if (isEnd)
    {
        outHr        = m_hr;
        outStatus    = m_status;
        m_isFinished = false;
    }

    return isEnd;
}





