#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/IDriveTestPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestZone
//
//  The parts of the drive test window the keyboard is in, in the order Tab
//  visits them: the tree, the Back button of a test, the Tour button, the
//  Export report button, and the visible page.
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveTestZone : Byte
{
    Tree,
    Back,
    Tour,
    Export,
    Page
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWalk
//
//  Where Tab and Shift+Tab move the keyboard in the drive test window. The
//  walk is circular. A zone that is not there is left out: Back is there
//  while a test is open, Tour is there when the window has it, Export is there while it is enabled, and the page is
//  there when it has a control to focus. The tree is always there, so the
//  keyboard is always in a zone that has a control.
//
//  While the keyboard is in the page, the page moves it from control to
//  control, and the walk moves on past the page's first or last control.
//  Entering the page puts the focus on its first control, or its last when
//  going back.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestWalk
{
public:
    struct Parts
    {
        bool              hasBack   = false;
        bool              hasExport = false;
        IDriveTestPane  * page      = nullptr;
        bool              hasTour   = false;
    };

    //  The zone the keyboard is in after the key, which is Tab or Shift+Tab.
    //  The page has the focus on a control when it is the zone returned.
    static DriveTestZone  Move (DriveTestZone from, const DxuiKeyEvent & ev, const Parts & parts);

private:
    static constexpr int  kZoneCount = 5;

    static DriveTestZone  GetNext   (DriveTestZone from, bool isBackward, const Parts & parts);
    static bool           IsPresent (DriveTestZone zone, const Parts & parts);
    static bool           TryEnter  (IDriveTestPane & page, bool isForward);
};





