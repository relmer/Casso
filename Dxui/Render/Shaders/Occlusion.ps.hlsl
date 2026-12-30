// Screen-space ambient occlusion for the desk scene.
//
// Reads the occlusion pre-pass's depth and returns, per pixel, the share of
// the room's ambient light that reaches that point past the geometry around
// it: 1 fully open, 0 enclosed. The scene's pixel shader scales only its
// ambient term by this; direct light and the shadow maps are separate.
//
// Each pixel's view-space position comes from its depth. Its normal comes
// from its neighbors' positions, taking on each axis the neighbor nearer in
// depth so a silhouette edge doesn't bend the normal. Samples are spread
// over the hemisphere around that normal, cosine weighted, out to a radius
// in millimeters. A sample counts as blocked when the surface drawn at its
// pixel is in front of it. A surface much farther in front than the radius
// counts less, so an object standing well in front of a wall doesn't cast a
// dark halo onto the wall.

Texture2D<float> depthTex : register(t0);

cbuffer Occlusion : register(b0)
{
    row_major float4x4 proj;
    row_major float4x4 invProj;
    float4             view;    // the viewport: xy its origin, zw its size (px)
    float4             bounds;  // the part of it on the target: xy first pixel, zw past the last
    float4             parm;    // x radius (mm), y strength
};

static const int kSamples = 16;


bool IsInBounds (int2 px)
{
    return all (px >= int2 (bounds.xy)) && all (px < int2 (bounds.zw));
}


// A pixel outside the viewport has nothing drawn at it, so it is at the far
// plane. The target can be larger than the viewport or end at its edge.
float3 ViewAt (int2 px)
{
    float   d   = IsInBounds (px) ? depthTex.Load (int3 (px, 0)) : 1.0f;
    float2  uv  = (px - view.xy + 0.5f) / view.zw;
    float2  ndc = float2 (uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f);
    float4  v   = mul (float4 (ndc, d, 1.0f), invProj);

    return v.xyz / v.w;
}


float main (float4 pos : SV_POSITION) : SV_Target
{
    int2    px     = int2 (pos.xy);
    float   depth  = depthTex.Load (int3 (px, 0));
    float   radius = parm.x;
    float   bias   = radius * 0.02f;
    float   occ    = 0.0f;
    float3  p, n, t, b, dx, dy, r, l, u, dn;
    float   noise;

    if (depth >= 1.0f)
    {
        return 1.0f;
    }

    p  = ViewAt (px);
    r  = ViewAt (px + int2 (1, 0)) - p;
    l  = p - ViewAt (px - int2 (1, 0));
    u  = ViewAt (px + int2 (0, 1)) - p;
    dn = p - ViewAt (px - int2 (0, 1));
    dx = (abs (r.z) < abs (l.z)) ? r : l;
    dy = (abs (u.z) < abs (dn.z)) ? u : dn;
    n  = normalize (cross (dy, dx));

    // Toward the eye, which is the view-space origin.
    if (dot (n, -p) < 0.0f)
    {
        n = -n;
    }

    t = normalize (cross (n, (abs (n.x) < 0.9f) ? float3 (1, 0, 0) : float3 (0, 1, 0)));
    b = cross (n, t);

    // Interleaved gradient noise turns the sample set per pixel; the blur
    // that follows averages the turns out.
    noise = frac (52.9829189f * frac (dot (pos.xy - view.xy, float2 (0.06711056f, 0.00583715f))));

    [unroll] for (int i = 0; i < kSamples; i++)
    {
        float   k     = (i + 0.5f) / kSamples;
        float   phi   = i * 2.39996323f + noise * 6.2831853f;
        float   ring  = sqrt (k);
        float3  h     = float3 (ring * cos (phi), ring * sin (phi), sqrt (1.0f - k));
        float   reach = radius * lerp (0.2f, 1.0f, frac (i * 0.6180339f + noise));
        float3  s     = p + (t * h.x + b * h.y + n * h.z) * reach;
        float4  c     = mul (float4 (s, 1.0f), proj);
        float2  ndc   = c.xy / c.w;
        int2    spx   = int2 (floor (float2 (ndc.x * 0.5f + 0.5f, 0.5f - ndc.y * 0.5f) * view.zw) + view.xy);
        float3  q;
        float   near;

        if (c.w <= 0.0f || !IsInBounds (spx))
        {
            continue;
        }

        if (depthTex.Load (int3 (spx, 0)) >= 1.0f)
        {
            continue;
        }

        q    = ViewAt (spx);
        near = smoothstep (0.0f, 1.0f, radius / max (abs (p.z - q.z), 1e-3f));

        if (q.z >= s.z + bias)
        {
            occ += near;
        }
    }

    return pow (saturate (1.0f - occ / kSamples), parm.y);
}
