// Wet footsteps (F4RHI_WET_FOOTSTEPS=1, live): where the player steps into a puddle of ours (rt_wet_game.inl) a small splash is heard with his step. The game
// knows nothing of them, and the picture shows the ground at his feet only if he looks down. So while there are puddles, a grid of points around him and where he
// is going is asked with rays from above, fifteen times a second, by the picture's own rule (rt_ground.hlsli). When the game plays a step of his
// (plugin/patches.cpp, StepPlay) the last answers are at hand: nothing waits for the card, and without a clear answer there is no splash.
static float WetRainNow(); static bool WetLies(float* film, float* pools);   // rt/rt_wet_game.inl: wet ground is in the picture; how soaked it is, how far the puddles have grown
namespace steps {
enum { kSide = 16, kCells = kSide * kSide, kIn = 64, kBack = 3, kKeep = 6, kNotes = 8 };
enum Why { kWet, kDry, kNoGround, kNoAnswer, kRealWater, kSameStep };
static const char* const kWhy[] = { "splash", "no puddle there", "no clear ground there", "nothing measured there", "real water", "has splashed already" };
static const float kApart = 12, kStale = 600, kEnough = 0.5f;   // the way between two points; ms after which an answer does not count any more; the share of puddle under a foot from which on it splashes
struct Seen { double at = -1e9; const void* world = nullptr; float corner[2] = {}, share[kCells], height[kCells]; unsigned char ground[kCells]; };   // ground: 0 none, 1 yes, 2 yes, but its slope is not known
struct Found { Why why; int points; float share, age, height; };
struct Note { bool right, live; Found f; float where[2]; };
struct Heard { UINT count, taken, playing; float loud, pitch, away; bool eyes; };   // what became of the splashes: how many, how many of them the game took, how many were still to be heard at the next one
static SRWLOCK lock = SRWLOCK_INIT;   // (the game's thread asks, the frame's measures). Under it:
static Heard heard = {}; static Seen ring[kKeep]; static Note notes[kNotes]; static UINT noted = 0, wetSteps = 0; static float going[2] = {}, rains = 0; static double ranAt = -1e9, splashed = -1e9;   // going: units a ms
static ComPtr<ID3D12PipelineState> pso; static ComPtr<ID3D12Resource> in, out, up, back; static char* upAt = nullptr; static const char* backAt = nullptr; static bool made = false, failed = false;
struct Sent { UINT64 fence = 0; double at; const void* world; float corner[2], z; }; static Sent sent[kBack]; static float late = 130;   // late: ms from a question to its answer, as they come in
static const UINT kRow = (kSide * 16 + 255) & ~255u;

static bool Make(ID3D12Device5* device, ID3D12RootSignature* root)
{
    made = true; D3D12_COMPUTE_PIPELINE_STATE_DESC d = {}; d.pRootSignature = root; d.CS.pShaderBytecode = kRtStepsCs; d.CS.BytecodeLength = sizeof kRtStepsCs;
    if (FAILED(device->CreateComputePipelineState(&d, IID_PPV_ARGS(&pso)))) return false;
    D3D12_HEAP_PROPERTIES hp = {}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC t = {}; t.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; t.Width = kIn; t.Height = 1; t.DepthOrArraySize = 1; t.MipLevels = 1; t.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; t.SampleDesc.Count = 1;
    if (FAILED(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &t, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&in)))) return false;
    t.Width = t.Height = kSide; t.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS; if (FAILED(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &t, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr, IID_PPV_ARGS(&out)))) return false;
    return SUCCEEDED(Buffer12(kIn * 16 * kBack, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_GENERIC_READ, up)) && SUCCEEDED(up->Map(0, nullptr, (void**)&upAt)) &&
           SUCCEEDED(Buffer12(kRow * kSide * kBack, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST, back)) && SUCCEEDED(back->Map(0, nullptr, (void**)&backAt));
}
static bool Asked()
{
    static UINT64 at = 0; static bool on = false; if (!at || g_presentIndex - at >= 10) { at = g_presentIndex + 1; on = EnvIs("F4RHI_WET_FOOTSTEPS", "1"); }
    return on;
}
static void Take(const Sent& s, const char* rows, double now)   // a measurement has come back
{
    if (s.at < 0) return;   // (asked before Forget)
    late += ((std::min)((std::max)((float)(now - s.at), 20.0f), 400.0f) - late) * 0.25f;
    AcquireSRWLockExclusive(&lock); Seen* old = ring; for (Seen& m : ring) if (m.at < old->at) old = &m;
    Seen& m = *old; m.at = s.at; m.world = s.world; m.corner[0] = s.corner[0]; m.corner[1] = s.corner[1];
    for (int y = 0; y < kSide; ++y) { const float* v = reinterpret_cast<const float*>(rows + y * kRow); for (int x = 0; x < kSide; ++x, v += 4) { const int i = y * kSide + x; m.ground[i] = !std::isfinite(v[0]) || !std::isfinite(v[1]) ? 0 : v[2] > 0.75f ? 1 : v[2] > 0.25f ? 2 : 0; m.share[i] = v[0]; m.height[i] = v[1] + s.z; } }
    ReleaseSRWLockExclusive(&lock);
}
static void Forget()   // nothing measured so far counts any more, nor what is still on its way
{
    AcquireSRWLockExclusive(&lock); for (Seen& m : ring) m.at = -1e9; going[0] = going[1] = 0; ranAt = -1e9; ReleaseSRWLockExclusive(&lock); for (Sent& s : sent) s.at = -1e9;
}
static void Tell(float film, float pools)
{
    static UINT told = 0, sounds = 0; Note n[kNotes]; Heard h; UINT to, all; AcquireSRWLockExclusive(&lock); h = heard; to = noted; all = wetSteps; memcpy(n, notes, sizeof n); ReleaseSRWLockExclusive(&lock);
    if (h.count != sounds) { sounds = h.count; if (sounds <= 20 || sounds % 50 == 0) Log("wet footsteps: splash %u, %.1f dB, pitch %.2f, %.0f units from the ear, %s person, rain %.2f; the game took %u, %u still played at the next one", sounds, h.loud, h.pitch, h.away, h.eyes ? "first" : "third", WetRainNow(), h.taken, h.playing); }
    if (to > told + kNotes) told = to - kNotes;
    for (; told < to; ++told) { if (told >= 60 && told % 50) continue; const Note& s = n[told % kNotes];
        Log("wet footsteps: step %u, %s at %.0f %.0f (%s): %s; %.2f puddle from %d points, %.0f ms old; soaked %.2f, puddles %.2f; %u of %u wet so far", told + 1, s.right ? "right" : "left", s.where[0], s.where[1], s.live ? "his foot" : "his foot is a guess", kWhy[s.f.why], s.f.share, s.f.points, s.f.age, film, pools, all, to); }
}
// Once a frame on the ray tracing list, after Passes::Begin. origin: scene space + origin = the world.
static void Run(ID3D12GraphicsCommandList4* list, rtp::Passes& passes, const float origin[3])
{
    static bool was = false; const bool on = !failed && Asked(); if (on != was) { was = on; Log("wet footsteps (F4RHI_WET_FOOTSTEPS): %s", on ? "on" : "off"); }
    float film = 0, pools = 0, feet = 0; playerlight::Sample s; const bool lies = on && WetLies(&film, &pools) && pools > 0.002f && playerlight::Place(s, feet) && !s.interior;
    if (!lies) { if (g_stepProbe.exchange(false)) Forget(); return; }
    if (!made && !Make(rt.device.Get(), passes.RootSignature())) { failed = true; if (g_stepProbe.exchange(false)) Forget(); Log("wet footsteps: could not be set up"); return; }
    static double ran = -1e9, next = 0, before = -1e9; static float last[2] = {}, from[2] = {}; static const void* world = nullptr; const double now = NowMs();
    if (now - ran > 500 || s.world != world || fabsf(s.pos[0] - last[0]) > 400 || fabsf(s.pos[1] - last[1]) > 400) { Forget(); before = -1e9; next = 0; }   // loaded, travelled, or the passes stood still
    ran = now; world = s.world; last[0] = s.pos[0]; last[1] = s.pos[1]; AcquireSRWLockExclusive(&lock); ranAt = now; rains = WetRainNow(); ReleaseSRWLockExclusive(&lock);
    if (!g_lightProbe) { memcpy(g_lightProbeAt, s.pos, 12); g_lightProbeAt[2] += 90; }
    if (!g_stepProbe.exchange(true)) return;   // (his own body is told apart from the next frame's scene on)
    const UINT64 done = g.fence12->GetCompletedValue(); if (done == UINT64_MAX) return; Tell(film, pools);
    int free = -1; for (int b = 0; b < kBack; ++b) { Sent& p = sent[b]; if (p.fence > done) continue; if (p.fence) { p.fence = 0; Take(p, backAt + b * kRow * kSide, now); } free = b; }
    if (free < 0 || now < next) return;
    float go[2], ahead[2]; for (int i = 0; i < 2; ++i) { go[i] = now - before < 500 && now > before ? (s.pos[i] - from[i]) / (float)(now - before) : 0; ahead[i] = (std::min)((std::max)(go[i] * (late + 50), -110.0f), 110.0f); from[i] = s.pos[i]; }   // (where he will be when the answer is used)
    AcquireSRWLockExclusive(&lock); memcpy(going, go, sizeof going); ReleaseSRWLockExclusive(&lock);
    before = now; next = now + 66; Sent& p = sent[free]; p.at = now; p.world = s.world; p.z = origin[2]; for (int i = 0; i < 2; ++i) p.corner[i] = floorf((s.pos[i] + ahead[i]) / kApart - kSide / 2 + 0.5f) * kApart;
    float* q = reinterpret_cast<float*>(upAt + free * kIn * 16); memset(q, 0, kIn * 16); q[0] = p.corner[0] - origin[0]; q[1] = p.corner[1] - origin[1]; q[2] = feet - origin[2]; q[3] = kApart; q[4] = fmodf(origin[0], 65536.0f); q[5] = fmodf(origin[1], 65536.0f); q[6] = film; q[7] = pools;
    p.fence = g.fenceValue + 2;   // (as SceneRetire: the list being recorded is through by then)
    const D3D12_RESOURCE_STATES read = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, write = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    auto turn = [&](ID3D12Resource* r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) { D3D12_RESOURCE_BARRIER x = {}; x.Transition = { r, 0, a, b }; list->ResourceBarrier(1, &x); };
    D3D12_TEXTURE_COPY_LOCATION tex = {}, buf = {}; buf.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    buf.PlacedFootprint.Offset = (UINT64)free * kIn * 16; buf.PlacedFootprint.Footprint = { DXGI_FORMAT_R32G32B32A32_FLOAT, kIn, 1, 1, kIn * 16 };
    turn(in.Get(), read, D3D12_RESOURCE_STATE_COPY_DEST); tex.pResource = in.Get(); buf.pResource = up.Get(); list->CopyTextureRegion(&tex, 0, 0, 0, &buf, nullptr); turn(in.Get(), D3D12_RESOURCE_STATE_COPY_DEST, read);
    ID3D12Resource* const srv[6] = { nullptr, nullptr, in.Get(), nullptr, nullptr, nullptr }; ID3D12Resource* const uav[3] = { out.Get(), nullptr, nullptr };   // srv[2] = t_a
    passes.Custom(list, pso.Get(), "wet footsteps", kSide, kSide, srv, uav, 0, 0, false);
    buf.PlacedFootprint.Offset = (UINT64)free * kRow * kSide; buf.PlacedFootprint.Footprint = { DXGI_FORMAT_R32G32B32A32_FLOAT, kSide, kSide, 1, kRow };
    turn(out.Get(), write, D3D12_RESOURCE_STATE_COPY_SOURCE); tex.pResource = out.Get(); buf.pResource = back.Get(); list->CopyTextureRegion(&buf, 0, 0, 0, &tex, nullptr); turn(out.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, write);
}
static float Heading() { __try { return *(const float*)(playerlight::Player() + 0xc8); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static bool Bone(const float* p, const playerlight::Sample& s, float* to)   // a foot of the game's skeleton, if it is where a foot of his can be
{
    __try { if (!p) return false; memcpy(to, p, 12); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    const float dx = to[0] - s.pos[0], dy = to[1] - s.pos[1]; return dx * dx + dy * dy < 80.0f * 80.0f && fabsf(to[2] - s.pos[2]) < 30;
}
// How much of the ground under a foot is puddle: the points within a shoe's length of it, in the newest measurement that reaches there (an older one is not asked when that one finds no ground).
// Only what the foot can stand on at once counts: the points at the height of the one nearest to it, not the street below a kerb as well. (Under the lock.)
static Found Under(double now, const void* world, const float* foot, float feet)
{
    Found f = { kNoAnswer }; const Seen* m = nullptr; int x0 = 0, y0 = 0;
    for (const Seen& e : ring) { if (now - e.at > kStale || e.world != world || (m && e.at <= m->at)) continue; const int x = (int)floorf((foot[0] - e.corner[0]) / kApart), y = (int)floorf((foot[1] - e.corner[1]) / kApart); if (x < 1 || y < 1 || x > kSide - 3 || y > kSide - 3) continue; m = &e; x0 = x; y0 = y; }
    if (!m) return f;
    f.why = kNoGround; f.age = (float)(now - m->at); float nearest = 14.0f * 14.0f; bool any = false;
    for (int pass = 0; pass < 2 && (!pass || any); ++pass) for (int y = y0 - 1; y <= y0 + 2; ++y) for (int x = x0 - 1; x <= x0 + 2; ++x) {
        const int i = y * kSide + x; const float dx = m->corner[0] + x * kApart - foot[0], dy = m->corner[1] + y * kApart - foot[1], d = dx * dx + dy * dy; if (d > 14.0f * 14.0f || !m->ground[i] || fabsf(m->height[i] - feet) > 20) continue;
        if (!pass) { if (d <= nearest) { nearest = d; f.height = m->height[i]; any = true; } } else if (fabsf(m->height[i] - f.height) <= (m->ground[i] == 1 ? 6.0f : 1.5f)) { f.share += m->share[i]; ++f.points; } }   // (a slope that is not known has to show in the heights)
    if (f.points) f.share /= f.points;
    if (f.points >= 2) f.why = f.share >= kEnough ? kWet : kDry;
    return f;
}
}
// The plugin's hooks (plugin/patches.cpp, StepFind and StepPlay), on the game's thread. Are there puddles at all?
extern "C" int __cdecl F4RHI_WetSteps() { return g_stepProbe ? 1 : 0; }
// The player puts down a foot: into a puddle? feet: his left and his right foot as the game's skeleton has them, or null. water: the game's own water is there.
// splash: where, how much of a puddle it is (0 just enough, 1 all of it), and how many dB it has to be louder: the rain is as bright a noise as the splash and covers it.
extern "C" int __cdecl F4RHI_WetStep(const float* const* feet, int right, int water, float* splash)
{
    using namespace steps; playerlight::Sample s; float floor_ = 0; if (!g_stepProbe || !EnvIs("F4RHI_WET_FOOTSTEPS", "1") || !playerlight::Place(s, floor_) || s.interior) return 0;
    const int me = right ? 1 : 0; float bone[2][3]; const bool have = Bone(feet[me], s, bone[me]), both = Bone(feet[1 - me], s, bone[1 - me]) && have; const float turn = Heading(), face[2] = { sinf(turn), cosf(turn) }, side = right ? 7.0f : -7.0f;
    char e[f4opt::VALUE]; const DWORD length = f4opt::Env("F4RHI_WET_FOOTSTEPS_VOLUME", e, sizeof e); const float volume = (std::min)((std::max)(0.1f, length && length < sizeof e ? (float)atof(e) : 0.5f), 1.0f);
    const double now = NowMs(); Note n = {}; n.right = me != 0; AcquireSRWLockExclusive(&lock);
    const float fast = sqrtf(going[0] * going[0] + going[1] * going[1]); const bool moves = fast > 0.03f; const float way[2] = { moves ? going[0] / fast : face[0], moves ? going[1] / fast : face[1] };
    n.live = both && moves && (bone[me][0] - bone[1 - me][0]) * way[0] + (bone[me][1] - bone[1 - me][1]) * way[1] > 4;   // the foot that comes down is ahead of the other: the skeleton walks with him. In first person it may not
    float place[2][2]; int places = 0; if (have) { for (int i = 0; i < 2; ++i) place[places][i] = bone[me][i] + 5 * face[i]; ++places; }   // (the bone is the ankle)
    if (!n.live) { const float lead = (std::min)(fast * 80, 25.0f); place[places][0] = s.pos[0] + side * face[1] + lead * way[0]; place[places][1] = s.pos[1] - side * face[0] + lead * way[1]; ++places; }   // a guess from where he goes: then both places have to lie in the puddle
    if (water) n.f.why = kRealWater; else if (now - splashed < 120) n.f.why = kSameStep; else if (now - ranAt > 250) n.f.why = kNoAnswer;
    else for (int i = 0; i < places; ++i) { const Found f = Under(now, s.world, place[i], floor_); const float height = i ? n.f.height : f.height; if (!i || (n.f.why == kWet && (f.why != kWet || f.share < n.f.share))) n.f = f; n.f.height = height; }
    const bool wet = n.f.why == kWet; memcpy(n.where, place[0], sizeof n.where); if (wet) { splashed = now; splash[0] = place[0][0]; splash[1] = place[0][1]; splash[2] = n.f.height; splash[3] = (std::min)((n.f.share - kEnough) / (1 - kEnough), 1.0f); splash[4] = 12 * rains + 20 * log10f(2 * volume); }
    notes[noted++ % kNotes] = n; wetSteps += wet; ReleaseSRWLockExclusive(&lock); return wet;
}
// What the game made of a splash. before: the last one is still playing. loud: in dB below its recording.
extern "C" void __cdecl F4RHI_WetHeard(int taken, int before, float loud, float pitch, float away, int eyes)
{
    using namespace steps; AcquireSRWLockExclusive(&lock); ++heard.count; heard.taken += taken != 0; heard.playing += before != 0; heard.loud = loud; heard.pitch = pitch; heard.away = away; heard.eyes = eyes != 0; ReleaseSRWLockExclusive(&lock);
}
