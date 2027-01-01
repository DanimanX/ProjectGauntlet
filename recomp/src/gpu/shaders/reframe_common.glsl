// ProjectGauntlet Re:Frame — shared GLSL 450 definitions for PBR, BVH/Grid traversal,
// Ray Tracing, and Path Tracing compute shaders (Vulkan SPIR-V + Metal MSL 2.1).

const float RF_PI = 3.14159265359;
const int RF_GRID_W = 32;
const int RF_GRID_H = 24;

const uint RF_FLAG_UI         = 1u << 0;
const uint RF_FLAG_HAS_ATLAS  = 1u << 1;
const uint RF_FLAG_QUAD_3D    = 1u << 2;
const uint RF_FLAG_EMISSIVE   = 1u << 3;
const uint RF_FLAG_HALF_TRANS = 1u << 4;
const uint RF_FLAG_FLAT_POLY  = 1u << 5;
const uint RF_FLAG_WATER_BG   = 1u << 6;

struct RfPrim {
    vec2 v0, v1, v2, v3;
    float z_depth, thickness;
    vec3 normal;
    float roughness, metallic, emissive;
    vec3 color;
    uint flags;
    vec4 atlas_rect; // u0, v0, du, dv
};

struct RfLight {
    vec3 pos;
    float radius;
    vec3 color;
    float intensity;
};

// Unpack RfPrim from raw vec4 buffer (6 vec4s = 96 bytes per primitive)
RfPrim load_prim(uint idx) {
    uint b = idx * 6u;
    vec4 d0 = PRIMS[b + 0u];
    vec4 d1 = PRIMS[b + 1u];
    vec4 d2 = PRIMS[b + 2u];
    vec4 d3 = PRIMS[b + 3u];
    vec4 d4 = PRIMS[b + 4u];
    vec4 d5 = PRIMS[b + 5u];
    RfPrim p;
    p.v0 = d0.xy; p.v1 = d0.zw;
    p.v2 = d1.xy; p.v3 = d1.zw;
    p.z_depth = d2.x; p.thickness = d2.y;
    p.normal = vec3(d2.z, d2.w, d3.x);
    p.roughness = d3.y; p.metallic = d3.z; p.emissive = d3.w;
    p.color = d4.xyz;
    p.flags = floatBitsToUint(d4.w);
    p.atlas_rect = d5;
    return p;
}

// Fast PCG RNG for stochastic RT/PT sampling
uint pcg_hash(uint v) {
    uint state = v * 747796405u + 2891336453u;
    uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

float rand01(inout uint seed) {
    seed = pcg_hash(seed);
    return float(seed & 0x00FFFFFFu) * (1.0 / 16777216.0);
}

vec3 srgb_to_lin(vec3 c) {
    return pow(max(c, vec3(0.0)), vec3(2.2));
}

vec3 lin_to_srgb(vec3 c) {
    return pow(max(c, vec3(0.0)), vec3(1.0 / 2.2));
}

float rf_luma(vec3 c) {
    return dot(c, vec3(0.2126, 0.7152, 0.0722));
}

// Point-in-triangle with barycentric coordinates
bool point_in_tri(vec2 p, vec2 a, vec2 b, vec2 c, out vec2 bary) {
    vec2 v0 = b - a, v1 = c - a, v2 = p - a;
    float d00 = dot(v0, v0);
    float d01 = dot(v0, v1);
    float d11 = dot(v1, v1);
    float d20 = dot(v2, v0);
    float d21 = dot(v2, v1);
    float denom = d00 * d11 - d01 * d01;
    if (abs(denom) < 1e-10) { bary = vec2(0.0); return false; }
    float inv = 1.0 / denom;
    float u = (d11 * d20 - d01 * d21) * inv;
    float v = (d00 * d21 - d01 * d20) * inv;
    bary = vec2(u, v);
    return (u >= -1e-4 && v >= -1e-4 && (u + v) <= 1.0001);
}

// Point-in-quad (A=v0, B=v1, C=v2, D=v3) returning interpolated UV in [0..1]^2
bool point_in_quad(vec2 p, RfPrim pr, out vec2 uv) {
    vec2 b;
    if (point_in_tri(p, pr.v0, pr.v1, pr.v2, b)) {
        // v0=(0,0), v1=(1,0), v2=(1,1)
        uv = vec2(b.x + b.y, b.y);
        return true;
    }
    if (point_in_tri(p, pr.v0, pr.v2, pr.v3, b)) {
        // v0=(0,0), v2=(1,1), v3=(0,1)
        uv = vec2(b.x, b.x + b.y);
        return true;
    }
    uv = vec2(0.0);
    return false;
}

// Intersect a 3D ray with a Re:Frame 2.5D/3D primitive slab [z - thickness, z + thickness].
bool intersect_prim(vec3 ro, vec3 rd, RfPrim pr, float t_min, float t_max, out float t_hit, out vec2 uv) {
    t_hit = t_max;
    uv = vec2(0.0);
    if ((pr.flags & RF_FLAG_UI) != 0u) return false;

    float z0 = pr.z_depth - pr.thickness;
    float z1 = pr.z_depth + pr.thickness;
    float t_enter = t_min;
    float t_exit = t_max;
    if (abs(rd.z) > 1e-6) {
        float tz0 = (z0 - ro.z) / rd.z;
        float tz1 = (z1 - ro.z) / rd.z;
        float tlo = min(tz0, tz1);
        float thi = max(tz0, tz1);
        t_enter = max(t_enter, tlo);
        t_exit = min(t_exit, thi);
        if (t_enter > t_exit) return false;
    } else {
        if (ro.z < z0 || ro.z > z1) return false;
    }

    // Evaluate at the plane z_depth (clamped to [t_enter, t_exit])
    float t_mid = abs(rd.z) > 1e-6 ? clamp((pr.z_depth - ro.z) / rd.z, t_enter, t_exit) : t_enter;
    if (t_mid < t_min || t_mid > t_max) return false;
    vec2 hp = ro.xy + rd.xy * t_mid;
    if (point_in_quad(hp, pr, uv)) {
        t_hit = t_mid;
        return true;
    }
    return false;
}

// Orthonormal basis from normal N (Frisvad)
void make_basis(vec3 N, out vec3 T, out vec3 B) {
    vec3 up = abs(N.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
    T = normalize(cross(up, N));
    B = cross(N, T);
}

// Cosine-weighted hemisphere sampling around N
vec3 sample_cosine_hemisphere(vec3 N, float u1, float u2) {
    float r = sqrt(u1);
    float phi = 2.0 * RF_PI * u2;
    vec3 local = vec3(r * cos(phi), r * sin(phi), sqrt(max(0.0, 1.0 - u1)));
    vec3 T, B;
    make_basis(N, T, B);
    return normalize(T * local.x + B * local.y + N * local.z);
}

// Cook-Torrance GGX PBR direct BRDF evaluation
vec3 eval_pbr(vec3 N, vec3 V, vec3 L, vec3 albedo, float roughness, float metallic) {
    float NdotL = max(dot(N, L), 0.0);
    if (NdotL <= 0.0) return vec3(0.0);
    float NdotV = max(dot(N, V), 1e-4);
    vec3 H = normalize(V + L);
    float NdotH = max(dot(N, H), 0.0);
    float HdotV = max(dot(H, V), 0.0);

    float a = max(roughness * roughness, 0.0025);
    float a2 = a * a;
    float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    float D = a2 / (RF_PI * denom * denom + 1e-6);

    float k = (roughness + 1.0);
    k = (k * k) * 0.125;
    float Gv = NdotV / (NdotV * (1.0 - k) + k);
    float Gl = NdotL / (NdotL * (1.0 - k) + k);
    float G = Gv * Gl;

    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    vec3 F = F0 + (1.0 - F0) * pow(1.0 - HdotV, 5.0);

    vec3 spec = (D * G * F) / (4.0 * NdotV * NdotL + 1e-4);
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    vec3 diff = kD * albedo / RF_PI;
    return (diff + spec) * NdotL;
}
