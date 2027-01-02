// What the hooks (patches*.cpp) use of the renderer module (rhi/) and of each other.
#pragma once
#include "hooks.h"
extern "C" {
int __cdecl F4RHI_DlssHdr(int stage, void* rendererData, void* renderTargetManager, float* offsets);
int __cdecl F4RHI_DlssGame(void* rendererData, void* renderTargetManager, unsigned sourceId, unsigned destId, float offsetX, float offsetY);
int __cdecl F4RHI_FlareScale(void* renderTargetManager, float* ratios);
void __cdecl F4RHI_GlassLight(const void* geometry, const float* bound, float influence, float* light);
int __cdecl F4RHI_WetSteps();
int __cdecl F4RHI_WetStep(const float* const* feet, int right, int water, float* splash);
void __cdecl F4RHI_WetHeard(int taken, int before, float loud, float pitch, float away, int eyes);
void __cdecl F4RHI_PlayerLight(const char* node, const float* at, const void* without, const char* seen, float* lamps, float* room, float direct);
int __cdecl F4RHI_LoadReady(void);
void __cdecl F4RHI_CellStep(void* grid, int all, void (*own)(void*, bool));
void __cdecl F4RHI_InputPolled(void);
void __cdecl F4RHI_JobsWait(void);
int __cdecl F4RHI_DoorMenu(int there);
void __cdecl F4RHI_DoorFade(float* black, float* fade);
unsigned __cdecl F4RHI_SavePack(const void* in, unsigned n, void* out, unsigned room, unsigned (*own)(const void*, unsigned, void*, unsigned));
unsigned long long __cdecl F4RHI_SaveWrite(void* file, const void* p, unsigned long long n, unsigned long long (*own)(void*, const void*, unsigned long long));
void __cdecl F4RHI_SaveTasks(void* self, void (*own)(void*));
void __cdecl F4RHI_ExtCacheBind(void (*origDetachCombined)(void*));
void __cdecl F4RHI_ExtCacheLoadInterior(int stage, void* tes, void* cell);
void __cdecl F4RHI_ExtCacheLeaveInterior(int stage, void* tes);
void __cdecl F4RHI_ExtCacheCellDetach(void* cell, unsigned char detachHavok, unsigned char duringUnload, void (*orig)(void*, unsigned char, unsigned char));
int __cdecl F4RHI_ExtCacheKeepRef3D(void* cell);
int __cdecl F4RHI_ExtCacheSkipCombinedDetach(void* cell);
void __cdecl F4RHI_ExtCacheOnUnloadCell(void* cell);
void __cdecl F4RHI_ExtCacheOnPurge(void* tes);
void __cdecl F4RHI_ExtCacheOnSetWorldSpace(void* tes, void* world);
int __cdecl F4RHI_TaaWanted(int was, int fxaa);
int __cdecl F4RHI_LoadScale(int stage, void* renderTargetManager);
int __cdecl F4RHI_PipboyScale(int stage, void* renderTargetManager);
int __cdecl F4RHI_OptionsMenuChange(unsigned id, double value);
struct F4RhiMenuRow { unsigned size; unsigned id; int movieType; int choiceCount; double value; const char* text; const char* choices[8]; };   // as in rhi/options/options_glue.inl
int __cdecl F4RHI_OptionsMenuRow(int row, F4RhiMenuRow* out);
int __cdecl F4RHI_SunGodrays(int stage, void* a, void* b);
int __cdecl F4RHI_SkyDraw(void* rendererData, void* renderTargetManager, const char* property, unsigned technique);
int __cdecl F4RHI_TexInflate(const void* input, const void* chunks, const unsigned* sizes, unsigned first, unsigned last, void* dest);
int __cdecl F4RHI_Umbra(int what, int arg);
unsigned __cdecl F4RHI_FrameTimeFlags(void);
unsigned __cdecl F4RHI_GameLoadPoll(void);
unsigned __cdecl F4RHI_GameTexSwaps(void);
unsigned __cdecl F4RHI_LoadFlags(void);
unsigned __cdecl F4RHI_MvFlags(void);
void __cdecl F4RHI_FgHudless(int background);
void __stdcall F4RHI_Frame(void* rendererData, void* renderTargetManager, void* mainContext);
void __cdecl F4RHI_GameTexPace(unsigned bytes);
void __cdecl F4RHI_Geometry(void* accumulator, void* geometry, void* mainAccumulator, unsigned renderMode, int mergeInstanced, unsigned hintMask);
void __cdecl F4RHI_GeometryLife(void* geometry, int born);
void __cdecl F4RHI_Jitter(float* offsetX, float* offsetY, unsigned width, unsigned height);
void __cdecl F4RHI_LodDistances(float* settings);
void __cdecl F4RHI_MergeShape(void* shape, const void* vertices, unsigned vertexSize, unsigned long long desc, unsigned totalVerts, const void* indices, unsigned totalIndices,
                              const void* shapeIds, unsigned alignment, const void* shapeDatas, unsigned shapeCount, unsigned lod0Tris);
void __cdecl F4RHI_ReflexMark(int point);
void __cdecl F4RHI_TexAhead(const void* input, const void* chunks, const unsigned* sizes, unsigned first, unsigned last);
void __cdecl F4RHI_TexAheadDone(const void* input);
struct F4CullBatch { unsigned view, count; const float* spheres; void* const* objects; unsigned char* flags; unsigned flagStride, first; const float* eye; };   // rhi/native/f4cull.h
unsigned __cdecl F4RHI_CullBatch(const F4CullBatch* b);
void __cdecl F4RHI_CullEnd(void);
long __stdcall F4RHI_CreateDeviceAndSwapChain(void*, int, void*, unsigned, const void*, unsigned, unsigned, const void*, void**, void**, void*, void**);
}
// the game's variables the renderer module works with
inline void* Renderer() { return G<void*>(AT(0x14609bf80)); }                // its Direct3D objects
inline void* Targets() { return &G<char>(AT(0x14384fd30)); }                 // its render target manager
inline float AppDelta() { return G<float>(AT(0x145b5b6d0)); }                // seconds of the last frame, with the game's time multiplier
inline float RealDelta() { return G<float>(AT(0x145b5b6d4)); }               // and without
inline void RatiosChanged() { if (void* m = G<void*>(AT(0x1467220e8))) Fn<void(void*)>(AT(0x1427da9b0))(m); }   // the image effects' full-screen shapes follow the target ratios
int HdrStage(int stage);
