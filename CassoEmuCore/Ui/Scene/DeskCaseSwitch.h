#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DeskCaseSwitch
//
//  The text interlace switch on the left side of an Apple /// Plus's case: its
//  geometry in both positions, in the coordinates of the machine's model, and
//  the box a click has to land in. The model also has the green "plus" on the
//  machine's front, which isn't part of the click target.
//
////////////////////////////////////////////////////////////////////////////////

class DeskCaseSwitch
{
public:
    static constexpr const char *  s_kpszPrefix  = "interlace_";   // the switch's parts
    static constexpr const char *  s_kpszLever   = "interlace_lever";
    static constexpr float         s_kLeverMm    = 4.5f;   // from the middle to either end
    static constexpr float         s_kHitGrowMm  = 3.0f;   // the click target past the parts

    HRESULT  Load     (std::span<const uint8_t> meshBlob);
    bool     IsLoaded () const { return !m_verts[0].empty(); }

    const std::vector<Dxui3DRenderer::Vertex> &  GetVerts (bool isOn) const { return m_verts[isOn ? 1 : 0]; }

    //  The switch, its plate, and a margin, out from the case and never into
    //  it: a ray through the case enters the machine's box first.
    void     GetHitBox (float outMin[3], float outMax[3]) const;

private:
    std::array<std::vector<Dxui3DRenderer::Vertex>, 2>  m_verts;   // [on]
    std::array<float, 3>                                m_min = {};
    std::array<float, 3>                                m_max = {};
};
