// The full-screen triangle for the ambient occlusion passes.
//
// No vertex buffer: the three corners come from SV_VertexID, and the one
// triangle covers the whole target with its overhang clipped away.

struct VSOut { float4 pos : SV_POSITION; };

VSOut main (uint id : SV_VertexID)
{
    VSOut   output;
    float2  uv = float2 ((id << 1) & 2, id & 2);

    output.pos = float4 (uv * float2 (2.0f, -2.0f) + float2 (-1.0f, 1.0f), 0.0f, 1.0f);
    return output;
}
