#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterGesture
//
//  What a pointer event over the printer window's paper area does.
//
////////////////////////////////////////////////////////////////////////////////

enum class PrinterGesture
{
    None,               // not the paper area's: the toolbar or the window gets it
    Compass,            // the compass arrows and orb
    Zoom,               // Ctrl+wheel and a touchpad pinch, toward the pointer
    ScrollPaper,        // wheel and two-finger slide: the paper scrolls
    OrbitByNotch,       // Shift+wheel and Shift+slide: the camera turns
    BeginOrbitDrag,     // a press that turns the camera once it travels
    BeginFramingDrag,   // a press that moves the zoomed view
    BeginScrollDrag,    // a press that scrolls the flat paper
};





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterGestureInput
//
//  The facts about one pointer event the mapping depends on.
//
////////////////////////////////////////////////////////////////////////////////

struct PrinterGestureInput
{
    bool  isWheel   = false;
    bool  isDown    = false;
    bool  isLeft    = false;
    bool  ctrl      = false;
    bool  shift     = false;
    bool  onCompass = false;
    bool  onPaper   = false;
    bool  is3D      = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterGestureMap
//
//  The printer window's gestures, matching the desk scene's while the 3D
//  printer is visible: a left drag, with or without Shift, turns the camera,
//  Shift+slide turns it, and Ctrl+drag moves the zoomed view. The wheel and
//  a two-finger slide scroll the paper back through earlier pages in either
//  view, and Ctrl+wheel zooms. On the flat paper a drag scrolls it.
//
////////////////////////////////////////////////////////////////////////////////

class PrinterGestureMap
{
public:
    static PrinterGesture  GetGesture (const PrinterGestureInput & in);
};
