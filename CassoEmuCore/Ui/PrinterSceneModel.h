#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterSceneModel
//
//  The ImageWriter II's baked mesh, split by material name into what the
//  printer window draws: the opaque body, the clear carriage cover, the
//  print head and ribbon cartridge that move with the head, and one range of
//  lamp vertices per front-panel lamp. The measured markers (where the paper lies, where the head travels,
//  the front plane, the brand axis) and the platen's axis are read off the
//  mesh and never drawn.
//
//  Vertices stay in model space: X right, Y back from the front face, Z up,
//  millimeters, feet on z = 0. Each has a normal for the lit shader.
//
//  Data in, data out: Load takes the blob bytes, so the whole path is
//  testable with a synthetic mesh.
//
////////////////////////////////////////////////////////////////////////////////

// The meaning of each front-panel lamp on the real machine. The two print
// quality lamps together encode the quality: left alone is draft, right
// alone is standard, both is near letter quality.
enum class PrinterLampRole
{
    Power,
    Select,
    Error,
    Quality0,      // the left print quality lamp
    Quality1,      // the right print quality lamp
};


// One lamp's placement: its lens center, the lens face (the lamps face up,
// so this is the top of the lens), its half-extents across the panel, and
// its triangles as a range into PrinterSceneModel::LampVerts.
struct PrinterLampAnchor
{
    PrinterLampRole  role        = PrinterLampRole::Power;
    float            center[3]   = {};
    float            topZ        = 0.0f;
    float            radiusX     = 0.0f;
    float            radiusY     = 0.0f;
    size_t           firstVertex = 0;
    size_t           vertexCount = 0;
};


// A measured line along X: where it lies in Y and Z and its X extent.
struct PrinterLine
{
    float  minX = 0.0f;
    float  maxX = 0.0f;
    float  y    = 0.0f;
    float  z    = 0.0f;
};


// The platen roller: its axis (along X at y, z), radius, and X extent.
struct PrinterPlaten
{
    float  y      = 0.0f;
    float  z      = 0.0f;
    float  radius = 0.0f;
    float  minX   = 0.0f;
    float  maxX   = 0.0f;
};


class PrinterSceneModel
{
public:
    static constexpr size_t  kLampCount = 5;

    // Fails, leaving the model empty, when a required part is missing: the
    // platen, the paper and head markers, the cover, or any lamp.
    HRESULT  Load (std::span<const uint8_t> meshBlob);

    const std::vector<Dxui3DRenderer::Vertex> &   GetOpaqueVerts () const { return m_opaque; }
    const std::vector<Dxui3DRenderer::Vertex> &   GetClearVerts  () const { return m_clear; }
    const std::vector<Dxui3DRenderer::Vertex> &   GetLampVerts   () const { return m_lamp; }

    // The head and ribbon parts, built at the head's home: centered in X on
    // the head line. Empty when the model lacks them.
    const std::vector<Dxui3DRenderer::Vertex> &   GetHeadVerts   () const { return m_head; }

    // Indexed by PrinterLampRole.
    const std::array<PrinterLampAnchor, kLampCount> &  GetLamps () const { return m_lamps; }

    const PrinterLine   & GetPaperLine   () const { return m_paperLine; }
    const PrinterLine   & GetHeadLine    () const { return m_headLine; }
    const PrinterPlaten & GetPlaten      () const { return m_platen; }
    float                 GetFrontPlaneY () const { return m_frontPlaneY; }
    float                 GetBrandAxisX  () const { return m_brandAxisX; }

    void  GetBoundsMin    (float out[3]) const { memcpy (out, m_boundsMin, sizeof (m_boundsMin)); }
    void  GetBoundsMax    (float out[3]) const { memcpy (out, m_boundsMax, sizeof (m_boundsMax)); }
    void  GetFootprintMin (float out[2]) const { memcpy (out, m_footprintMin, sizeof (m_footprintMin)); }
    void  GetFootprintMax (float out[2]) const { memcpy (out, m_footprintMax, sizeof (m_footprintMax)); }

    // Part names as the generator writes them.
    static constexpr const char *  s_kpszPlaten       = "platen";
    static constexpr const char *  s_kpszCover        = "cover";
    static constexpr const char *  s_kpszPaperAnchor  = "paper_anchor";
    static constexpr const char *  s_kpszHeadAnchor   = "head_anchor";
    static constexpr const char *  s_kpszFrontAnchor  = "front_anchor";
    static constexpr const char *  s_kpszBrandAnchor  = "brand_anchor";
    static constexpr const char *  s_kpszGroundAnchor = "ground_anchor";
    static constexpr const char *  s_kpszHeadPrefix   = "head_";
    static constexpr const char *  s_kpszRibbonPrefix = "ribbon_";

    // Lamp part names, indexed by PrinterLampRole.
    static constexpr const char *  s_kpszLamps[kLampCount] =
    {
        "lamp_power", "lamp_select", "lamp_error", "lamp_quality_0", "lamp_quality_1",
    };

private:
    struct Box
    {
        float  lo[3] = {  FLT_MAX,  FLT_MAX,  FLT_MAX };
        float  hi[3] = { -FLT_MAX, -FLT_MAX, -FLT_MAX };

        bool   IsEmpty () const { return hi[0] < lo[0]; }
    };

    static void  GrowBox (Box & box, const struct ObjTriangle & tri);

    static PrinterLine  MakeLine (const Box & box);

    void  Clear                  ();
    void  BuildLamps             (const std::array<std::vector<Dxui3DRenderer::Vertex>, kLampCount> & perLamp);
    void  ComputeBounds          ();
    void  ComputeGroundFootprint ();

    std::vector<Dxui3DRenderer::Vertex>          m_opaque;
    std::vector<Dxui3DRenderer::Vertex>          m_clear;
    std::vector<Dxui3DRenderer::Vertex>          m_lamp;
    std::vector<Dxui3DRenderer::Vertex>          m_head;
    std::array<PrinterLampAnchor, kLampCount>    m_lamps           = {};
    PrinterLine                                  m_paperLine;
    PrinterLine                                  m_headLine;
    PrinterPlaten                                m_platen;
    float                                        m_frontPlaneY     = 0.0f;
    float                                        m_brandAxisX      = 0.0f;
    float                                        m_boundsMin[3]    = {};
    float                                        m_boundsMax[3]    = {};
    float                                        m_footprintMin[2] = {};
    float                                        m_footprintMax[2] = {};
};
