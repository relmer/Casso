#include "Pch.h"

#include "Widgets/DxuiGlow.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiGlow::GetFalloff
//
////////////////////////////////////////////////////////////////////////////////

float DxuiGlow::GetFalloff (float distancePx, float spreadPx)
{
    float  left = (spreadPx > 0.0f) ? 1.0f - std::clamp (distancePx / spreadPx, 0.0f, 1.0f) : 0.0f;



    return left * left;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiGlow::DrawHalo
//
//  Rounded rectangles over each other, from the widest to the area itself. The
//  alpha of each is what brings the ones under it up to the falloff at its edge.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiGlow::DrawHalo (IDxuiPainter & painter, float x, float y, float width, float height, float radiusPx, float spreadPx, uint32_t argb, float strength)
{
    float  under = 0.0f;



    for (float grow = std::floor (spreadPx); grow >= 0.0f; grow -= kStepPx)
    {
        float  target = strength * GetFalloff (grow, spreadPx);
        float  alpha  = (under < 1.0f) ? (target - under) / (1.0f - under) : 0.0f;



        painter.FillRoundedRect (x - grow, y - grow, width + 2.0f * grow, height + 2.0f * grow, radiusPx + grow, WithAlpha (argb, alpha));

        under = target;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiGlow::DrawBeam
//
//  The two halves of the band brighten to its center line, and the light past
//  each edge fades out from the brightness at the edge.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiGlow::DrawBeam (IDxuiPainter & painter, float x, float y, float width, float height, float spreadPx, uint32_t argb, float strength)
{
    uint32_t  center = WithAlpha (argb, strength);
    uint32_t  edge   = WithAlpha (argb, strength * kEdgeShare);
    uint32_t  none   = WithAlpha (argb, 0.0f);
    float     half   = height / 2.0f;



    if (spreadPx > 0.0f)
    {
        painter.FillGradientRect (x, y - spreadPx, width, spreadPx, none, edge);
    }

    painter.FillGradientRect (x, y,        width, half, edge,   center);
    painter.FillGradientRect (x, y + half, width, half, center, edge);

    if (spreadPx > 0.0f)
    {
        painter.FillGradientRect (x, y + height, width, spreadPx, edge, none);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiGlow::WithAlpha
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DxuiGlow::WithAlpha (uint32_t argb, float alpha)
{
    uint32_t  byte = (uint32_t) std::lround (std::clamp (alpha, 0.0f, 1.0f) * kAlphaMax);



    return (byte << kAlphaShift) | (argb & kRgbMask);
}
