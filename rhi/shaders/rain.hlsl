// The game has already drawn the drops that passed its roof and depth tests.
Texture2D<float4> drops : register(t0);
Texture2D<float3> scene : register(t1);
Texture2D<float> depth : register(t2);
cbuffer View : register(b0) { int2 last; float light, gain; }

float4 vs(uint id : SV_VertexID) : SV_Position
{
    return float4(float2((id << 1) & 2, id & 2) * float2(2, -2) + float2(-1, 1), 0, 1);
}

float3 behind(int2 p, float z, float3 centre)
{
    float other = depth[p];
    // Stay on the same surface even at the edge of a first-person mesh.
    float tolerance = min(0.00006, 0.035 * min(z, 1 - z) + 0.0000002);
    return abs(other - z) <= tolerance ? scene[p] : centre;
}

float4 ps(float4 pos : SV_Position) : SV_Target
{
    int2 p = int2(pos.xy);
    float4 drop = drops[p];   // rgb: the lamps' light on it, already times its coverage
    float a = drop.a * gain;
    if (a == 0) discard;
    int2 l = max(p - int2(1, 0), 0), r = min(p + int2(1, 0), last);
    int2 u = max(p - int2(0, 1), 0), d = min(p + int2(0, 1), last);
    float2 slope = float2(drops[r].a - drops[l].a, drops[d].a - drops[u].a) * gain;
    float2 offset = clamp(float2(2.6, 1.4) * slope + float2(0.16, -0.28) * a, -1, 1);
    float3 c = scene[p];
    float z = depth[p];
    float3 x = behind(offset.x < 0 ? l : r, z, c);
    float3 y = behind(offset.y < 0 ? u : d, z, c);
    float2 w = abs(offset);
    w *= saturate(3.2 * a) * 0.78 / max(1, w.x + w.y);
    float3 bent = c + (x - c) * w.x + (y - c) * w.y;
    float rim = clamp(2.5 * slope.x - 1.2 * slope.y, -1, 1);
    float coverage = a / (a + 0.26);
    float3 colour = bent * (1 + coverage * (0.42 * rim + 0.075 * abs(rim) - 0.105));
    colour += drop.rgb * (0.7 * light);
    return float4(min(colour, float3(65024, 65024, 64512)), 1);
}
