#include "Pch.h"

#include "Ui/Debugger/Panes/DoublePress.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DoublePress::Press
//
////////////////////////////////////////////////////////////////////////////////

bool DoublePress::Press (const DxuiMouseEvent & ev)
{
    const DxuiSystemSettings  & settings = DxuiSystemSettings::Instance();
    ULONGLONG                   now      = GetTickCount64();
    SIZE                        reach    = settings.GetDoubleClickSizePx();
    bool                        isDouble = m_last.has_value() && now - m_last->time <= (ULONGLONG) settings.GetDoubleClickMs() &&
                                           std::abs (ev.positionDip.x - m_last->at.x) <= reach.cx && std::abs (ev.positionDip.y - m_last->at.y) <= reach.cy;



    m_last.reset();

    if (!isDouble)
    {
        m_last = Last { now, ev.positionDip };
    }

    return isDouble;
}
