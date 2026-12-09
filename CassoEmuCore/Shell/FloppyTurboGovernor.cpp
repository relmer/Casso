#include "Pch.h"

#include "Shell/FloppyTurboGovernor.h"

#include "Devices/Floppy35/Sony35Drive.h"
#include "Machines/Apple2/Common/Disk2Controller.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FloppyTurboGovernor::Observe
//
//  Stores the cycle of the latest slice in which the guest moved data through
//  a floppy.
//
////////////////////////////////////////////////////////////////////////////////

void FloppyTurboGovernor::Observe (
    bool      hadActivity,
    uint64_t  nowCycle)
{
    if (hadActivity)
    {
        m_hasActivity       = true;
        m_lastActivityCycle = nowCycle;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloppyTurboGovernor::ShouldRunAtMaximum
//
//  True while fast floppies are enabled and the last data access is no more
//  than a tenth of a second of emulated time old.
//
////////////////////////////////////////////////////////////////////////////////

bool FloppyTurboGovernor::ShouldRunAtMaximum (
    bool      isEnabled,
    uint64_t  nowCycle,
    double    cpuClockHz) const
{
    uint64_t  window   = (uint64_t) (cpuClockHz * kAccessWindowSeconds);
    bool      isAfter  = m_hasActivity && nowCycle >= m_lastActivityCycle;
    bool      isRecent = isAfter && nowCycle - m_lastActivityCycle <= window;



    return isEnabled && isRecent;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FloppyTurboGovernor::ConsumeActivity
//
//  Every device is checked, not only up to the first with activity, so every
//  flag is clear before the next slice.
//
////////////////////////////////////////////////////////////////////////////////

bool FloppyTurboGovernor::ConsumeActivity (
    std::span<Disk2Controller * const>  controllers,
    std::span<Sony35Drive * const>      drives)
{
    bool  hadActivity = false;



    for (Disk2Controller * controller : controllers)
    {
        hadActivity = controller->ConsumeDataActivity() || hadActivity;
    }

    for (Sony35Drive * drive : drives)
    {
        hadActivity = drive->ConsumeDataActivity() || hadActivity;
    }

    return hadActivity;
}
