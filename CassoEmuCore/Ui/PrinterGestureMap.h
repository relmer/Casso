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
//  Shift+slide turns it, and Ctrl+drag moves the view. The wheel and
//  a two-finger slide scroll the paper back through earlier pages in either
//  view, and Ctrl+wheel zooms. On the flat paper a drag scrolls it.
//
////////////////////////////////////////////////////////////////////////////////

class PrinterGestureMap
{
public:
    // The part of the printer, or of the view when that is smaller, that is
    // on screen at a pan limit.
    static constexpr float  kPanVisible = 0.25f;

    static PrinterGesture  GetGesture  (const PrinterGestureInput & in);

    // How far the flat paper may pan sideways at this zoom, 0 = not at all
    // and 1 = an edge centered: (1 - 1/zoom).
    static float           GetPanRange (float zoom);

    // The camera offsets, along one screen axis, at which kPanVisible of the
    // printer is on screen. The printer spans extentLo..extentHi about the
    // camera's resting target and the view covers halfView either side of
    // the camera.
    static void            GetPanLimit (float extentLo, float extentHi, float halfView, float & lo, float & hi);
};
