// Wet ground (F4RHI_WETGROUND; docs\port\water.md): how wet a pixel's surface is, its puddles, and the rings of raindrops in them. Included by rt_reflect.hlsl.
// The pass is the reflections' own (trace, temporal, atrous, resolve) with another rule for what is traced: ground that rain can reach. One number says it all:
//   s  0 dry .. 0.5 soaked, a film over the surface's own relief .. 1 standing water. The traced grid keeps it as the lobe's width (WetAlpha), and the resolve reads it back.
#ifndef RT_WET_HLSLI
#define RT_WET_HLSLI
#define g_wetFilm r_waveTall       // 0..1: how soaked everything under the open sky is
#define g_wetPools r_waveLen       // 0..1: how far the puddles have grown
#define g_wetRain r_waveHeading    // 0..1: how hard it rains now
#define g_wetGain r_foam           // strength of what wet ground mirrors
#define g_wetGame r_waterDepth     // 1: the game's own glossy puddles are pools in any weather
float WetAlpha(float s) { return s < 0.5 ? lerp(0.32, 0.11, s * 2) : lerp(0.11, 0.004, s * 2 - 1); }
float WetOf(float alpha) { return alpha > 0.11 ? saturate((0.32 - alpha) / 0.21) * 0.5 : 0.5 + 0.5 * saturate((0.11 - alpha) / 0.106); }
// The surface's own plane from the depth buffer: of each pair of neighbours the one the depth runs on to in a straight line (stored depth is straight across a plane), else the
// nearer one. So the ground at the foot of a plank is still ground. Grass and leaves lying about come out steep and torn.
float3 WetPlane(GbufView v, int2 px, float3 pos)
{
    const int2 last = int2(v.rect) - 1; float3 e[2];
    for (int k = 0; k < 2; ++k) {
        const int2 o = k ? int2(0, 2) : int2(2, 0), a = clamp(px - o, 0, last), b = clamp(px + o, 0, last);
        const float r0 = t_depth.Load(int3(px, 0)), ra = t_depth.Load(int3(a, 0)), rb = t_depth.Load(int3(b, 0));
        const float3 da = pos - GbufPosition(v, a + 0.5, ra), db = GbufPosition(v, b + 0.5, rb) - pos; bool first = dot(da, da) < dot(db, db);
        if (all(a == px - o) && all(b == px + o)) {
            const float bendA = abs(ra - 2 * t_depth.Load(int3(px - o / 2, 0)) + r0), bendB = abs(rb - 2 * t_depth.Load(int3(px + o / 2, 0)) + r0);
            if (bendA < 0.5 * bendB) first = true; else if (bendB < 0.5 * bendA) first = false;
        }
        e[k] = first ? da : db;
    }
    float3 n = cross(e[1], e[0]); const float l = length(n); if (l < 1e-9) return 0; n /= l; return n.z < 0 ? -n : n;
}
// The same where a scrap of paper, a leaf or a chip lies on level ground: at its rim the depth takes a small step and the plane comes out steep. The ground a few units
// around counts there, if it goes on at this height before and behind the pixel and on one side of it.
float3 WetGround(GbufView v, int2 px, float3 pos, float dist, float3 nb)
{
    const float3 gn = WetPlane(v, px, pos); if (gn.z > 0.97 || gn.z < 0.4 || nb.z < 0.7) return gn;
    const float each = max(dist * r_pixelAngle / r_ratio, 1e-3), low = clamp((g_cameraPos.z - pos.z) / max(dist, 1e-3), 0.05, 1);
    const int2 o = clamp(int2(5 / each, 5 * low / each), int2(4, 3), int2(40, 40)), last = int2(v.rect) - 1; float3 at[4]; bool on[4], seen[4];
    for (int k = 0; k < 4; ++k) {
        const int2 q = px + (k < 2 ? int2(k ? o.x : -o.x, 0) : int2(0, k == 3 ? o.y : -o.y)); at[k] = 0; seen[k] = all(q >= 0) && all(q <= last); on[k] = !seen[k]; if (!seen[k]) continue;
        const float raw = t_depth.Load(int3(q, 0)); if (GbufIsSky(raw) || GbufIsFirstPerson(raw)) continue;
        at[k] = GbufPosition(v, q + 0.5, raw) - pos; const float away = length(at[k].xy); on[k] = away < 60 && abs(at[k].z) < min(0.3 * away, 2.5);
    }
    if (!on[2] || !on[3] || !(on[0] || on[1])) return gn;
    if (!(on[0] && on[1] && seen[0] && seen[1] && seen[2] && seen[3])) return float3(0, 0, 1);
    const float3 n = normalize(cross(at[3] - at[2], at[1] - at[0])); return n.z < 0 ? -n : n;
}
// s of the pixel and the normal its film has. (the cheap questions first; the ray to the sky last)
float WetAt(GbufView v, uint2 px, out float3 pos, out float dist, out float3 n)
{
    n = float3(0, 0, 1); if (!GbufSurface(v, px, pos, dist) || dist > r_maxDist) return 0;
    const float4 m = t_material.Load(int3(px, 0)); if (abs(m.w * 255 - 1) < 0.25) return 0;
    const float3 nb = GbufNormal(px); if (nb.z < -0.15) return 0;
    float own = 0; if (g_wetGame > 0 && nb.z > 0.9 && t_envmap.Load(int3(px, 0)).y > 0.5 / 255 && !(MetalMark(t_albedoMark.Load(int3(px, 0)).a) >= 0)) own = smoothstep(0.55, 0.75, m.x) * smoothstep(0.1, 0.3, m.y);
    if (g_wetFilm <= 0.01 && own <= 0) return 0;
    const float3 gn = WetGround(v, px, pos, dist, nb); const float flat_ = nb.z < 0.45 ? 0 : smoothstep(0.80, 0.93, gn.z);
    if (flat_ <= 0) {   // roofs, walls, cars, people: a thin film where the rain reaches them. What the plane and the material's normal do not agree on is grass and leaves
        if (g_wetFilm <= 0.01) return 0; const float3 side = dot(gn, nb) < 0 ? -gn : gn; const float solid = smoothstep(0.72, 0.9, dot(side, nb)); if (solid <= 0) return 0;
        const float2 q = pos.xy + r_rippleAt; const float n4 = WaterNoise(float2(q.x + q.y, (q.x - q.y) * 0.3 + pos.z * 0.2) / 53);   // it runs down a wall in broad streaks
        const float thin = g_wetFilm * solid * lerp(0.22, 0.75, smoothstep(0, 0.75, nb.z)) * (0.6 + 0.4 * n4); if (thin < 0.04) return 0;
        const float3 up = normalize(float3(0.22 * side.xy, 1)); if (Luma(Visibility(pos + nb * 8 + side * 4, up, 0, 9000)) < 0.5) return 0;
        const float away = saturate((r_maxDist - dist) / (0.25 * r_maxDist)); n = nb; return 0.5 * saturate(thin) * away;
    }
    const float2 w = pos.xy + r_rippleAt; const float n1 = WaterNoise(w / 430), n2 = WaterNoise(w / 137 + 17), n3 = WaterNoise(w / 41 + 5);
    float film = g_wetFilm * flat_ * (0.72 + 0.28 * n2), pool = 0;
    if (g_wetPools > 0.002) {
        const float high = 0.55 * n1 + 0.3 * n2 + 0.15 * n3, line_ = lerp(0.08, 0.64, pow(g_wetPools, 0.6));   // the low places fill first
        pool = saturate((line_ - high) / 0.05) * smoothstep(0.955, 0.99, gn.z); pool *= saturate(1.35 - 9 * (1 - nb.z) * (1.2 - pool));   // stones and kerbs stand out of the shallow rim
    }
    if (max(film, pool) > 0.01) {   // open sky above? From over a person's head, so that nobody carries a dry patch about; the edge under a roof wanders
        const float3 up = normalize(float3(0.10 * (n3 - 0.5), 0.10 * (n2 - 0.5), 1)); const float3 from = pos + float3(40 * (n3 - 0.5), 40 * (n2 - 0.5), 170);
        if (Luma(Visibility(from, up, 0, 9000)) < 0.5) film = pool = 0;
    }
    if (max(film, pool) > 0.01 && !GroundLike(pos)) { film *= 0.7; pool = 0; }   // the top of a car, a sandbag, somebody lying there: damp, no puddle on it
    pool = max(pool, own); film = max(film, own); const float fade = saturate((r_maxDist - dist) / (0.25 * r_maxDist)), s = lerp(0.5 * saturate(film), 1, pool) * fade; if (s < 0.02) return 0;
    n = normalize(lerp(nb, float3(0, 0, 1), lerp(0.6 * film * smoothstep(0.93, 0.98, gn.z), 1, saturate(2 * pool)))); return s;
}
// The share of the mirrored light wet ground sends to the eye: Schlick's curve, a little kinder than water is (from standing height a street would hardly shine otherwise). A film breaks up over the relief: less of it.
float WetShare(float s, float nv) { return min(0.95, (0.07 + 0.93 * pow(1 - nv, 3.4)) * lerp(0.4, 1, saturate(s * 2 - 1)) * g_wetGain) * smoothstep(0.02, 0.4, s); }
// Rings of raindrops: each cell of a grid gets a drop now and then, two grids of them. The slope of the water.
float2 WetRings(float2 p, float t, float rain)
{
    float2 sum = 0;
    for (int k = 0; k < 3; ++k) {
        const float size = 19 + 7 * k; const float2 q = p / size + 13.7 * k, c = floor(q);
        for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
            const float2 cell = c + float2(x, y); const float h = WaterHash(cell + 7 * k), beat = t * (1.1 + 0.5 * h) + 17 * h, n = floor(beat), age = beat - n, h2 = WaterHash(cell + n * 1.37); if (h2 > 0.25 + 0.6 * rain) continue;
            const float2 at = cell + 0.5 + 0.7 * (float2(WaterHash(cell + n), WaterHash(cell.yx + n + 3.1)) - 0.5), d = q - at; const float r = length(d), x_ = (r - age * 1.05) * 22;
            sum += d / max(r, 1e-3) * (sin(x_) * exp(-x_ * x_ * 0.09) * (1 - age) * (1 - age) * smoothstep(0, 0.12, r));
        }
    }
    return sum * rain;
}
#endif
