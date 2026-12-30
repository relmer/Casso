#include "Pch.h"

#include "Shell/Input/ChromeFocusOrder.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ChromeFocusOrder::ChromeFocusOrder
//
////////////////////////////////////////////////////////////////////////////////

ChromeFocusOrder::ChromeFocusOrder (int toolbarCount, int statusCount, const std::vector<int> & driveBarCounts) :
    m_toolbarCount (toolbarCount),
    m_statusCount  (statusCount)
{
    for (int c = 0; c < (int) driveBarCounts.size(); c++)
    {
        for (int entry = 0; entry < driveBarCounts[(size_t) c]; entry++)
        {
            m_driveBarStops.push_back ({ c, entry, false });

            if (entry == 0 && driveBarCounts[(size_t) c] > 1)
            {
                m_driveBarStops.push_back ({ c, -1, true });
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChromeFocusOrder::GetDriveBarStop
//
////////////////////////////////////////////////////////////////////////////////

DriveBarFan::Stop ChromeFocusOrder::GetDriveBarStop (int stop) const
{
    int  index = GetIndex (stop, GetDriveStop (kDriveCount), (int) m_driveBarStops.size());



    return (index >= 0) ? m_driveBarStops[(size_t) index] : DriveBarFan::Stop();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChromeFocusOrder::FindDriveBarStop
//
////////////////////////////////////////////////////////////////////////////////

int ChromeFocusOrder::FindDriveBarStop (const DriveBarFan::Stop & stop) const
{
    auto  it = std::find (m_driveBarStops.begin(), m_driveBarStops.end(), stop);



    return (it != m_driveBarStops.end()) ? GetDriveStop (kDriveCount) + (int) (it - m_driveBarStops.begin()) : kNone;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChromeFocusOrder::GetStopAbove
//
////////////////////////////////////////////////////////////////////////////////

int ChromeFocusOrder::GetStopAbove (int stop) const
{
    DriveBarFan::Stop  from  = GetDriveBarStop (stop);
    int                entry = from.isArrow ? 1 : from.entry + 1;
    int                above = from.IsValid() ? FindDriveBarStop ({ from.driveClass, entry, false }) : kNone;



    return (above != kNone) ? above : stop;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChromeFocusOrder::GetStopBelow
//
////////////////////////////////////////////////////////////////////////////////

int ChromeFocusOrder::GetStopBelow (int stop) const
{
    DriveBarFan::Stop  from  = GetDriveBarStop (stop);
    int                below = (from.IsValid() && from.entry > 0) ? FindDriveBarStop ({ from.driveClass, from.entry - 1, false }) : kNone;



    return (below != kNone) ? below : stop;
}
