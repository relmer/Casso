#include "Pch.h"

#include "Devices/Printer/MeshBlob.h"
#include "Devices/Printer/ObjMeshParser.h"
#include "Ui/Scene/DeskCaseSwitch.h"
#include "Ui/Scene/DeskSceneModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DeskCaseSwitch::Load
//
//  Every part but the lever is in the same place in both positions. The
//  machine's front is toward -y, and forward is on.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DeskCaseSwitch::Load (std::span<const uint8_t> meshBlob)
{
    HRESULT                            hr        = S_OK;
    std::vector<ObjTriangle>           triangles;
    std::vector<std::string>           names;
    std::vector<std::array<float, 3>>  normals;
    bool                               hasLever  = false;



    m_verts[0].clear();
    m_verts[1].clear();
    m_min = {  FLT_MAX,  FLT_MAX,  FLT_MAX };
    m_max = { -FLT_MAX, -FLT_MAX, -FLT_MAX };

    hr = MeshBlob::Read (meshBlob, triangles, names, normals);
    CHRA (hr);

    for (size_t t = 0; t < triangles.size(); t++)
    {
        const std::array<float, 3>  * corners = normals.empty() ? nullptr : &normals[t * 3];
        std::string                   part    = ObjMeshParser::MaterialName (triangles[t], names);
        bool                          isLever = part == s_kpszLever;
        bool                          isBadge = !part.starts_with (s_kpszPrefix);

        hasLever = hasLever || isLever;

        for (int on = 0; on < 2; on++)
        {
            size_t  first = m_verts[on].size();
            float   shift = !isLever ? 0.0f : (on == 1) ? -s_kLeverMm : s_kLeverMm;

            DeskSceneModel::AppendLitTri (m_verts[on], triangles[t], corners);

            for (size_t i = first; i < m_verts[on].size(); i++)
            {
                Dxui3DRenderer::Vertex  & v = m_verts[on][i];

                v.y += shift;

                if (isBadge)
                {
                    continue;
                }

                m_min = { std::min (m_min[0], v.x), std::min (m_min[1], v.y), std::min (m_min[2], v.z) };
                m_max = { std::max (m_max[0], v.x), std::max (m_max[1], v.y), std::max (m_max[2], v.z) };
            }
        }
    }

    CBRA (hasLever);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeskCaseSwitch::GetHitBox
//
////////////////////////////////////////////////////////////////////////////////

void DeskCaseSwitch::GetHitBox (float outMin[3], float outMax[3]) const
{
    outMin[0] = m_min[0] - s_kHitGrowMm;
    outMax[0] = 0.0f;

    for (int axis = 1; axis < 3; axis++)
    {
        outMin[axis] = m_min[(size_t) axis] - s_kHitGrowMm;
        outMax[axis] = m_max[(size_t) axis] + s_kHitGrowMm;
    }
}
