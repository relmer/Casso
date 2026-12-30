#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DeskCardConnector
//
//  The connectors of the Apple ///'s ProFile cards, seen through the slot
//  openings at the back of its case, in the coordinates of the machine's
//  model. The mesh is one card's, in slot 4, which is the opening on the left
//  from behind. A card in another slot is the same mesh moved over.
//
////////////////////////////////////////////////////////////////////////////////

class DeskCardConnector
{
public:
    static constexpr int    s_kLastSlot    = 4;
    static constexpr float  s_kSlotPitchMm = 25.55f;   // cad_apple3_profile_card.py has the same figure

    HRESULT  Load (std::span<const uint8_t> meshBlob);

    //  The slots with a card. Returns whether they differ from the last ones.
    bool     SetSlots (const std::vector<int> & slots);

    //  Every card's connector, empty with no card or no mesh.
    const std::vector<Dxui3DRenderer::Vertex> &  GetVerts () const { return m_verts; }

private:
    void  Build ();

    std::vector<Dxui3DRenderer::Vertex>  m_cardVerts;   // the mesh as loaded
    std::vector<Dxui3DRenderer::Vertex>  m_verts;
    std::vector<int>                     m_slots;
};
