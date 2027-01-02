// Wet ground in the game's frame (F4RHI_WETGROUND, live): soaked streets, puddles that grow while it rains and dry up after it, and what they mirror. Included after sky\clouds.inl.
//   Direct3D 12, with the reflections: every pixel of ground under the open sky is asked how wet it is (rt_wet.hlsli) and gets one ray                 (WetRun12)
//   Direct3D 11, before the game puts its picture together: what the ray met into the specular light, the game's cube map out, the surface darker     (WetCompose)
// Nothing of the game's weather is changed: how wet it is follows from the weather's class and the game's clock, sleeping and waiting included.
//   F4RHI_WETGROUND 0..2   how strongly wet ground mirrors; 0 off
//   F4RHI_WETGROUND_LEVEL  a test's fixed wetness, 0..1 (puddles the same)     F4RHI_WETGROUND_RES 2 a ray for four pixels (the default: looks the same at a third of the cost), 1 one a pixel     F4RHI_WETGROUND_SPEED so many times faster, for a test     F4RHI_WETGROUND_DEBUG 1 the mirror picture, 2 film red, puddles green, 3 share
static struct WetGround {
    rtp::Reflections pass; bool failed = false, asked = false; UINT width = 0, height = 0, ratio = 1; float on = 0, film = 0, pools = 0, rain = 0; double hour = -1; UINT64 readAt = 0, inputsAt = 0, ranAt = 0; long frames = 0;
    ComPtr<ID3D11Texture2D> out11, alb11; ComPtr<ID3D12Resource> out12, alb12; ComPtr<ID3D11ShaderResourceView> outSrv; ComPtr<ID3D11PixelShader> add, fade, dark; ComPtr<ID3D11BlendState> plus, times, blue;
} rfg;
static bool WetOn() { return rfg.on > 0 && !rfg.failed; }
static bool WetRan() { return rfg.ranAt == g_presentIndex + 1; }
static ID3D11ShaderResourceView* WetMirror() { return WetRan() ? rfg.outSrv.Get() : nullptr; }
static ID3D12Resource* WetMotion() { return WetRan() && rfg.pass.settings.motion ? rfg.pass.Motion() : nullptr; }
static rtp::Reflections& WetPass() { return rfg.pass; }
static bool WetLies(float* film, float* pools) { *film = rfg.film; *pools = rfg.pools; return rfg.on > 0 && !rfg.failed && rfg.ranAt && g_presentIndex + 1 - rfg.ranAt <= 3; }
static float WetFilmNow() { return rfg.film; } static float WetRainNow() { return rfg.rain; }
// The game's own wet look (bEnableWetnessMaterials:Display) puts one gloss on everything, under a roof as in the street: it knows no shelter. While this pass runs, that switch is held off,
// so that what the rain does not reach keeps its dry material, and the rays decide for the rest (WetAt). Rain, ripples and the weather stay the game's. F4RHI_WETGROUND_VANILLA=1: left alone.
static void WetHoldTick()
{
    static const bool leave = EnvIs("F4RHI_WETGROUND_VANILLA", "1"); static bool held = false; if (leave) return;
    const bool want = rfg.on > 0 && !rfg.failed && rfg.ranAt && g_presentIndex + 1 - rfg.ranAt < 30; if (want == held) return;
    __try { bool* own = reinterpret_cast<bool*>(reinterpret_cast<char*>(GetModuleHandleA(nullptr)) + RVA(0x38c79a8)); if (want && !*own) return;   // (switched off by the player: nothing to hold)
        *own = !want; held = want; } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    static int said = 0; if (said++ < 4) Log("wet ground: the game's own wet look %s", want ? "held off: rays decide what the rain reaches" : "given back");
}
// How wet the land is by now. Dry when a game is loaded: the film comes in a minute of rain, the puddles after it in about four, and when it stops they shrink away within five.
// Minutes are the game's own running time (a pause stands still); time slept or waited away counts at the game's usual twenty to one, indoors too.
static void WetClock()
{
    static UINT64 at = 0; if (at == g_presentIndex + 1) return; at = g_presentIndex + 1; auto of = [](int kind) { return kind >= 0 && (kind & 4) ? 1.0f : 0.0f; }; SkyRead s; double gone = 0; float w[4]; WaveLook(w); static float before = -1; float dt = before >= 0 ? w[0] - before : 0; before = w[0]; if (!(dt > 0 && dt < 1)) dt = 0;
    if (SkyReadNow(&s)) { float rain = of(s.kind[0]); if (s.kind[1] >= 0 && s.pct < 1) rain = of(s.kind[1]) + (rain - of(s.kind[1])) * s.pct; rfg.rain = rain; if (rfg.hour >= 0) { gone = s.hour - rfg.hour; if (gone < -12) gone += 24; } rfg.hour = s.hour; }
    char e[16]; static const float speed = GetEnvironmentVariableA("F4RHI_WETGROUND_SPEED", e, sizeof e) ? (float)atof(e) : 1; float minutes = dt / 60 * speed; if (gone > 0.2 && gone < 24) minutes += (float)gone * 3;
    auto step = [&](float& v, float up, float down) { v = (std::min)(1.0f, (std::max)(0.0f, v + minutes * (rfg.rain > 0.5f ? 1 / up : -1 / down))); }; step(rfg.film, 1, 6); if (rfg.film > 0.5f || rfg.rain <= 0.5f) step(rfg.pools, 4, 5);
    if (GetEnvironmentVariableA("F4RHI_WETGROUND_LEVEL", e, sizeof e)) rfg.film = rfg.pools = (std::min)(1.0f, (std::max)(0.0f, (float)atof(e)));
}
static bool WetInputs11(const game::RendererData* rd, const UINT* rtIds, bool interior)
{
    WetClock(); SkyDomeDraw11(interior);
    if (!rfg.readAt || g_presentIndex + 1 - rfg.readAt >= 15) { rfg.readAt = g_presentIndex + 1; char e[16]; float v = f4opt::Env("F4RHI_WETGROUND", e, sizeof e) ? (float)atof(e) : 0; if (!(v > 0 && v <= 4)) v = 0; if (v != rfg.on) { rfg.on = v; Log("wet ground: %.2f", v); } }
    if (!(rfg.on > 0) || rfg.failed || interior) return false; ReflectRead(); HRESULT hr;
    ID3D11Texture2D* mat = rtIds[30] < 101 ? rd->renderTargets[rtIds[30]].texture : nullptr, *env = rtIds[29] < 101 ? rd->renderTargets[rtIds[29]].texture : nullptr, *alb = rtIds[26] < 101 ? rd->renderTargets[rtIds[26]].texture : nullptr; if (!mat || !env || !alb) return false;
    if (rfl.inputsAt != g_presentIndex + 1) { if (!ReflectShared(mat, rfl.mat11, rfl.mat12, "material (30)") || !ReflectShared(env, rfl.env11, rfl.env12, "cube-map (29)")) return false; ReflectCopy11(rfl.mat11.Get(), mat); ReflectCopy11(rfl.env11.Get(), env); }
    if (rfl.inputsAt != g_presentIndex + 1 || !rfl.albNow) { if (!ReflectShared(alb, rfl.alb11, rfl.alb12, "albedo (26)")) return false; ReflectCopy11(rfl.alb11.Get(), alb); }
    if (!rfg.add) {
        static const char text[] = "Texture2D<float4> t : register(t0); float4 At(float4 p) { float4 c = t.Load(int3(p.xy, 0)); if (c.a < 0.01) discard; return c; }\n"
            "float4 add(float4 pos : SV_Position) : SV_Target { return float4(max(At(pos).rgb, 0), 0); }\n"
            "float4 fade(float4 pos : SV_Position) : SV_Target { return float4(1, 1, sqrt(saturate(1 - At(pos).a * 1.6)), 1); }\n"   // the cube map's weight is the square of what is stored
            "float4 dark(float4 pos : SV_Position) : SV_Target { float s = At(pos).a; float k = lerp(1, 0.5, smoothstep(0, 0.5, s)); k = lerp(k, 0.42, saturate(s * 2 - 1)); return float4(k.xxx, 1); }\n";   // water in the pores: less light comes back
        ComPtr<ID3DBlob> b, err; auto make = [&](const char* entry, ComPtr<ID3D11PixelShader>& to) { b.Reset(); err.Reset(); return SUCCEEDED(hr = D3DCompile(text, sizeof text - 1, "wet", nullptr, nullptr, entry, "ps_5_0", 0, 0, &b, &err)) && SUCCEEDED(hr = g.device11->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &to)); };
        D3D11_BLEND_DESC d = {}; auto& t = d.RenderTarget[0]; t.BlendEnable = TRUE; t.SrcBlend = t.DestBlend = D3D11_BLEND_ONE; t.BlendOp = t.BlendOpAlpha = D3D11_BLEND_OP_ADD; t.SrcBlendAlpha = D3D11_BLEND_ZERO; t.DestBlendAlpha = D3D11_BLEND_ONE; t.RenderTargetWriteMask = 7; D3D11_BLEND_DESC m = d; m.RenderTarget[0].SrcBlend = D3D11_BLEND_DEST_COLOR; m.RenderTarget[0].DestBlend = D3D11_BLEND_ZERO; D3D11_BLEND_DESC z = m; z.RenderTarget[0].RenderTargetWriteMask = 4;
        if (!make("fade", rfg.fade) || !make("dark", rfg.dark) || FAILED(hr = g.device11->CreateBlendState(&d, &rfg.plus)) || FAILED(hr = g.device11->CreateBlendState(&m, &rfg.times)) || FAILED(hr = g.device11->CreateBlendState(&z, &rfg.blue)) || !make("add", rfg.add)) { Log("wet ground: Direct3D 11 -> 0x%08lx %s; off", hr, err ? (const char*)err->GetBufferPointer() : ""); rfg.failed = true; return false; }
    }
    D3D11_TEXTURE2D_DESC have = {}; if (rfg.out11) rfg.out11->GetDesc(&have);
    if (have.Width != dv.width || have.Height != dv.height) {
        WaitForD3D12(dv.lastSubmitted); rfg.out11.Reset(); rfg.out12.Reset(); rfg.outSrv.Reset(); D3D11_TEXTURE2D_DESC s = {}; s.Width = dv.width; s.Height = dv.height; s.MipLevels = s.ArraySize = 1; s.SampleDesc.Count = 1; s.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; s.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE; s.MiscFlags = D3D11_RESOURCE_MISC_SHARED | D3D11_RESOURCE_MISC_SHARED_NTHANDLE;
        if (FAILED(hr = ShareAs(s, rfg.out11, rfg.out12)) || FAILED(hr = g.device11->CreateShaderResourceView(rfg.out11.Get(), nullptr, &rfg.outSrv))) { Log("wet ground: shared result -> 0x%08lx; off", hr); rfg.failed = true; return false; }
    }
    rfg.inputsAt = g_presentIndex + 1; return true;
}
static bool WetRun12(const rtp::Frame& frame, bool reset)
{
    if (rfg.failed || rfg.inputsAt != g_presentIndex + 1) return false; rtp::ReflectSettings& s = rfg.pass.settings; char e[16];
    if (rfg.width != dv.width || rfg.height != dv.height) {
        if (rfg.width) WaitForD3D12((std::max)(dv.lastSubmitted, g.fenceValue)); rfg.width = rfg.height = 0; s.wet = true; s.water = s.metal = s.missKeep = s.softGate = s.envOnly = false; s.ground = s.steady = true; s.ratio = EnvIs("F4RHI_WETGROUND_RES", "1") ? 1 : 2; s.rayLength = 9000; s.maxDist = 9000; s.history = 32; s.clampLuma = 8; s.reuse = rfl.reuse; s.weight = 0; s.alphaCap = 0.3f;
        if (!rfg.pass.Init(rt.device.Get(), dv.width, dv.height, 16)) { Log("wet ground: Init failed (%s); off", rfg.pass.Error()); rfg.failed = true; return false; }
        rfg.pass.mark = [](ID3D12GraphicsCommandList4* l, const char* name) { Crumb(l, name); g_gpuTime.Mark(l, !strcmp(name, "reflect trace") ? "wet ground trace" : !strcmp(name, "reflect resolve") ? "wet ground resolve" : "wet ground filter"); };
        rfg.pass.SetMaterialTexture(0, scene.atlas12.Get(), DXGI_FORMAT_R8G8B8A8_UNORM); if (scene.mask12) rfg.pass.SetMaterialTexture(5, scene.mask12.Get(), DXGI_FORMAT_R8G8B8A8_UNORM); if (scene.table12) rfg.pass.SetMaterialTexture(1, scene.table12.Get(), DXGI_FORMAT_R8G8B8A8_UNORM); rfg.width = dv.width; rfg.height = dv.height; reset = true;
        Log("wet ground: ready at %ux%u, a ray for %u pixels; %.0f MB of textures", dv.width, dv.height, s.ratio * s.ratio, rfg.pass.TextureBytes() / 1048576.0);
    }
    if (!(rfg.frames % 15)) s.debug = GetEnvironmentVariableA("F4RHI_WETGROUND_DEBUG", e, sizeof e) ? (UINT)atoi(e) : 0; s.wetFilm = rfg.film; s.wetPools = rfg.pools; s.wetRain = rfg.rain; s.wetGain = rfg.on; s.wetGame = !EnvIs("F4RHI_WETGROUND_OWN", "0"); { float w[4]; WaveLook(w); s.waterTime = fmodf(w[0], 600); for (int i = 0; i < 2; ++i) s.waterAt[i] = fmodf(rn.posAdjustNow[i], 65536.0f); }
    if (reset || rfg.ranAt != g_presentIndex) rfg.pass.ResetHistory(); s.motion = MirrorMotionOn(); rtp::ReflectFrame f; f.scene = frame; f.scene.lit = nullptr; f.material = rfl.mat12.Get(); f.envmap = rfl.env12.Get(); f.albedo = rfl.alb12.Get(); f.skyDome = SkyDome12(); if (s.motion && rfl.ranAt == g_presentIndex + 1 && rfl.pass.settings.motion) f.scene.motion = rfl.pass.Motion();
    const bool color = rfl.reuse && rfl.color12 && rfl.colorAt == g_presentIndex && !reset; f.prevColor = color ? rfl.color12.Get() : nullptr; f.scale[0] = g_renderRatio[0]; f.scale[1] = g_renderRatio[1]; { const float to[2] = { 2.0f / RenderW(), -2.0f / RenderH() }; for (int i = 0; i < 2; ++i) { f.jitter[i] = frame.c.jitter[i] * to[i]; f.prevJitter[i] = frame.c.prevJitter[i] * to[i]; } }
    const D3D12_RESOURCE_STATES kRead = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE; ID3D12Resource* in[4] = { f.material, f.envmap, f.prevColor, f.albedo }; for (ID3D12Resource* r : in) if (r) Transition(r, D3D12_RESOURCE_STATE_COMMON, kRead);
    rfg.pass.Run(rt.list.Get(), f); for (ID3D12Resource* r : in) if (r) Transition(r, kRead, D3D12_RESOURCE_STATE_COMMON);
    ID3D12Resource* from = rfg.pass.Result(); Transition(from, kRead, D3D12_RESOURCE_STATE_COPY_SOURCE); Transition(rfg.out12.Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_DEST); { D3D12_TEXTURE_COPY_LOCATION dst = {}, src = {}; dst.pResource = rfg.out12.Get(); src.pResource = from; const D3D12_BOX box = { 0, 0, 0, (std::min)((UINT)RenderW(), dv.width), (std::min)((UINT)RenderH(), dv.height), 1 }; g.list->CopyTextureRegion(&dst, 0, 0, 0, &src, &box); } Transition(rfg.out12.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_COMMON); Transition(from, D3D12_RESOURCE_STATE_COPY_SOURCE, kRead);
    rfg.ranAt = g_presentIndex + 1; if (++rfg.frames % 900 == 30) Log("wet ground: rain %.2f, soaked %.2f, puddles %.2f, hour %.2f; last picture %d", rfg.rain, rfg.film, rfg.pools, rfg.hour, (int)color); return true;
}
// The path tracer's view "Light alone" (F4RHI_PT_VIEW): every surface grey, so that only the light is left to see.
static void PathGrey(const game::RendererData* rd, const UINT* rtIds)
{
    if (!PathOn() || !pathTune.view || rtIds[26] >= 101) return; ID3D11RenderTargetView* alb = rd->renderTargets[rtIds[26]].rtView; if (!alb) return;
    static ComPtr<ID3D11PixelShader> ps; static ComPtr<ID3D11BlendState> rgb; static bool bad = false; if (bad) return;
    if (!ps) {
        static const char text[] = "float4 ps(float4 pos : SV_Position) : SV_Target { return float4(0.5, 0.5, 0.5, 1); }"; ComPtr<ID3DBlob> b, err; D3D11_BLEND_DESC d = {}; d.RenderTarget[0].RenderTargetWriteMask = 7;
        if (FAILED(D3DCompile(text, sizeof text - 1, "grey", nullptr, nullptr, "ps", "ps_5_0", 0, 0, &b, &err)) || FAILED(g.device11->CreateBlendState(&d, &rgb)) || FAILED(g.device11->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &ps))) { bad = true; return; }
    }
    ID3D11DeviceContext* c = dv.deferred.Get(); D3D11_VIEWPORT v = { 0, 0, (float)RenderW(), (float)RenderH(), 0, 1 }; const float one[4] = { 1, 1, 1, 1 }; c->RSSetViewports(1, &v); c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); c->VSSetShader(dv.vs11.Get(), nullptr, 0);
    c->OMSetRenderTargets(1, &alb, nullptr); c->OMSetBlendState(rgb.Get(), one, ~0u); c->PSSetShader(ps.Get(), nullptr, 0); c->Draw(3, 0);
    ComPtr<ID3D11CommandList> cl; if (SUCCEEDED(c->FinishCommandList(FALSE, &cl))) g.context11->ExecuteCommandList(cl.Get(), TRUE);
}
static void WetCompose(const game::RendererData* rd, const UINT* rtIds, int secondTarget)
{
    PathGrey(rd, rtIds); if (!WetRan() || !rfg.outSrv || !secondTarget) return; auto view = [&](UINT i) { return rtIds[i] < 101 ? rd->renderTargets[rtIds[i]].rtView : (ID3D11RenderTargetView*)nullptr; }; ID3D11RenderTargetView* spec = view(34), *env = view(29), *alb = view(26); if (!spec) return;
    ID3D11DeviceContext* c = dv.deferred.Get(); D3D11_VIEWPORT v = { 0, 0, (float)RenderW(), (float)RenderH(), 0, 1 }; ID3D11ShaderResourceView* sr = rfg.outSrv.Get(); const float one[4] = { 1, 1, 1, 1 }; c->RSSetViewports(1, &v); c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); c->VSSetShader(dv.vs11.Get(), nullptr, 0); c->PSSetShaderResources(0, 1, &sr);
    auto draw = [&](ID3D11RenderTargetView* to, ID3D11BlendState* how, ID3D11PixelShader* ps) { if (!to) return; c->OMSetRenderTargets(1, &to, nullptr); c->OMSetBlendState(how, one, ~0u); c->PSSetShader(ps, nullptr, 0); c->Draw(3, 0); }; draw(spec, rfg.plus.Get(), rfg.add.Get()); draw(env, rfg.blue.Get(), rfg.fade.Get()); draw(alb, rfg.times.Get(), rfg.dark.Get());
    ComPtr<ID3D11CommandList> cl; if (SUCCEEDED(c->FinishCommandList(FALSE, &cl))) g.context11->ExecuteCommandList(cl.Get(), TRUE);
}
