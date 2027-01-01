// Ray-traced reflections (design, costs and limits: docs\port\rt_reflections.md). C++ side: rt_reflect.h.
//
// One ray a traced pixel, on a grid r_ratio times coarser than the game's pixels (2: half resolution; traced pixel h
// is the game's pixel h * r_ratio), and only where the surface is glossy enough (ReflCoverage): everything else keeps
// the game's cube map and costs one material read. Entry points, in the order a frame runs them:
//
//   trace     the ray: direction drawn from the GGX lobe's visible normals (alpha from the game's gloss, capped at
//             r_alphaCap). What it meets is, in order of preference: (1) if the camera sees that point this frame, last
//             frame's lit colour there (one texture read, the game's own lighting in full detail); (2) else the hit lit
//             here as the indirect-light pass lights its hits (sun with a shadow ray, one local light from the grid
//             with a shadow ray, glow, the object's colour from the per-instance record: one colour a texture);
//             (3) on a miss, the sky as last frame drew it if that direction is on screen, else the sky cube map if the
//             caller has one, else the game's directional ambient.
//             u_0: rgb radiance, a = hit distance (0: miss, -1: not traced). u_1: this frame's geometry on the traced
//             grid (PackGeo).
//   temporal  accumulation over frames. A mirror's picture moves with the thing reflected, not with the mirror, so a
//             smooth surface looks its history up where the reflected point's image was (the point at surface
//             distance + hit distance along the view ray), a rough one where the surface was (the game's motion
//             vector); either must find the same reflector there. History is clamped to this frame's 3 x 3
//             neighbourhood, tightly on smooth surfaces (whose one ray is exact) and loosely on rough ones.
//             t_a raw, t_b last accumulation (a = frames), t_c last moments; u_0 accumulation, u_1 moments, u_2 the
//             filter's first input (rgb, a = variance of the accumulated value).
//   atrous    edge-stopping spatial filter (p_a: step). Its reach follows the lobe: no wider than the blur the lobe
//             itself gives the reflected picture at this hit distance (so a smooth surface is not blurred, contact
//             reflections stay sharp), and never across another plane, normal or roughness.
//             t_a input, t_b raw (for the hit distance); u_0 output.
//   resolve   to the game's resolution: rgb radiance, a = how much of the game's cube-map term the traced result
//             replaces at this pixel (0 where nothing was traced). Dispatch over the rendered rectangle.
//             t_a the filtered result, t_b raw, t_c the accumulation (debug views); u_0 the result.
#include "rt_common.hlsli"
#include "rt_gbuf.hlsli"
#include "rt_reflect_weight.hlsli"
#include "../lighting/metal.hlsli"

cbuffer ReflCb : register(b3)
{
    row_major float4x4 r_worldToClip;   // scene space -> this frame's clip space as drawn (the inverse of g_clipToWorld)
    float2 r_texSize;  float2 r_scale;          // the game's targets; the share of them rendered into
    float2 r_jitter;   float2 r_prevJitter;     // uv shifts (GbufJitterUv) of this and last frame
    uint   r_ratio;    uint  r_flags;  uint r_debug;  uint r_historyMax;
    float  r_glossMin; float r_glossFade; float r_strengthMin; float r_alphaCap;
    float  r_rayLength; float r_clampLuma; float r_hitAmbient; float r_blurPixels;
    float  r_clampK;   float r_sigma;  float r_pixelAngle; float r_virtualAlpha;   // pixelAngle: radians a traced pixel at the picture's centre
    float  r_lobeBlur; float r_skyMips; float r_farScreen; float r_envGain;   // envGain: rt_reflect_weight.hlsli, ReflWeight
    float  r_maxDist;  float r_maxDistFade; float r_groundZ; float r_shadedKeep;       // maxDist: surfaces further from the camera than this are not traced (0: no limit); the share of it the hand-over takes
    uint   r_waterCount; float r_waterReach; float r_waterGain; float r_waterMaxDist;   // REFL_WATER: triangles in t_waterTris; ray length; x Fresnel; water further than this is left alone
    float3 r_waterMin; float r_waterCap;      // the box around all of them (scene space); the largest share of the game's water colour replaced
    float3 r_waterMax; uint r_sparse;
    float r_limit; float r_rippleTime; uint r_waterFlags; float r_ripple;   // waterFlags: 1 water alone, 2 a miss takes the sky or far land on the screen
    float2 r_rippleAt; float r_waveTall; float r_waveLen;   // r_sparse (REFL_RAWOUT, a ray a pixel): 0 or 1 every pixel is traced; 2, 4: one of so many, another one each frame
    float r_waveHeading; float r_foam; float r_waterDepth; float r_pad5;   // waves: crest to trough (0: the old faint ripples alone), longest, heading; foam and depth colour: strength, 0 off
    float2 r_edgeAt; float r_edgeHalf; float r_pad6;   // the loaded square: beyond it the game draws a simple stand-in for water that is not in the list
};
#define REFL_REUSE    1u   // hits and misses the camera sees take last frame's lit colour (t_prevColor)
#define REFL_SKYCUBE  2u   // t_skyCube is bound: misses off screen read it
#define REFL_ENVONLY  4u   // only pixels the game gives a cube map (t_envmap y) are traced
#define REFL_NOVIRTUAL 8u  // history is always looked up with the surface's motion (for comparison)
#define REFL_W_VANILLA 16u // the result is weighted, ready to be added to the specular light: the game's own lighting (ReflWeight model 0)
#define REFL_W_GGX    32u  // the same for the GGX replacement (model 1)
#define REFL_ENVMAP   64u  // t_envmap is bound: the weight counts the game's own cube-map weight in
// The cheap profile (F4RHI_RTREFLECT=lite); with none of these set every pass is what it was without them.
#define REFL_MISSKEEP 128u // a ray that meets nothing within r_rayLength (and whose direction is not in the picture) brings nothing and
                           // replaces nothing: the game's own cube-map term stays for that share of the lobe (moments.w: the share that met something)
#define REFL_PICK     256u // a traced pixel stands for whichever pixel of its r_ratio x r_ratio block is wanted first (thin metal is
                           // not lost between the grid's points); which one is kept in the geometry (PackGeo)
#define REFL_W_ENVSCALE 512u // the weight is multiplied by min(the material's cube-map scale, 1) where the game has a cube map: the GGX composite's own weight
Texture2D<float4>   t_material  : register(t20);   // the game's target 30: x gloss, y specular strength, w material id
Texture2D<float4>   t_prevColor : register(t21);   // last frame's lit scene colour, linear (the game's target 1 before tone mapping)
TextureCube<float4> t_skyCube   : register(t22);   // scene-space sky, linear
Texture2D<float4>   t_envmap    : register(t23);   // the game's target 29 (REFL_ENVONLY)
#define REFL_NOGROUND 2048u // ground is left to the game (GroundLike below): pavement, puddles, wet cracks and floors keep the game's cube map,
                            // whose brightness the game ties to the pixel's own light and a traced hit cannot match. The top of an object
                            // (a car's roof and hood, a table, a machine) is not ground and is traced
#define REFL_STEADY 8192u   // temporal: a one-ray sample is at most twice its brightest neighbour, and while nothing moves the history is not cut by the colour clamp (F4RHI_RTREFLECT_STEADY)
#define REFL_SOFTGATE 4096u // the resolve gates by the gloss filtered over the surface around a pixel, not by the pixel's own (F4RHI_RTREFLECT_SOFTGATE)
#define REFL_WATER    1024u // water (F4RHI_RTREFLECT_WATER): t_waterTris holds the water surfaces in view and the `water` pass ran; the resolve marks water pixels (a < 0)
#define REFL_RAWOUT   32768u  // the raw trace goes to DLSS Ray Reconstruction: the resolve also writes u_1, how far each pixel's ray went (ReflectSettings::rawOut)
#define REFL_MOTION   65536u  // the resolve writes u_2, the motion of what a pixel SHOWS (docs\port\mirror_motion.md): the game's motion vectors, but the mirrored
                              // scene's where a mirror is most of what is seen. For the upscaler and frame generation, which follow the surface otherwise.
#define REFL_METAL    16384u // the metal profile (F4RHI_RTREFLECT=metal, with F4RHI_METAL): what is traced is decided for a whole surface, by the mark its material left in
                            // the albedo target's alpha (metal.hlsli), not by a pixel's own gloss or cube map: a chipped surface is one reflector. How much each of
                            // its pixels shows is their gloss's and the composite's business (MetalGain: bare metal reflects more, and in its colour). No water in it
Texture2D<float4>   t_waterGeo  : register(t24);   // the water pass's: rg the water's normal (octahedral), b distance from the camera (0: no water at this traced pixel)
Texture2D<float4>   t_waterRaw  : register(t25);   // rgb what the mirror ray met, a 1 if it met anything
struct WaterTri { float3 a, b, c; };               // scene space
StructuredBuffer<WaterTri> t_waterTris : register(t26);

#define REFL_WET      131072u // wet ground (rt_wet.hlsli): what is traced, how it faces and how smooth it is are the rain's business; the resolve gives rgb = light for the specular target, a = how wet
#define REFL_DOME     262144u // t_waterRaw is the whole sky (SkyToMap below; rhi\rt\rt_sky_game.inl) in the passes that do not read the water's ray
GbufView View() { return GbufMake(r_texSize, r_scale); }
uint2 TracedSize(GbufView v) { return (uint2(v.rect) + r_ratio - 1) / r_ratio; }

// The sky in a direction the picture does not show. The layout is clouds.hlsli's SkyToMap.
float3 SkySeen(float3 d)
{
    if (!(r_flags & REFL_DOME)) return Sky(d);
    float3 m = float3(d.xy, max((d.z + 0.05) / 1.05, 0)); m /= abs(m.x) + abs(m.y) + m.z; return max(t_waterRaw.SampleLevel(g_clampSampler, float2(m.x + m.y, m.x - m.y) * 0.5 + 0.5, 0).rgb, 0);
}
// ---- geometry on the traced grid: rg the normal (octahedral), b = alpha + 2 * source, a = distance (0: not traced) --
float2 OctEnc(float3 n)
{
    n /= abs(n.x) + abs(n.y) + abs(n.z); float2 e = n.xy;
    if (n.z < 0) e = (1 - abs(e.yx)) * float2(e.x >= 0 ? 1 : -1, e.y >= 0 ? 1 : -1);
    return e;
}
float3 OctDec(float2 e)
{
    float3 n = float3(e, 1 - abs(e.x) - abs(e.y)); float t = saturate(-n.z);
    n.x += n.x >= 0 ? -t : t; n.y += n.y >= 0 ? -t : t; return normalize(n);
}
// pick: the pixel of the block the traced pixel stands for (REFL_PICK; 0 0 otherwise), added to the normal's two
// numbers as 4 x pick (they lie in -1..1; with pick 0 0 they are stored as they always were).
float2 GeoPick(float4 g) { return floor((g.xy + 1.5) * 0.25); }
float4 PackGeo(float3 n, float alpha, uint source, float dist, uint2 pick) { return float4(OctEnc(n) + 4.0 * pick, alpha + 2.0 * source, dist); }
void UnpackGeo(float4 g, out float3 n, out float alpha, out uint source) { n = OctDec(g.xy - 4.0 * GeoPick(g)); source = uint(g.z * 0.5); alpha = g.z - 2.0 * source; }
// The centre of the game's pixel that traced pixel h (geometry g) stands for.
float2 GeoPixel(int2 h, float4 g) { return float2(h * (int)r_ratio) + GeoPick(g) + 0.5; }
// How much of the traced result a surface shows (rt_reflect_weight.hlsli, ReflCoverage), less the fade-out toward r_maxDist.
// A colour that can be accumulated: a number that is not one (an overflowed highlight in last frame's picture, a light
// record gone wrong) would otherwise stay in the history and spread through the filter as a black patch that still
// takes the game's cube map away.
float3 Finite(float3 c) { c = max(c, 0); return all(c < 1e30) ? c : 0; }   // (max(NaN, 0) is 0; an infinity fails the comparison)
#define t_albedoMark t_waterGeo                       // REFL_METAL: the game's target 26 as it is stored, for its alpha
#define REFL_MARKED   524288u // materials carry F4RHI_METAL's marks: a marked pixel's reflection is raised to metal's by the composite (MetalGain), so the game's own cube-map weight must not raise it here as well (twice: white guns under path tracing in 0.8.3)
bool MetalAt(int2 px) { return MetalMark(t_albedoMark.Load(int3(px, 0)).a) >= 0; }
Texture2D<float4> t_marks : register(t27);           // the game's target 26 in every pass (t24 is the water's while there is water)
float EnvGain(int2 px) { return (r_flags & REFL_MARKED) && MetalMark(t_marks.Load(int3(px, 0)).a) >= 0 ? 0.0 : r_envGain; }
// REFL_METAL: gloss and strength of the metal around a pixel, so that the lobe is the surface's and not a chip's
float2 MetalAround(GbufView v, int2 px, float2 own)
{
    static const int2 kAt[8] = { int2(-2, 0), int2(2, 0), int2(0, -2), int2(0, 2), int2(-4, -4), int2(4, -4), int2(-4, 4), int2(4, 4) };
    float2 s = own; float w = 1;
    for (int k = 0; k < 8; ++k) { int2 q = clamp(px + kAt[k], 0, int2(v.rect) - 1); if (MetalAt(q)) { s += t_material.Load(int3(q, 0)).xy; w += 1; } }
    return s / w;
}
float Cover(float4 m, float dist)
{
    float c = ReflCoverage(m, r_glossMin, r_glossFade, r_strengthMin);
    if (r_maxDist > 0) c *= saturate((r_maxDist - dist) / max(r_maxDist * r_maxDistFade, 1.0));
    return c;
}
// Is the game's pixel px one to trace from? (the material first: most pixels end there, with one read)
// (sideOnly: not if it faces up)
bool Wanted(GbufView v, uint2 px, out float4 m, out float3 pos, out float dist, bool sideOnly = false)
{
    pos = 0; dist = 0; m = t_material.Load(int3(px, 0));
    if (r_flags & REFL_METAL) {
        if (!MetalAt(px) || abs(m.w * 255 - 1) < 0.25) return false;
        m.xy = MetalAround(v, px, m.xy);
        return Cover(m, 0) > 0 && GbufSurface(v, px, pos, dist) && Cover(m, dist) > 0;
    }
    if (ReflCoverage(m, r_glossMin, r_glossFade, r_strengthMin) <= 0) return false;
    if ((r_flags & REFL_ENVONLY) && t_envmap.Load(int3(px, 0)).y <= 0.5 / 255) return false;
    if (!GbufSurface(v, px, pos, dist)) return false;
    if (sideOnly && GbufNormal(px).z > r_groundZ) return false;
    return Cover(m, dist) > 0;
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
#define SRC_SCREEN 0u   // last frame's lit colour
#define SRC_SHADED 1u   // lit here
#define SRC_SKY_SCREEN 2u
#define SRC_SKY 3u      // cube map or ambient
// REFL_MISSKEEP: the share of the game's cube-map term a ray's result takes the place of (and the ray's colour is scaled by)
float Met(uint source) { return !(r_flags & REFL_MISSKEEP) ? 1.0 : source == SRC_SKY ? 0.0 : source == SRC_SHADED ? r_shadedKeep : 1.0; }

// ---- the lobe -------------------------------------------------------------------------------------------------------
// A visible normal of the GGX distribution (Heitz 2018), in the frame where the surface normal is z. ve: the view vector.
float3 SampleVndf(float3 ve, float a, float2 u)
{
    float3 vh = normalize(float3(a * ve.x, a * ve.y, ve.z));
    float lensq = dot(vh.xy, vh.xy);
    float3 t1 = lensq > 1e-8 ? float3(-vh.y, vh.x, 0) / sqrt(lensq) : float3(1, 0, 0), t2 = cross(vh, t1);
    float r = sqrt(u.x), phi = 6.2831853 * u.y, p1 = r * cos(phi), p2 = r * sin(phi), s = 0.5 * (1 + vh.z);
    p2 = (1 - s) * sqrt(max(0, 1 - p1 * p1)) + s * p2;
    float3 nh = p1 * t1 + p2 * t2 + sqrt(max(0, 1 - p1 * p1 - p2 * p2)) * vh;
    return normalize(float3(a * nh.x, a * nh.y, max(1e-6, nh.z)));
}

// ---- what a ray brings back -----------------------------------------------------------------------------------------
// Last frame's lit colour of the scene point `at` (or, sky: of the direction `dir`), if the camera sees it this frame.
// Seen = it projects into the picture and the depth buffer holds that very point there (a surface in front hides it,
// and what lies behind another surface is not it). The colour comes from where that pixel's surface was last frame.
// spread (pixels): above 0 the colour is the mean of four reads that far apart (for a ray that stands for many pixels).
bool ScreenColor(GbufView v, float3 at, float3 dir, float3 n, bool haveNormal, bool sky, out float3 color, float spread = 0)
{
    color = 0;
    float4 c = mul(r_worldToClip, float4(sky ? g_cameraPos + dir * 1e6 : at, 1)); if (c.w <= 0) return false;
    float2 uv = GbufUv(c); if (!GbufInside(uv)) return false;
    int2 px = GbufPixel(v, uv); float raw = t_depth.Load(int3(px, 0));
    float2 prevUv;
    if (sky) {
        // a miss: the sky there (its motion vector is zero: it moves with the camera's rotation alone), or something
        // far away in that direction that the ray was too short to reach (from so far the parallax between the
        // camera and the reflecting point no longer matters)
        if (GbufIsFirstPerson(raw)) return false;
        if (!GbufIsSky(raw)) {
            if (length(GbufPosition(v, px + 0.5, raw) - g_cameraPos) < r_farScreen) return false;
            prevUv = uv + GbufMotion(px) + (r_prevJitter - r_jitter);
        } else {
            // water (spread): a branch beside this pixel has its colour in the sky's own edge pixels, which the waves would draw as fine lines
            if (spread > 0) { static const int2 kAround[4] = { int2(4, 0), int2(-4, 0), int2(0, 4), int2(0, -4) }; for (int e = 0; e < 4; ++e) if (!GbufIsSky(t_depth.Load(int3(clamp(px + kAround[e], 0, int2(v.rect) - 1), 0)))) return false; }
            float4 pc = mul(g_worldToPrevClip, float4(g_prevCameraPos + dir * 1e6, 1)); if (pc.w <= 0) return false;
            prevUv = GbufUv(pc) + r_prevJitter;
        }
    } else {
        if (GbufIsSky(raw) || GbufIsFirstPerson(raw)) return false;
        float3 p = GbufPosition(v, px + 0.5, raw), toCam = g_cameraPos - at; float dh = length(toCam), ds = length(p - g_cameraPos);
        float3 np = GbufNormal(px);
        float slope = max(abs(dot(np, toCam)) / max(dh, 1e-3), 0.05);
        if (abs(ds - dh) > dh * (0.004 + 1.5 * v.invRect.y / slope) + 1.0) return false;
        if (haveNormal && dot(np, n) < 0.25) return false;   // the other side of a thin thing
        prevUv = uv + GbufMotion(px) + (r_prevJitter - r_jitter);
    }
    if (!GbufInside(prevUv)) return false;
    if (spread > 0) {
        float2 s = spread * v.invRect;
        for (int k = 0; k < 4; ++k) color += max(t_prevColor.SampleLevel(g_clampSampler, GbufSampleUv(v, prevUv + s * float2((k & 1) ? 0.5 : -0.5, (k & 2) ? 0.5 : -0.5)), 0).rgb, 0);
        color *= 0.25; return true;
    }
    color = max(t_prevColor.SampleLevel(g_clampSampler, GbufSampleUv(v, prevUv), 0).rgb, 0);
    return true;
}
// A hit lit here, as the indirect-light pass lights its hits (rt_gi.hlsl): what the game's deferred passes would put
// on that surface, less everything the per-instance record does not know (texture detail, normal maps, fog).
#ifdef RT_PATH
#define PT_ALPHA_MIN 0.12   // (a mirrored thing shows its own shine sharper than bounced light needs it)
float3 Thrown(float3 albedo) { return lerp(albedo, Luma(albedo).xxx, saturate(g_pad2)); }   // (as rt_gi.hlsl)
float3 SunTint(float3 light, float share, float3 d) { return light; }
float3 PathTail(uint2 px, uint k, float3 at, RtHit h, float3 d) { return g_offscreenBounce * Sky(h.normal); }
#include "rt_path.hlsli"
#endif
float3 ShadeHit(uint2 h, float3 at, float3 d, RtHit ht)
{
#ifdef RT_PATH
    return PathLight(h, g_frame, at, d, ht, g_ptBounces);
#endif
    if (ht.back && (g_flags & RT_FLAG_BACK_BLACK)) return 0;
    float3 from = at + ht.normal * g_rayBias, light = Sky(ht.normal) * r_hitAmbient;
    if (g_flags & RT_FLAG_SUN) {
        float nl = dot(ht.normal, g_toSun);
        g_solidFirst = true; if (nl > 0) light += g_sunColor * nl * Visibility(from, SunSample(float2(Rand(h, g_frame, 2), Rand(h, g_frame, 3))), 0, g_shadowRayLength);
    }
    light += LocalLights(at, ht.normal, from, Rand(h, g_frame, 4), Rand(h, g_frame, 5));
    return ht.emissive + ht.albedo * light;
}

#include "rt_water.hlsli"
#include "rt_wet.hlsli"
// r_sparse: the pixel of a block (2 x 1, 2 x 2) that gets the ray this frame. Drawn afresh each frame, block by block. The pixel then shows its ray times
// the block's size and the others nothing: right on average, and no two pixels ever share a ray, which is what Ray Reconstruction can average away. (A ray shown by a whole
// block of 2 x 2 or 4 x 4 pixels is a light square to it, a detail it keeps.)
// The trace is dispatched a thread a block, not a thread a pixel: rays then fill the graphics card's waves instead of one lane in four of each.
uint2 SparseBlock() { return uint2(2, r_sparse == 2 ? 1 : 2); }
uint2 Chosen(uint2 b) { const uint k = (Pcg(b.x + Pcg(b.y + Pcg(g_frame + 0x51ed270bu))) >> 8) % r_sparse, w = SparseBlock().x; return uint2(k % w, k / w); }
[numthreads(8, 8, 1)]
void trace(uint3 id : SV_DispatchThreadID)
{
    GbufView v = View(); uint2 h = id.xy, px = h * r_ratio;
    if (r_sparse > 1) {   // (ratio 1) this thread's block: all of it marked as not traced, then the chosen pixel goes on
        const uint2 size = SparseBlock(), b = id.xy, c0 = b * size, take = Chosen(b);
        for (uint k = 0; k < r_sparse; ++k) { const uint2 o = uint2(k % size.x, k / size.x); if (any(o != take)) { u_0[c0 + o] = float4(0, 0, 0, -1); u_1[c0 + o] = 0; } }
        h = px = c0 + take;
    }
    if (any(px >= uint2(v.rect))) return;
    float4 raw = float4(0, 0, 0, -1), geo = 0; float3 pos; float dist; float4 m; uint2 pick = 0;
    // REFL_NOGROUND: a pixel that does not face up is taken first (a rail over the road); an up-facing one is taken if the
    // block has no other, and then asked whether it is ground
    const bool sort = (r_flags & REFL_NOGROUND) != 0;
    float wetS = 0; float3 wetN = 0; bool want;
    if (r_flags & REFL_WET) { wetS = WetAt(v, px, pos, dist, wetN); want = wetS > 0; m = 0; } else want = Wanted(v, px, m, pos, dist, sort);
    if (!want && !(r_flags & REFL_WET) && (r_flags & REFL_PICK)) {
        for (uint k = 1; k < r_ratio * r_ratio && !want; ++k) {
            uint2 o = uint2(k % r_ratio, k / r_ratio), q = h * r_ratio + o; if (any(q >= uint2(v.rect))) continue;
            if (Wanted(v, q, m, pos, dist, sort)) { want = true; px = q; pick = o; }
        }
    }
    if (!want && sort) {
        px = h * r_ratio; want = Wanted(v, px, m, pos, dist, false);
        if (!want && (r_flags & REFL_PICK)) {
            for (uint k = 1; k < r_ratio * r_ratio && !want; ++k) {
                uint2 o = uint2(k % r_ratio, k / r_ratio), q = h * r_ratio + o; if (any(q >= uint2(v.rect))) continue;
                if (Wanted(v, q, m, pos, dist, false)) { want = true; px = q; pick = o; }
            }
        }
        if (want && GroundLike(pos)) want = false;
    }
    {
        if (want) {
            float3 n = GbufNormal(px), toEye = normalize(g_cameraPos - pos);
            float alpha = ReflAlpha(m.x); if (r_flags & REFL_WET) { n = wetN; alpha = WetAlpha(wetS); } const float a = min(alpha, r_alphaCap);
            if (dot(n, toEye) < 0.02) n = normalize(n + toEye * (0.02 - dot(n, toEye)));   // a bump-mapped normal facing away from the eye
            float3 t, b; Basis(n, t, b);
            float3 ve = float3(dot(toEye, t), dot(toEye, b), dot(toEye, n));
            float3 hv = SampleVndf(ve, a, float2(Rand(h, g_frame, 0), Rand(h, g_frame, 1)));
            float3 ld = reflect(-ve, hv); if (ld.z < 0.01) ld.z = 0.02 - ld.z;                // (below the surface: mirrored back above it)
            float3 d = normalize(t * ld.x + b * ld.y + n * ld.z), from = pos + n * Bias(dist);
            RtHit ht; float3 c; uint source; float tHit = 0; bool self = false;
            const bool faint = (r_flags & REFL_WET) && WetShare(wetS, dot(n, toEye)) < 0.075;   // hardly to be seen on damp ground at one's feet: the sky's light will do
            // Paper and leaves lie a little above the wet ground, and a ray from just before one would bring its dark underside: it goes on through what it meets from below so close.
            const float3 up = (r_flags & REFL_WET) ? WetGround(v, px, pos, dist, GbufNormal(px)) : 0; const float reach = (r_flags & REFL_WET) && wetS < 0.55 ? 4500.0 : r_rayLength; float gone = 0; bool met = false;
            for (int pass = 0; pass < 3 && !faint; ++pass) {
                met = Closest(from, d, 0, reach - gone, ht);
                if (!(r_flags & REFL_WET) || !met || dot(HIT_FACE(ht), up) > -0.7 || dot(from + d * ht.t - pos, up) > 2.5 + Bias(dist)) break;
                from += d * (ht.t + 0.05); gone += ht.t + 0.05; met = false;
            }
            if (met) {
                float3 at = from + d * ht.t; tHit = gone + ht.t;
                bool haveNormal = g_instances[ht.inst].attrBase != ~0u;
                // the surface itself: a point in the reflector's own plane cannot be seen in it. A bump-mapped normal sends
                // rays into the flat geometry it sits on; what they bring is the surface's own (wet, dark) colour in place
                // of the cube map. Such a ray counts as one that met nothing. (Applied after the branches below, not as
                // one of them: as a first branch the software adapter never finished a frame.)
                self = (r_flags & REFL_MISSKEEP) && abs(dot(HIT_FACE(ht), n)) > 0.5 && abs(dot(HIT_FACE(ht), at - pos)) < 0.5 + Bias(dist) + 0.02 * ht.t;
                if ((r_flags & REFL_REUSE) && ScreenColor(v, at, d, HIT_FACE(ht), haveNormal, false, c)) source = SRC_SCREEN;
                else { c = ShadeHit(h, at, d, ht); source = SRC_SHADED; if (r_flags & REFL_MISSKEEP) c *= r_shadedKeep; }   // (lit without indirect light or texture detail: it takes only this share of the cube map's place, Met)
            } else if ((r_flags & REFL_REUSE) && ScreenColor(v, 0, d, 0, false, true, c)) source = SRC_SKY_SCREEN;
            else {
                source = SRC_SKY;
                if (r_flags & REFL_MISSKEEP) c = 0;   // (the resolve leaves the game's cube map this ray's share)
                else if (r_flags & REFL_SKYCUBE) c = max(t_skyCube.SampleLevel(g_clampSampler, d, sqrt(a) * r_skyMips).rgb, 0);
                else c = SkySeen(d);
            }
            if (self) { c = 0; source = SRC_SKY; tHit = (r_flags & REFL_RAWOUT) ? 0.01 : 0; }   // (REFL_RAWOUT: the surface itself, not the far distance)
            c = Finite(c);
            float l = Luma(c); if (l > r_clampLuma) c *= r_clampLuma / l;   // one ray into the sun's image would take the whole history to fade
            raw = float4(c, tHit); geo = PackGeo(n, alpha, source, min(dist, 60000.0), pick);
        }
    }
    u_0[h] = raw; u_1[h] = geo;
}

// ---- accumulation ---------------------------------------------------------------------------------------------------
// Last frame's accumulation and moments at uv, from the taps that show the same reflector. virt: the lookup is for the
// reflected point's image (target = that point), so the test is "this tap lies in the reflector's plane"; else the
// test is "this tap is the surface point itself, where it was" (tol: allowed difference in distance from last frame's camera).
bool History(GbufView v, int2 size, float2 uv, bool virt, float3 target, float3 pos, float3 n, float alpha, float dist, float expect, float tol, out float4 hist, out float4 mom)
{
    hist = 0; mom = 0; float w = 0;
    float2 pp = (uv * v.rect - 0.5) / r_ratio; int2 ip = int2(floor(pp)); float2 f = pp - ip;
    float3 toTarget = normalize(target - g_prevCameraPos);
    for (int j = 0; j < 4; ++j) {
        int2 o = int2(j & 1, j >> 1), q = ip + o; if (any(q < 0) || any(q >= size)) continue;
        float4 gp = t_geoPrev.Load(int3(q, 0)); if (gp.a <= 0) continue;
        float3 np; float ap; uint sp; UnpackGeo(gp, np, ap, sp);
        // (REFL_STEADY: on a chipped gloss mask the pixel a block is traced from, and with it the lobe's width, changes with the projection jitter; a history
        // refused for that starts again from one ray, which is a dot that blinks. The width may differ by its own size.)
        if (dot(np, n) < ((r_flags & REFL_STEADY) ? 0.9 - 0.25 * saturate((alpha - 0.15) / 0.35) : 0.9) || abs(ap - alpha) > ((r_flags & REFL_STEADY) ? 1.0 * alpha + 0.05 : 0.25 * alpha + 0.02)) continue;
        if (virt) { if (abs(dot(n, g_prevCameraPos + toTarget * gp.a - pos)) > 0.01 * dist + 1.0) continue; }
        else if (abs(gp.a - expect) > tol) continue;
        float wj = (o.x ? f.x : 1 - f.x) * (o.y ? f.y : 1 - f.y);
        hist += t_b.Load(int3(q, 0)) * wj; mom += t_c.Load(int3(q, 0)) * wj; w += wj;
    }
    if (w < 0.05) return false;
    hist /= w; mom /= w; return true;
}

[numthreads(8, 8, 1)]
void temporal(uint3 id : SV_DispatchThreadID)
{
    GbufView v = View(); int2 h = id.xy, size = TracedSize(v); if (any(h >= size)) return;
    float4 geo = t_geo.Load(int3(h, 0)), raw = t_a.Load(int3(h, 0));
    if (geo.a <= 0) { u_0[h] = 0; u_1[h] = 0; u_2[h] = 0; return; }
    float3 n; float alpha; uint source; UnpackGeo(geo, n, alpha, source);

    float3 m1 = 0, m2 = 0; float cnt = 0, invMin = 1e9, invMax = 0, oMax = 0, top = -1, second = 0; float3 topC = 0;   // top, second: the brightest two of the nine; inv: one over the hit distance (a miss: 0); oMax: the brightest of the other eight
    for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
        int2 q = h + int2(x, y); if (any(q < 0) || any(q >= size)) continue;
        float4 c = t_a.Load(int3(q, 0)); if (c.a < 0) continue;
        m1 += c.rgb; m2 += c.rgb * c.rgb; cnt += 1; float iq = c.a > 0 ? 1 / c.a : 0; invMin = min(invMin, iq); invMax = max(invMax, iq); if (x || y) oMax = max(oMax, Luma(c.rgb));
        float lq = Luma(c.rgb); if (lq > top) { second = max(top, 0); top = lq; topC = c.rgb; } else second = max(second, lq);
    }
    // REFL_STEADY: the brightest of the nine is held to twice the next one in their mean as well. Without this one ray into a lamp made its
    // eight neighbours start from a ninth of it where they had no history: a bright spot three traced pixels wide on every uncovered plank.
    if ((r_flags & REFL_STEADY) && cnt > 1 && top > 2 * second + 0.02) { float f = (2 * second + 0.02) / top; m1 -= topC * (1 - f); m2 -= topC * topC * (1 - f * f); }
    m1 = max(m1, 0) / cnt; m2 /= cnt; float3 sd = sqrt(max(0, m2 - m1 * m1));
    // REFL_STEADY: in a dark room one ray in many comes back from a lamp, up to r_clampLuma bright among neighbours that met dark metal; the
    // filter spreads it into a soft dot that lives as long as the history. Such a sample is held to twice the brightest of its eight neighbours.
    if (r_flags & REFL_STEADY) { float l0 = Luma(raw.rgb), lim = 2 * oMax + 0.02; if (l0 > lim) raw.rgb *= lim / l0; }

    float2 pc = GeoPixel(h, geo); int2 fpx = int2(pc);
    float3 view = GbufViewDir(v, pc), pos = g_cameraPos + view * geo.a;
    float expect = length(pos - g_prevCameraPos);
    float tol = expect * (0.01 + 2.0 * r_ratio * v.invRect.y / max(abs(dot(n, view)), 0.02));
    // The history lives on the jittered pixel grid as if there were no jitter (a still view fetches the same pixel
    // every frame, with no resampling blur; the jitter then averages over the pixel's footprint), so the two lookups
    // below leave the jitter out on both sides.
    float2 uvSurface = pc * v.invRect + GbufMotion(fpx);
    float4 sc = mul(g_worldToPrevClip, float4(pos, 1));
    if (sc.w > 0 && !(g_flags & RT_FLAG_STATIC_HISTORY) && length((uvSurface - (GbufUv(sc) + r_jitter)) * v.rect) > 0.75) tol = max(tol, 0.1 * expect);   // the surface moves by itself (rt_denoise.hlsl)
    float4 hist = 0, mom = 0; bool have = false;
    if (!(p_d & 1)) {
        float hitT = raw.a > 0 ? raw.a : 60000.0;
        if (alpha < r_virtualAlpha && !(r_flags & REFL_NOVIRTUAL)) {
            float3 target = pos + view * hitT; float4 vc = mul(g_worldToPrevClip, float4(target, 1));
            if (vc.w > 0) have = History(v, size, GbufUv(vc) + r_jitter, true, target, pos, n, alpha, geo.a, expect, tol, hist, mom);
        }
        if (!have) have = History(v, size, uvSurface, false, pos, pos, n, alpha, geo.a, expect, tol, hist, mom);
    }
    float len = 0, lum = Luma(raw.rgb); float3 color = raw.rgb;
    if (!have && (r_flags & REFL_STEADY)) { color = m1; lum = Luma(m1); len = min(cnt * 0.33, 2); }   // no history: the nine rays around speak for the pixel, not its one
    // .w: did the ray bring anything (REFL_MISSKEEP: a miss off screen did not); accumulated, the share of the lobe that does
    float4 moments = float4(lum, lum * lum, raw.a > 0 ? 1 / raw.a : 0, Met(source));
    if (have) {
        len = hist.a; hist.rgb = Finite(hist.rgb);
        // What the rays met has changed distance (something moved into or out of the reflection): no ray of the
        // neighbourhood comes back from near where the history's came from. Its colour may well lie inside the
        // clamp of a rough surface below, so this is the test that ends such a ghost.
        // (Nine rays say little where only some of the lobe meets anything, so the cut grows with how far outside
        // their range the history lies.)
        if (r_clampK > 0) {
            float beyond = max(mom.z / (1.6 * invMax + 2e-5), 0.6 * invMin / (mom.z + 2e-5));
            if (beyond > 1) len = min(len, max(1.0, float(r_historyMax) / (beyond * beyond * beyond)));
        }
        if (r_clampK > 0) {
            float k = r_clampK * (1 + 8 * saturate(alpha / 0.35));
            // REFL_STEADY, nothing moving (camera in place, the surface's motion vector under a tenth of a pixel): nine one-ray samples say little about
            // what a history of dozens holds, and cutting it to three frames each time they disagree is the boil on dark metal. The clamp is four times
            // as wide and does not shorten the history; a change in what the rays meet is still caught by the distance test above.
            const bool still = (r_flags & REFL_STEADY) && length(GbufMotion(fpx) * v.rect) < 0.1 && length(g_cameraPos - g_prevCameraPos) < 0.02;
            float3 slack = (k * sd + 0.03 * (m1 + 0.05)) * (still ? 4 : 1), c = clamp(hist.rgb, m1 - slack, m1 + slack);
            if (!still && any(abs(c - hist.rgb) > 0.25 * (hist.rgb + 0.02))) len = min(len, 3);
            hist.rgb = c;
        }
        float a = 1 / (len + 1);
        color = lerp(hist.rgb, raw.rgb, a); moments = lerp(mom, moments, a);
    }
    len = min(len + 1, max(4.0, float(r_historyMax) * saturate(alpha / 0.15 + 0.5)));   // a smooth surface's one ray is nearly exact: less to accumulate, more to ghost
    float var = max(0, moments.y - moments.x * moments.x);
    if (len < 4) var = max(var, Luma(sd * sd));
    u_0[h] = float4(color, len); u_1[h] = moments; u_2[h] = float4(color, var / len);
}

// ---- spatial filter -------------------------------------------------------------------------------------------------
static const float kTap[3] = { 3.0 / 8, 1.0 / 4, 1.0 / 16 };
[numthreads(8, 8, 1)]
void atrous(uint3 id : SV_DispatchThreadID)
{
    GbufView v = View(); int2 h = id.xy, size = TracedSize(v); if (any(h >= size)) return;
    float4 c = t_a.Load(int3(h, 0)), geo = t_geo.Load(int3(h, 0));
    if (geo.a <= 0) { u_0[h] = 0; return; }
    float3 n; float alpha; uint source; UnpackGeo(geo, n, alpha, source);
    // the reach, in traced pixels: the blur the lobe gives the reflected picture (its angle, seen from the eye across
    // surface distance + hit distance), capped
    float tHit = t_b.Load(int3(h, 0)).a; if (tHit <= 0) tHit = 60000.0;
    float sigma = min(r_blurPixels, r_lobeBlur * min(alpha, r_alphaCap) * tHit / (tHit + geo.a) / r_pixelAngle);
    if (sigma < 0.3) { u_0[h] = c; return; }
    float var = 0, vw = 0;
    for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
        int2 q = h + int2(x, y); if (any(q < 0) || any(q >= size)) continue;
        float k = (x ? 1 : 2) * (y ? 1 : 2); var += t_a.Load(int3(q, 0)).a * k; vw += k;
    }
    float lumScale = 1 / (r_sigma * sqrt(max(var / vw, 0)) + 1e-3), lum = Luma(c.rgb), inv2s2 = 1 / (2 * sigma * sigma);
    float3 pos = g_cameraPos + GbufViewDir(v, GeoPixel(h, geo)) * geo.a;
    // How alike the normals must be. REFL_STEADY: a rough surface's lobe is far wider than the 64th power allows for (it halves at 8 degrees), and on a
    // bump-mapped one no neighbour passes it; the power follows the lobe, 64 up to roughness 0.15 and 8 from 0.42.
    const bool steady = (r_flags & REFL_STEADY) != 0; const float rr = 0.15 / max(alpha, 0.15), facing = steady ? max(64 * rr * rr, 8) : 64, slope = steady ? 0.25 + 0.5 * alpha : 0.25;
    float w0 = kTap[0] * kTap[0]; float3 sum = c.rgb * w0; float varSum = c.a * w0 * w0, wSum = w0;
    for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx) {
        if (!dx && !dy) continue;
        int2 o = int2(dx, dy) * (int)p_a, q = h + o; if (any(q < 0) || any(q >= size)) continue;
        float4 gq = t_geo.Load(int3(q, 0)); if (gq.a <= 0) continue;
        float3 nq; float aq; uint sq; UnpackGeo(gq, nq, aq, sq);
        float4 cq = t_a.Load(int3(q, 0));
        float3 off = g_cameraPos + GbufViewDir(v, GeoPixel(q, gq)) * gq.a - pos;
        float w = kTap[abs(dx)] * kTap[abs(dy)] * exp(-dot(o, o) * inv2s2)
                * exp(-abs(dot(n, off)) / (slope * length(off) + 0.001 * geo.a))
                * pow(saturate(dot(n, nq)), facing)
                * exp(-abs(aq - alpha) / (0.3 * alpha + 0.01))
                * exp(-abs(Luma(cq.rgb) - lum) * lumScale);
        sum += cq.rgb * w; varSum += cq.a * w * w; wSum += w;
    }
    float3 mean = sum / wSum;
    // REFL_METAL and REFL_STEADY, the last round: a traced pixel in a groove or on an edge has no neighbour that faces its way, so nothing above has averaged it, and its few rays
    // stand as a light dot. It may be a quarter brighter than the second brightest of the eight around it, whichever way they face, and twice their mean.
    if ((r_flags & (REFL_METAL | REFL_STEADY)) && p_a >= 4) {
        float l1 = 0, l2 = 0, all = 0; uint count = 0;
        for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
            int2 q = h + int2(x, y); if ((!x && !y) || any(q < 0) || any(q >= size) || t_geo.Load(int3(q, 0)).a <= 0) continue;
            float l = Luma(t_a.Load(int3(q, 0)).rgb); if (l > l1) { l2 = l1; l1 = l; } else if (l > l2) l2 = l; all += l; ++count; }
        float l0 = Luma(mean), most = min(1.25 * l2, 2 * all / max(count, 1u)) + 0.002;
        if (count >= 3 && l0 > most) mean *= most / l0;
    }
    u_0[h] = float4(mean, varSum / (wSum * wSum));
}

// ---- water (REFL_WATER) ---------------------------------------------------------------------------------------------
// The game draws water after its lighting, into the lit scene, and writes neither the G-buffer nor depth: nothing above
// knows a pixel is water. So the water surfaces in view arrive as a short list of triangles (t_waterTris; they are NOT
// in the ray-tracing scene, whose other users would meet them), and the camera's own ray is intersected with the list:
// water is seen where it lies in front of what the depth buffer holds.
//   water     on the traced grid: the camera ray of the traced pixel's centre against the list, then ONE mirror ray off
//             the flat water (no lobe and no random number: the result is the same every frame the camera stands
//             still, so it needs no accumulation and gives Ray Reconstruction nothing to mistake for detail). What it
//             meets is taken as the trace pass takes it, but lit without random choices (ambient and the sun only);
//             a ray that meets nothing brings nothing, and the game's own water reflection stays.
//             u_0: rgb, a = how far the ray went (0: it met nothing). u_1: rg normal, b distance from the camera (0: no water), a the bed's depth
//             straight below plus 1, below 0 where the sun does not reach the water.
//   resolve   a pixel is water where the plane of a neighbouring traced pixel's water lies in front of its depth:
//             the result is rgb = the reflection, a = MINUS the share of the game's water colour it replaces
//             (Schlick's Fresnel for water x r_waterGain, at most r_waterCap). The negative sign is what tells the
//             Direct3D 11 side to blend it into the lit scene after the game's water instead of adding it to the
//             specular light.
// The centre of traced pixel h as the frame was drawn, for the UNJITTERED centre of its block: the ray's direction
// then does not move with the projection jitter.
// Where the point p of the scene was in last frame's picture, less where pixel centre pc is now (GbufMotion's convention). What a flat mirror shows
// moves like a real thing standing as far behind the mirror as the mirrored one stands before it: p = eye + ray x (way to the mirror + way from it).
float2 MotionOf(GbufView v, float2 pc, float3 p, float2 none) { float4 c = mul(g_worldToPrevClip, float4(p, 1)); return c.w > 0 ? GbufUv(c) + r_jitter - pc * v.invRect : none; }
static float2 s_shown;        // u_2 of the pixel resolve is at
// With r_waterFlags & 4 it is the pixel's own place instead, which moves with the jitter: an upscaler (or the game's own temporal anti-aliasing) then
// gathers a finer mirror picture from frame to frame, as it does of everything else. Held still it saw one ray a pixel for ever, and drew the blocks.
float2 WaterHeld(GbufView v) { return (r_waterFlags & 4) ? 0 : r_jitter * v.rect; }
float2 WaterCentre(GbufView v, int2 h) { return (float2(h) + 0.5) * r_ratio + WaterHeld(v); }
float3 ShadeHitStill(float3 at, RtHit ht)
{
    if (ht.back && (g_flags & RT_FLAG_BACK_BLACK)) return 0;
    float3 from = at + ht.normal * g_rayBias, light = Sky(ht.normal) * r_hitAmbient;
    if (g_flags & RT_FLAG_SUN) { float nl = dot(ht.normal, g_toSun); if (nl > 0) light += g_sunColor * nl * Visibility(from, g_toSun, 0, g_shadowRayLength); }
    return ht.emissive + ht.albedo * light;
}
// How far along the ray level water must lie in front of the scene: 0.005 units straight up. Water level with a surface (a film of algae) was water in one
// frame and not in the next, by the rounding of the depth.
float WaterLead(float3 n, float den) { return all(n.xy == 0) ? 0.005 / max(-den, 1e-4) : 0; }
[numthreads(8, 8, 1)]
void water(uint3 id : SV_DispatchThreadID)
{
    GbufView v = View(); int2 h = id.xy, size = TracedSize(v); if (any(h >= size)) return;
    float4 raw = 0, geo = 0;
    float2 pc = WaterCentre(v, h); float3 dir = GbufViewDir(v, pc), o = g_cameraPos;
    float3 d = float3(abs(dir.x) > 1e-6 ? dir.x : 1e-6, abs(dir.y) > 1e-6 ? dir.y : 1e-6, abs(dir.z) > 1e-6 ? dir.z : 1e-6);
    float3 t0 = (r_waterMin - o) / d, t1 = (r_waterMax - o) / d, lo = min(t0, t1), hi = max(t0, t1);
    if (max(max(lo.x, lo.y), max(lo.z, 0)) <= min(min(hi.x, hi.y), min(hi.z, r_waterMaxDist))) {
        float best = 1e30; float3 bn = 0;
        for (uint i = 0; i < r_waterCount; ++i) {
            WaterTri w = t_waterTris[i];
            float3 e1 = w.b - w.a, e2 = w.c - w.a, p = cross(dir, e2); float det = dot(e1, p); if (abs(det) < 1e-12) continue;
            float f = 1 / det; float3 s = o - w.a; float u = f * dot(s, p); if (u < 0 || u > 1) continue;
            float3 q = cross(s, e1); float vv = f * dot(dir, q); if (vv < 0 || u + vv > 1) continue;
            float t = f * dot(e2, q); if (t > 1 && t < best) { best = t; bn = cross(e1, e2); }
        }
        if (best < r_waterMaxDist) {
            float3 n = normalize(bn); if (dot(n, dir) > 0) n = -n;
            int2 px = clamp(int2(pc), 0, int2(v.rect) - 1); float rawD = t_depth.Load(int3(px, 0));
            float dist = GbufIsSky(rawD) ? 1e30 : length(GbufPosition(v, px + 0.5, rawD) - o);
            // The depth is that pixel's, along the ray through ITS centre, half a pixel from this one: seen at a low angle
            // the bed's distance changes by more over half a pixel than shallow water lies above it. So the water's
            // plane is met with that pixel's own ray before the two are compared (as WaterAt does for every pixel).
            float3 dc = GbufViewDir(v, px + 0.5); float denc = dot(n, dc), front = denc < -1e-4 ? dot(n, dir * best) / denc : best;
            // seen from above (n.z: the scene's up; a waterfall's sheet and the surface seen from below are left alone), in front of the scene
            if (!GbufIsFirstPerson(rawD) && front + WaterLead(n, denc) < dist && n.z > 0.5 && dot(n, dir) < -0.01) {
                g_rtBody = RT_BODY_ALL;
                float3 pos = o + dir * best, rd = reflect(dir, n), from = pos + n * Bias(best);
                RtHit ht; float3 c = 0; float met = 0;   // met: how far the ray went (0: it brought nothing)
                if (Closest(from, rd, 0, r_waterReach, ht)) {
                    float3 at = from + rd * ht.t; met = max(ht.t, 1);
                    if (!((r_flags & REFL_REUSE) && ScreenColor(v, at, rd, ht.normal, g_instances[ht.inst].attrBase != ~0u, false, c, 0.5 * r_ratio))) c = ShadeHitStill(at, ht);
                    c = Finite(c); float l = Luma(c); if (l > r_clampLuma) c *= r_clampLuma / l;
                } else if ((r_waterFlags & 2) && (r_flags & REFL_REUSE)) {
                    // Nothing within reach: the sky, or land further off, if the camera sees it in that direction. Where it does not (beyond the
                    // picture's edge, or behind a trunk on this shore), the soft mean of a dozen places around, taken from the picture mirrored at
                    // its edge, giving way to the sky's mean colour: water at one's feet mirrors the sky overhead. (It was the edge's own colour,
                    // or the first free place beside it: the edge's row drawn out into upright streaks, with hard bands where a tree stood in it.)
                    float seen = 0; float4 cs = mul(r_worldToClip, float4(o + rd * 1e6, 1));
                    if (cs.w > 0) {
                        const float2 uv = GbufUv(cs), in_ = clamp(uv, 0.03, 0.97), out_ = abs(uv - in_); const float edge = saturate(max(out_.x, out_.y) / 0.03);
                        float3 sharp = 0; const bool direct = edge < 1 && ScreenColor(v, 0, rd, 0, false, true, sharp, r_ratio); seen = saturate(1 - 1.5 * max(out_.x, out_.y));
                        if (!direct || edge > 0) {
                            const float2 mid = in_ - clamp(uv - in_, -0.3, 0.3), inward = float2(1, mid.y < 0.5 ? 1 : -1); float4 sum = 0;
                            for (int k = 0; k < 12; ++k) {
                                const float2 by = float2(((k & 3) - 1.5) * 0.13 + ((k >> 2) - 1) * 0.04, (k >> 2) * 0.09); float3 q;
                                const float2 at = clamp(mid + by * inward, 0.02, 0.98);
                                if (ScreenColor(v, 0, GbufViewDir(v, at * v.rect), 0, false, true, q, 24)) sum += float4(q, 1) * exp(-20 * dot(by, by));
                            }
                            const float3 soft = (r_flags & REFL_DOME) ? SkySeen(rd) : lerp(Sky(rd), sum.rgb / max(sum.a, 1e-4), saturate(sum.a / 2)); c = direct ? lerp(sharp, soft, edge) : soft;   // (few places free: mostly the mean colour, so that none of them shows when it goes)
                        } else c = sharp;
                    }
                    c = lerp(SkySeen(rd), c, seen * seen * (3 - 2 * seen)); met = 60000;
                    c = Finite(c); float l = Luma(c); if (l > r_clampLuma) c *= r_clampLuma / l;
                }
                float under = 0, lit = 1;
                if (r_waterDepth + r_foam + r_waveTall > 0) {
                    under = Closest(pos - n * 0.5, float3(0, 0, -1), 0, kWaterDeep, ht) ? ht.t : kWaterDeep;
                    if (g_flags & RT_FLAG_SUN) lit = Luma(Visibility(from, g_toSun, 0, g_shadowRayLength)) > 0.5;
                }
                raw = float4(c, met); geo = float4(OctEnc(n), best, lit > 0 ? under + 1 : -under - 1);
            }
        }
    }
    u_0[h] = raw; u_1[h] = geo;
}
// The slope of the waves at a place in the world: four trains of them, each left out where a pixel (foot units wide there) no longer shows it.
float2 Waves(float2 p, float foot)
{
    static const float4 kWave[4] = { float4(0.94, 0.34, 210, 0.016), float4(0.62, -0.78, 122, 0.014), float4(-0.42, 0.91, 71, 0.013), float4(0.99, -0.12, 39, 0.011) };   // direction, length, steepness
    float2 s = 0;
    for (int i = 0; i < 4; ++i) { float k = 6.2831853 / kWave[i].z; s += kWave[i].xy * (kWave[i].w * saturate(kWave[i].z / (3 * foot) - 0.5) * cos(k * dot(kWave[i].xy, p) - sqrt(686 * k) * r_rippleTime + 1.7 * i)); }
    return s;
}
// Is the game's pixel px water? o: rgb light to add, a = WaterPack of what stays of the picture under it.
bool WaterAt(GbufView v, uint2 px, out float4 o)
{
    o = 0; float rawD = t_depth.Load(int3(px, 0)); if (GbufIsFirstPerson(rawD)) return false;
    float2 pc = px + 0.5; float3 dir = GbufViewDir(v, pc);
    float dist = GbufIsSky(rawD) ? 1e30 : length(GbufPosition(v, pc, rawD) - g_cameraPos);
    int2 size = TracedSize(v); float2 u = (pc - WaterHeld(v)) / r_ratio - 0.5;
    // the surface here, from the four traced pixels around
    float3 n = 0; float t = 0, wAll = 0, under = 0, sun = 0;
    for (int m = 0; m < 4; ++m) {
        int2 k = int2(m & 1, m >> 1), q = int2(floor(u)) + k; if (any(q < 0) || any(q >= size)) continue;
        float4 g = t_waterGeo.Load(int3(q, 0)); if (g.z <= 0) continue;
        float3 gn = OctDec(g.xy); float den = dot(gn, dir); if (den > -0.01) continue;
        float gt = dot(gn, GbufViewDir(v, WaterCentre(v, q)) * g.z) / den; if (gt <= 0 || gt + WaterLead(gn, den) >= dist) continue;   // that water's plane at this pixel: behind the scene here
        float2 f = u - floor(u); float w = (k.x ? f.x : 1 - f.x) * (k.y ? f.y : 1 - f.y) + 0.01;
        n += gn * w; t += gt * w; under += (abs(g.w) - 1) * w; sun += (g.w > 0) * w; wAll += w;
    }
    if (wAll <= 0) return false;
    n = normalize(n); t /= wAll;
    { const float4 cs = mul(r_worldToClip, float4(g_cameraPos + dir * t, 1)); if (cs.z <= 0) return false; }   // nearer than the near plane: the game has cut its water away here, and shows what lies under it
    WaterPoint p; p.dir = dir; p.dist = t; p.under = max(under / wAll, 0); p.sun = (g_flags & RT_FLAG_SUN) ? sun / wAll : 0; p.way = min(dist - t, 1e4);
    float facing = max(-dot(n, dir), 0.02), foot = t * r_pixelAngle / r_ratio / facing; p.world = g_cameraPos.xy + dir.xy * t + r_rippleAt;
    // waves: lower over a shallow bed, lower where the wind is weak; a pixel looks a little further on where the surface has sunk below the sheet
    // The eye close above the surface (going under, or swimming): waves as tall as its height would jump about before it, and all of it would go at
    // once as the eye passes the sheet. The waves sink first, then the rest gives way to the game's own water.
    const float above = -dot(n, dir) * t, near_ = smoothstep(1, 14, above);
    float2 slope = r_ripple * near_ * Waves(p.world, foot); float crest = 0, lost = 0;
    if (r_waveTall > 0) {
        float gust = 0.55 + 0.75 * WaterNoise(p.world / 1900 + r_rippleTime * 0.02), tall = r_waveTall * gust * saturate(p.under / (3 * r_waveTall)) * (1 + saturate((p.under - 500) / 900)) * ((g_flags & RT_FLAG_SUN) ? 1 : 0.3) * smoothstep(0.5, 3.5, above / r_waveTall);
        if (tall > 0.05) {
            float3 w = WaveField(p.world, foot, lost); float2 on = dir.xy * (tall * (1 - w.z) / max(facing, 0.12));
            w = WaveField(p.world + on, foot, lost); slope += w.xy * tall; lost *= tall; crest = w.z * saturate(gust);
        }
    }
    float3 nw = normalize(float3(n.xy / max(n.z, 0.1) - slope, 1));
    {   // the waves tilt the mirror: this pixel shows what the flat one shows at the pixel whose ray leaves in the same direction
        float3 seen = reflect(reflect(dir, nw), n);
        if (dot(n, seen) < -0.012) { float4 cs = mul(r_worldToClip, float4(g_cameraPos + seen * 1e5, 1));
            if (cs.w > 0) { float2 un = (GbufUv(cs) + ((r_waterFlags & 4) ? r_jitter : 0)) * v.rect / r_ratio - 0.5; un = clamp(un, 0, float2(size) - 1); /* (past the picture's edge: the edge's, where falling back to the flat mirror drew a line) */ int2 qn = int2(un + 0.5); if (t_waterGeo.Load(int3(qn, 0)).z > 0) u = un; } }
    }
    int2 ip = int2(floor(u)); float2 f = u - ip; float3 sum = 0; float met = 0, wm = 0, inv = 0;
    for (int j = 0; j < 4; ++j) {
        int2 k = int2(j & 1, j >> 1), q = ip + k; if (any(q < 0) || any(q >= size) || t_waterGeo.Load(int3(q, 0)).z <= 0) continue;
        float w = (k.x ? f.x : 1 - f.x) * (k.y ? f.y : 1 - f.y) + 0.01; float4 c = t_waterRaw.Load(int3(q, 0)); sum += c.rgb * w; if (c.a > 0) { met += w; inv += w / c.a; } wm += w;
    }
    float2 off = abs(p.world - r_rippleAt - r_edgeAt); float edge = saturate((r_edgeHalf - max(off.x, off.y)) / 3500);   // gives way to the stand-in instead of ending in a line
    float far = saturate((r_waterMaxDist - t) / (0.2 * r_waterMaxDist)) * edge * edge * (3 - 2 * edge) * near_, cosV = max(-dot(nw, dir), 0.01) + 0.5 * lost;
    float share = met > 1e-4 ? min((0.02 + 0.98 * pow(saturate(1 - cosV), 5)) * r_waterGain, r_waterCap) * (met / wm) * far : 0;
    float3 mirror = met > 1e-4 ? sum / met : 0, add = 0; float way = 0, foam = 0;
    float3 sky = Sky(float3(0, 0, 1)); sky = lerp(sky, Luma(sky), 0.5); float3 sunIn = g_sunColor * p.sun;
    if (r_waterDepth > 0) {   // the water has a colour of its own, more of it the more water the eye looks through; thin crests let the sun behind them through
        way = min(p.way, 600) * r_waterDepth * far; float body = 1 - exp(-way / 260), through = pow(saturate(dot(dir, g_toSun) * 0.5 + 0.5), 4) * crest * crest;
        add = kWaterBody * (sky + sunIn * (0.75 * saturate(g_toSun.z) + 1.6 * through)) * body;
    }
    add = lerp(add, mirror, share);
    if (r_foam > 0) { foam = WaterFoam(p, foot, r_waveTall > 0 ? crest : 0, slope) * far; add = lerp(add, 0.5 * (sky + sunIn * saturate(dot(nw, g_toSun))), foam); }
    float cover = 1 - (1 - share) * (1 - foam);
    if (cover < 0.002 && way < 0.5) return false;
    if (r_flags & REFL_MOTION) {   // the layer that is most of the picture here: the mirror, the surface with its foam and colour, or (as the game says) the bed
        if (share * (1 - foam) > 0.3) s_shown = MotionOf(v, pc, g_cameraPos + dir * (t + met / max(inv, 1e-6)), s_shown);
        else if (foam > 0.4 || way > 180) s_shown = MotionOf(v, pc, g_cameraPos + dir * t, s_shown);
    }
    o = float4(Finite(add), WaterPack(cover, way, frac(52.9829189 * frac(dot(float2(px), float2(0.06711056, 0.00583715)))))); return true;
}

// ---- to the game's resolution ---------------------------------------------------------------------------------------
// REFL_RAWOUT: most of what flashes for a frame while the view turns (Ray Reconstruction has few old frames to weigh it against then) is one ray that came back from beside a lamp
// among neighbours that did not. A ray is at most r_limit times as bright as the brightest of the traced pixels around it (R pixels each way); a lamp's reflection covers many and stays.
// (For one ray in four pixels, which counts for four: flicker while standing 0.030 to 0.010 and 0.080 to 0.031. With a ray for every pixel or every other one it brings nothing and takes 3 to 5 % of the light.)
float3 Limited(int2 px, float3 c, int2 last, int R)
{
    if (r_limit <= 0) return c;
    float most = 0; for (int y = -R; y <= R; ++y) for (int x = -R; x <= R; ++x) { if (!x && !y) continue; const float4 q = t_a.Load(int3(clamp(px + int2(x, y), 0, last), 0)); if (q.a >= 0) most = max(most, Luma(q.rgb)); }
    const float l = Luma(c), lim = r_limit * most + 0.01; return l > lim ? c * (lim / l) : c;
}
// The same for a pixel of a smooth solid surface whose mirror ray went `hit` units: a bulging one shows what it mirrors nearer behind it
// (1 / image = 1 / hit + 2 x curvature), down to the surface itself on fine relief. The curvature is that between the pixels two to either side.
float2 MotionMirrored(GbufView v, uint2 px, float3 pos, float dist, float3 n, float hit)
{
    float bend = 0; const int2 last = int2(v.rect) - 1;
    for (int k = 0; k < 2; ++k) {
        const int2 a = k ? int2(0, 2) : int2(2, 0), q0 = clamp(int2(px) - a, 0, last), q1 = clamp(int2(px) + a, 0, last); float3 p0, p1; float d0, d1;
        if (!GbufSurface(v, q0, p0, d0) || !GbufSurface(v, q1, p1, d1) || abs(d0 - d1) > 0.05 * dist) continue;
        const float3 dp = p1 - p0; bend = max(bend, dot(GbufNormal(q1) - GbufNormal(q0), dp) / max(dot(dp, dp), 1e-4));
    }
    const float3 dir = GbufViewDir(v, px + 0.5); const float image = 1 / (1 / max(hit, 1) + 2 * bend / max(-dot(n, dir), 0.1));
    return MotionOf(v, px + 0.5, g_cameraPos + dir * (dist + image), GbufMotion(px));
}
void resolvePixel(uint2 px);
[numthreads(8, 8, 1)]
void resolve(uint3 id : SV_DispatchThreadID)
{
    GbufView v = View(); if (any(id.xy >= uint2(v.rect))) return;
    s_shown = GbufMotion(id.xy); resolvePixel(id.xy);
    if (r_flags & REFL_MOTION) u_2[id.xy] = float4(s_shown, 0, 0);
}
// Wet ground: the filtered mirror picture, stirred by the rings where water stands, times what water reflects at this angle; a = how wet.
// The traced pixels around lend their light only to a pixel on their own surface, and how the film faces is the pixel's own: a stone, a kerb or a crack keeps its edge.
void ResolveWet(GbufView v, uint2 px)
{
    float3 pos; float dist; u_0[px] = 0; if (!GbufSurface(v, px, pos, dist) || dist > r_maxDist) return;
    const int2 size = TracedSize(v), base = int2(px / r_ratio); const float2 f = r_ratio > 1 ? frac(float2(px) / r_ratio) : 0; const int first = r_ratio > 1 ? 4 : 1;
    if (g_wetFilm <= 0.01) { bool some = false; for (int i = 0; i < first; ++i) some = some || t_geo.Load(int3(min(base + int2(i & 1, i >> 1), size - 1), 0)).a > 0; if (!some) return; }
    const float3 nb = GbufNormal(px); if (nb.z < -0.15 || abs(t_material.Load(int3(px, 0)).w * 255 - 1) < 0.25) return;
    const float3 gn = WetGround(v, px, pos, dist, nb), side = dot(gn, nb) < 0 ? -gn : gn; const float flat_ = nb.z < 0.45 ? 0 : smoothstep(0.80, 0.93, gn.z);
    const float keep = smoothstep(0, 0.3, max(flat_, smoothstep(0.72, 0.9, dot(side, nb)))); if (keep <= 0) return;   // grass and leaves
    float3 c = 0; float s = 0, w = 0, wet = 0, best = 0; int2 at = base;
    for (int reach = 0; reach < (r_ratio > 1 ? 2 : 1) && w <= 0; ++reach) for (int j = 0; j < (reach ? 16 : first); ++j) {
        const int2 o = reach ? int2(j & 3, j >> 2) - 1 : int2(j & 1, j >> 1), q = clamp(base + o, 0, size - 1); const float2 d = abs(float2(o) - f); float wq = reach ? exp(-dot(d, d)) : (1 - d.x) * (1 - d.y) + 0.001;
        const float4 gq = t_geo.Load(int3(q, 0)); const float2 centre = GeoPixel(q, gq); float3 off;
        if (gq.a > 0) off = g_cameraPos + GbufViewDir(v, centre) * gq.a - pos;
        else { const float raw = t_depth.Load(int3(int2(centre), 0)); if (GbufIsSky(raw) || GbufIsFirstPerson(raw)) continue; off = GbufPosition(v, centre, raw) - pos; }
        const float away = length(off); if (abs(dot(off, pos - g_cameraPos)) > (0.06 * dist + 4) * dist) continue;
        wq *= saturate(2 - abs(dot(gn, off)) / (0.05 * away + 0.0012 * dist + 0.25)); if (wq <= 0) continue;
        if (gq.a <= 0) { w += wq; continue; }
        float3 nq; float aq; uint sq; UnpackGeo(gq, nq, aq, sq); wq *= smoothstep(0.2, 0.6, dot(nq, side)); if (wq <= 0) continue;
        s += WetOf(aq) * wq; c += t_a.Load(int3(q, 0)).rgb * wq; wet += wq; w += wq; if (wq > best) { best = wq; at = q; }
    }
    if (best <= 0) return; c /= wet; s = s / w * keep; if (s < 0.01) return;
    const float pool = saturate(s * 2 - 1); const float3 n = flat_ > 0 ? normalize(lerp(nb, float3(0, 0, 1), lerp(0.6 * saturate(s * 2) * smoothstep(0.93, 0.98, gn.z), 1, saturate(2 * pool)))) : nb;
    const float3 eye = (g_cameraPos - pos) / max(dist, 1e-3); float nv = max(saturate(dot(normalize(n + 0.5 * side), eye)), 0.5 * saturate(dot(side, eye)));
    float2 slope = 0;
    if (pool > 0.05) {
        const float2 p = pos.xy + r_rippleAt; const float foot = dist * r_pixelAngle / r_ratio / max(nv, 0.05), fine = saturate(1.4 - foot / 5);
        if (g_wetRain > 0.01 && fine > 0) slope = 0.16 * fine * WetRings(p, r_rippleTime, smoothstep(0.35, 0.9, g_wetRain));
        slope += (0.002 + 0.01 * g_wetRain) * (float2(WaterNoise(p / 13 + 0.9 * r_rippleTime), WaterNoise(p / 11 - 0.8 * r_rippleTime + 9)) - 0.5); slope *= pool;
        // a mirror tilted by the slope shows what stands elsewhere: the way to it on the screen, for a thing as far off as the ray went
        const float3 rd = reflect(-eye, n), rt = reflect(-eye, normalize(n + float3(slope, 0))); const float tr = t_b.Load(int3(at, 0)).a, far = tr > 0 ? min(tr, 3000.0) : 3000;
        const float4 a4 = mul(r_worldToClip, float4(pos - 2 * dot(rd * far, n) * n + rd * far, 1)), b4 = mul(r_worldToClip, float4(pos - 2 * dot(rt * far, n) * n + rt * far, 1));
        if (a4.w > 0 && b4.w > 0) {
            const float2 to = clamp((float2(px) + (GbufUv(b4) - GbufUv(a4)) * v.rect) / r_ratio, 0, float2(size - 1)); const int2 b0 = int2(to); const float2 ft = to - b0; float3 sum = 0; float sw = 0;
            for (int k = 0; k < 4; ++k) {
                const int2 o = int2(k & 1, k >> 1), q = min(b0 + o, size - 1); const float wq = (o.x ? ft.x : 1 - ft.x) * (o.y ? ft.y : 1 - ft.y); const float4 gq = t_geo.Load(int3(q, 0)); if (wq <= 0 || gq.a <= 0) continue;
                float3 nq; float aq; uint sq; UnpackGeo(gq, nq, aq, sq); if (WetOf(aq) > 0.7) { sum += t_a.Load(int3(q, 0)).rgb * wq; sw += wq; }
            }
            if (sw > 0) c = lerp(c, sum / sw, saturate(pool * 2));
        }
        nv = saturate(nv + dot(slope, eye.xy));
    }
    const float share = WetShare(s, nv);
    if (r_debug >= 1) { u_0[px] = float4(r_debug == 1 ? c : r_debug == 2 ? float3(saturate(s * 2), pool, 0) : share.xxx, s); return; }
    if ((r_flags & REFL_MOTION) && pool > 0.5 && share > 0.25) { const float tr = t_b.Load(int3(at, 0)).a; s_shown = MotionMirrored(v, px, pos, dist, n, tr > 0 ? tr : 60000.0); }
    u_0[px] = float4(Finite(c) * share, s);
}
void resolvePixel(uint2 px)
{
    GbufView v = View();
    if (r_flags & REFL_WET) { ResolveWet(v, px); return; }
    if (r_flags & REFL_RAWOUT) u_1[px] = 0;   // no ray: what this pixel shows moves with the surface
    if (r_flags & REFL_WATER) { float4 wr; if (WaterAt(v, px, wr)) { u_0[px] = wr; return; } if (r_waterFlags & 1) { u_0[px] = 0; return; } }
    float3 pos; float dist;
    if (!GbufSurface(v, px, pos, dist)) { u_0[px] = 0; return; }
    float4 m = t_material.Load(int3(px, 0)); float3 n = 0; bool haveN = false;
    // REFL_SOFTGATE: whether and how much this pixel shows the traced term is decided by the gloss of the surface AROUND it (5 x 5 pixels two
    // apart, same facing), not by its own texel: a chipped-paint gloss mask otherwise switches the reflection on and off chip by chip, and
    // in a dark room the chips left out stand as dark flecks inside the sheen (Mass Fusion's wall trim). The pixel's own gloss still
    // shapes the weight (ReflWeight below), smoothly.
    float4 mg = m;
    if (r_flags & REFL_METAL) {
        if (!MetalAt(px) || abs(m.w * 255 - 1) < 0.25) { u_0[px] = 0; return; }
        mg.xy = MetalAround(v, px, m.xy);
    } else if (r_flags & REFL_SOFTGATE) {
        if (abs(m.w * 255 - 1) < 0.25) { u_0[px] = 0; return; }
        if ((r_flags & REFL_ENVONLY) && t_envmap.Load(int3(px, 0)).y <= 0.5 / 255) { u_0[px] = 0; return; }
        // nothing traced in the four traced pixels around: nothing to show whatever the gloss says (most of a frame leaves here, before the filter's reads)
        { int2 sz = TracedSize(v), b0 = int2(px / r_ratio); bool any4 = false;
          for (int j = 0; j < (r_ratio > 1 ? 4 : 1) && !any4; ++j) any4 = t_geo.Load(int3(min(b0 + int2(j & 1, j >> 1), sz - 1), 0)).a > 0;
          if (!any4) { u_0[px] = 0; return; } }
        // twelve taps: the ring two pixels out (eight) and the four axis points four pixels out
        static const int2 kGate[12] = { int2(-2, 0), int2(2, 0), int2(0, -2), int2(0, 2), int2(-2, -2), int2(2, -2), int2(-2, 2), int2(2, 2), int2(-4, 0), int2(4, 0), int2(0, -4), int2(0, 4) };
        n = GbufNormal(px); haveN = true; float2 s = m.xy; float ws = 1;
        for (int gi = 0; gi < 12; ++gi) {
            int2 q = clamp(int2(px) + kGate[gi], 0, int2(v.rect) - 1); float4 mq = t_material.Load(int3(q, 0)); if (abs(mq.w * 255 - 1) < 0.25) continue;
            float wq = pow(saturate(dot(n, GbufNormal(q))), 8); s += mq.xy * wq; ws += wq; }
        mg.xy = s / ws;
    }
    float cover = Cover(mg, dist);
    if (cover > 0 && (r_flags & REFL_ENVONLY) && t_envmap.Load(int3(px, 0)).y <= 0.5 / 255) cover = 0;
    if (cover <= 0) { u_0[px] = 0; return; }
    if (!haveN) n = GbufNormal(px); float alpha = ReflAlpha(mg.x);
    if (r_sparse > 1) {   // a pixel of its own ray or none: how much the rays around brought, and from how far, is taken from the traced ones nearby that show the same surface
        const int2 last = TracedSize(v) - 1; const float4 mine = t_a.Load(int3(px, 0)); const bool traced = t_geo.Load(int3(px, 0)).a > 0; const int R = 1; float metS = 0, hitS = 0, wS = 0;
        for (int y = -R; y <= R; ++y) for (int x = -R; x <= R; ++x) { const int2 q = clamp(int2(px) + int2(x, y), 0, last); const float4 gq = t_geo.Load(int3(q, 0)); if (gq.a <= 0) continue;
            float3 nq; float aq; uint sq; UnpackGeo(gq, nq, aq, sq); const float wq = pow(saturate(dot(n, nq)), 8) * exp(-abs(gq.a - dist) / (0.02 * dist + 1)) + 1e-4; const float tq = t_b.Load(int3(q, 0)).a;
            metS += Met(sq) * wq; hitS += (tq > 0 ? 1 / tq : 0) * wq; wS += wq; }
        const float own = cover, met = wS > 0 ? metS / wS : 0.5;
        if (r_flags & REFL_RAWOUT) u_1[px] = wS > 0 ? (hitS > 0 ? min(wS / hitS, 65504.0) : 65504.0) : 0;
        float3 c = traced ? Limited(px, mine.rgb, last, 2) * r_sparse : 0; const float3 env = (r_flags & REFL_ENVMAP) ? t_envmap.Load(int3(px, 0)).xyz : 0;
        float w = ReflWeight((r_flags & REFL_W_GGX) ? 1u : 0u, m.x, m.y, dot(n, normalize(g_cameraPos - pos)), ReflGameEnvWeight(m.x, m.y, env), EnvGain(px));
        if ((r_flags & REFL_W_ENVSCALE) && env.y > 0.5 / 255) w = max(w * min(50 * env.z * env.z, 1), saturate(ReflGameEnvWeight(m.x, m.y, env) * EnvGain(px)));
        u_0[px] = float4(c * w * own, own * saturate(met)); return;
    }
    int2 size = TracedSize(v), base = int2(px / r_ratio), best = base; float2 f = r_ratio > 1 ? frac(float2(px) / r_ratio) : 0;
    float3 sum = 0; float wSum = 0, wBest = 0, met = 0, like = 0;   // met: the share of the lobe that brought something (REFL_MISSKEEP)
    for (int j = 0; j < (r_ratio > 1 ? 4 : 1); ++j) {
        int2 o = int2(j & 1, j >> 1), q = min(base + o, size - 1);
        float4 gq = t_geo.Load(int3(q, 0)); if (gq.a <= 0) continue;
        float3 nq; float aq; uint sq; UnpackGeo(gq, nq, aq, sq);
        float3 off = g_cameraPos + GbufViewDir(v, GeoPixel(q, gq)) * gq.a - pos;
        float same = exp(-abs(dot(n, off)) / (0.25 * length(off) + 0.001 * dist)) * pow(saturate(dot(n, nq)), 16) * exp(-abs(aq - alpha) / (0.3 * alpha + 0.01));
        float w = ((o.x ? f.x : 1 - f.x) * (o.y ? f.y : 1 - f.y) + 0.01) * same; like = max(like, same);
        if (w > wBest) { wBest = w; best = q; }
        sum += t_a.Load(int3(q, 0)).rgb * w; wSum += w;
        if (r_flags & REFL_MISSKEEP) met += ((p_a & 1) ? t_d.Load(int3(q, 0)).w : Met(sq)) * w;   // p_a 1: t_d holds this frame's moments
    }
    if (r_flags & REFL_RAWOUT) { const float tr = t_b.Load(int3(best, 0)).a; u_1[px] = wBest <= 0 || tr < 0 ? 0 : tr > 0 ? min(tr, 65504.0) : 65504.0; }   // (a ray that met nothing: the sky's distance)
    if (wSum < 1e-4) { u_0[px] = 0; return; }   // no traced pixel of this surface nearby: the game's cube map stays
    // REFL_NOGROUND: ground is not traced, so a ground pixel beside a traced top (the road beside a car's hood) finds only
    // that top's traced pixels, with next to no weight; normalised they would hand it the top's reflection whole
    float ground = (r_flags & REFL_NOGROUND) && n.z > r_groundZ ? saturate((like - 0.1) * 4) : 1;
    // REFL_SOFTGATE shows the traced term on pixels that were not traced themselves, so a pixel may find a single traced pixel at the far corner
    // of its four, with next to no weight; normalised, that one sample (as bright as r_clampLuma lets a ray be) would be handed over whole and
    // stand as a soft bright dot on dark metal. The term fades with the weight found.
    if (r_flags & (REFL_SOFTGATE | REFL_METAL)) ground *= saturate(2 * wSum);
    cover *= ground; if (cover <= 0) { u_0[px] = 0; return; }
    float3 c = sum / wSum; if ((r_flags & REFL_RAWOUT) && r_ratio == 1) c = Limited(px, c, size - 1, 1);
    if (r_flags & REFL_MISSKEEP) cover *= saturate(met / wSum);   // (the colour already is: a ray that met nothing brought 0)
    if (r_debug >= 2) {
        float4 gq = t_geo.Load(int3(best, 0)); float3 nq; float aq; uint sq; UnpackGeo(gq, nq, aq, sq);
        if (r_debug == 2) c = sq == SRC_SCREEN ? float3(0.1, 1, 0.1) : sq == SRC_SHADED ? float3(1, 0.1, 0.1) : sq == SRC_SKY_SCREEN ? float3(0.1, 1, 1) : float3(0.1, 0.1, 1);
        else if (r_debug == 3) c = aq / 0.35;
        else if (r_debug == 4) { float t = t_b.Load(int3(best, 0)).a; c = t > 0 ? float3(t, t, t) / 2000.0 : float3(0, 0, 1); }
        else if (r_debug == 5) c = t_c.Load(int3(best, 0)).a / max(1.0, float(r_historyMax));
        else if (r_debug == 6) c = max(t_b.Load(int3(best, 0)).rgb, 0);
    }
    if (r_flags & (REFL_W_VANILLA | REFL_W_GGX)) {
        float3 env = (r_flags & REFL_ENVMAP) ? t_envmap.Load(int3(px, 0)).xyz : 0;
        float w = ReflWeight((r_flags & REFL_W_GGX) ? 1u : 0u, m.x, m.y, dot(n, normalize(g_cameraPos - pos)), ReflGameEnvWeight(m.x, m.y, env), EnvGain(px));
        if ((r_flags & REFL_W_ENVSCALE) && env.y > 0.5 / 255) w = max(w * min(50 * env.z * env.z, 1), saturate(ReflGameEnvWeight(m.x, m.y, env) * EnvGain(px)));
        // the colour: of what was traced, the share this surface shows. With REFL_MISSKEEP it is already scaled by the
        // share of rays that met something, so only the surface's own coverage goes in (not cover, which now has that share too)
        float own = (r_flags & REFL_MISSKEEP) ? Cover(mg, dist) * ground : cover;
        c *= r_debug >= 1 ? own : w * own;   // (the debug views go out unweighted)
    }
    if ((r_flags & REFL_MOTION) && alpha < 0.12 && cover > 0.5) {
        const float3 env = (r_flags & REFL_ENVMAP) ? t_envmap.Load(int3(px, 0)).xyz : 0;
        const float w = ReflWeight((r_flags & REFL_W_GGX) ? 1u : 0u, m.x, m.y, dot(n, normalize(g_cameraPos - pos)), ReflGameEnvWeight(m.x, m.y, env), EnvGain(px)), tr = t_b.Load(int3(best, 0)).a;
        // ... and more of the picture than the surface itself: under the same light a painted floor shows its own colour, and its pattern, as strongly as its
        // albedo is bright. With the mirror's motion that pattern slid over the floor while the player moved. (Marked metal has no colour of its own to show.)
        float own = 0; if (!(r_flags & REFL_WATER) && !((r_flags & REFL_METAL) && MetalAt(px))) { const float3 stored = t_albedoMark.Load(int3(px, 0)).rgb; own = Luma(stored * stored); }
        if (w * cover > max(0.4, 1.5 * own) && tr >= 0) s_shown = MotionMirrored(v, px, pos, dist, n, tr > 0 ? tr : 60000.0);
    }
    u_0[px] = float4(c, cover);
}
