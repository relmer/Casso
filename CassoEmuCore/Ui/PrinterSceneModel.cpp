#include "Pch.h"

#include "Ui/PrinterSceneModel.h"

#include "Devices/Printer/MeshBlob.h"
#include "Devices/Printer/ObjMeshParser.h"
#include "Ui/Scene/DeskSceneModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterSceneModel::Clear
//
////////////////////////////////////////////////////////////////////////////////

void PrinterSceneModel::Clear()
{
    m_opaque.clear();
    m_clear.clear();
    m_lamp.clear();
    m_head.clear();

    m_lamps       = {};
    m_paperLine   = {};
    m_headLine    = {};
    m_platen      = {};
    m_frontPlaneY = 0.0f;
    m_brandAxisX  = 0.0f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterSceneModel::GrowBox
//
////////////////////////////////////////////////////////////////////////////////

void PrinterSceneModel::GrowBox (Box & box, const ObjTriangle & tri)
{
    for (const float * p : { tri.p0, tri.p1, tri.p2 })
    {
        for (size_t axis = 0; axis < 3; axis++)
        {
            box.lo[axis] = (std::min) (box.lo[axis], p[axis]);
            box.hi[axis] = (std::max) (box.hi[axis], p[axis]);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterSceneModel::MakeLine
//
//  A marker box read as a line along X: its X extent, and the middle of its
//  Y and Z extents, so markers of any thickness produce the same line.
//
////////////////////////////////////////////////////////////////////////////////

PrinterLine PrinterSceneModel::MakeLine (const Box & box)
{
    PrinterLine  line;



    line.minX = box.lo[0];
    line.maxX = box.hi[0];
    line.y    = (box.lo[1] + box.hi[1]) * 0.5f;
    line.z    = (box.lo[2] + box.hi[2]) * 0.5f;

    return line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterSceneModel::Load
//
//  Splits the triangles by material name. Markers are measured and dropped;
//  the cover goes to the clear batch; the head and ribbon parts go to the
//  head batch; each lamp has a separate range; everything else is the opaque body, with the desk scene's finish
//  markers applied. A model without one of the parts the scene places
//  things against fails, and the model is left empty rather than half
//  loaded.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PrinterSceneModel::Load (std::span<const uint8_t> meshBlob)
{
    HRESULT                                                       hr          = S_OK;
    std::vector<ObjTriangle>                                      triangles;
    std::vector<std::string>                                      names;
    std::vector<std::array<float, 3>>                             normals;
    std::array<std::vector<Dxui3DRenderer::Vertex>, kLampCount>   perLamp;
    Box                                                           platenBox;
    Box                                                           paperBox;
    Box                                                           headBox;
    Box                                                           frontBox;
    Box                                                           brandBox;
    Box                                                           groundBox;
    bool                                                          hasPart     = false;
    bool                                                          hasCover    = false;



    Clear();

    hr = MeshBlob::Read (meshBlob, triangles, names, normals);
    CHR (hr);

    for (size_t t = 0; t < triangles.size(); t++)
    {
        const ObjTriangle            & tri     = triangles[t];
        const std::string            & part    = ObjMeshParser::MaterialName (tri, names);
        const std::array<float, 3>   * corners = normals.empty() ? nullptr : &normals[t * 3];
        size_t                         lamp    = kLampCount;
        Box                          * marker  = (part == s_kpszPaperAnchor) ? &paperBox
                                               : (part == s_kpszHeadAnchor)  ? &headBox
                                               : (part == s_kpszFrontAnchor) ? &frontBox
                                               : (part == s_kpszBrandAnchor) ? &brandBox
                                               : (part == s_kpszGroundAnchor) ? &groundBox
                                               : nullptr;

        // Markers are measured, never drawn.
        if (marker != nullptr)
        {
            GrowBox (*marker, tri);
            continue;
        }

        for (size_t i = 0; i < kLampCount; i++)
        {
            if (part == s_kpszLamps[i])
            {
                lamp = i;
            }
        }

        if (lamp < kLampCount)
        {
            DeskSceneModel::AppendLitTri (perLamp[lamp], tri, corners);
            continue;
        }

        if (part == s_kpszCover)
        {
            hasCover = true;
            DeskSceneModel::AppendLitTri (m_clear, tri, corners);
            continue;
        }

        if (part.rfind (s_kpszHeadPrefix, 0) == 0 || part.rfind (s_kpszRibbonPrefix, 0) == 0)
        {
            DeskSceneModel::AppendLitTri (m_head, tri, corners);
            continue;
        }

        if (part == s_kpszPlaten)
        {
            GrowBox (platenBox, tri);
        }

        if (DeskSceneModel::IsPlateFinish (tri))
        {
            size_t  first = m_opaque.size();

            DeskSceneModel::AppendLitTri     (m_opaque, tri, corners);
            DeskSceneModel::ApplyPlateFinish (tri, m_opaque, first);
        }
        else
        {
            DeskSceneModel::AppendLitTri (m_opaque, tri, corners);
        }
    }

    hasPart = !m_opaque.empty();
    CBREx (hasPart, E_INVALIDARG);

    hasPart = !platenBox.IsEmpty();
    CBREx (hasPart, E_INVALIDARG);

    hasPart = !paperBox.IsEmpty() && !headBox.IsEmpty();
    CBREx (hasPart, E_INVALIDARG);

    CBREx (hasCover, E_INVALIDARG);

    for (const std::vector<Dxui3DRenderer::Vertex> & verts : perLamp)
    {
        hasPart = !verts.empty();
        CBREx (hasPart, E_INVALIDARG);
    }

    m_paperLine = MakeLine (paperBox);
    m_headLine  = MakeLine (headBox);

    // The roller's axis is the middle of its box, and its radius the larger
    // half-extent across the axis: a faceted cylinder can fall a hair short
    // of the true radius on one axis but never on both.
    m_platen.y      = (platenBox.lo[1] + platenBox.hi[1]) * 0.5f;
    m_platen.z      = (platenBox.lo[2] + platenBox.hi[2]) * 0.5f;
    m_platen.radius = (std::max) (platenBox.hi[1] - platenBox.lo[1], platenBox.hi[2] - platenBox.lo[2]) * 0.5f;
    m_platen.minX   = platenBox.lo[0];
    m_platen.maxX   = platenBox.hi[0];

    BuildLamps    (perLamp);
    ComputeBounds();

    m_frontPlaneY = frontBox.IsEmpty() ? m_boundsMin[1] : (frontBox.lo[1] + frontBox.hi[1]) * 0.5f;
    m_brandAxisX  = brandBox.IsEmpty() ? 0.0f           : (brandBox.lo[0] + brandBox.hi[0]) * 0.5f;

    // The model's ground marker, when it has one, replaces the footprint
    // measured from the parts near the desk.
    if (!groundBox.IsEmpty())
    {
        m_footprintMin[0] = groundBox.lo[0];  m_footprintMax[0] = groundBox.hi[0];
        m_footprintMin[1] = groundBox.lo[1];  m_footprintMax[1] = groundBox.hi[1];
    }

Error:
    if (FAILED (hr))
    {
        Clear();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterSceneModel::BuildLamps
//
//  Lays the lamps end to end in one vertex array, in role order, and
//  measures each lens. The lamps face up, so the lens face is the top of
//  the part and its radii lie across the panel in X and Y.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterSceneModel::BuildLamps (const std::array<std::vector<Dxui3DRenderer::Vertex>, kLampCount> & perLamp)
{
    for (size_t i = 0; i < kLampCount; i++)
    {
        PrinterLampAnchor  & anchor = m_lamps[i];
        float                lo[3]  = {  FLT_MAX,  FLT_MAX,  FLT_MAX };
        float                hi[3]  = { -FLT_MAX, -FLT_MAX, -FLT_MAX };

        for (const Dxui3DRenderer::Vertex & v : perLamp[i])
        {
            lo[0] = (std::min) (lo[0], v.x);  hi[0] = (std::max) (hi[0], v.x);
            lo[1] = (std::min) (lo[1], v.y);  hi[1] = (std::max) (hi[1], v.y);
            lo[2] = (std::min) (lo[2], v.z);  hi[2] = (std::max) (hi[2], v.z);
        }

        anchor.role        = (PrinterLampRole) i;
        anchor.center[0]   = (lo[0] + hi[0]) * 0.5f;
        anchor.center[1]   = (lo[1] + hi[1]) * 0.5f;
        anchor.center[2]   = (lo[2] + hi[2]) * 0.5f;
        anchor.topZ        = hi[2];
        anchor.radiusX     = (hi[0] - lo[0]) * 0.5f;
        anchor.radiusY     = (hi[1] - lo[1]) * 0.5f;
        anchor.firstVertex = m_lamp.size();
        anchor.vertexCount = perLamp[i].size();

        m_lamp.insert (m_lamp.end(), perLamp[i].begin(), perLamp[i].end());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterSceneModel::ComputeBounds
//
////////////////////////////////////////////////////////////////////////////////

void PrinterSceneModel::ComputeBounds()
{
    float   lo[3] = {  FLT_MAX,  FLT_MAX,  FLT_MAX };
    float   hi[3] = { -FLT_MAX, -FLT_MAX, -FLT_MAX };



    for (const std::vector<Dxui3DRenderer::Vertex> * batch : { &m_opaque, &m_clear, &m_lamp, &m_head })
    {
        for (const Dxui3DRenderer::Vertex & v : *batch)
        {
            lo[0] = (std::min) (lo[0], v.x);  hi[0] = (std::max) (hi[0], v.x);
            lo[1] = (std::min) (lo[1], v.y);  hi[1] = (std::max) (hi[1], v.y);
            lo[2] = (std::min) (lo[2], v.z);  hi[2] = (std::max) (hi[2], v.z);
        }
    }

    memcpy (m_boundsMin, lo, sizeof (m_boundsMin));
    memcpy (m_boundsMax, hi, sizeof (m_boundsMax));

    ComputeGroundFootprint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterSceneModel::ComputeGroundFootprint
//
//  The XY extent of the body near the ground, in the same band the desk
//  scene's devices use, so the contact shadow sits under the feet and the
//  case rather than under the knob that overhangs them. No contact geometry
//  falls back to the box.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterSceneModel::ComputeGroundFootprint()
{
    float   height  = m_boundsMax[2] - m_boundsMin[2];
    float   band    = (std::max) (DeskSceneModel::kGroundBandMm, height * DeskSceneModel::kGroundBandFraction);
    float   ceiling = m_boundsMin[2] + band;
    float   lo[2]   = {  FLT_MAX,  FLT_MAX };
    float   hi[2]   = { -FLT_MAX, -FLT_MAX };



    for (const Dxui3DRenderer::Vertex & v : m_opaque)
    {
        if (v.z <= ceiling)
        {
            lo[0] = (std::min) (lo[0], v.x);  hi[0] = (std::max) (hi[0], v.x);
            lo[1] = (std::min) (lo[1], v.y);  hi[1] = (std::max) (hi[1], v.y);
        }
    }

    if (lo[0] >= hi[0] || lo[1] >= hi[1])
    {
        lo[0] = m_boundsMin[0];  hi[0] = m_boundsMax[0];
        lo[1] = m_boundsMin[1];  hi[1] = m_boundsMax[1];
    }

    m_footprintMin[0] = lo[0];  m_footprintMax[0] = hi[0];
    m_footprintMin[1] = lo[1];  m_footprintMax[1] = hi[1];
}





