#include "Pch.h"

#include "Ui/PrinterGestureMap.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterGestureMap::GetGesture
//
//  The compass is tested first, since it sits over the paper. A wheel over
//  the compass is the paper's, like a wheel anywhere else in the window.
//
////////////////////////////////////////////////////////////////////////////////

PrinterGesture PrinterGestureMap::GetGesture (const PrinterGestureInput & in)
{
    PrinterGesture  gesture = PrinterGesture::None;



    if (in.isWheel)
    {
        if (in.ctrl)
        {
            gesture = PrinterGesture::Zoom;
        }
        else if (in.shift && in.is3D)
        {
            gesture = PrinterGesture::OrbitByNotch;
        }
        else
        {
            gesture = PrinterGesture::ScrollPaper;
        }
    }
    else if (in.isDown && in.is3D && in.onCompass && in.isLeft)
    {
        gesture = PrinterGesture::Compass;
    }
    else if (in.isDown && in.onPaper && !in.is3D && in.isLeft)
    {
        gesture = PrinterGesture::BeginScrollDrag;
    }
    else if (in.isDown && in.onPaper && in.is3D && in.isLeft && in.ctrl)
    {
        gesture = PrinterGesture::BeginFramingDrag;
    }
    else if (in.isDown && in.onPaper && in.is3D && in.isLeft)
    {
        gesture = PrinterGesture::BeginOrbitDrag;
    }

    return gesture;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterGestureMap::GetPanRange
//
////////////////////////////////////////////////////////////////////////////////

float PrinterGestureMap::GetPanRange (float zoom)
{
    return 1.0f - 1.0f / (std::max) (zoom, 1.0f);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterGestureMap::GetPanLimit
//
////////////////////////////////////////////////////////////////////////////////

void PrinterGestureMap::GetPanLimit (float extentLo, float extentHi, float halfView, float & lo, float & hi)
{
    float  part = kPanVisible * (std::min) (extentHi - extentLo, 2.0f * halfView);



    lo = extentLo - halfView + part;
    hi = extentHi + halfView - part;
}
