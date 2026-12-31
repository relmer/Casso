#pragma once

#include "Pch.h"
#include "Render/IDxuiPainter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiGlow
//
//  Light around a lit area, for a widget to paint behind or over it. DrawHalo is
//  light on every side of a rounded rectangle, brightest at its edge and gone
//  spreadPx away. DrawBeam is light across a band from left to right: brightest
//  along its center line, and fading above and below its edges.
//
//  argb is the light's color, and its alpha is ignored. strength is the light's
//  opacity where it is brightest, from 0 to 1.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiGlow
{
public:
    static void  DrawHalo (IDxuiPainter & painter, float x, float y, float width, float height, float radiusPx, float spreadPx, uint32_t argb, float strength);
    static void  DrawBeam (IDxuiPainter & painter, float x, float y, float width, float height, float spreadPx, uint32_t argb, float strength);

    //  The light's opacity at a distance from the edge, as a share of the
    //  brightest: 1 at the edge, 0 at spreadPx and beyond, and dropping
    //  faster near the edge.
    static float  GetFalloff (float distancePx, float spreadPx);

private:
    static constexpr float     kStepPx      = 1.0f;
    static constexpr float     kEdgeShare   = 0.45f;
    static constexpr float     kAlphaMax    = 255.0f;
    static constexpr int       kAlphaShift  = 24;
    static constexpr uint32_t  kRgbMask     = 0x00FFFFFFu;

    static uint32_t  WithAlpha (uint32_t argb, float alpha);
};
