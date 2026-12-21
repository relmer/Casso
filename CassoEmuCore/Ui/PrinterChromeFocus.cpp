#include "Pch.h"

#include "Ui/PrinterChromeFocus.h"

#include "Ui/PrinterFocusOrder.h"
#include "Ui/PrinterStatusBand.h"
#include "Ui/PrinterToolbar.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterChromeFocus::PrinterChromeFocus
//
////////////////////////////////////////////////////////////////////////////////

PrinterChromeFocus::PrinterChromeFocus (PrinterToolbar & toolbar, PrinterStatusBand & band, ZoomStepFn onZoomStep, ActionFn onZoomReset) :
    m_toolbar     (toolbar),
    m_band        (band),
    m_onZoomStep  (std::move (onZoomStep)),
    m_onZoomReset (std::move (onZoomReset)),
    m_stop        (PrinterFocusOrder::kNone)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterChromeFocus::GetStops
//
//  One flag per stop: each toolbar entry, then the zoom control, which can
//  always take focus.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<bool> PrinterChromeFocus::GetStops() const
{
    std::vector<bool>  stops;
    int                entryCount = m_toolbar.GetEntryCount();
    int                index      = 0;



    for (index = 0; index < entryCount; index++)
    {
        stops.push_back (m_toolbar.CanFocusEntry (index));
    }

    stops.push_back (true);

    return stops;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterChromeFocus::SetStop
//
////////////////////////////////////////////////////////////////////////////////

void PrinterChromeFocus::SetStop (int stop)
{
    int  entryCount = m_toolbar.GetEntryCount();



    m_stop = stop;
    m_toolbar.SetFocusIndex ((stop >= 0 && stop < entryCount) ? stop : -1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterChromeFocus::IsZoomFocused
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterChromeFocus::IsZoomFocused() const
{
    return m_stop >= 0 && m_stop == m_toolbar.GetEntryCount();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterChromeFocus::Clear
//
////////////////////////////////////////////////////////////////////////////////

void PrinterChromeFocus::Clear()
{
    SetStop (PrinterFocusOrder::kNone);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterChromeFocus::Refresh
//
//  Focus moves to the next stop when the focused entry becomes disabled.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterChromeFocus::Refresh()
{
    std::vector<bool>  stops  = GetStops();
    bool               isLost = m_stop >= 0 && m_stop < (int) stops.size() && !stops[(size_t) m_stop];



    if (isLost)
    {
        SetStop (PrinterFocusOrder::GetNext (stops, (int) stops.size(), m_stop, true, true));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterChromeFocus::OnKey
//
//  An entry's open popup takes every key. Otherwise Tab moves focus, and the
//  focused stop handles its keys.
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterChromeFocus::OnKey (const DxuiKeyEvent & ev)
{
    std::vector<bool>  stops     = GetStops();
    bool               isHandled = false;
    bool               isTab     = ev.vk == VK_TAB && !ev.ctrl && !ev.alt;
    bool               isDown    = ev.kind == DxuiKeyEventKind::Down;



    if (m_toolbar.IsPopupOpen())
    {
        isHandled = isDown && m_toolbar.HandleKey (ev.vk);
    }
    else if (isDown && isTab)
    {
        SetStop (PrinterFocusOrder::GetNext (stops, (int) stops.size(), m_stop, !ev.shift, true));
        isHandled = true;
    }
    else if (isDown && m_stop >= 0)
    {
        isHandled = HandleStopKey (ev);
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterChromeFocus::HandleStopKey
//
//  Left and Right along the toolbar stop at its ends; they do not run on to
//  the zoom control, which only Tab moves to.
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterChromeFocus::HandleStopKey (const DxuiKeyEvent & ev)
{
    std::vector<bool>  stops      = GetStops();
    int                entryCount = m_toolbar.GetEntryCount();
    bool               isZoom     = IsZoomFocused();
    bool               isActivate = ev.vk == VK_RETURN || ev.vk == VK_SPACE;
    bool               isRight    = ev.vk == VK_RIGHT;
    bool               isMove     = ev.vk == VK_LEFT || isRight;



    if (isZoom && isActivate)
    {
        m_onZoomReset();
    }
    else if (isZoom && isMove)
    {
        m_onZoomStep (isRight ? 1 : -1);
    }
    else if (!isZoom && isActivate)
    {
        m_toolbar.ActivateFocused();
    }
    else if (!isZoom && isMove)
    {
        SetStop (PrinterFocusOrder::GetNext (stops, entryCount, m_stop, isRight, false));
    }

    return isActivate || isMove;
}
