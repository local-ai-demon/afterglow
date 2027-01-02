// The night filter (F4RHI_NIGHTFILTER): the indirect light's and the lamps' denoiser in place of rt_denoise.hlsl, calmer on walls in dark scenes.
// Accumulation over frames along the game's
// motion vectors, then an edge-stopping atrous filter steered by each pixel's variance (the SVGF scheme, cut down:
// the history keeps the unfiltered accumulation, so filter blur never feeds back into it).
// Works at full resolution (shadows) or half (indirect): p_a is the ratio between the game's pixels and this pass's.
//
// temporal: t_a this frame's noisy signal, t_b last frame's accumulation (rgb, a = frames accumulated), t_c last
//   frame's moments (mean and mean square of luma), t_geo / t_geoPrev this and last frame's geometry at this pass's
//   resolution, t_motion the game's motion vectors (full resolution).
//   u_0 new accumulation, u_1 new moments, u_2 the atrous filter's first input (rgb, a = variance of the accumulated value).
//   p_b most frames to accumulate; p_c (float) how many standard deviations of this frame's 5x5 neighbourhood the
//   history may differ from its mean before it is clamped (0: no clamp) - this is what stops ghosting when the light
//   changes without the surface moving (a character's shadow leaving a wall). With p_d bit 1 (indirect light) p_c
//   counts standard errors of the neighbourhood's mean instead, against the history's own mean there (see below).
//   With p_d bit 4 (16) the signal is t_a's alpha (the local lights' specular share, rt_lights.hlsl). (Bit 2 is the à-trous step's "skip flat"; bit 3 is read by Passes::Dispatch alone.)
// atrous: t_a input (rgb, a = variance), u_0 output likewise. p_b step in pixels (1, 2, 4, ...), p_c (float) how many
//   standard deviations of luma difference a neighbour may have.
#include "rt_common.hlsli"

uint2 PassSize() { return (uint2(g_size) + p_a - 1) / p_a; }
// scene-space position of this pass's pixel q, given its distance from the camera
float3 PosAt(int2 q, float dist) { return g_cameraPos + ViewDir(float2(q * p_a) + 0.5) * dist; }
float3 Signal(int2 q) { float4 v = t_a.Load(int3(q, 0)); return (p_d & 16) ? v.aaa : v.rgb; }

// The group's 8 x 8 pixels and two around them, read once for all 64 (each pixel looks at 5 x 5): rgb the signal, a = 1 on
// a surface, 0 on the sky and outside the picture. (The lamps' shares with p_d bit 5: a = the unshadowed lamp light there, t_d.
// Where no lamp reaches, the share says 1 and multiplies nothing; it must not tell a dark neighbour that it is lit.)
// p_d bits 20 to 26 (indirect light): the surface a pixel showed before the one it shows now, kept until it comes back. A
// thin bar is under a pixel in a few of the jitter's positions only and would start again from a handful of rays every time.
// t_d last frame's, u_3 this frame's, both twice as wide as the pass: on the left rgb and the frames it holds, on the right its
// normal (xy, the sign of z in the sign of the distance), distance and mean square of luma. The bits say what share of the
// frames is left after one more frame out of sight, in percent (0: off).
#define KEEP ((p_d >> 20) & 127)
int KeptWidth() { uint kw, kh; u_3.GetDimensions(kw, kh); return kw / 2; }
struct Kept { float4 light; float4 geo; float square; };
Kept LoadKept(int2 q, int half)
{
    Kept k; k.light = t_d.Load(int3(q, 0)); float4 v = t_d.Load(int3(q.x + half, q.y, 0));
    k.geo = float4(v.xy, sqrt(max(0, 1 - dot(v.xy, v.xy))) * (v.z < 0 ? -1 : 1), abs(v.z)); k.square = v.w; return k;
}
void StoreKept(int2 q, int half, Kept k) { u_3[q] = k.light; u_3[int2(q.x + half, q.y)] = float4(k.geo.xy, k.geo.z < 0 ? -k.geo.w : k.geo.w, k.square); }
#define TW 12
groupshared float4 gs_tap[TW * TW];
[numthreads(8, 8, 1)]
void temporal(uint3 id : SV_DispatchThreadID, uint3 inGroup : SV_GroupThreadID, uint me : SV_GroupIndex)
{
    { int2 from = int2(id.xy - inGroup.xy) - 2, all = PassSize();
      for (uint i = me; i < TW * TW; i += 64) { int2 q = from + int2(i % TW, i / TW); bool on = !any(q < 0) && !any(q >= all) && t_geo.Load(int3(q, 0)).w > 0; gs_tap[i] = on ? float4(Signal(q), (p_d & 40) == 40 ? Luma(t_d.Load(int3(q * p_a, 0)).rgb) + 1e-6 : 1) : 0; } }
    GroupMemoryBarrierWithGroupSync();
    int2 px = id.xy; int2 size = PassSize(); if (px.x >= size.x || px.y >= size.y) return;
    float4 geo = t_geo.Load(int3(px, 0)); float3 raw = Signal(px);
    const bool keep = KEEP > 0; const int half = keep ? KeptWidth() : 0; Kept kept = (Kept)0, last = (Kept)0; int2 lastAt = 0;
    if (keep && !(p_d & 1)) {
        lastAt = int2(floor((px * p_a + 0.5 + t_motion.Load(int3(px * p_a, 0)) * g_size) / p_a));
        if (!any(lastAt < 0) && !any(lastAt >= size)) {
            kept = LoadKept(lastAt, half); kept.light.a *= KEEP * 0.01; if (kept.light.a < 0.5) kept = (Kept)0;
            last.geo = t_geoPrev.Load(int3(lastAt, 0)); last.light = t_b.Load(int3(lastAt, 0)); last.square = t_c.Load(int3(lastAt, 0)).y;
        }
    }
    if (geo.w <= 0) {
        if (keep) { if (last.geo.w > 0) kept = last; StoreKept(px, half, kept); }
        u_0[px] = float4(raw, 0); u_1[px] = 0; u_2[px] = float4(raw, 0); return;
    }

    // p_d bits 8 to 15 (indirect light): the most a ray may bring, as a multiple of the light around it. A small and very
    // bright surface far away (a tube, a lamp's glass: thousands of times the light of a night) is met by one ray in
    // ten thousand; no history is long enough to average that, and every hit is a spot that comes and fades. The light
    // around it: the largest of last frame's there, the open sky's, and what the other rays of the 5 x 5 say without their brightest.
    // Average square roots so a second rare hit cannot lift the limit for the first as far.
    const float most = (p_d >> 8) & 255; float cap = 1e30; float3 round = 0; float roundN = 0, roundLen = 0;
    if (most > 0) {
        float all = 0, top = 0, count = 0;
        for (int fy = -2; fy <= 2; ++fy) for (int fx = -2; fx <= 2; ++fx) { float4 c = gs_tap[(inGroup.y + 2 + fy) * TW + inGroup.x + 2 + fx]; if (c.a <= 0) continue; float l = sqrt(max(0, Luma(c.rgb))); all += l; top = max(top, l); count += 1; }
        float around = count > 1 ? (all - top) / (count - 1) : 0, before = 0, bn = 0;
        if (!(p_d & 1)) { int2 b0 = int2(floor((px * p_a + 0.5 + t_motion.Load(int3(px * p_a, 0)) * g_size) / p_a));
            for (int by = -1; by <= 1; ++by) for (int bx = -1; bx <= 1; ++bx) { int2 q = b0 + int2(bx, by); if (any(q < 0) || any(q >= size) || t_geoPrev.Load(int3(q, 0)).w <= 0) continue; float4 b = t_b.Load(int3(q, 0)); before += Luma(b.rgb); bn += 1; round += b.rgb * b.a; roundN += b.a; } }
        roundLen = bn > 0 ? roundN / bn : 0;
        cap = most * max(max(around * around, bn > 0 ? before / bn : 0), max(Luma(Sky(geo.xyz)), 1e-5));
        float l = Luma(raw); if (l > cap) raw *= cap / l;
    }

    // p_d bit 7, the lamps' shares where no lamp reaches, here or two pixels around: 1, and it multiplies nothing. Nothing to average; a lamp that is
    // switched on starts from its own rays.
    if (p_d & 128) {
        bool lit = false;
        for (int k = 0; k < 25 && !lit; ++k) { const float4 c = gs_tap[(inGroup.y + k / 5) * TW + inGroup.x + k % 5]; lit = c.a > 0 && (c.a > 2e-6 || any(abs(c.rgb - 1) > 0.002)); }
        if (!lit) { u_0[px] = 1; u_1[px] = float4(1, 1, 0, 0); u_2[px] = float4(1, 1, 1, 0); return; }
    }

    // this frame's neighbourhood: mean and spread, of the colour (for the clamp) and of the luma (variance while the history is short)
    float3 m1 = 0, m2 = 0; float n = 0;
    for (int y = -2; y <= 2; ++y) for (int x = -2; x <= 2; ++x) {
        float4 c = gs_tap[(inGroup.y + 2 + y) * TW + inGroup.x + 2 + x]; if (c.a <= 0) continue;
        { float l = Luma(c.rgb); if (l > cap) c.rgb *= cap / l; }
        m1 += c.rgb; m2 += c.rgb * c.rgb; n += 1;
    }
    // p_d bits 3 and 5 together (the lamps' shares): in deep shadow one ray in dozens reaches a lamp and says "all of its light",
    // up to four times over. Where the 24 around it agree on next to nothing it is held near what they say; in a penumbra
    // they differ among themselves and it passes. What is lost is a share of a few hundredths.
    if ((p_d & 40) == 40 && n > 8) {
        float3 mo = 0, so = 0; float wo = 0;
        for (int oy = -2; oy <= 2; ++oy) for (int ox = -2; ox <= 2; ++ox) {
            if (!ox && !oy) continue;
            float4 c = gs_tap[(inGroup.y + 2 + oy) * TW + inGroup.x + 2 + ox]; if (c.a <= 0) continue;
            mo += c.rgb * c.a; so += c.rgb * c.rgb * c.a; wo += c.a;
        }
        mo /= wo; so = sqrt(max(0, so / wo - mo * mo)); float3 held = min(raw, mo + 2 * so + 0.1);
        m1 += held - raw; m2 += held * held - raw * raw; raw = held;
    }
    m1 /= n; m2 /= n; float3 sd = sqrt(max(0, m2 - m1 * m1));

    // where this surface was last frame
    // The motion vector is the surface point's previous position minus its present one, both without the projection's
    // jitter. The history is fetched at pixel + motion: with nothing moving that is the same pixel, so a still picture
    // accumulates pixel by pixel and is never resampled (the jitter's sub-pixel wobble averages out in the history).
    // RT_FLAG_JITTER_EXACT fetches where the point was actually drawn last frame instead (one bilinear fetch more a
    // frame for a still picture: softer). Where the point truly was, jitter taken out, is what the moving-surface
    // test below needs.
    int2 fpx = px * p_a;
    float2 prevUv = (fpx + 0.5) * g_invSize + t_motion.Load(int3(fpx, 0));
    float2 prevUvTrue = prevUv - g_jitter * g_invSize;
    float2 pp = (prevUv * g_size - 0.5) / p_a;
    if (g_flags & RT_FLAG_JITTER_EXACT) pp += (g_prevJitter - g_jitter) / p_a;
    int2 ip = int2(floor(pp)); float2 f = pp - ip;
    float3 view = ViewDir(fpx + 0.5), pos = g_cameraPos + view * geo.w;
    float expect = length(pos - g_prevCameraPos);
    float tol = expect * (0.01 + 2.0 * p_a * g_invSize.y / max(abs(dot(geo.xyz, view)), 0.02));   // looser on surfaces seen edge-on, whose depth changes fast across a pixel
    // A surface that moves by itself (a character, a door): where a still surface at this point would have been last
    // frame differs from where the game's motion vector says this one was. The distance test above assumes it stood
    // still, and would throw its history away every frame it moves toward or away from the camera faster than the
    // tolerance; for such pixels the test only asks for last frame's surface there to be at a like distance (10 %),
    // which still rejects the background a moving thing uncovers.
    if (!(g_flags & RT_FLAG_STATIC_HISTORY)) {
        float4 sc = mul(g_worldToPrevClip, float4(pos, 1));
        if (sc.w > 0) { float2 still = float2(sc.x / sc.w * 0.5 + 0.5, 0.5 - sc.y / sc.w * 0.5);
                        if (length((prevUvTrue - still) * g_size) > 0.75) tol = max(tol, 0.1 * expect); }
    }
    float4 hist = 0; float2 mom = 0; float w = 0;
    for (int j = 0; j < 4 && !(p_d & 1); ++j) {   // p_d bit 0: there is no last frame (first frame, or after a cut)
        int2 o = int2(j & 1, j >> 1), q = ip + o; if (any(q < 0) || any(q >= size)) continue;
        float4 gp = t_geoPrev.Load(int3(q, 0));
        if (gp.w <= 0 || abs(gp.w - expect) > tol || dot(gp.xyz, geo.xyz) < 0.85) continue;
        float wj = (o.x ? f.x : 1 - f.x) * (o.y ? f.y : 1 - f.y);
        hist += t_b.Load(int3(q, 0)) * wj; mom += t_c.Load(int3(q, 0)).xy * wj; w += wj;
    }
    bool back = false;   // (its history was out of sight until now)
    if (keep) {
        const bool still = last.geo.w > 0 && abs(last.geo.w - expect) <= tol && dot(last.geo.xyz, geo.xyz) >= 0.85;
        if (w <= 0.01 && !(p_d & 1)) {
            float4 kl = 0; float2 km = 0; float kw = 0;
            for (int ky = -1; ky <= 1; ++ky) for (int kx = -1; kx <= 1; ++kx) {
                int2 q = lastAt + int2(kx, ky); if (any(q < 0) || any(q >= size)) continue;
                Kept k = LoadKept(q, half); if (k.light.a < 0.5 || k.geo.w <= 0 || abs(k.geo.w - expect) > tol || dot(k.geo.xyz, geo.xyz) < 0.85) continue;
                float wj = k.light.a / (0.25 + kx * kx + ky * ky); kl += k.light * wj; km += float2(Luma(k.light.rgb), k.square) * wj; kw += wj;
            }
            if (kw > 0) { hist = kl / kw; mom = km / kw; w = 1; back = true; }
        }
        if (!still && last.geo.w > 0) kept = last;
        StoreKept(px, half, kept);
    }
    // No tap passed: with a jittered projection the pixel on a silhouette (and every pixel of foliage) shows one surface
    // this frame and another the next, so the surface seen now was drawn a pixel away last frame, not here. Its history
    // is looked for in the 3x3 pixels around the reprojected position before it is given up; without this such pixels
    // start again from one sample every time the jitter flips them and never settle.
    bool rescued = false;
    if (w <= 0.01 && !(p_d & 1) && !(g_flags & RT_FLAG_NO_RESCUE)) {
        rescued = true;
        hist = 0; mom = 0; w = 0; int2 c0 = int2(floor(pp + 0.5));
        for (int ry = -1; ry <= 1; ++ry) for (int rx = -1; rx <= 1; ++rx) {
            int2 q = c0 + int2(rx, ry); if (any(q < 0) || any(q >= size)) continue;
            float4 gp = t_geoPrev.Load(int3(q, 0));
            if (gp.w <= 0 || abs(gp.w - expect) > tol || dot(gp.xyz, geo.xyz) < 0.85) continue;
            float2 dq = float2(q) - pp; float wj = 1 / (0.25 + dot(dq, dq));
            hist += t_b.Load(int3(q, 0)) * wj; mom += t_c.Load(int3(q, 0)).xy * wj; w += wj;
        }
    }
    float2 change = 0;   // indirect light: t_c.zw keeps the 5x5 mean's change and its estimated variance
    float len = 0, seen = 0; float lum = Luma(raw);   // seen: the frames its history holds, also where the light has changed and they count for less
    float3 color = raw; float2 moments = float2(lum, lum * lum);
    float near = 1;   // how many frames the light of this one counts for
    if ((w <= 0.01 || back) && (p_d & 32) && (p_d & 3) != 3) {   // (not the indirect light of a first frame: it still lacks its further bounces and must not count as several)
        // p_d bit 5: a pixel without history does not start from its one ray (a lucky one is a bright dot, which the filter
        // spreads and the history keeps) but from the mean of the rays around it as far away as it is, and counts as several frames. Those that face
        // another way count less, not nothing: a blade of grass or a splinter has next to no neighbour of its own.
        float3 s1 = 0, topC = 0; float s2 = 0, sn = 0, sw = 0, top = 0, second = 0;
        for (int sy = -2; sy <= 2; ++sy) for (int sx = -2; sx <= 2; ++sx) {
            float4 tap = gs_tap[(inGroup.y + 2 + sy) * TW + inGroup.x + 2 + sx]; if (tap.a <= 0) continue;
            float4 gs = t_geo.Load(int3(px + int2(sx, sy), 0)); if (abs(gs.w - geo.w) > max(tol, 0.03 * geo.w + 2)) continue;
            if (p_d & 8) tap.rgb = saturate(tap.rgb);
            { float l = Luma(tap.rgb); if (l > cap) tap.rgb *= cap / l; }
            float ls = Luma(tap.rgb), kn = dot(gs.xyz, geo.xyz) < 0.7 ? 0.3 : 1; sn += kn; kn *= tap.a; s1 += tap.rgb * kn; s2 += ls * ls * kn; sw += kn;
            if (ls * kn > top) { second = top; top = ls * kn; topC = tap.rgb * kn; } else second = max(second, ls * kn);
        }
        // A single sunlit hit is common. For indirect light, trim it only as it nears the ray limit.
        if (top > 2 * second) s1 -= topC * (1 - 2 * second / top) * (most > 0 ? saturate(2 * top / cap - 1) : 1);
        if (sn > 1) { color = max(s1, 0) / sw; moments = float2(Luma(color), s2 / sw); near = max(min(sn * 0.5, 6), 1); len = near - 1; }
    }
    if (w > 0.01) {
        hist /= w; mom /= w; len = hist.a; seen = len;
        // (history found a pixel away while the picture moves is a neighbour's, uncovered ground more often than not: it counts for a few frames, enough to start from, not for a settled one)
        if (rescued && length((prevUv - (fpx + 0.5) * g_invSize) * g_size) > 0.25) len = min(len, 6);
        float k = asfloat(p_c);
        if (k > 0 && (p_d & 2)) {
            // p_d bit 1 (indirect light): one ray a pixel is far too noisy for the clamp below (the spread of single
            // samples is several times the signal), so a lamp switched off would linger for the whole history. Compared
            // instead: the mean of this frame's 5x5 samples against the mean of the HISTORY over the same 5x5 (detail
            // inside the block cancels). A 5x5 that missed every bright spot can have almost no spread. Unless the
            // change exceeds the history's spread too, ask the surrounding 15x15 to confirm its direction.
            float3 hm = 0; float2 hv = 0; float hn = 0; int2 c0 = int2(floor(pp + 0.5));
            for (int y2 = -2; y2 <= 2; ++y2) for (int x2 = -2; x2 <= 2; ++x2) {
                int2 q = c0 + int2(x2, y2); if (any(q < 0) || any(q >= size)) continue;
                if (t_geoPrev.Load(int3(q, 0)).w <= 0) continue;
                hm += t_b.Load(int3(q, 0)).rgb; hv += t_c.Load(int3(q, 0)).xy; hn += 1;
            }
            if (hn > 12 && n > 12) {
                hm /= hn; hv /= hn;
                const float3 delta = m1 - hm, slack = 0.03 * (m1 + hm) + 0.002, band = k * sd / sqrt(n) + slack;
                const float v = max(0, hv.y - hv.x * hv.x);
                const float fresh = 0.25;
                change = lerp(t_c.Load(int3(c0, 0)).zw, float2(Luma(delta), max(v, Luma(sd * sd)) / n), fresh);
                float3 excess = sign(delta) * max(abs(delta) - band, 0);
                // Nine disjoint 5x5 blocks from the previous frame. The running mean cuts variance by fresh / (2 - fresh).
                float2 sum = 0;
                for (int iy = -1; iy <= 1; ++iy) for (int ix = -1; ix <= 1; ++ix) {
                    const int2 q = c0 + 5 * int2(ix, iy);
                    if (all(q >= 0) && all(q < size)) sum += t_c.Load(int3(q, 0)).zw;
                }
                const bool changed = abs(sum.x) > 3 * sqrt(sum.y * (fresh / (2 - fresh))) + 9 * 0.04 * Luma(hm);
                if (changed) len = min(len, 4);   // follow a switch even where the new rays alone are too noisy
                const float3 spread = max(sd, sqrt(v) * hm / max(Luma(hm), 1e-4));
                if (!any(abs(delta) > k * spread / sqrt(n) + slack))
                    excess = changed ? (sum.x < 0 ? min(excess, 0) : max(excess, 0)) : 0;
                if (any(excess != 0)) { float3 z3 = abs(delta) / band; float z = max(z3.x, max(z3.y, z3.z)); len = min(len, max(2, len / (z * z))); hist.rgb = max(hist.rgb + excess, 0); mom = float2(Luma(hist.rgb), Luma(hist.rgb) * Luma(hist.rgb) + max(0, mom.y - mom.x * mom.x)); }
            }
        } else if (k > 0) { float3 slack = k * sd + 0.05 * (m1 + 0.2);   // (the slack: 25 one-ray samples at the faint end of a penumbra can all read "lit")
                     float3 lo = m1 - slack, hi = m1 + slack; float3 c = clamp(hist.rgb, lo, hi);
                     if (any(c != hist.rgb)) len = min(len, 3); hist.rgb = c; }   // the light changed here: start trusting new frames again
        if (!back) { near = 1; color = raw; }
        float a = near / (len + near);
        color = lerp(hist.rgb, color, a); moments = lerp(mom, moments, a); len += near - 1;
    }
    len = min(len + 1, float(p_b));
    float var = max(0, moments.y - moments.x * moments.x);
    if (len < 4) var = max(var, Luma(sd * sd));
    u_0[px] = float4(color, len); u_1[px] = float4(moments, change);
    // p_d bits 16 to 19 (indirect light): a pixel that stands for fewer frames than this shows in part the light last frame
    // had around it, whatever the surface: alone on its surface and rarely seen it would show single rays. Its history stays its own.
    // Where the light has changed the pixels around it hold as few frames as it does, and it keeps to what it sees.
    const float sure = min(float((p_d >> 16) & 15), roundLen);
    const float held = max(len, seen);
    if (held < sure && roundN > 0) { const float s = held / sure; color = lerp(round / roundN, color, s); var *= s * s; }
    u_2[px] = float4(color, var / len);
}

static const float kTap[3] = { 3.0 / 8, 1.0 / 4, 1.0 / 16 };   // the B3 spline's 5 taps
[numthreads(8, 8, 1)]
void atrous(uint3 id : SV_DispatchThreadID)
{
    int2 px = id.xy; int2 size = PassSize(); if (px.x >= size.x || px.y >= size.y) return;
    float4 c = t_a.Load(int3(px, 0)); float4 geo = t_geo.Load(int3(px, 0));
    if (geo.w <= 0) { u_0[px] = c; return; }
    // the variance itself is noisy: a 3x3 Gaussian of it steers the luma weight
    float var = 0, vw = 0;
    for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
        int2 q = px + int2(x, y); if (any(q < 0) || any(q >= size)) continue;
        float k = (x ? 1 : 2) * (y ? 1 : 2); var += t_a.Load(int3(q, 0)).a * k; vw += k;
    }
    // p_d bit 2: where nothing around is uncertain (fully lit, fully dark: most of a shadow picture) the luma weight
    // below lets no differing neighbour in anyway; the pixel is passed through and the 24 taps are saved.
    if ((p_d & 4) && var <= 0) { u_0[px] = c; return; }
    float lumScale = 1 / (asfloat(p_c) * sqrt(max(var / vw, 0)) + 1e-3);
    // the direction through a pixel is linear in the pixel before it is normalised (the far plane is a plane): three
    // unprojections here instead of one a tap
    float3 ray0 = Unproject(NdcOf(0.5), 1) - g_cameraPos, rayX = (Unproject(NdcOf(float2(1.5, 0.5)), 1) - g_cameraPos - ray0) * p_a, rayY = (Unproject(NdcOf(float2(0.5, 1.5)), 1) - g_cameraPos - ray0) * p_a;
    float3 pos = normalize(ray0 + rayX * px.x + rayY * px.y) * geo.w; float lum = Luma(c.rgb);   // (relative to the camera)
    float3 sum = c.rgb * (kTap[0] * kTap[0]); float varSum = c.a * (kTap[0] * kTap[0]) * (kTap[0] * kTap[0]), wSum = kTap[0] * kTap[0];
    for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx) {
        if (!dx && !dy) continue;
        int2 q = px + int2(dx, dy) * (int)p_b; if (any(q < 0) || any(q >= size)) continue;
        float4 gq = t_geo.Load(int3(q, 0)); if (gq.w <= 0) continue;
        float4 cq = t_a.Load(int3(q, 0));
        float3 off = normalize(ray0 + rayX * q.x + rayY * q.y) * gq.w - pos;
        // same plane: the neighbour lies in the surface's plane (to within a slope, since the normals may be bump-mapped ones)
        float nn = saturate(dot(geo.xyz, gq.xyz)); nn *= nn; nn *= nn; nn *= nn; nn *= nn; nn *= nn;   // to the 32nd power
        float w = kTap[abs(dx)] * kTap[abs(dy)] * nn
                * exp(-abs(dot(geo.xyz, off)) / (0.25 * length(off) + 0.001 * geo.w) - abs(Luma(cq.rgb) - lum) * lumScale);
        sum += cq.rgb * w; varSum += cq.a * w * w; wSum += w;
    }
    u_0[px] = float4(sum / wSum, varSum / (wSum * wSum));
}
