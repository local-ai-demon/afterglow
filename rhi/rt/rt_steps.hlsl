// Is there a puddle where the player steps (rt_steps.inl)? A grid of points around his feet, each asked what the picture asks its pixels (rt_wet.hlsli),
// but with rays from above: neither where the camera looks nor his own body makes a difference.
// t_a: texel 0 = the grid's corner in scene space, z at his feet, w = the way from one point to the next; 1 = xy to add to scene space for the noise, z how soaked the land is, w how far the puddles have grown
// u_0: x = how much of a puddle the picture shows there, 0..1; y = the ground's height in scene space; z = 1 if there is ground, 0.5 if its slope is not known, 0 if there is none
#include "rt_common.hlsli"
#include "rt_ground.hlsli"
// The first surface below, with its triangle's normal (0: the mesh came without any).
bool Below(float3 from, float way, out float t, out float3 n)
{
    RayDesc r; r.Origin = from; r.Direction = float3(0, 0, -1); r.TMin = 0; r.TMax = way; t = 0; n = 0;
    RT_QUERY;
    q.TraceRayInline(g_scene, 0, RT_MASK_OPAQUE | RT_MASK_CUTOUT, r);
    while (q.Proceed()) {
        if (q.CandidateType() != CANDIDATE_NON_OPAQUE_TRIANGLE) continue;
        RtInstance c = g_instances[q.CandidateInstanceIndex()];
        if (!(c.flags & RT_INST_CUTOUT) || Material(c, HitUv(c, q.CandidatePrimitiveIndex(), q.CandidateTriangleBarycentrics())).a * CornerAlpha(c, q.CandidatePrimitiveIndex(), q.CandidateTriangleBarycentrics()) >= c.alphaRef)
            q.CommitNonOpaqueTriangleHit();
    }
    if (q.CommittedStatus() != COMMITTED_TRIANGLE_HIT) return false;
    RtInstance i = g_instances[q.CommittedInstanceIndex()]; t = q.CommittedRayT(); n = HitNormalObject(i, q.CommittedPrimitiveIndex()); if (!(dot(n, n) > 0)) { n = 0; return true; }
    n = normalize(mul((float3x3)q.CommittedObjectToWorld3x4(), n)); if (n.z < 0) { if (!(i.flags & RT_INST_TWOSIDED)) return false; n = -n; }   // (from behind: no ground)
    return true;
}
[numthreads(8, 8, 1)]
void steps(uint3 id : SV_DispatchThreadID)
{
    g_rtBody = 0; u_0[id.xy] = 0; const float4 at = t_a.Load(int3(0, 0, 0)), wet = t_a.Load(int3(1, 0, 0));
    const float3 from = float3(at.xy + at.w * id.xy, at.z + 60); float t; float3 up; if (!Below(from, 120, t, up)) return;
    const bool known = dot(up, up) > 0; const float level = known ? up.z : 1;
    const float3 pos = from - float3(0, 0, t), n = PuddleNoise(pos.xy + wet.xy); const float film = wet.z * smoothstep(0.80, 0.93, level) * (0.72 + 0.28 * n.y);
    float pool = PuddleAt(n, wet.w, level, level); if (pool > 0.01 && (!PuddleOpen(pos, n) || !GroundLike(pos))) pool = 0;
    u_0[id.xy] = float4(saturate(2 * lerp(0.5 * saturate(film), 1, pool) - 1), pos.z, known ? 1 : 0.5, 0);
}
