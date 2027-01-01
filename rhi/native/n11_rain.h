// F4RHI_RAIN. Included by n11_draw.h inside namespace n11.
#pragma once
#include "../out/rain_vs.h"
#include "../out/rain_ps.h"

inline bool Context::RainShaders() const
{
    const ShaderCore *v = stage[kVS].shader, *p = stage[kPS].shader;
    if (!v || !p) return false;
    // Textured Effect techniques with a rain emitter. The snow techniques share pixel shaders.
    switch (v->key) {
    case 0x7b6f211921558b3dull: return p->key == 0x56fad1f9645f3164ull || p->key == 0x7dc32a90beb97bc9ull || p->key == 0x772b41741b3ab59aull;
    case 0x7f5ad61b66617676ull: return p->key == 0x778e933c09b188efull;
    case 0xe54b4c6da54e05e9ull: return p->key == 0x496b977be267cb9full;
    case 0x882c9ed6d59f3f90ull: return p->key == 0x165bad7142cdb925ull;
    default: return false;
    }
}

// The one technique without lamps: its colour says nothing about the light on a drop.
inline bool Context::RainLit() const { return stage[kPS].shader && stage[kPS].shader->key != 0x778e933c09b188efull; }

// F4RHI_RAIN_TEXTURE: the module's own drops. Like the game's they have 8 x 2 cells, of which a drop shows one.
inline void LoadRainShapes(Device* dev, const wchar_t* folder)
{
    static const wchar_t* const names[3] = { L"rain.dds", L"rain_heavy.dds", L"rain_light.dds" };
    ShaderResourceView* made[3] = {}; int i = 0;
    for (; i < 3; ++i) {
        std::vector<unsigned char> d;
        if (FILE* f = _wfopen((std::wstring(folder) + names[i]).c_str(), L"rb")) {
            fseek(f, 0, SEEK_END); const long n = ftell(f); fseek(f, 0, SEEK_SET);
            if (n > 148 && n < 32 << 20) { d.resize(n); if (fread(d.data(), 1, n, f) != (size_t)n) d.clear(); }
            fclose(f);
        }
        UINT h[37] = {}; if (d.size() > 148) memcpy(h, d.data(), 148);   // the file's header: [3] height, [4] width, [7] mips, [21] "DX10", [32] format
        const UINT side = h[4], mips = h[7];
        if (h[0] != 0x20534444 || h[21] != 0x30315844 || h[32] != DXGI_FORMAT_BC7_UNORM || h[3] != side || side < 4 || side > 4096 || side & (side - 1) || !mips || side >> (mips - 1) == 0) break;
        D3D11_SUBRESOURCE_DATA init[13] = {}; size_t at = 148;
        for (UINT m = 0; m < mips; ++m) { const UINT blocks = side >> m > 4 ? (side >> m) / 4 : 1; init[m].pSysMem = d.data() + at; init[m].SysMemPitch = blocks * 16; at += (size_t)blocks * blocks * 16; }
        if (at != d.size()) break;
        D3D11_TEXTURE2D_DESC t = { side, side, mips, 1, DXGI_FORMAT_BC7_UNORM, { 1, 0 }, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0 };
        ComPtr<ID3D11Texture2D> texture; ID3D11ShaderResourceView* view = nullptr;
        if (FAILED(DeviceInterface(dev)->CreateTexture2D(&t, init, &texture)) || FAILED(DeviceInterface(dev)->CreateShaderResourceView(texture.Get(), nullptr, &view))) break;
        made[i] = static_cast<ShaderResourceView*>(view); made[i]->Pin(); view->Release();
    }
    if (i < 3) { for (auto* s : made) if (s) s->Unpin(); Log("Rain texture: %ls%ls is missing or cannot be read. The rain keeps its own.", folder, names[i]); return; }
    memcpy(dev->rainShapes, made, sizeof made);
}
// Which of them fits: heavy rain is known by its speed. Light rain has groups of drops in a larger texture, the game's
// own rain a single drop to a cell. -1: the texture the game has bound.
inline int Context::RainShape()
{
    if (!g_rainShapes.load(std::memory_order_acquire) || !dev->rainShapes[0]) return -1;
    float fall; memcpy(&fall, ChunkOf(stage[kVS].cb[2]).cpu + 19 * 16 + 8, 4);
    const ResourceCore* c = stage[kPS].srv[0]->core; return fall < -60 ? 1 : c && c->width > 256 ? 2 : 0;
}

// Up to four lamps reach a drop in full, as the game has worked them out. Of the sky's even light (row 12 of the
// effect's b2) a third is kept: all of it is what turns the drops into white lines.
inline void Context::RainLight()
{
    StageState& st = stage[kPS]; Buffer* b = st.cb[2]; const UINT rows = 15;
    if (!RainLit() || !b || b->kind != Buffer::kRenamed || RowsOf(b) < rows || st.shader->info.cbRows[2] > rows) return;
    const unsigned char* from = ChunkOf(b).cpu; if (!from) return;
    alignas(16) float light[rows * 4]; memcpy(light, from, sizeof light);
    for (UINT i = 48; i < 51; ++i) light[i] *= 0.35f;
    const Chunk c = dev->upload.Alloc(sizeof light); if (!c) return;
    memcpy(c.cpu, light, sizeof light); rec->retired.push_back(c);
    rec->list->SetGraphicsRootConstantBufferView(kRootCbBase + kRootCbPerStage + RootCbSlot(2), c.gpu); st.cbAddr[2] = ~0ull;
}

// Lists on the direct queue each leave both textures in their starting states. A larger target gets
// a new pair without invalidating any list in flight. Changing the render scale only changes the rectangle.
inline Device::RainSurface* RainTarget(Device* dev, UINT width, UINT height, DXGI_FORMAT format)
{
    std::lock_guard<std::mutex> hold(dev->rainLock);
    for (auto& s : dev->rainSurfaces)
        if (s.format == format && s.width >= width && s.height >= height) return &s;
    // Keep a bounded set of physical sizes even when a window is resized repeatedly.
    if (dev->rainSurfaces.size() >= 4 || dev->frame.load(std::memory_order_relaxed) < dev->rainRetry) return nullptr;
    Device::RainSurface s; s.width = width; s.height = height; s.format = format;
    D3D12_RESOURCE_DESC d = {}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = width; d.Height = height;
    d.DepthOrArraySize = d.MipLevels = d.SampleDesc.Count = 1; d.Format = format;
    D3D12_HEAP_PROPERTIES hp = HeapProps(D3D12_HEAP_TYPE_DEFAULT);
    D3D12_GRAPHICS_PIPELINE_STATE_DESC p = {}; p.pRootSignature = dev->rootGraphics.Get();
    p.VS = { kRainVs, sizeof kRainVs }; p.PS = { kRainPs, sizeof kRainPs };
    p.SampleMask = ~0u; p.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; p.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    p.BlendState.RenderTarget[0].RenderTargetWriteMask = 7; p.RTVFormats[0] = format; p.NumRenderTargets = p.SampleDesc.Count = 1;
    HRESULT hr = dev->d12->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&s.scene));
    d.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; d.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_CLEAR_VALUE clear = {}; clear.Format = d.Format;
    if (SUCCEEDED(hr)) hr = dev->d12->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_RENDER_TARGET, &clear, IID_PPV_ARGS(&s.mask));
    if (SUCCEEDED(hr)) hr = dev->d12->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&s.resolve));
    if (SUCCEEDED(hr)) s.target = dev->rtvPool.Alloc(true);
    if (!s.target.ptr) {
        dev->rainRetry = dev->frame.load(std::memory_order_relaxed) + 120;
        return nullptr;
    }
    dev->d12->CreateRenderTargetView(s.mask.Get(), nullptr, s.target);
    dev->rainSurfaces.push_back(std::move(s));
    return &dev->rainSurfaces.back();
}

inline ID3D12PipelineState* Context::RainBegin()
{
    if (stage[kGS].shader || stage[kHS].shader || stage[kDS].shader) return nullptr;
    Buffer* b = stage[kVS].cb[2];
    if (!b || b->kind != Buffer::kRenamed || RowsOf(b) < 24) return nullptr;
    const unsigned char* cb = ChunkOf(b).cpu;
    if (!cb) return nullptr;
    // The effect's b2 holds the cube size and one fifteenth of the velocity. Dust can use the same material flags.
    float box, fall;
    memcpy(&box, cb + 18 * 16, 4); memcpy(&fall, cb + 19 * 16 + 8, 4);
    if (!(fall <= -49.9f && fall >= -73.5f && box >= 1000 && box <= 1200)) return nullptr;
    auto original = []() -> ID3D12PipelineState* {
        static std::atomic<bool> said{ false };
        if (!said.exchange(true)) Log("Realistic rain is unavailable in this view. Using the original rain.");
        return nullptr;
    };
    if (rtCount != 1 || !rtv[0] || !dsv || omUavCount || predicate || !openQueries.empty() || viewportCount != 1 ||
        !stage[kPS].srv[0] || !stage[kPS].srv[8]) return original();
    const auto& vp = viewports[0]; const ResourceCore* c = rtv[0]->core; const ResourceCore* z = dsv->core;
    const DXGI_FORMAT f = rtv[0]->format;
    if ((f != DXGI_FORMAT_R11G11B10_FLOAT && f != DXGI_FORMAT_R16G16B16A16_FLOAT) ||
        c->dim != D3D11_RESOURCE_DIMENSION_TEXTURE2D || z->dim != c->dim || c->array != 1 || z->array != 1 ||
        c->samples != 1 || z->samples != 1 || rtv[0]->range.mip0 || dsv->range.mip0 ||
        !(z->bind & D3D11_BIND_SHADER_RESOURCE) || !IsDepthTypeless(z->format) ||
        vp.TopLeftX != 0 || vp.TopLeftY != 0 || !(vp.Width >= 1 && vp.Width <= c->width && vp.Height >= 1 && vp.Height <= c->height) ||
        z->width != c->width || z->height != c->height) return original();
    const LONG w = (LONG)(vp.Width + 0.5f), h = (LONG)(vp.Height + 0.5f);
    if (rain && (rainRect.right != w || rainRect.bottom != h)) RainEnd();
    ID3D12PipelineState* mask = MakePipeline(false, true);
    if (!mask || rain) return mask;

    Device::RainSurface* s = RainTarget(dev, c->width, c->height, f);
    if (!s) return original();
    const Chunk size = dev->upload.Alloc(16);
    if (!size) return original();
    const int shape = RainShape(); static const float gains[3] = { 2.0f, 2.2f, 3.2f }, glow[3] = { 1.0f, 1.0f, 1.2f };   // thinner drops than the game's: as clear by day, and light rain near lamps
    const struct { LONG x, y; float light, gain; } bounds = { w - 1, h - 1, g_rainLight.load(std::memory_order_relaxed) * (shape < 0 ? 1.0f : glow[shape]), shape < 0 ? 1.0f : gains[shape] };
    memcpy(size.cpu, &bounds, sizeof bounds); rec->retired.push_back(size); rainSize = size.gpu;
    D3D12_CPU_DESCRIPTOR_HANDLE cpu; if (!AllocVisible(3, &cpu, &rainViews, true)) return original();
    D3D12_SHADER_RESOURCE_VIEW_DESC srv = {}; srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; srv.Texture2D.MipLevels = 1;
    auto view = [&](ID3D12Resource* resource, DXGI_FORMAT fmt) {
        srv.Format = fmt; dev->d12->CreateShaderResourceView(resource, &srv, cpu); cpu.ptr += dev->visible.step;
    };
    view(s->mask.Get(), DXGI_FORMAT_R16G16B16A16_FLOAT); view(s->scene.Get(), f); view(z->r.res.Get(), DepthReadFormatOf(z->format));
    rainRect = { 0, 0, w, h }; rain = s;
    const float clear[4] = {}; rec->list->ClearRenderTargetView(s->target, clear, 1, &rainRect);
    return mask;
}

// Resolve consecutive drops once, before the next use of the scene or the end of this list.
inline void Context::RainEnd()
{
    Device::RainSurface& s = *rain; rain = nullptr;
    ID3D12GraphicsCommandList* list = rec->list.Get(); ResourceCore* c = rtv[0]->core; ResourceCore* z = dsv->core;
    list->OMSetRenderTargets(0, nullptr, FALSE, nullptr);
    Require(&c->r, rtv[0]->range, c, D3D12_RESOURCE_STATE_COPY_SOURCE);
    D3D12_TEXTURE_COPY_LOCATION src = {}, dst = {}; src.pResource = c->r.res.Get(); dst.pResource = s.scene.Get();
    const UINT w = (UINT)rainRect.right, h = (UINT)rainRect.bottom;
    D3D12_BOX box = { 0, 0, 0, w, h, 1 }; list->CopyTextureRegion(&dst, 0, 0, 0, &src, &box);
    Require(&c->r, rtv[0]->range, c, D3D12_RESOURCE_STATE_RENDER_TARGET);
    ViewRange plane = dsv->range; plane.all = false; plane.planeCount = 1;
    Require(&z->r, plane, z, ReadStateOf(z));
    const auto read = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    Barrier(s.mask.Get(), 0, D3D12_RESOURCE_STATE_RENDER_TARGET, read);
    Barrier(s.scene.Get(), 0, D3D12_RESOURCE_STATE_COPY_DEST, read);
    D3D12_VIEWPORT vp = { 0, 0, (float)w, (float)h, 0, 1 };
    list->RSSetViewports(1, &vp); list->RSSetScissorRects(1, &rainRect);
    list->OMSetRenderTargets(1, &rtv[0]->handle, FALSE, nullptr);
    list->SetGraphicsRootSignature(dev->rootGraphics.Get()); list->SetPipelineState(s.resolve.Get());
    list->SetGraphicsRootDescriptorTable(4, rainViews);
    list->SetGraphicsRootConstantBufferView(kRootCbBase + kRootCbPerStage, rainSize);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->DrawInstanced(3, 1, 0, 0);
    Barrier(s.mask.Get(), 0, read, D3D12_RESOURCE_STATE_RENDER_TARGET);
    Barrier(s.scene.Get(), 0, read, D3D12_RESOURCE_STATE_COPY_DEST);
    MarkAllDirty();
}
