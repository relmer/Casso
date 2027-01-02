#include "Pch.h"

#include "Devices/Printer/MeshBlob.h"
#include "Devices/Printer/ObjMeshParser.h"
#include "Ui/Scene/DeskCardConnector.h"
#include "Ui/Scene/DeskSceneModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DeskCardConnector::Load
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DeskCardConnector::Load (std::span<const uint8_t> meshBlob)
{
    HRESULT                            hr        = S_OK;
    std::vector<ObjTriangle>           triangles;
    std::vector<std::string>           names;
    std::vector<std::array<float, 3>>  normals;



    m_cardVerts.clear();

    hr = MeshBlob::Read (meshBlob, triangles, names, normals);
    CHRA (hr);

    for (size_t t = 0; t < triangles.size(); t++)
    {
        DeskSceneModel::AppendLitTri (m_cardVerts, triangles[t], normals.empty() ? nullptr : &normals[t * 3]);
    }

Error:
    Build();

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskCardConnector::SetSlots
//
////////////////////////////////////////////////////////////////////////////////

bool DeskCardConnector::SetSlots (const std::vector<int> & slots)
{
    bool  isChanged = slots != m_slots;



    if (isChanged)
    {
        m_slots = slots;
        Build();
    }

    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskCardConnector::Build
//
//  Slot 1 is nearest the left side of the case, which is at x = 0.
//
////////////////////////////////////////////////////////////////////////////////

void DeskCardConnector::Build()
{
    m_verts.clear();
    m_verts.reserve (m_cardVerts.size() * m_slots.size());

    for (int slot : m_slots)
    {
        float  shift = (float) (slot - s_kLastSlot) * s_kSlotPitchMm;

        for (Dxui3DRenderer::Vertex vertex : m_cardVerts)
        {
            vertex.x += shift;
            m_verts.push_back (vertex);
        }
    }
}
