// Ground, and where rain water stands on it. The picture (rt_wet.hlsli) and the player's steps (rt_steps.hlsl) ask the same questions here, so that
// a step sounds wet where a puddle is seen. Included after rt_common.hlsli.
#ifndef RT_GROUND_HLSLI
#define RT_GROUND_HLSLI
float WaterHash(float2 p) { float3 q = frac(float3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }
float WaterNoise(float2 p)
{
    float2 i = floor(p), f = p - i; f *= f * (3 - 2 * f);
    return lerp(lerp(WaterHash(i), WaterHash(i + float2(1, 0)), f.x), lerp(WaterHash(i + float2(0, 1)), WaterHash(i + 1), f.x), f.y);
}
// REFL_NOGROUND: is the up-facing surface at pos ground, as opposed to the top of an object? Nothing in the G-buffer
// tells a car's roof from the road (the materials of both are cube-mapped with the same strengths, and precombined
// meshes make an instance's bounds meaningless), so the scene is asked: ground goes on. Four probes GROUND_REACH units
// away along the world's axes drop from GROUND_LIFT above the surface to as far below; where two or more of them land
// on something that faces up, the surface continues at about this height in two directions: a road, a pavement, a
// floor (also beside a wall, in a corner, in an alley; a kerb or a slope of up to 1 in 4 does not end it). A car roof
// or hood, a table top, the top of a machine or a crate ends within reach on at least three sides, and stands more than
// GROUND_LIFT above the ground around it. (What that loses: tops lower than GROUND_LIFT, and the middle of a top that
// is over 2 x GROUND_REACH long along a world axis, a bus roof seen from above.)
#define GROUND_REACH 192.0
#define GROUND_LIFT  48.0
bool GroundLike(float3 pos)
{
    uint on = 0;
    for (uint k = 0; k < 4 && on < 2; ++k) {
        float3 o = pos + float3(k == 0 ? GROUND_REACH : k == 1 ? -GROUND_REACH : 0, k == 2 ? GROUND_REACH : k == 3 ? -GROUND_REACH : 0, GROUND_LIFT);
        RtHit ht; if (Closest(o, float3(0, 0, -1), 0, 2 * GROUND_LIFT, ht) && !ht.back && ht.normal.z > 0.5) ++on;
    }
    return on >= 2;
}
// Three sizes of noise at a place. w: scene space + the camera's offset, so that it stays where it is in the world.
float3 PuddleNoise(float2 w) { return float3(WaterNoise(w / 430), WaterNoise(w / 137 + 17), WaterNoise(w / 41 + 5)); }
// How much of a puddle stands there, 0..1, if the rain reaches it. pools: how far the puddles have grown; plane, relief: the z of the surface's own normal and of its material's.
float PuddleAt(float3 n, float pools, float plane, float relief)
{
    if (pools <= 0.002) return 0;
    const float high = 0.55 * n.x + 0.3 * n.y + 0.15 * n.z, line_ = lerp(0.08, 0.64, pow(pools, 0.6));   // the low places fill first
    const float pool = saturate((line_ - high) / 0.05) * smoothstep(0.955, 0.99, plane); return pool * saturate(1.35 - 9 * (1 - relief) * (1.2 - pool));   // stones and kerbs stand out of the shallow rim
}
// Open sky above? From over a person's head, so that nobody carries a dry patch about; the edge under a roof wanders.
bool PuddleOpen(float3 pos, float3 n)
{
    const float3 up = normalize(float3(0.10 * (n.z - 0.5), 0.10 * (n.y - 0.5), 1)); const float3 from = pos + float3(40 * (n.z - 0.5), 40 * (n.y - 0.5), 170);
    return Luma(Visibility(from, up, 0, 9000)) >= 0.5;
}
#endif
