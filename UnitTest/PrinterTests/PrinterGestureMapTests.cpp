#include "Pch.h"

#include "Ui/PrinterGestureMap.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterGestureMapTests
//
//  The printer window's pointer gestures, for the 3D printer and for the
//  flat paper.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PrinterGestureMapTests)
{
public:

    static PrinterGestureInput  MakeWheel (bool is3D, bool ctrl, bool shift)
    {
        PrinterGestureInput  in;



        in.isWheel = true;
        in.is3D    = is3D;
        in.ctrl    = ctrl;
        in.shift   = shift;

        return in;
    }


    static PrinterGestureInput  MakeLeftPress (bool is3D, bool onPaper, bool onCompass, bool ctrl)
    {
        PrinterGestureInput  in;



        in.isDown    = true;
        in.isLeft    = true;
        in.is3D      = is3D;
        in.onPaper   = onPaper;
        in.onCompass = onCompass;
        in.ctrl      = ctrl;

        return in;
    }


    static bool  IsGesture (PrinterGesture expected, const PrinterGestureInput & in)
    {
        return PrinterGestureMap::GetGesture (in) == expected;
    }


    TEST_METHOD (Wheel_ScrollsThePaperInBothViews)
    {
        Assert::IsTrue (IsGesture (PrinterGesture::ScrollPaper, MakeWheel (true,  false, false)));
        Assert::IsTrue (IsGesture (PrinterGesture::ScrollPaper, MakeWheel (false, false, false)));
    }


    TEST_METHOD (CtrlWheel_ZoomsInBothViews)
    {
        Assert::IsTrue (IsGesture (PrinterGesture::Zoom, MakeWheel (true,  true, false)));
        Assert::IsTrue (IsGesture (PrinterGesture::Zoom, MakeWheel (false, true, false)));
    }


    TEST_METHOD (ShiftWheel_TurnsTheCameraOnlyIn3D)
    {
        Assert::IsTrue (IsGesture (PrinterGesture::OrbitByNotch, MakeWheel (true,  false, true)));
        Assert::IsTrue (IsGesture (PrinterGesture::ScrollPaper,  MakeWheel (false, false, true)));
    }


    TEST_METHOD (LeftPressOnPaper_In3D_ArmsAnOrbit)
    {
        Assert::IsTrue (IsGesture (PrinterGesture::BeginOrbitDrag, MakeLeftPress (true, true, false, false)));
    }


    TEST_METHOD (ShiftLeftPressOnPaper_In3D_ArmsAnOrbit)
    {
        PrinterGestureInput  in = MakeLeftPress (true, true, false, false);



        in.shift = true;

        Assert::IsTrue (IsGesture (PrinterGesture::BeginOrbitDrag, in));
    }


    TEST_METHOD (CtrlLeftPressOnPaper_In3D_FramesTheZoomedView)
    {
        Assert::IsTrue (IsGesture (PrinterGesture::BeginFramingDrag, MakeLeftPress (true, true, false, true)));
    }


    TEST_METHOD (LeftPressOnFlatPaper_Scrolls)
    {
        Assert::IsTrue (IsGesture (PrinterGesture::BeginScrollDrag, MakeLeftPress (false, true, false, false)));
        Assert::IsTrue (IsGesture (PrinterGesture::BeginScrollDrag, MakeLeftPress (false, true, false, true)));
    }


    TEST_METHOD (LeftPressOnCompass_IsTheCompassOnlyIn3D)
    {
        Assert::IsTrue (IsGesture (PrinterGesture::Compass,         MakeLeftPress (true,  true, true, false)));
        Assert::IsTrue (IsGesture (PrinterGesture::BeginScrollDrag, MakeLeftPress (false, true, true, false)));
    }


    TEST_METHOD (PressOffThePaper_IsNotAGesture)
    {
        Assert::IsTrue (IsGesture (PrinterGesture::None, MakeLeftPress (true,  false, false, false)));
        Assert::IsTrue (IsGesture (PrinterGesture::None, MakeLeftPress (false, false, false, false)));
    }


    TEST_METHOD (RightPressOnPaper_IsNotAGesture)
    {
        PrinterGestureInput  in = MakeLeftPress (true, true, false, false);



        in.isLeft = false;

        Assert::IsTrue (IsGesture (PrinterGesture::None, in));
    }
};
