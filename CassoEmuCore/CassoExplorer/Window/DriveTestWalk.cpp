#include "Pch.h"

#include "CassoExplorer/Window/DriveTestWalk.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWalk::Move
//
//  A page that has no control to focus is passed over, in the direction of the
//  key.
//
////////////////////////////////////////////////////////////////////////////////

DriveTestZone DriveTestWalk::Move (DriveTestZone from, const DxuiKeyEvent & ev, const Parts & parts)
{
    DriveTestZone  zone     = from;
    bool           isInPage = from == DriveTestZone::Page && parts.page != nullptr;
    bool           isDone   = isInPage && parts.page->HandleTabKey (ev);



    for (int step = 0; !isDone && step < kZoneCount; step++)
    {
        zone   = GetNext (zone, ev.shift, parts);
        isDone = zone != DriveTestZone::Page || (parts.page != nullptr && TryEnter (*parts.page, !ev.shift));
    }

    return zone;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWalk::GetNext
//
//  The next zone that is there, after `from` or before it, wrapping.
//
////////////////////////////////////////////////////////////////////////////////

DriveTestZone DriveTestWalk::GetNext (DriveTestZone from, bool isBackward, const Parts & parts)
{
    int            step = isBackward ? kZoneCount - 1 : 1;
    int            at   = ((int) from + step) % kZoneCount;
    DriveTestZone  next = (DriveTestZone) at;



    for (int attempt = 0; attempt < kZoneCount && !IsPresent (next, parts); attempt++)
    {
        at   = (at + step) % kZoneCount;
        next = (DriveTestZone) at;
    }

    return next;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWalk::IsPresent
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestWalk::IsPresent (DriveTestZone zone, const Parts & parts)
{
    bool  isPresent = true;



    switch (zone)
    {
        case DriveTestZone::Tree:   isPresent = true;                    break;
        case DriveTestZone::Back:   isPresent = parts.hasBack;           break;
        case DriveTestZone::Tour:   isPresent = parts.hasTour;           break;
        case DriveTestZone::Export: isPresent = parts.hasExport;         break;
        case DriveTestZone::Page:   isPresent = parts.page != nullptr;   break;
    }

    return isPresent;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWalk::TryEnter
//
//  False when the page has no control to focus.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestWalk::TryEnter (IDriveTestPane & page, bool isForward)
{
    page.ClearFocus();
    page.HandleFocusEntered (isForward);

    return page.GetFocusedControl() != nullptr;
}





