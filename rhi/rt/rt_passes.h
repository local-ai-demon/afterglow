// The ray tracing passes of rhi\rt\ as one object a Direct3D 12 renderer drives: soft sun shadows and one-bounce
// indirect light, each denoised (checks R6, R8, R10; design in docs\port\rt_next.md). Self-contained: needs only a
// device, the shader headers build.ps1 makes (rhi\out\rt\*.h), and what Frame lists. Used by rhi\rt\test\rt_test.cpp
// and by rhi\f4rhi.cpp (F4RHI_SOFTSHADOWS, F4RHI_GI).
//
// A frame:
//     passes.Begin(list, frame);     // constants, descriptor heap, root signature, the geometry texture
//     passes.Shadow(list);           // -> ShadowResult(): rgb = share of sunlight arriving (coloured through glass)
//     passes.Gi(list);               // -> GiResult():     rgb = indirect light, in the units of the game's ambient amb(N)
//     passes.End(list);              // keeps this frame for the next one
// Begin sets a descriptor heap and a compute root signature on the list; the caller sets its own again afterwards.
// The three game textures must be readable by compute shaders (NON_PIXEL_SHADER_RESOURCE) from Begin to End.
// The results are left in NON_PIXEL_SHADER_RESOURCE.
#pragma once
#include <d3d12.h>
#include <wrl/client.h>
#include <functional>
#include <vector>

namespace rtnrd { class Denoiser; }
namespace rtp {

struct Constants {                 // rt_common.hlsli: RtCb. Matrices are row-major and multiply column vectors, as f4rhi's shaders
    float clipToWorld[16];
    float worldToPrevClip[16];
    float viewToWorld[16];
    float cameraPos[3];     float depthMin;
    float prevCameraPos[3]; UINT  frame;
    float toSun[3];         float sunTanRadius;
    float sunColor[3];      UINT  flags;
    float ambX[4], ambY[4], ambZ[4], ambT[4];
    float size[2];          float invSize[2];
    UINT  shadowSpp, giSpp, lightCount; float rayBias;
    float giRayLength, giClamp, offscreenBounce, shadowRayLength;
    float gridMin[3], gridInvCell;     // the light grid (BuildLightGrid fills these four)
    UINT  gridDim[3], tableTex;        // tableTex: which material texture is the colour table (~0u: none)
    float litScale, biasGrow, biasMax, lightEven;   // litScale: Frame::lit times this is the light arriving (3 for the game's target 33); ray start = rayBias * min(1 + distance * biasGrow, biasMax); lightEven: share of the one-light draws made evenly rather than by weight (0..1)
    float jitter[2], prevJitter[2];    // the projection's sub-pixel shift this frame and last, in pixels of the rendered rectangle (x right, y down): a point whose unjittered position is p was drawn at p + jitter. clipToWorld has it in; worldToPrevClip and the motion vectors do not. Zero when the projection is not jittered
    float geoNormalReach, lsFillSize;  // FLAG_GEO_NORMAL: up to this distance (0: 20,000 units). lsFillSize (Lights()): lights whose class bits say "fill" have a source of this radius when it is larger than lsLightSize, and stop their rays up to 0.8 of the way short (0: fills are as every light)
    float thinLayers, thinTint;        // FLAG_TRANSMIT: thin layers a shadow ray may cross before the next one stops it (0: 3); how far the light takes a layer's hue, 0..1
    // ---- Lights() alone (rt_lights.hlsl) ----
    float fpInvProj[16];               // the game's inverse first-person projection (LS_FP_MATRIX)
    float hairScale[4], hairShift[4];  // the game's hair constants (cb12 rows 28, 29)
    UINT  lsFlags, lsCandidates; float lsLightNear, lsLightSize;   // LS_*; most lights of a grid cell looked at a pixel (1..128); a shadow ray stops this far short of the light; radius of the light's source (0: a point)
    float lsSpatialRadius; UINT lsMaxM; float lsSnap, lsBodySize; float pad1, contactLen, contactReach, pad2;   // contactLen, contactReach (FLAG_CONTACT): the march's length in units (0: 1.25 x the ray's start offset) and how far from the camera pixels get one. (pad1, pad2: free; rt_test uses pad1. It was beside geoNormalReach until lsFillSize and the thin-surface pair filled that row.)
    // spatial reuse radius in pixels; most frames a reservoir counts for; denoised shares above 1 - lsSnap are 1; the source radius instances of MASK_PLAYERBODY are shadowed with when it is larger than lsLightSize (0: off)
    UINT  ptBounces, ptLamps, ptFlags; float ptGlow, ptLamp; UINT ptGlowCount; float ptPad[2];   // the path tracer alone (rt_path.hlsli)
};
enum : UINT { PT_ROULETTE = 1, PT_TAIL = 2 };
enum : UINT { LS_TEMPORAL = 1, LS_SPATIAL = 2, LS_GGX = 4, LS_FP_TRACE = 8, LS_FP_MATRIX = 16, LS_NOSHADOW = 32, LS_CENTRE = 64, LS_SIGNAL = 128, LS_SKIN = 256, LS_HAIR = 512 };   // (LS_SIGNAL is set by Lights() itself: Settings::lightsSignal)   // rt_common.hlsli: RT_LS_*
enum : UINT { FLAG_SUN = 1, FLAG_FEEDBACK = 2, FLAG_TEX_GAMMA = 4, FLAG_AMB_GAMMA = 8, FLAG_LIT = 16, FLAG_BACKSUN = 32, FLAG_BACK_BLACK = 64, FLAG_ALL_LIGHTS = 128, FLAG_STATIC_HISTORY = 256, FLAG_OCCLUDER_DIST = 512,
              FLAG_WHITE_NOISE = 0x400, FLAG_CACHE = 0x800, FLAG_GEO_NORMAL = 0x1000, FLAG_JITTER_EXACT = 0x2000, FLAG_NO_RESCUE = 0x4000, FLAG_BACK_SHEETS = 0x8000,
              FLAG_TRANSMIT = 0x10000, FLAG_TRANSMIT_DEBUG = 0x20000, FLAG_CONTACT = 0x80000, FLAG_SKIN = 0x100000, FLAG_SOLID_FIRST = 0x200000 };   // CONTACT (F4RHI_CONTACTSHADOWS): rt_common.hlsli ContactShadow. (0x40000 is FLAG_FPSHADOW on the shelved branch w3-fpshadow.)   // rt_common.hlsli: RT_FLAG_* (FLAG_CACHE: rt_cache.hlsli; 1024 on branch w3-bounce, which is WHITE_NOISE here). Free: 0x40000 and up (docs\port\integration_w3.md keeps the list). TRANSMIT: instances marked INST_THIN let a share of the light through (docs\port\rt_transmission.md)
enum : UINT { MASK_OPAQUE = 1, MASK_CUTOUT = 2, MASK_GLASS = 4, MASK_PARTICLE = 8, MASK_PLAYERBODY = 16, MASK_LOD = 32, MASK_PLAYER = 64 };
// The mask of an instance that is none of the special kinds: a solid thing, or one whose triangles are tested (FORCE_NON_OPAQUE). Asked last, when its flags are known.
inline UINT KindMask(UINT mask, UINT instanceFlags) { return mask != 0xff ? mask : (instanceFlags & 8 /* D3D12_RAYTRACING_INSTANCE_FLAG_FORCE_NON_OPAQUE */) ? MASK_CUTOUT : MASK_OPAQUE; }
//   // PLAYER: what hangs under the player's own nodes while the player's light is in the lamp pass (F4RHI_PIPBOYSHADOW; rt_common.hlsli RT_MASK_PLAYER): met by every ray but that light's own   // LOD: distant-LOD stand-in shapes (F4RHI_LODCASTERS): shadow rays alone   // PLAYERBODY: rt_common.hlsli
enum : UINT { INST_CUTOUT = 1, INST_GLASS = 2, INST_UV = 4, INST_TWOSIDED = 8, INST_THIN = 16, INST_THIN_TRI = 32, INST_NOGLOW = 64, INST_VALPHA = 128, INST_MAT = 256, INST_MASK = 512 };   // NOGLOW: the shape's glow is in the lights' lists as lights of its own (F4RHI_EMISSIVE_LIGHTS): the indirect light's hits leave its emissive out   // THIN: a leaf, a cloth, a shade (with FLAG_TRANSMIT; the instance must be non-opaque in the top-level structure and its geometry NO_DUPLICATE_ANYHIT_INVOCATION, as glass). THIN_TRI (with THIN and UV): only the triangles whose normal word has bit 0 set are thin (rt_thin.h tells sheets from trunks)
enum : UINT { LIGHT_SPOT = 1, LIGHT_HEMI = 2, LIGHT_FLAT = 4, LIGHT_NOSHADOW = 8, LIGHT_SPECULAR = 16, LIGHT_NOROUGH = 32, LIGHT_NORIM = 64, LIGHT_BOX = 128, LIGHT_SKIP_SHIFT = 10 };   // bits 10..15 (Lights() alone): in units of 4, how far from the light its shadow rays stop when that is more than lsLightNear (a bulb inside its shade); half the way to the light at most.   // the last four: Lights() alone. LIGHT_BOX: lit only inside a box; `exponent` = the index in the light buffer of the box's record (LightBoxRecord). Lights(): bits 16..31 of entry i = 1 + this frame's index of the light that had index i last frame (0: gone)
struct Instance {                  // rt_common.hlsli: RtInstance. One per instance of the top-level structure, in its order
    UINT attrBase, tex; float alphaRef; UINT flags;
    float uvRect[4];
    float albedo[3], thin;             // thin: INST_THIN: the share of the light one crossing lets through, 0..1
    float emissive[3]; UINT glow;      // glow: 0, or 1 + (x | y << 8) of the colour-table texel that multiplies emissive
};
struct Light {                     // rt_common.hlsli: RtLight (64 bytes). color: what a surface facing the light at no distance receives (the game's pow(diffuse, 2.2) x fade x dimmer)
    float pos[3], radius;
    float color[3]; UINT flags;        // LIGHT_*
    float axis[3], cosOuter;           // spot / hemisphere axis (unit, away from the light); cosine of the cone's half angle
    float atten[3], exponent;          // the game's a0, a1, a2: falloff (1 - sat(a0 + a1 sat(d / radius)^a2))^2.2; the cone's exponent
};
// The record a LIGHT_BOX light points at, an entry of the same buffer (outside the lights' own indices): a point p is
// inside when |dot(p - centre, rows[k])| <= half[k] for k = 0, 1, 2 (rows: 9 floats, the game's BSLight rotation rows).
inline Light LightBoxRecord(const float* centre, const float* half, const float* rows)
{
    Light b = {}; for (int k = 0; k < 3; ++k) { b.pos[k] = centre[k]; b.color[k] = half[k]; b.axis[k] = rows[k]; b.atten[k] = rows[3 + k]; }
    b.radius = rows[6]; b.cosOuter = rows[7]; b.exponent = rows[8]; return b;
}
// The light grid LocalLights() in rt_common.hlsli reads: which lights reach each cell of a box around them. Writes
// gridMin, gridInvCell, gridDim into c and the buffer's contents (cells + 1 offsets, then light indices) into out.
// Lights further than range from centre are left out of the grid (they light nothing). An empty out and
// gridDim 0 when there are no lights.
// orderAbove: cells that list more lights than this have their list put in order of what each light can give the cell at
// most, strongest first (Lights() looks at the head of such a list light by light and samples the rest); 0: no ordering.
void BuildLightGrid(const Light* lights, UINT count, const float* centre, float range, Constants& c, std::vector<UINT>& out, UINT orderAbove = 0);
UINT MaxCellLights(const Constants& c, const std::vector<UINT>& grid);   // the most lights any cell of the grid lists (count itself without a grid)

struct Frame {
    ID3D12Resource* depth = nullptr;    // the game's depth as a one-channel float texture (f4rhi: dv.depth12)
    ID3D12Resource* normal = nullptr;   // target 27, R16G16_UNORM
    ID3D12Resource* motion = nullptr;   // target 32, R16G16_FLOAT
    D3D12_GPU_VIRTUAL_ADDRESS tlas = 0, instances = 0, triAttr = 0, lights = 0, lightGrid = 0;   // instances: Instance[]; triAttr: UINT[]; lights: Light[] (0: none); lightGrid: BuildLightGrid's buffer (0 with gridDim 0)
    ID3D12Resource* lit = nullptr;      // FLAG_LIT: last frame's diffuse light a pixel (the game's target 33 as it stood at the end of the frame), full resolution, NON_PIXEL_SHADER_RESOURCE; null clears the flag
    ID3D12Resource* material = nullptr; // FLAG_SKIN: target 30, NON_PIXEL_SHADER_RESOURCE
    D3D12_GPU_VIRTUAL_ADDRESS cache = 0, cacheCb = 0;   // FLAG_CACHE: the radiance cache's table and constants (rtp::RadianceCache::Attach fills both and sets the flag; rt_cache.h); 0 clears the flag
    Constants c = {};
};
// The indirect light handed to a denoiser other than the built-in one and NRD (Passes::giDenoiser; f4rhi: AMD's FSR Ray
// Regeneration), at half resolution. All textures are maxWidth x maxHeight with the picture in the top-left width x height,
// readable by compute shaders; `out` is writable. What is in them: rt_regen.hlsl. No matrix or jitter is applied to them:
// texel q is the light at the game's pixel 2 q.
struct GiJob {
    ID3D12Resource *depth, *motion, *normal, *albedo, *noisy, *out;
    UINT width, height, maxWidth, maxHeight; bool reset; const Constants* c;
};
struct Settings {
    bool denoise = true;                // off: the results are the raw traces
    bool giTextures = true;             // set false BEFORE Init when Gi() will never be called (another pass has the indirect light: rtp::RestirGi): its four textures are not made (116 MiB at 3840x2160)
    bool giFull = false;                // with denoise off: the indirect light is traced at every pixel (GiResult() is that raw trace; no upsample). For DLSS Ray Reconstruction (docs\port\dlss_rr.md), which wants one independent sample a pixel
    bool giPacked = false;              // the indirect light's shadow rays are gathered into lists without gaps before they are traced (rt_gi.hlsl, tracePacked): the same rays and the same picture, faster on AMD's hardware. One ray a pixel only
    bool giHalf = false;                // indirect light: a ray at every other half-resolution pixel, the rest of them next frame (rt_gi.hlsl, traceHalf; own denoiser only)
    float giFirstPersonSharp = 64;      // how alike the two surfaces must face: the power of the cosine between them (16: thumb and fist ran into each other, laptop test 2026-12-31)
    float giFirstPersonCrease = 1.5f;      // how strongly hands and weapon darken themselves where they lie close (rt_gi.hlsl, FirstPersonCrease; 0: not at all)
    bool giFirstPerson = true;          // with giFull: the light on the hands and the weapon is averaged over the pixels that face the same way (rt_gi.hlsl, FirstPersonMean)
    UINT giHalfSplit = 0;               // with denoise off and giFull off (the half-resolution trace handed over raw): not 0 = a sample brighter than giHalfSplitK times its brightest neighbour on the same surface is cut to that before the upsample, and the cut part goes to the one traced pixel times this gain (4 keeps the mean; 1 gives full-resolution-sized outliers at a quarter of their number, darker). F4RHI_RR_GIHALF=2; rt_gi.hlsl OutlierSplit. The cut part goes once to the traced pixel and gain - 1 times to one other of its 2 x 2 (giHalfSplitWhere 0: the diagonal one, 1: one of the three at random). Measured (rr_test.exe -specks): rank 3 spoils sunlit scenes; k 2, rank 0 leaves them as they were
    float giHalfSplitK = 2.0f; UINT giHalfSplitRank = 0, giHalfSplitWhere = 0;   // the neighbour the cut is measured by, counted from the brightest (0: the brightest; 3 or 4: about the median, which a second bright sample next door does not move)
    UINT shadowHistory = 24, giHistory = 48;      // most frames accumulated
    UINT shadowAtrous = 3, giAtrous = 4;          // filter iterations (steps 1, 2, 4, ...)
    float shadowClamp = 1.0f, giClamp = 4.0f;     // history clamp (0: off). Shadows: in standard deviations of the neighbourhood's samples. Indirect light: in standard errors of the neighbourhood's mean, against the history's mean there
    float shadowSigma = 3.0f, giSigma = 4.0f;     // luma edge-stopping, in standard deviations
    bool atrousSkipFlat = false;        // the shadow filter passes a pixel through when nothing in its 3x3 is uncertain (fully lit or fully dark): the result differs by under 0.001 and most of a shadow picture costs one tap instead of 25
    // NVIDIA's NRD in place of the denoiser above (rt_nrd.h; needs Passes::nrd and denoise). Off by default.
    bool nrdShadow = false, nrdGi = false;        // SIGMA for the sun's shadows; ReLAX for the indirect light
    UINT nrdShadowFrames = 5, nrdGiFrames = 30, nrdGiFastFrames = 6, nrdGiAtrous = 4;   // nrdGiAtrous: ReLAX's filter iterations (NRD's default is 5)
    float nrdGiPrepass = 0;                       // ReLAX's pre-pass blur radius in its own (half-resolution) pixels. Off: with it (NRD's default, 30) the result sat 5 % from the reference however long it accumulated, without it 3 % (rt_nrd.md section 6). A signal from ReSTIR needs it back on
    // What NRD is told about the projection's jitter, and which normal its guide carries (both measured: docs\port\integration_w3.md)
    float nrdJitter = -1.0f;            // rtnrd::Camera::jitter = Constants::jitter times this. -1: the sample's place as NRD defines it (the unjittered matrices put the pixel's point at its centre + cameraJitter); 0: NRD is not told
    UINT nrdShadingNormal = 2;          // which of NRD's normal guides carry the G-buffer's bump-mapped normal: bit 0 the full-resolution one (SIGMA, the shadows), bit 1 the half-resolution one (ReLAX, the indirect light). The others carry what t_geo holds (with FLAG_GEO_NORMAL the surface's own normal, rebuilt from depth). 2: ReLAX comes out nearer the reference with the bump-mapped normal, SIGMA slightly nearer with the surface's own
    // Lights()
    bool lightsDenoise = true;          // off (or denoise off): as lightsRaw
    bool lightsRaw = false;             // the one-ray estimates are applied as they are: no denoiser, nothing carried from frame to frame (no centring on last frame's shares, no reservoir reuse, no averaging of an estimated unshadowed light). For a denoiser that works on the composed frame (DLSS Ray Reconstruction)
    bool lightsHalf = true;             // the built-in denoiser works on the shares at half resolution (a quarter of its cost; the unshadowed light stays at full resolution). Off, or with `denoiser` set: full resolution
    bool lightsSignal = false;          // with `denoiser` set: the trace also writes the signal NVIDIA's SIGMA takes (DenoiseJob::signal) and the hook is offered ONE job, "lights signal", before the two of the shares. The ray then finds the nearest occluder (dearer than the first), and reservoirs are not reused
    bool lightsSpecular = true;         // the specular light's share is denoised by itself; off: it follows the diffuse light's (half the denoising)
    bool nightFilter = false;           // indirect light and lamps: rt_denoise_night.hlsl in place of rt_denoise.hlsl (F4RHI_NIGHTFILTER); giSure, giKeep, giCalm and giFirefly are its own
    UINT giSure = 15;                   // indirect light: a pixel that stands for fewer frames than this shows in part the light around it (0: off, at most 15)
    UINT giKeep = 98;                   // indirect light: a surface out of sight keeps its history, this percentage of its frames after each frame (0: off)
    bool giCalm = true;                 // indirect light: a pixel without history starts from the rays around it (as lightsCalm for the lamps)
    UINT giFirefly = 48;                // indirect light: a ray brings at most this many times the light around it (0: off)
    bool atrousNarrow = true;           // indirect light and lamps: the filter's rounds after the first take 3 x 3 taps, not 5 x 5 (StarMrGamer, Fallout4-RT pull request 30)
    float giSpots = 1.0f;               // indirect light: what a sample has above this many times its neighbours' mean is shared out over them (0: off; steps of a quarter; rt_denoise.hlsl "white spots")
    bool scatter = true;                // grass, twigs, thin things: the filter of the indirect light and of the lamps asks for a like distance only where next to no neighbour faces the same way (rt_denoise.hlsl "Scatter")
    bool lightsCalm = true;             // against bright dots while the picture moves: a pixel without history starts from the rays around it, and so does a thin thing's own estimate in resolve
    UINT lightsHistory = 24, lightsAtrous = 3; float lightsClamp = 1.0f, lightsSigma = 3.0f;
};
// One denoising job of Lights(), for a denoiser other than the built-in one (Passes::denoiser). The signal is a share
// of light arriving, about 0..1 (single estimates may lie outside): rgb of `noisy`, or its alpha when `alpha`.
// noisy is in NON_PIXEL_SHADER_RESOURCE, out (R16G16B16A16_FLOAT, rgb to be written, same size) in UNORDERED_ACCESS;
// both are to be left so. The game textures are as Frame has them, and as all of them only the top-left width x height
// (c->size) is the picture. Return DENOISE_BUILTIN (0, false) to have the built-in denoiser do it, DENOISE_DONE (1,
// true) when `out` was written, DENOISE_RAW when the one-ray estimates are to be applied as they are (when every job
// of a frame is answered so, the next frame runs as Settings::lightsRaw: nothing carried over from frame to frame).
// Passes sets its heap and root signature again after the call.
enum { DENOISE_BUILTIN = 0, DENOISE_DONE = 1, DENOISE_RAW = 2 };
struct DenoiseJob {
    const char* what; bool alpha; bool reset;      // reset: there is no usable last frame
    ID3D12Resource* noisy; ID3D12Resource* out;
    ID3D12Resource* depth; ID3D12Resource* normal; ID3D12Resource* motion;
    ID3D12Resource* material;                      // the game's target 30 (x: gloss), may be null
    ID3D12Resource* geo; ID3D12Resource* geoPrev;  // rt_prep's: scene-space normal, distance from the camera (0: sky)
    UINT width, height; const Constants* c;        // the frame's constants (matrices, camera)
    // Only in the job "lights signal" (Settings::lightsSignal), else null: RGBA16F, NON_PIXEL_SHADER_RESOURCE, in the form
    // rt_nrd_pack.hlsli (branch w3-nrd) gives the sun's trace: rgb = the light that gets through toward the one lamp the
    // pixel chose (1, 0, glass tint), a = the penumbra's radius from the nearest occluder (65504: none; 0: no lamp lights
    // the pixel). `out`'s rgb, denoised, is then used as the share of BOTH the diffuse and the specular light (docs\port\rt_lights.md).
    ID3D12Resource* signal; float lightDiameter;   // lightDiameter: 2 x lsLightSize, what the radii were computed with (0: point lamps, every radius at a hit is 0)
};
struct LightsIn {
    ID3D12Resource* albedo = nullptr;    // the game's target 26 (sRGB view: linear colour; a: the hair's diffuse cap), NON_PIXEL_SHADER_RESOURCE
    ID3D12Resource* material = nullptr;  // target 30
    DXGI_FORMAT albedoFormat = DXGI_FORMAT_UNKNOWN;   // the view's format when the resource is typeless
    bool estimate = false;               // some grid cell lists more lights than lsCandidates: the unshadowed light is averaged over frames
    UINT view = 0;                       // 0 the picture; 1 the shares alone; 2 unshadowed; 3 lights a cell; 4 the class of the light that gives each pixel most (rt_lightclass.h: fixture green, effect blue, fill red, unknown grey)
};

class Passes {
public:
    // width, height: the size of the game's targets. The passes work on the top-left Frame::c.size of them (the game's
    // render scale); nothing outside that rectangle is read or written, and a change of it starts the history afresh.
    bool Init(ID3D12Device5* device, UINT width, UINT height, UINT maxMaterialTextures = 1024);   // false: see Error(). May be called again (another size)
    const char* Error() const { return error_; }
    void SetMaterialTexture(UINT index, ID3D12Resource* texture, DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN);   // g_matTex[index]
    void ResetHistory() { reset_ = true; lsReset_ = true; }
    Settings settings;
    // An NRD wrapper the caller made, with signal nrdShadowSignal a SIGMA shadow at ratio 1 and nrdGiSignal a ReLAX
    // diffuse at ratio 2 (rt_nrd.h). Null, not ready, or settings.nrd* off: this class's own denoiser runs. If NRD
    // fails on a frame the own denoiser takes that frame (NrdRan() tells which ran).
    rtnrd::Denoiser* nrd = nullptr; UINT nrdShadowSignal = 0, nrdGiSignal = 1; float frameMs = 0;   // frameMs: time since the last frame for NRD (0: it measures)
    UINT NrdRan() const { return nrdRan_; }   // bit 0: the last Shadow went through NRD, bit 1: the last Gi
    // What Init and the denoiser made so far, in bytes of textures. The own denoiser's history of a signal (two history,
    // two moment and one filter texture: 253 MiB for the shadows and 63 MiB for the indirect light at 3840 x 2160) is made
    // the first time that denoiser runs for the signal, so it is never made while NRD (or nothing) denoises it.
    UINT64 TextureBytes() const { return bytes_; }
    std::function<void(ID3D12GraphicsCommandList4*, const char*)> mark;   // called after each dispatch with its name (for timing)

    void Begin(ID3D12GraphicsCommandList4* list, const Frame& frame);
    // For debug views and the test program: Bind is the first half of Begin (heap, root signature, constants, scene);
    // Custom then runs any compute shader written against rt_common.hlsli: srv[0..5] are t8..t13, uav[0..2] are u0..u2
    // (the caller sees to their states), a and b reach the shader as p_a and p_b. gameTextures false leaves t5..t7 unbound.
    void Bind(ID3D12GraphicsCommandList4* list, const Frame& frame);
    void Custom(ID3D12GraphicsCommandList4* list, ID3D12PipelineState* pso, const char* name, UINT w, UINT h, ID3D12Resource* const srv[6], ID3D12Resource* const uav[3], UINT a, UINT b, bool gameTextures, ID3D12Resource* uav3 = nullptr, UINT c = 0,
                ID3D12Resource* args = nullptr, ID3D12CommandSignature* signature = nullptr);   // args: the group counts come from this buffer (INDIRECT_ARGUMENT) instead of w and h
    ID3D12RootSignature* RootSignature() const { return root_.Get(); }
    void Restore(ID3D12GraphicsCommandList4* list);   // the heap, root signature and scene bindings of Bind again, after somebody else's were set (nothing else changes)
    ID3D12Resource* Geo() const { return geo_[cur_ & 1].r.Get(); }   // this frame's full-resolution geometry (rt_prep's output; NON_PIXEL_SHADER_RESOURCE after Begin)
    void Shadow(ID3D12GraphicsCommandList4* list);
    void FirstPersonMean(ID3D12GraphicsCommandList4* list); ID3D12Resource* FirstPersonLight(ID3D12GraphicsCommandList4* list, ID3D12Resource* light);   // the raw light on the hands and the weapon, averaged over what faces the same way
    void Gi(ID3D12GraphicsCommandList4* list);
    // NRD's ReLAX (signal nrdGiSignal, half resolution) on an indirect-light signal another pass traced on the same
    // grid (half pixel q = the game's pixel 2 q): rtp::RestirGi::denoiser calls this. Between Begin and End, in place
    // of Gi(). noisy: RGBA16F, rgb radiance without the surface's colour, a = hit distance (0: none),
    // NON_PIXEL_SHADER_RESOURCE; dest: RGBA16F, UNORDERED_ACCESS. Leaves this object's heap and root signature set.
    // False: NRD does not have the indirect light this frame (the caller's own denoiser takes it).
    bool NrdRadiance(ID3D12GraphicsCommandList4* list, ID3D12Resource* noisy, ID3D12Resource* dest, bool reset);
    void End(ID3D12GraphicsCommandList4* list);
    // The local lights' direct light with one shadow ray a pixel (rt_lights.hlsl; check R11; docs\port\rt_lights.md).
    // frame as Begin's, with lights / lightGrid / c.lightCount / c.grid* holding the lamps to draw and the ls* fields
    // set. Call after this frame's Begin: before End, or after it (also on another command list, later the same
    // frame). Leaves LightsDiffuse() (what the game's lamp shaders would add to target 33, shadowed) and
    // LightsSpecular() (to target 34) in NON_PIXEL_SHADER_RESOURCE: textures of the rendered rectangle's size
    // (RenderWidth() x RenderHeight()), to be copied or drawn into the top-left corner of the game's targets.
    // Its textures are made when first needed, of the rectangle's size, and made again when that changes (nothing
    // submitted earlier may still be running on the GPU then); LightsBytes() is what they take.
    bool Lights(ID3D12GraphicsCommandList4* list, const Frame& frame, const LightsIn& in);
    ID3D12Resource* LightsDiffuse() const { return lsDiffuse_; }
    ID3D12Resource* LightsSpecular() const { return lsSpecular_; }
    ID3D12Resource* Geo(ID3D12GraphicsCommandList4* list);            // this frame's geometry texture (rt_prep: scene-space normal, distance), made readable; after Begin
    ID3D12Resource* LightsShares() const { return lsShares_; }       // rgb: share of the diffuse light arriving, a: of the specular; at half resolution with lightsHalf; null when nothing was denoised
    UINT64 LightsBytes() const { return lsBytes_; }
    // The census (docs\port\rt_lights.md section 8): what each of frame.c.lightCount lights (frame.lights; at most
    // kCensusLights, no grid needed) gives the picture unshadowed, measured at kCensusCols x kCensusRows points of the
    // rendered rectangle. Call as Lights(), any time after this frame's Begin; the list may hold other lights than the
    // frame's Lights() call had. LightsCensusRead, once the list has run on the GPU: weight[i] = the sum over the points
    // of Luma(albedo x diffuse + specular) of light i, lit[i] = the points it lights. False: nothing to read.
    enum { kCensusLights = 1024, kCensusCols = 192, kCensusRows = 96 };
    bool LightsCensus(ID3D12GraphicsCommandList4* list, const Frame& frame, const LightsIn& in);
    bool LightsCensusRead(float* weight, float* lit, UINT count, float* reach = nullptr);   // reach: count * kCensusRows distances from the light to the nearest surface, 65504 none
    void LightsRelease() { lsW_ = lsH_ = 0; }                         // the pass's textures are let go at its next call (and those it then needs made again)
    std::function<int(ID3D12GraphicsCommandList4*, const DenoiseJob&)> denoiser;   // empty: the built-in one. Returns DENOISE_*

    ID3D12Resource* ShadowResult() const { return shadowResult_; }   // full resolution, R16G16B16A16_FLOAT
    ID3D12Resource* GiResult() const { return giResult_; }           // full resolution
    ID3D12Resource* GiHalf() const { return giHalfResult_; }         // half resolution, before the upsample
    ID3D12Resource* GiHistory() const { return giHistory_; }         // half resolution: the accumulation, a = frames accumulated (for tests)
    // Set: denoises the indirect light in place of the built-in filter (settings.denoise on, NRD not running). It may set its
    // own heap and root signature. False: the built-in filter runs this frame.
    std::function<bool(ID3D12GraphicsCommandList4*, const GiJob&)> giDenoiser;
    ID3D12Resource* RegenInput(int i) const { return regen_[i].r.Get(); }   // for tests: rt_regen.hlsl's u_0..u_3, then the white texture
    UINT HalfWidth() const { return hw_; } UINT HalfHeight() const { return hh_; }   // of the textures
    UINT RenderWidth() const { return rw_; } UINT RenderHeight() const { return rh_; }   // the rectangle of the last Bind: what is valid in the results (half-resolution ones: (n + 1) / 2)

private:
    struct Tex { Microsoft::WRL::ComPtr<ID3D12Resource> r; D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COMMON; };
    enum { kPasses = 48, kSrvs = 10, kUavs = 4, kSlots = kSrvs + kUavs, kPipelines = 20 };
    bool LsNeed(Tex& t, UINT w, UINT h, DXGI_FORMAT f);
    bool MakeTex(Tex& t, UINT w, UINT h, DXGI_FORMAT f);
    bool OwnTextures(UINT scale);       // the own denoiser's history, moments and second filter texture of a signal (1 shadows, 2 indirect light), made the first time it runs
    void Use(ID3D12GraphicsCommandList4* list, Tex& t, D3D12_RESOURCE_STATES s);
    void Tables(ID3D12GraphicsCommandList4* list, ID3D12Resource* const srv[kSrvs], ID3D12Resource* const uav[kUavs]);
    void Dispatch(ID3D12GraphicsCommandList4* list, int pipeline, const char* name, UINT w, UINT h,
                  Tex* const srv[kSrvs - 4], Tex* const uav[kUavs], UINT a, UINT b, float c, ID3D12Resource* extB = nullptr, UINT bits = 0, ID3D12Resource* extA = nullptr);
    void Denoise(ID3D12GraphicsCommandList4* list, const char* what, UINT scale, Tex& raw, Tex* hist, Tex* mom, Tex* filt, Tex* geo, UINT maxHistory, float clampK, UINT iterations, float sigma, Tex** result, UINT d = 0, Tex* light = nullptr, bool night = false);
    bool NightGi();                     // whether the night filter has the indirect light: it is asked for and its textures are there

    Microsoft::WRL::ComPtr<ID3D12Device5> device_;
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> pso_[kPipelines];
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> heap_;
    Microsoft::WRL::ComPtr<ID3D12Resource> cb_, dummy_, blueUpload_, noCache_;   // noCache_: what u8 is bound to when a frame has no radiance cache
    Tex blue_, geo_[2], geoHalf_[2], shRaw_, shHist_[2], shMom_[2], shFilt_[2], giRaw_, giHist_[2], giMom_[2], giFilt_[2], giFull_, giPrev_, giRawFull_, giChange_[2], giGive_, giKept_[2]; bool giNightWas_ = false;   // giRawFull_: made on first use (Settings::giFull)
    Tex lsRaw_, lsHalf_, lsSig_, lsRes_[2], lsUd_, lsUs_, lsAccD_[2], lsAccS_[2], lsHistD_[2], lsMomD_[2], lsFiltD_[2], lsHistS_[2], lsMomS_[2], lsFiltS_[2], lsOutD_, lsOutS_, lsShare_[2];
    Tex regen_[5]; bool regenWhite_ = false;   // GiJob's inputs, made on first use
    bool GiHook(ID3D12GraphicsCommandList4* list);
    Tex lsCen_; Microsoft::WRL::ComPtr<ID3D12Resource> lsCenRead_; UINT lsCenPitch_ = 0; bool lsCenAsked_ = false;
    bool lsReset_ = true, lsHookRaw_ = false; UINT lsHeldAt_ = ~0u - 1 /* the frame lsShare_ last took the raw estimates (Lights: hold) */, lsLast_ = ~0u, lsResAt_ = ~0u - 1, lsAccAt_ = ~0u - 1 /* the frames lsRes_ and lsAcc_ were last written */, geoCur_ = 0, prepFrame_ = 0, lsW_ = 0, lsH_ = 0; UINT64 lsBytes_ = 0;
    ID3D12Resource* lsDiffuse_ = nullptr; ID3D12Resource* lsSpecular_ = nullptr; ID3D12Resource* lsShares_ = nullptr;
    unsigned char* cbAt_ = nullptr;
    UINT w_ = 0, h_ = 0, hw_ = 0, hh_ = 0, rw_ = 0, rh_ = 0, rhw_ = 0, rhh_ = 0, inc_ = 0, maxTex_ = 0, pass_ = 0, cbSlot_ = 0, cur_ = 0;
    bool reset_ = true, blueSent_ = false, nrdBegun_ = false; UINT nrdRan_ = 0;
    DXGI_FORMAT extAFormat_ = DXGI_FORMAT_UNKNOWN; Tex* inMotionSlot_ = nullptr;   // Lights(): the view format of t_a when it is a game texture; a texture of the passes in the motion vectors' slot
    UINT ownAt_[2] = { ~1u, ~1u };      // the frame (cur_) the own denoiser last ran in, [0] shadows, [1] indirect light: after a gap its history is of another time and is not used
    UINT64 bytes_ = 0;
    Frame frame_;
    ID3D12Resource* shadowResult_ = nullptr; ID3D12Resource* giResult_ = nullptr; ID3D12Resource* giHalfResult_ = nullptr; ID3D12Resource* giHistory_ = nullptr;
    const char* error_ = "";
};

// A 64 x 64 blue-noise texture (void-and-cluster), one byte a pixel: `out` takes 4096 bytes.
void MakeBlueNoise(unsigned char* out);

}
