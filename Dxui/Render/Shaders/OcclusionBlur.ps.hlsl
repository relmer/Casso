// Smooths the raw ambient occlusion over a 5 by 5 block.
//
// A neighbor counts only when its surface is within a millimeter or so of
// this pixel's in depth, so the blur stays on one surface and doesn't bleed
// across a silhouette onto whatever is behind it.

Texture2D<float> occTex   : register(t0);
Texture2D<float> depthTex : register(t1);

cbuffer Occlusion : register(b0)
{
    row_major float4x4 proj;
    row_major float4x4 invProj;
    float4             view;    // the viewport: xy its origin, zw its size (px)
    float4             bounds;  // the part of it on the target: xy first pixel, zw past the last
    float4             parm;    // x radius (mm), y strength
};


float ViewZ (int2 px)
{
    float   d   = depthTex.Load (int3 (px, 0));
    float2  uv  = (px - view.xy + 0.5f) / view.zw;
    float2  ndc = float2 (uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f);
    float4  v   = mul (float4 (ndc, d, 1.0f), invProj);

    return v.z / v.w;
}


float main (float4 pos : SV_POSITION) : SV_Target
{
    int2    px   = int2 (pos.xy);
    float   z0   = ViewZ (px);
    float   sum  = 0.0f;
    float   wsum = 0.0f;
    float   tol  = max (1.0f, abs (z0) * 0.002f);

    [unroll] for (int y = -2; y <= 2; y++)
    {
        [unroll] for (int x = -2; x <= 2; x++)
        {
            int2   q = clamp (px + int2 (x, y), int2 (bounds.xy), int2 (bounds.zw) - 1);
            float  w = (abs (ViewZ (q) - z0) <= tol) ? 1.0f : 0.0f;

            sum  += occTex.Load (int3 (q, 0)) * w;
            wsum += w;
        }
    }

    return (wsum > 0.0f) ? sum / wsum : 1.0f;
}
