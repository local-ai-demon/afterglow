// Waves, depth and foam for the water the reflection pass finds (rt_reflect.hlsl, REFL_WATER; docs\port\water.md).
// Everything here works from the water surface, what lies under it and the time: no game shader and no texture is needed.
// Lengths are game units (1.43 cm). Included by rt_reflect.hlsl after its constants.
#ifndef RT_WATER_HLSLI
#define RT_WATER_HLSLI

static const float  kWaterDeep = 2000;                             // the ray that looks for the bed goes this far down
static const float3 kWaterBody = float3(0.0125, 0.0165, 0.0105);      // share of the arriving light the water itself sends back
#include "rt_ground.hlsli"   // WaterHash, WaterNoise
// Foam: torn threads where a drifting noise crosses its middle, two sizes of them pulled about by a third, with bubbles in between. 0..1.
float WaterFroth(float2 p, float t)
{
    p += 9 * (float2(WaterNoise(p / 21 + 0.09 * t), WaterNoise(p / 17 + 40 - 0.08 * t)) - 0.5) + 3 * (float2(WaterNoise(p / 5.5 + 9), WaterNoise(p / 6.1 + 77)) - 0.5);
    float a = 1 - abs(2 * WaterNoise(p / 11 + float2(0.12, 0.05) * t) - 1), b = 1 - abs(2 * WaterNoise(p / 4.7 - float2(0.07, 0.11) * t) - 1), c = WaterNoise(p / 1.7);
    return saturate(0.5 * a * a + 0.3 * b * b + 0.28 * c);
}
// The waves at a place in the world: xy slope, z height, both for waves one unit tall. exp(sin - 1): broad troughs, narrow crests; each
// train leans on the ones before it and runs as fast as a deep-water wave of its length. foot: how wide a pixel is there; a train a
// pixel cannot show is left out, and `lost` says how rough the surface is with what is missing.
float3 WaveField(float2 p, float foot, out float lost)
{
    float len = r_waveLen, a = 1, all = 0, turn = r_waveHeading; float3 sum = 0; lost = 0;
    p += 0.22 * r_waveLen * (float2(WaterNoise(p / (1.7 * r_waveLen)), WaterNoise(p / (1.5 * r_waveLen) + 31)) - 0.5);   // no train runs straight for long
    for (int i = 0; i < 9; ++i) {
        float2 d; sincos(turn, d.y, d.x); float k = 6.2831853 / len, s, c; sincos(dot(d, p) * k - sqrt(686 * k) * r_rippleTime + 1.7 * i, s, c);
        float e = exp(s - 1), keep = a * saturate(len / (3 * foot) - 0.5);
        sum += float3(d * (keep * e * c * k), keep * e + (a - keep) * 0.466); all += a; lost += (a - keep) * k * 0.4;
        p -= d * (0.35 * a * e * c / k); len *= 0.72; a *= 0.78; turn += (i & 1) ? -1.31 : 0.93;
    }
    lost /= all; return sum / all;
}
// Two numbers in one half float below 0 (exact: the integer IS the half's bits): the share of the picture under the water that is covered (0..1,
// 160 steps) and the way its light goes through the water (0..600 units, 192 steps, finer when short). Dithered by the caller. rt_water_game.inl reads it.
float WaterPack(float cover, float way, float dither)
{
    uint a = (uint)min(saturate(cover) * 159 + dither, 159), b = (uint)min(sqrt(saturate(way / 600)) * 191 + dither, 191);
    return -f16tof32(1024 + a * 192 + b);
}
struct WaterPoint { float3 dir; float2 world; float dist, under, way, sun; };   // under: depth of the bed below; way: units of water behind the surface along the view; sun: its visible share

// How much of the point is foam.
float WaterFoam(WaterPoint w, float foot, float crest, float2 slope)
{
    if (r_foam <= 0) return 0;
    float drift = WaterNoise(w.world / 90 + r_rippleTime * 0.05);
    // The bed is made of large flat triangles: lines of one depth on it are straight, with corners at its vertices. What the foam goes by is
    // bent by noise of three sizes, more of it further out, so that neither its rim nor the runs on the shore draw them.
    const float bent = (WaterNoise(w.world / 47 + 11.3) - 0.5) * 22 + (WaterNoise(w.world / 19 + 3.7) - 0.5) * 12 + (WaterNoise(w.world / 7) - 0.5) * 5;
    w.under = max(w.under + bent * saturate(w.under / 6 + 0.35), 0);
    const float rim = smoothstep(0, 1, saturate(1 - w.under / 22));
    // sheets of it that run up the shore one after the other, each broken along its length
    float run = frac(w.under / 34 + r_rippleTime * 0.16 + 0.9 * drift), line_ = smoothstep(0.45, 0.85, run) * smoothstep(1, 0.88, run) * saturate(1.15 - w.under / 48) * smoothstep(12, 26, w.under);
    float touch = 0.8 * saturate(1 - w.way / 9), caps = 0.55 * smoothstep(0.80, 0.98, crest);
    float want = max(max(rim * (0.45 + 0.4 * drift), line_ * (0.35 + 0.6 * drift)), max(touch, caps)); if (want < 0.02) return 0;
    float fine = saturate(1.6 - foot / 5);   // threads narrower than a pixel become an even tone
    return 0.8 * saturate(r_foam * lerp(want * 0.4, smoothstep(0.95 - 0.8 * want, 1.35 - 0.8 * want, WaterFroth(w.world + slope * 20, r_rippleTime)) * saturate(want * 1.8), fine));
}
#endif
