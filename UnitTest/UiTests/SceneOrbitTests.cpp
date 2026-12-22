#include "Pch.h"

#include "Ui/Scene/SceneOrbit.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SceneOrbitTests
//
//  The orbit math the desk scene and the printer window share: yaw wraps,
//  pitch clamps, the drag rate comes from the viewport's width, and the
//  orbited eye stays at its distance and in its elevation range.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SceneOrbitTests)
{
public:

    static constexpr float  kTolerance = 1e-4f;
    static constexpr float  kPi        = std::numbers::pi_v<float>;


    static float  GetDistance (const float a[3], const float b[3])
    {
        float  dx = a[0] - b[0];
        float  dy = a[1] - b[1];
        float  dz = a[2] - b[2];



        return std::sqrt (dx * dx + dy * dy + dz * dz);
    }


    TEST_METHOD (AddYaw_WrapsPastPiToTheNegativeSide)
    {
        float  yaw = SceneOrbit::AddYaw (kPi - 0.1f, 0.3f);



        Assert::AreEqual (-kPi + 0.2f, yaw, kTolerance);
    }


    TEST_METHOD (AddYaw_WrapsPastMinusPiToThePositiveSide)
    {
        float  yaw = SceneOrbit::AddYaw (-kPi + 0.1f, -0.3f);



        Assert::AreEqual (kPi - 0.2f, yaw, kTolerance);
    }


    TEST_METHOD (AddPitch_ClampsToTheRange)
    {
        Assert::AreEqual (0.5f,  SceneOrbit::AddPitch (0.4f,  0.3f, -0.5f, 0.5f), kTolerance);
        Assert::AreEqual (-0.5f, SceneOrbit::AddPitch (-0.4f, -0.3f, -0.5f, 0.5f), kTolerance);
        Assert::AreEqual (0.2f,  SceneOrbit::AddPitch (0.1f,  0.1f, -0.5f, 0.5f), kTolerance);
    }


    TEST_METHOD (GetRadPerPx_SweepsTheFullTurnAcrossTheViewport)
    {
        constexpr float  kWidthPx = 900.0f;



        Assert::AreEqual (SceneOrbit::kDragSweepRad, SceneOrbit::GetRadPerPx (kWidthPx) * kWidthPx, kTolerance);
    }


    TEST_METHOD (GetRadPerPx_UsesTheMinimumWidthForATinyViewport)
    {
        Assert::AreEqual (SceneOrbit::GetRadPerPx (SceneOrbit::kMinSweepWidthPx),
                          SceneOrbit::GetRadPerPx (10.0f), kTolerance);
    }


    TEST_METHOD (GetOrbitEye_ZeroOrbit_IsTheBaseEye)
    {
        const float  base[3] = { 0.0f, 470.0f, 700.0f };
        const float  at[3]   = { 0.0f, 190.0f, -130.0f };
        float        eye[3]  = {};



        SceneOrbit::GetOrbitEye (base, at, 0.0f, 0.0f, -1.5f, 1.5f, eye);

        Assert::AreEqual (base[0], eye[0], 0.01f);
        Assert::AreEqual (base[1], eye[1], 0.01f);
        Assert::AreEqual (base[2], eye[2], 0.01f);
    }


    TEST_METHOD (GetOrbitEye_NegativeYaw_SwingsTheEyeToTheLeftAndKeepsDistance)
    {
        const float  base[3] = { 0.0f, 0.0f, 100.0f };
        const float  at[3]   = { 0.0f, 0.0f, 0.0f };
        float        eye[3]  = {};



        SceneOrbit::GetOrbitEye (base, at, -kPi / 2.0f, 0.0f, -1.5f, 1.5f, eye);

        Assert::AreEqual (-100.0f, eye[0], 0.01f);
        Assert::AreEqual (0.0f,    eye[2], 0.01f);
        Assert::AreEqual (100.0f,  GetDistance (eye, at), 0.01f);
    }


    TEST_METHOD (GetOrbitEye_PositivePitch_RaisesTheEye)
    {
        const float  base[3] = { 0.0f, 0.0f, 100.0f };
        const float  at[3]   = { 0.0f, 0.0f, 0.0f };
        float        eye[3]  = {};



        SceneOrbit::GetOrbitEye (base, at, 0.0f, 0.5f, -1.5f, 1.5f, eye);

        Assert::IsTrue (eye[1] > 0.0f);
        Assert::AreEqual (100.0f * std::sin (0.5f), eye[1], 0.01f);
    }


    TEST_METHOD (GetOrbitEye_ElevationIsClampedToTheRange)
    {
        const float  base[3] = { 0.0f, 0.0f, 100.0f };
        const float  at[3]   = { 0.0f, 0.0f, 0.0f };
        float        eye[3]  = {};



        SceneOrbit::GetOrbitEye (base, at, 0.0f, 3.0f, 0.0f, 1.0f, eye);

        Assert::AreEqual (100.0f * std::sin (1.0f), eye[1], 0.01f);

        SceneOrbit::GetOrbitEye (base, at, 0.0f, -3.0f, 0.1f, 1.0f, eye);

        Assert::AreEqual (100.0f * std::sin (0.1f), eye[1], 0.01f);
    }


    TEST_METHOD (GetFitScale_BoxInsideTheView_IsOne)
    {
        const float  eye[3] = { 0.0f, 0.0f, 100.0f };
        const float  at[3]  = { 0.0f, 0.0f, 0.0f };
        const float  lo[3]  = { -10.0f, -10.0f, -10.0f };
        const float  hi[3]  = {  10.0f,  10.0f,  10.0f };



        Assert::AreEqual (1.0f, SceneOrbit::GetFitScale (eye, at, lo, hi, 1.0f, 1.0f, 0.9f));
    }


    TEST_METHOD (GetFitScale_BoxPastTheSide_BringsItToTheLimit)
    {
        // The nearest corners are 50 from the eye and 90 across: 1.8 half
        // views at a tangent of 1, so the tangent doubles for a 0.9 limit.
        const float  eye[3] = { 0.0f, 0.0f, 100.0f };
        const float  at[3]  = { 0.0f, 0.0f, 0.0f };
        const float  lo[3]  = { -90.0f, -1.0f, 0.0f };
        const float  hi[3]  = {  90.0f,  1.0f, 50.0f };



        Assert::AreEqual (2.0f, SceneOrbit::GetFitScale (eye, at, lo, hi, 1.0f, 1.0f, 0.9f), 0.001f);
    }


    TEST_METHOD (GetFitScale_BoxPastTheBottom_Grows_PastTheTop_DoesNot)
    {
        const float  eye[3]     = { 0.0f, 0.0f, 100.0f };
        const float  at[3]      = { 0.0f, 0.0f, 0.0f };
        const float  belowLo[3] = { -1.0f, -180.0f, 0.0f };
        const float  belowHi[3] = {  1.0f,    0.0f, 0.0f };
        const float  aboveLo[3] = { -1.0f,    0.0f, 0.0f };
        const float  aboveHi[3] = {  1.0f,  180.0f, 0.0f };



        Assert::AreEqual (2.0f, SceneOrbit::GetFitScale (eye, at, belowLo, belowHi, 1.0f, 1.0f, 0.9f), 0.001f);
        Assert::AreEqual (1.0f, SceneOrbit::GetFitScale (eye, at, aboveLo, aboveHi, 1.0f, 1.0f, 0.9f));
    }


    TEST_METHOD (GetFitScale_CornerBehindTheEye_IsSkipped)
    {
        const float  eye[3] = { 0.0f, 0.0f, 100.0f };
        const float  at[3]  = { 0.0f, 0.0f, 0.0f };
        const float  lo[3]  = { -500.0f, 0.0f, 150.0f };
        const float  hi[3]  = {  500.0f, 0.0f, 200.0f };



        Assert::AreEqual (1.0f, SceneOrbit::GetFitScale (eye, at, lo, hi, 1.0f, 1.0f, 0.9f));
    }
};
