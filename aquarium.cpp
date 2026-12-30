#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <vector>

// ============================================================================
// Fish 1: Exact Original "Sonnet 5.6" (from main.cpp, verbatim shaders & geometry)
// ============================================================================
namespace OrigFish {

static const char* VS = R"(
#version 330
in vec3 vertexPosition; in vec3 vertexNormal; in vec2 vertexTexCoord; in vec4 vertexColor;
uniform mat4 mvp; uniform mat4 matModel; uniform float uTime;
out vec3 wPos; out vec3 wNormal; out vec2 uv; flat out int part;
void main() {
    part = int(vertexColor.r * 255.0 + 0.5);
    uv = vertexTexCoord;
    vec3 p = vertexPosition, n = vertexNormal;

    // Traveling wave from head to tail
    float back = max((1.2 - p.x) / 2.1, 0.0);
    float ph = p.x * 2.6 + uTime * 5.0;
    float A = 0.10;
    float slope = A * (-2.0 * back / 2.1 * sin(ph) + back * back * 2.6 * cos(ph));
    p.z += A * back * back * sin(ph);
    n.x -= slope * n.z;

    // Soft secondary motion on fins: stronger toward the edge
    if (part == 1) p.z += sin(uTime * 3.5 - uv.y * 5.0 + uv.x * 9.0) * 0.11 * uv.y * uv.y;
    if (part == 4) p.z += sin(uTime * 11.0 - uv.y * 3.0) * 0.09 * uv.y * sign(p.z);

    wPos = (matModel * vec4(p, 1.0)).xyz;
    wNormal = mat3(matModel) * n;
    gl_Position = mvp * vec4(p, 1.0);
}
)";

static const char* FS = R"(
#version 330
in vec3 wPos; in vec3 wNormal; in vec2 uv; flat in int part;
uniform vec3 uViewPos;
out vec4 finalColor;
void main() {
    vec3 N = normalize(wNormal), V = normalize(uViewPos - wPos);
    if (dot(N, V) < 0.0) N = -N;                       // two-sided lighting
    vec3 L = normalize(vec3(0.4, 1.0, 0.6));
    float diff = max(dot(N, L), 0.0);
    float spec = pow(max(dot(N, normalize(L + V)), 0.0), 60.0);
    float rim  = pow(1.0 - max(dot(N, V), 0.0), 3.0);
    vec3 irid  = 0.5 + 0.5 * cos(6.283 * (rim + uv.x * 0.6 + vec3(0.55, 0.35, 0.15)));

    vec3 col; float alpha = 1.0;
    if (part == 0) {                                   // body with scales
        vec2 g = vec2(uv.x * 34.0, uv.y * 36.0);
        g.y += mod(floor(g.x), 2.0) * 0.5;
        float scale = smoothstep(0.25, 0.65, length(fract(g) - vec2(0.2, 0.5)));
        col = mix(vec3(0.05, 0.08, 0.35), vec3(0.0, 0.45, 0.75), sin(uv.y * 6.283) * 0.5 + 0.5);
        col = mix(vec3(0.12, 0.03, 0.12), col, smoothstep(0.08, 0.35, uv.x));
        col *= 1.0 - 0.3 * scale * smoothstep(0.2, 0.3, uv.x);
        col = col * (0.35 + 0.75 * diff) + irid * rim * 0.6 + spec * 0.7;
    } else if (part == 1 || part == 4) {               // fins with rays
        float ray = pow(abs(sin(uv.x * 75.0 + sin(uv.y * 6.0) * 0.6)), 8.0);
        col = mix(vec3(0.04, 0.10, 0.55), vec3(0.85, 0.04, 0.18), smoothstep(0.3, 0.85, uv.y));
        col = col * (0.55 + 0.55 * diff) + ray * 0.16 + irid * rim * 0.35 + spec * 0.25;
        alpha = mix(0.95, 0.62, uv.y) + ray * 0.15;
        if (part == 4) alpha *= 0.55;
    } else if (part == 2) {                            // iris
        col = vec3(0.85, 0.65, 0.2) * (0.4 + 0.7 * diff) + spec;
    } else {                                           // pupil
        col = vec3(0.01) + pow(spec, 2.0) * 1.5;
    }
    finalColor = vec4(col, alpha);
}
)";

struct Builder {
    std::vector<float> pos, nrm, uv;
    std::vector<unsigned char> col;

    void surface(int nu, int nv, int part, const std::function<Vector3(float, float)>& f) {
        auto vert = [&](float u, float v) {
            Vector3 p = f(u, v);
            float cu = Clamp(u, 0.003f, 0.997f), cv = Clamp(v, 0.003f, 0.997f), e = 0.002f;
            Vector3 du = Vector3Subtract(f(cu + e, cv), f(cu - e, cv));
            Vector3 dv = Vector3Subtract(f(cu, cv + e), f(cu, cv - e));
            Vector3 n = Vector3Normalize(Vector3CrossProduct(du, dv));
            pos.insert(pos.end(), {p.x, p.y, p.z});
            nrm.insert(nrm.end(), {n.x, n.y, n.z});
            uv.insert(uv.end(), {u, v});
            col.insert(col.end(), {(unsigned char)part, 0, 0, 255});
        };
        for (int i = 0; i < nu; i++)
            for (int j = 0; j < nv; j++) {
                float u0 = (float)i / nu, u1 = (float)(i + 1) / nu;
                float v0 = (float)j / nv, v1 = (float)(j + 1) / nv;
                vert(u0, v0); vert(u1, v0); vert(u1, v1);
                vert(u0, v0); vert(u1, v1); vert(u0, v1);
            }
    }

    Mesh upload() const {
        Mesh m = {0};
        m.vertexCount = (int)pos.size() / 3;
        m.triangleCount = m.vertexCount / 3;
        auto copy = [](const auto& s) {
            using T = typename std::decay_t<decltype(s)>::value_type;
            T* d = (T*)MemAlloc((unsigned)(s.size() * sizeof(T)));
            for (size_t i = 0; i < s.size(); i++) d[i] = s[i];
            return d;
        };
        m.vertices = copy(pos); m.normals = copy(nrm);
        m.texcoords = copy(uv); m.colors = copy(col);
        UploadMesh(&m, false);
        return m;
    }
};

static float bodyX(float t) { return Lerp(1.2f, -0.9f, t); }
static float bodyH(float t) {
    t = Clamp(t, 0.0f, 1.0f);
    return 0.02f + 0.13f * t + 0.36f * powf(fmaxf(sinf(PI * powf(t, 0.7f)), 0.0f), 0.8f);
}

static void buildFish(Builder& solid, Builder& fins) {
    solid.surface(80, 48, 0, [](float u, float v) {
        float a = v * 2 * PI, h = bodyH(u);
        return Vector3{bodyX(u), sinf(a) * h, cosf(a) * h * 0.5f};
    });

    for (float s : {-1.0f, 1.0f}) {
        auto sphere = [&](int part, float r, float z) {
            solid.surface(16, 12, part, [=](float u, float v) {
                float a = u * 2 * PI, b = (v - 0.5f) * PI;
                return Vector3{0.93f + r * cosf(b) * cosf(a), 0.06f + r * sinf(b),
                               s * z + r * cosf(b) * sinf(a)};
            });
        };
        sphere(2, 0.075f, 0.135f);
        sphere(3, 0.045f, 0.185f);
    }

    fins.surface(70, 30, 1, [](float u, float v) {
        float th = Lerp(-85.0f, 85.0f, u) * DEG2RAD;
        float len = 1.25f * (1.0f + 0.035f * sinf(u * 55.0f) + 0.05f * sinf(u * 17.0f));
        return Vector3{-0.86f - cosf(th) * len * v,
                       (u - 0.5f) * 0.26f + sinf(th) * len * v - 0.15f * v * v, 0.0f};
    });

    auto longFin = [&](float side, float t0, float t1, float len0, float len1) {
        fins.surface(40, 20, 1, [=](float u, float v) {
            float t = Lerp(t0, t1, u);
            float a = Lerp(15.0f, 72.0f, u) * DEG2RAD;
            float len = Lerp(len0, len1, u) * (1.0f + 0.05f * sinf(u * 30.0f));
            return Vector3{bodyX(t) - sinf(a) * len * v,
                           side * (bodyH(t) * 0.9f + cosf(a) * len * v), 0.0f};
        });
    };
    longFin(1.0f, 0.48f, 0.90f, 0.50f, 0.85f);
    longFin(-1.0f, 0.40f, 0.92f, 0.55f, 1.05f);

    for (float s : {-1.0f, 1.0f}) {
        fins.surface(6, 24, 1, [=](float u, float v) {
            float width = 0.14f * (1.0f - v * 0.8f);
            return Vector3{bodyX(0.3f) + (u - 0.5f) * width - 0.4f * v * v,
                           -bodyH(0.3f) * 0.85f - 0.85f * v,
                           s * (0.07f + 0.10f * v)};
        });
        fins.surface(16, 10, 4, [=](float u, float v) {
            float th = Lerp(-55.0f, 35.0f, u) * DEG2RAD, len = 0.36f * v;
            return Vector3{0.60f - cosf(th) * len, -0.08f + sinf(th) * len,
                           s * (bodyH(0.29f) * 0.48f + 0.55f * len)};
        });
    }
}

} // namespace OrigFish

// ============================================================================
// Fish 2: "Helium" Betta (from betta_ai.cpp, verbatim shaders & geo)
// ============================================================================
namespace AiFish {

static const char* FISH_VS = R"(
#version 330
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec2 vertexTexCoord;
in vec4 vertexColor;

uniform mat4 mvp;
uniform mat4 matModel;
uniform float uTime;
uniform float uPhase;
uniform float uFlare;

out vec3 wPos;
out vec3 wNormal;
out vec2 vUv;
flat out int vPart;
out float vFlex;
out float vSide;

void main() {
    vPart = int(floor(vertexColor.r * 255.0 + 0.5));
    vFlex = vertexColor.g;
    vSide = vertexColor.b * 2.0 - 1.0;
    vUv = vertexTexCoord;

    vec3 p = vertexPosition;
    vec3 n = vertexNormal;

    float t = uTime + uPhase;

    float s = clamp((1.22 - p.x) / 2.12, 0.0, 1.85);
    float bodyFlex = s * s;

    if (vPart == 1 || vPart == 2) {
        float spread = uFlare * 0.095 * vFlex;
        p.y *= (1.0 + spread);
    } else if (vPart == 7) {
        p.z += sign(p.z) * uFlare * 0.055 * vFlex;
        p.y -= uFlare * 0.032 * vFlex;
    }

    float k = 2.75;
    float w = 3.85;
    float wavePhase = t * w - s * k * 2.10;
    float amp = 0.055 + uFlare * 0.025;
    float env = mix(0.014, amp * 1.45, min(bodyFlex, 1.65));
    float offsetZ = env * sin(wavePhase);
    float dOffsetDx = -env * (k) * cos(wavePhase) * 0.48;

    if (vPart == 1) {
        float fanRipple = sin(t * 4.4 - vUv.y * 5.8 + vUv.x * 11.5);
        float fineRuffle = sin(t * 6.8 - vUv.y * 9.0 - vUv.x * 22.0) * 0.35;
        float silk = (fanRipple + fineRuffle) * 0.145 * vFlex * vFlex;
        offsetZ += silk;
        dOffsetDx += cos(t * 4.4 - vUv.y * 5.8 + vUv.x * 11.5) * 0.18 * vFlex;
    } else if (vPart == 2) {
        float curtain = sin(t * 4.0 - vUv.y * 5.4 + vUv.x * 8.5);
        float edgeWave = sin(t * 6.2 - vUv.y * 8.5 + vUv.x * 19.0) * 0.32;
        offsetZ += (curtain + edgeWave) * 0.12 * vFlex * vFlex;
        dOffsetDx += cos(t * 4.0 - vUv.y * 5.4 + vUv.x * 8.5) * 0.14 * vFlex;
    } else if (vPart == 3) {
        float ribbon = sin(t * 3.8 - vUv.y * 6.2 + vSide * 1.4);
        offsetZ += ribbon * 0.11 * vFlex * vFlex;
        p.x += sin(t * 3.8 - vUv.y * 4.5 + vSide) * 0.045 * vFlex;
    } else if (vPart == 4) {
        float beat = sin(t * 9.5 + (vSide > 0.0 ? 0.0 : 0.85) - vUv.y * 2.1);
        float flutterAngle = (beat * 0.42 + 0.10) * vFlex * vSide;
        p.z += flutterAngle * 0.24;
        p.x -= abs(beat) * 0.04 * vFlex;
        p.y += cos(t * 9.5 + vSide) * 0.025 * vFlex;
    }

    p.z += offsetZ;
    n.x -= dOffsetDx * n.z;
    n = normalize(n);

    vec4 world = matModel * vec4(p, 1.0);
    wPos = world.xyz;
    wNormal = normalize(mat3(matModel) * n);
    gl_Position = mvp * vec4(p, 1.0);
}
)";

static const char* FISH_FS = R"(
#version 330
in vec3 wPos;
in vec3 wNormal;
in vec2 vUv;
flat in int vPart;
in float vFlex;
in float vSide;

uniform vec3 uViewPos;
uniform float uTime;

out vec4 finalColor;

vec3 iridescence(float t) {
    return 0.5 + 0.5 * cos(6.28318 * (t + vec3(0.56, 0.34, 0.14)));
}

float causticPattern(vec2 p, float t) {
    float a = sin(p.x * 3.8 + t * 1.15) * cos(p.y * 3.4 - t * 0.90);
    float b = sin((p.x + p.y) * 5.2 - t * 1.45) * 0.5;
    float c = abs(a + b);
    return pow(max(1.0 - c, 0.0), 5.0);
}

void main() {
    vec3 N = normalize(wNormal);
    vec3 V = normalize(uViewPos - wPos);
    if (dot(N, V) < 0.0) N = -N;

    vec3 Lkey  = normalize(vec3(0.32, 0.92, 0.58));
    vec3 Lback = normalize(vec3(-0.42, 0.48, -0.78));
    vec3 Lfill = normalize(vec3(0.15, -0.92, 0.30));

    float ndl     = max(dot(N, Lkey), 0.0);
    float fill    = max(dot(N, Lfill), 0.0);
    float ndv     = max(dot(N, V), 0.0);
    float fresnel = pow(max(1.0 - ndv, 0.0), 2.8);

    vec3 Hkey = normalize(Lkey + V);
    float spec = pow(max(dot(N, Hkey), 0.0), 64.0);
    float specSoft = pow(max(dot(N, Hkey), 0.0), 16.0);

    float sss = pow(max(dot(V, -Lback), 0.0), 3.0) * 0.55 +
                pow(max(1.0 - abs(dot(N, Lback)), 0.0), 2.0) * 0.35;

    float caustic = causticPattern(wPos.xz * 1.25 + wPos.y * 0.35, uTime) * smoothstep(-0.2, 0.95, N.y);

    vec3 irid = iridescence(fresnel * 0.85 + vUv.x * 0.35 - vUv.y * 0.15);

    vec3 col = vec3(0.0);
    float alpha = 1.0;

    if (vPart == 0) {
        vec2 scUv = vec2(vUv.x * 36.0, vUv.y * 32.0);
        float rowIdx = floor(scUv.x);
        scUv.y += mod(rowIdx, 2.0) * 0.5;
        vec2 cell = fract(scUv) - vec2(0.28, 0.5);
        float dist = length(cell * vec2(1.0, 1.15));

        float scaleMask = smoothstep(0.11, 0.25, vUv.x) * (1.0 - smoothstep(0.95, 1.0, vUv.x));
        float scaleEdge = smoothstep(0.32, 0.62, dist);
        float scaleCrown = 1.0 - smoothstep(0.0, 0.52, dist);

        vec3 sN = normalize(N + vec3(-cell.x, -cell.y, 0.0) * 0.48 * scaleMask);
        float sNdl = max(dot(sN, Lkey), 0.0);
        float sSpec = pow(max(dot(sN, Hkey), 0.0), 52.0);

        float bellyMask = smoothstep(-0.55, 0.45, wNormal.y);
        vec3 deepIndigo = vec3(0.025, 0.055, 0.27);
        vec3 royalBlue  = vec3(0.018, 0.26, 0.68);
        vec3 aquaSheen  = vec3(0.04, 0.62, 0.80);

        vec3 scaleCol = mix(royalBlue, aquaSheen, scaleCrown * 0.72 + bellyMask * 0.18);
        scaleCol = mix(deepIndigo, scaleCol, 0.55 + 0.45 * (1.0 - scaleEdge));

        vec3 headCol = vec3(0.055, 0.022, 0.075);
        float gillSheen = exp(-pow((vUv.x - 0.21) * 18.0, 2.0)) * 0.35;
        headCol += vec3(0.04, 0.32, 0.55) * gillSheen;

        vec3 base = mix(headCol, scaleCol, smoothstep(0.09, 0.29, vUv.x));
        base *= (1.0 - 0.38 * scaleEdge * scaleMask);

        float tailBlend = smoothstep(0.82, 0.99, vUv.x);
        base = mix(base, vec3(0.03, 0.14, 0.68), tailBlend * 0.65);

        float mouthMask = (1.0 - smoothstep(0.0, 0.06, vUv.x)) * exp(-pow((wNormal.y - 0.05) * 4.0, 2.0));
        base *= (1.0 - 0.42 * mouthMask);

        col = base * (0.28 + 0.82 * sNdl)
            + vec3(0.03, 0.15, 0.22) * fill * 0.55
            + irid * fresnel * (0.45 + 0.35 * scaleMask)
            + vec3(0.85, 0.96, 1.0) * sSpec * (0.35 + 0.55 * scaleMask)
            + vec3(0.28, 0.75, 0.85) * caustic * 0.14;

    } else if (vPart == 1 || vPart == 2) {
        float baseFreq = (vPart == 1) ? 42.0 : 28.0;
        float r1 = abs(sin(vUv.x * baseFreq + sin(vUv.y * 4.5) * 0.20));
        float r2 = abs(sin(vUv.x * baseFreq * 2.0 + sin(vUv.y * 7.5) * 0.28));
        float rayPrimary = pow(max(r1, 0.0), 14.0);
        float rayBranch  = pow(max(r2, 0.0), 18.0);
        float branchMix  = smoothstep(0.32, 0.72, vUv.y);
        float ray = mix(rayPrimary, max(rayPrimary * 0.82, rayBranch * 0.95), branchMix);
        float groove = 1.0 - smoothstep(0.0, 0.38, mix(r1, r2, branchMix));

        float silkMicro = 0.5 + 0.5 * sin(vUv.y * 62.0 + sin(vUv.x * 20.0) * 0.7);

        float colorSplit = smoothstep(0.16, 0.70, vUv.y - ray * 0.14 + sin(vUv.x * 18.0) * 0.045);
        vec3 rootBlue  = vec3(0.025, 0.16, 0.76);
        vec3 violetMid = vec3(0.26, 0.05, 0.45);
        vec3 crimson   = vec3(0.90, 0.042, 0.16);
        vec3 pearlEdge = vec3(0.74, 0.84, 1.0);

        vec3 finCol = mix(rootBlue, violetMid, smoothstep(0.10, 0.42, colorSplit));
        finCol = mix(finCol, crimson, smoothstep(0.30, 0.86, colorSplit));
        float edgeRim = smoothstep(0.89, 1.0, vUv.y);
        finCol = mix(finCol, pearlEdge, edgeRim * 0.30);

        finCol *= (1.0 - 0.18 * groove * (0.4 + 0.6 * vUv.y));
        finCol += mix(vec3(0.12, 0.34, 0.72), vec3(0.38, 0.12, 0.22), colorSplit) * ray * 0.72;
        finCol *= (0.94 + 0.08 * silkMicro);

        vec3 sssTint = mix(vec3(0.12, 0.35, 0.90), vec3(1.0, 0.16, 0.28), colorSplit);

        col = finCol * (0.48 + 0.62 * ndl)
            + sssTint * sss * (0.28 + 0.32 * (1.0 - ray))
            + vec3(0.02, 0.12, 0.20) * fill * 0.35
            + irid * fresnel * 0.38
            + vec3(0.95, 0.97, 1.0) * (spec * 0.28 + specSoft * 0.08)
            + vec3(0.30, 0.75, 0.90) * caustic * 0.10;

        alpha = mix(0.96, 0.58, smoothstep(0.0, 0.96, vUv.y)) + ray * 0.16 + edgeRim * 0.08;
        alpha = clamp(alpha, 0.0, 0.98);

    } else if (vPart == 3) {
        float ray = pow(max(abs(sin(vUv.x * 16.0)), 0.0), 8.0);
        vec3 baseCol = mix(vec3(0.04, 0.12, 0.62), vec3(0.84, 0.06, 0.22), smoothstep(0.18, 0.78, vUv.y));
        baseCol = mix(baseCol, vec3(0.82, 0.88, 1.0), smoothstep(0.82, 1.0, vUv.y) * 0.45);
        col = baseCol * (0.50 + 0.60 * ndl) + baseCol * sss * 0.35 + irid * fresnel * 0.32 + spec * 0.22;
        alpha = clamp(mix(0.95, 0.66, vUv.y) + ray * 0.12, 0.0, 0.96);

    } else if (vPart == 4) {
        float ray = pow(max(abs(sin(vUv.x * 36.0)), 0.0), 10.0);
        vec3 pCol = mix(vec3(0.08, 0.28, 0.72), vec3(0.76, 0.22, 0.36), smoothstep(0.20, 0.82, vUv.y));
        pCol = mix(pCol, vec3(0.86, 0.94, 1.0), smoothstep(0.78, 1.0, vUv.y) * 0.40);
        col = pCol * (0.55 + 0.55 * ndl) + ray * 0.18 + irid * fresnel * 0.40 + spec * 0.28;
        alpha = clamp((mix(0.68, 0.26, vUv.y) + ray * 0.16), 0.10, 0.78);

    } else if (vPart == 5) {
        float fiber = 0.85 + 0.15 * sin(vUv.x * 48.0);
        vec3 gold = mix(vec3(0.55, 0.32, 0.08), vec3(0.96, 0.76, 0.24), fiber);
        col = gold * (0.38 + 0.80 * ndl) + irid * fresnel * 0.25 + vec3(1.0) * spec * 0.95;

    } else if (vPart == 6) {
        float glint = pow(max(dot(N, Hkey), 0.0), 140.0);
        col = vec3(0.012, 0.015, 0.022) + vec3(1.0, 0.98, 0.95) * glint * 1.9 + irid * fresnel * 0.18;

    } else {
        vec3 beard = vec3(0.07, 0.02, 0.08);
        col = beard * (0.35 + 0.75 * ndl) + vec3(0.06, 0.35, 0.62) * fresnel * 0.55 + spec * 0.45;
    }

    finalColor = vec4(col, alpha);
}
)";

struct FishMeshBuilder {
    std::vector<float> vertices, normals, texcoords;
    std::vector<unsigned char> colors;

    void addPatch(int segU, int segV, int partId, float sideSign,
                  const std::function<Vector3(float, float)>& eval,
                  const std::function<float(float, float)>& flexFn) {
        const float eps = 0.0025f;
        const unsigned char bPart = static_cast<unsigned char>(partId);
        const unsigned char bSide = static_cast<unsigned char>(sideSign < 0.0f ? 0 : 255);

        auto emitVertex = [&](float u, float v) {
            Vector3 p = eval(u, v);
            float cu = Clamp(u, 0.004f, 0.996f);
            float cv = Clamp(v, 0.004f, 0.996f);
            Vector3 du = Vector3Subtract(eval(cu + eps, cv), eval(cu - eps, cv));
            Vector3 dv = Vector3Subtract(eval(cu, cv + eps), eval(cu, cv - eps));
            Vector3 n = Vector3CrossProduct(du, dv);
            float len = Vector3Length(n);
            n = (len > 1e-6f) ? Vector3Scale(n, 1.0f / len) : Vector3{0.0f, 0.0f, 1.0f};
            unsigned char bFlex = static_cast<unsigned char>(Clamp(flexFn(u, v), 0.0f, 1.0f) * 255.0f + 0.5f);

            vertices.insert(vertices.end(), {p.x, p.y, p.z});
            normals.insert(normals.end(), {n.x, n.y, n.z});
            texcoords.insert(texcoords.end(), {u, v});
            colors.insert(colors.end(), {bPart, bFlex, bSide, 255});
        };

        for (int i = 0; i < segU; ++i) {
            float u0 = static_cast<float>(i) / segU;
            float u1 = static_cast<float>(i + 1) / segU;
            for (int j = 0; j < segV; ++j) {
                float v0 = static_cast<float>(j) / segV;
                float v1 = static_cast<float>(j + 1) / segV;
                emitVertex(u0, v0); emitVertex(u1, v0); emitVertex(u1, v1);
                emitVertex(u0, v0); emitVertex(u1, v1); emitVertex(u0, v1);
            }
        }
    }

    Mesh buildAndUpload() const {
        Mesh mesh = {0};
        mesh.vertexCount = static_cast<int>(vertices.size() / 3);
        mesh.triangleCount = mesh.vertexCount / 3;
        auto allocCopy = [](const auto& src) {
            using T = typename std::decay_t<decltype(src)>::value_type;
            T* dst = static_cast<T*>(MemAlloc(static_cast<unsigned int>(src.size() * sizeof(T))));
            std::copy(src.begin(), src.end(), dst);
            return dst;
        };
        mesh.vertices = allocCopy(vertices);
        mesh.normals = allocCopy(normals);
        mesh.texcoords = allocCopy(texcoords);
        mesh.colors = allocCopy(colors);
        UploadMesh(&mesh, false);
        return mesh;
    }
};

struct BodyProfile { float x, yTop, yBot, halfW; };

static float smoothstepf(float e0, float e1, float x) {
    float t = Clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static BodyProfile sampleBody(float u) {
    u = Clamp(u, 0.0f, 1.0f);
    BodyProfile bp;
    bp.x = Lerp(1.22f, -0.90f, u);
    float snoutTaper = powf(fmaxf(sinf(PI * powf(u, 0.62f)), 0.0f), 0.78f);
    float tailPinch = 1.0f - 0.18f * smoothstepf(0.75f, 1.0f, u);
    float yCenter = 0.075f * powf(1.0f - u, 3.2f) - 0.012f * sinf(PI * u);
    float hTop = (0.010f + 0.31f * snoutTaper + 0.085f * smoothstepf(0.65f, 1.0f, u)) * tailPinch;
    float hBot = (0.010f + 0.40f * snoutTaper * (0.86f + 0.22f * powf(1.0f - u, 0.75f)) + 0.085f * smoothstepf(0.65f, 1.0f, u)) * tailPinch;
    bp.yTop = yCenter + hTop;
    bp.yBot = yCenter - hBot;
    float gillBulge = 0.022f * expf(-powf((u - 0.22f) / 0.072f, 2.0f));
    float widthBase = 0.008f + 0.188f * snoutTaper + 0.022f * smoothstepf(0.55f, 0.92f, u) + gillBulge;
    bp.halfW = widthBase * (1.0f - 0.68f * smoothstepf(0.84f, 1.0f, u));
    return bp;
}

static void buildHalfmoonBetta(FishMeshBuilder& opaque, FishMeshBuilder& fins) {
    opaque.addPatch(88, 52, 0, 1.0f,
        [](float u, float v) {
            BodyProfile bp = sampleBody(u);
            float theta = v * 2.0f * PI;
            float sy = sinf(theta), cz = cosf(theta);
            float yMid = 0.5f * (bp.yTop + bp.yBot);
            float yRad = 0.5f * (bp.yTop - bp.yBot);
            float pinch = 1.0f - 0.08f * sy * sy;
            return Vector3{bp.x, yMid + sy * yRad, cz * bp.halfW * pinch};
        },
        [](float u, float) { return u; });

    const float eyeU = 0.135f;
    BodyProfile eyeBp = sampleBody(eyeU);
    float eyeY = 0.5f * (eyeBp.yTop + eyeBp.yBot) + 0.045f;
    float eyeZBase = eyeBp.halfW * 0.80f;
    for (float side : {-1.0f, 1.0f}) {
        auto addSphere = [&](int partId, float r, float xOff, float yOff, float zOff) {
            opaque.addPatch(18, 12, partId, side,
                [=](float u, float v) {
                    float phi = u * 2.0f * PI, lat = (v - 0.5f) * PI;
                    return Vector3{eyeBp.x + xOff + r * cosf(lat) * cosf(phi),
                                   eyeY + yOff + r * sinf(lat),
                                   side * (eyeZBase + zOff) + r * cosf(lat) * sinf(phi)};
                },
                [](float, float) { return 0.0f; });
        };
        addSphere(5, 0.072f, 0.0f, 0.0f, 0.005f);
        addSphere(6, 0.044f, 0.006f, 0.0f, 0.046f);
    }

    for (float side : {-1.0f, 1.0f}) {
        opaque.addPatch(14, 10, 7, side,
            [=](float u, float v) {
                float bu = Lerp(0.14f, 0.25f, u);
                BodyProfile bp = sampleBody(bu);
                float drop = sinf(u * PI) * 0.075f * v;
                float flare = sinf(u * PI) * 0.030f * v;
                return Vector3{bp.x - 0.02f * v, bp.yBot * 0.90f - drop, side * (bp.halfW * 0.55f + flare)};
            },
            [](float, float v) { return v; });
    }

    fins.addPatch(84, 34, 1, 1.0f,
        [](float u, float v) {
            float angle = Lerp(-90.0f, 90.0f, u) * DEG2RAD;
            float baseOffY = (u - 0.5f) * 0.17f;
            float dShape = 0.92f + 0.11f * sinf(u * PI);
            float scallop = 1.0f + 0.020f * cosf(u * 26.0f * PI) + 0.026f * sinf(u * 9.0f * PI);
            float maxLen = 1.42f * dShape * scallop;
            float r = maxLen * v;
            float pleat = sinf(u * 14.0f * PI) * 0.052f * powf(v, 1.5f);
            float gravityDroop = -0.07f * v * v;
            return Vector3{-0.85f - cosf(angle) * r, baseOffY + sinf(angle) * r + gravityDroop, pleat};
        },
        [](float, float v) { return v; });

    auto addCurtainFin = [&](float sideY, float uStart, float uEnd, float lenFront, float lenRear, float sweep) {
        fins.addPatch(48, 22, 2, sideY,
            [=](float u, float v) {
                float bu = Lerp(uStart, uEnd, u);
                BodyProfile bp = sampleBody(bu);
                float rootY = (sideY > 0.0f) ? bp.yTop * 0.88f : bp.yBot * 0.88f;
                float tilt = Lerp(12.0f, sweep, powf(u, 0.72f)) * DEG2RAD;
                float scallop = 1.0f + 0.028f * sinf(u * 11.0f * PI) + 0.016f * cosf(u * 24.0f * PI);
                float rearCurve = 1.0f - 0.08f * powf(u, 4.0f);
                float len = Lerp(lenFront, lenRear, powf(u, 0.70f)) * scallop * rearCurve * v;
                float pleat = sinf(u * 10.0f * PI + sideY) * 0.048f * powf(v, 1.55f);
                return Vector3{bp.x - sinf(tilt) * len, rootY + sideY * cosf(tilt) * len, pleat};
            },
            [](float, float v) { return v; });
    };
    addCurtainFin(1.0f, 0.36f, 0.96f, 0.50f, 1.12f, 70.0f);
    addCurtainFin(-1.0f, 0.33f, 0.97f, 0.58f, 1.24f, 76.0f);

    for (float side : {-1.0f, 1.0f}) {
        BodyProfile vbp = sampleBody(0.25f);
        float lenScale = (side > 0.0f) ? 1.0f : 0.92f;
        fins.addPatch(8, 24, 3, side,
            [=](float u, float v) {
                float w = 0.17f * (1.0f - v * 0.85f);
                float sweepBack = -0.58f * powf(v, 1.32f);
                float curveOut = side * (0.045f + 0.125f * powf(v, 0.92f));
                return Vector3{vbp.x + (u - 0.5f) * w + sweepBack,
                               vbp.yBot * 0.84f - 0.96f * lenScale * v,
                               curveOut + sinf(v * PI) * 0.024f * side};
            },
            [](float, float v) { return v; });

        BodyProfile pbp = sampleBody(0.25f);
        fins.addPatch(18, 12, 4, side,
            [=](float u, float v) {
                float fan = Lerp(-58.0f, 40.0f, u) * DEG2RAD;
                float edge = 1.0f + 0.04f * sinf(u * 10.0f * PI);
                float r = 0.42f * edge * v;
                return Vector3{pbp.x - 0.04f - cosf(fan) * r,
                               -0.06f + sinf(fan) * r,
                               side * (pbp.halfW * 0.72f + 0.52f * r)};
            },
            [](float, float v) { return v; });
    }
}

} // namespace AiFish

// ============================================================================
// Fish 3: "Helium Critic" Halfmoon Betta (embedded directly from betta_realistic.cpp)
// ============================================================================
#define BETTA_REALISTIC_AS_LIB
#include "betta_realistic.cpp"
#undef BETTA_REALISTIC_AS_LIB

// ============================================================================
// Aquarium Environment Shaders (Room Backdrop, Caustic Scape, Water, Glass)
// ============================================================================

static const char* ROOM_VS = R"(
#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
out vec2 vUv;
void main() {
    vUv = vertexTexCoord;
    gl_Position = vec4(vertexPosition.xy, 0.9999, 1.0);
}
)";

static const char* ROOM_FS = R"(
#version 330
in vec2 vUv;
uniform float uNight;
out vec4 finalColor;
void main() {
    vec2 uv = vUv;
    // Cozy dimmed room wall behind the glowing rimless tank
    vec3 dayBot  = vec3(0.032, 0.042, 0.056);
    vec3 dayTop  = vec3(0.068, 0.095, 0.125);
    vec3 dayHalo = vec3(0.055, 0.175, 0.215);

    vec3 ngtBot  = vec3(0.012, 0.015, 0.028);
    vec3 ngtTop  = vec3(0.020, 0.032, 0.062);
    vec3 ngtHalo = vec3(0.020, 0.065, 0.165);

    vec3 col = mix(mix(dayBot, dayTop, uv.y), mix(ngtBot, ngtTop, uv.y), uNight);
    float d = length((uv - vec2(0.5, 0.52)) * vec2(1.45, 1.05));
    col += mix(dayHalo, ngtHalo, uNight) * exp(-d * d * 2.2);
    float vig = smoothstep(1.35, 0.28, length((uv - 0.5) * vec2(1.15, 1.05)));
    col *= mix(0.58, 1.0, vig);
    finalColor = vec4(col, 1.0);
}
)";

static const char* TANK_VS = R"(
#version 330
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec2 vertexTexCoord;
in vec4 vertexColor;

uniform mat4 mvp;
uniform mat4 matModel;
uniform float uTime;

out vec3 wPos;
out vec3 wNormal;
out vec2 vUv;
out vec4 vCol;

void main() {
    vec3 p = vertexPosition;
    vec3 n = vertexNormal;
    vUv = vertexTexCoord;
    vCol = vertexColor;

    // Gentle sway for aquatic plant blades (encoded via vertexColor.a < 0.99 marker)
    if (vertexColor.a < 0.95) {
        float h = clamp(vertexTexCoord.y, 0.0, 1.0);
        float phase = p.x * 1.4 + p.z * 1.9 + uTime * 1.7;
        float sway = h * h * 0.16;
        p.x += sin(phase) * sway;
        p.z += cos(phase * 0.85 + 0.7) * sway * 0.6;
    }

    vec4 world = matModel * vec4(p, 1.0);
    wPos = world.xyz;
    wNormal = normalize(mat3(matModel) * n);
    gl_Position = mvp * vec4(p, 1.0);
}
)";

static const char* TANK_FS = R"(
#version 330
in vec3 wPos;
in vec3 wNormal;
in vec2 vUv;
in vec4 vCol;

uniform vec3 uViewPos;
uniform float uTime;
uniform float uNight;

out vec4 finalColor;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float caustic(vec2 p, float t) {
    float a = sin(p.x * 3.1 + t * 1.2) * cos(p.y * 2.8 - t * 0.95);
    float b = sin((p.x - p.y) * 4.4 + t * 1.5) * 0.55;
    float c = sin((p.x + p.y * 1.3) * 5.6 - t * 1.1) * 0.35;
    return pow(max(1.0 - abs(a + b + c) * 0.85, 0.0), 4.5);
}

void main() {
    vec3 N = normalize(wNormal);
    vec3 V = normalize(uViewPos - wPos);
    bool isPlant = vCol.a < 0.95;
    if (isPlant && dot(N, V) < 0.0) N = -N;

    vec3 L = normalize(vec3(0.18, 0.96, 0.25));
    float diff = max(dot(N, L), 0.0);
    vec3 base = vCol.rgb;

    // Subtle procedural pebble/grain variation for substrate & rocks; warm smooth grain for tabletop
    bool isTable = (wPos.y < -2.115 && (abs(wPos.x) > 5.59 || abs(wPos.z) > 2.69)) || wPos.y < -2.155;
    if (!isPlant && !isTable && wPos.y > -2.115) {
        float g1 = hash21(floor(wPos.xz * 26.0 + wPos.y * 11.0));
        float g2 = hash21(floor(wPos.xz * 54.0));
        base *= 0.82 + 0.28 * g1 + 0.12 * g2;
    } else if (isTable) {
        float grain = sin(wPos.z * 14.0 + sin(wPos.x * 1.8) * 1.4) * 0.5 + 0.5;
        base *= 0.86 + 0.20 * grain;
    }

    // Leaf central vein shading for aquatic plants
    if (isPlant) {
        float vein = exp(-pow((vUv.x - 0.5) * 14.0, 2.0));
        base = mix(base, base * vec3(1.25, 1.32, 0.95), vein * 0.45);
        base *= (0.72 + 0.42 * vUv.y);
    }

    vec3 ambColor = mix(vec3(0.14, 0.25, 0.29), vec3(0.06, 0.11, 0.24), uNight);
    vec3 keyColor = mix(vec3(0.95, 0.98, 1.0), vec3(0.32, 0.54, 0.95), uNight);

    // Underwater caustics dancing across interior floor, stones, driftwood & plants
    float insideTank = step(wPos.y, 1.97) * step(-5.57, wPos.x) * step(wPos.x, 5.57)
                     * step(-2.67, wPos.z) * step(wPos.z, 2.67);
    float cMask = smoothstep(-0.15, 0.95, N.y) * insideTank;
    float cVal = caustic(wPos.xz * 1.05 + wPos.y * 0.25, uTime);
    vec3 cTint = mix(vec3(0.32, 0.78, 0.85), vec3(0.16, 0.36, 0.85), uNight);

    vec3 col = base * (ambColor + keyColor * diff * 0.85) + cTint * cVal * cMask * (isPlant ? 0.20 : 0.36);

    // Subtle specular sheen on smooth wet stones & tabletop wood
    vec3 H = normalize(L + V);
    float specAmt = isPlant ? 0.14 : (wPos.y < -2.18 ? 0.18 : 0.10);
    col += keyColor * pow(max(dot(N, H), 0.0), 28.0) * specAmt;

    // Soft underwater depth attenuation inside the tank, or cozy tank-glow pool on tabletop
    if (insideTank > 0.5) {
        float backFog = smoothstep(-0.8, -2.70, wPos.z) * 0.22;
        vec3 fogCol = mix(vec3(0.025, 0.14, 0.19), vec3(0.015, 0.04, 0.12), uNight);
        col = mix(col, fogCol, backFog);
    } else if (isTable) {
        vec2 boxDist = max(abs(wPos.xz) - vec2(5.55, 2.65), vec2(0.0));
        float dTank = length(boxDist);
        vec3 spillCol = mix(vec3(0.06, 0.22, 0.26), vec3(0.04, 0.10, 0.26), uNight);
        col += spillCol * exp(-dTank * 0.68) * 0.55;
        float distFade = smoothstep(12.2, 4.4, length(wPos.xz * vec2(0.72, 1.0)));
        col *= mix(0.28, 1.0, distFade);
    }

    finalColor = vec4(col, 1.0);
}
)";

static const char* WATER_VS = R"(
#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
uniform mat4 mvp;
uniform mat4 matModel;
uniform float uTime;
out vec3 wPos;
out vec3 wNormal;
void main() {
    vec3 p = vertexPosition;
    float r1 = sin(p.x * 2.1 + uTime * 2.2) * cos(p.z * 2.5 - uTime * 1.7);
    float r2 = sin((p.x * 1.3 - p.z * 1.7) * 3.1 + uTime * 3.0) * 0.45;
    float distAir = length(p.xz - vec2(4.25, -1.68));
    float ring = sin(distAir * 9.5 - uTime * 6.5) * exp(-distAir * 1.15) * 0.032;
    p.y += (r1 + r2) * 0.022 + ring;

    float dx = cos(p.x * 2.1 + uTime * 2.2) * 2.1 * cos(p.z * 2.5 - uTime * 1.7) * 0.022;
    float dz = -sin(p.x * 2.1 + uTime * 2.2) * sin(p.z * 2.5 - uTime * 1.7) * 2.5 * 0.022;
    wNormal = normalize(vec3(-dx, 1.0, -dz));
    vec4 world = matModel * vec4(p, 1.0);
    wPos = world.xyz;
    gl_Position = mvp * vec4(p, 1.0);
}
)";

static const char* WATER_FS = R"(
#version 330
in vec3 wPos;
in vec3 wNormal;
uniform vec3 uViewPos;
uniform float uNight;
out vec4 finalColor;
void main() {
    vec3 N = normalize(wNormal);
    vec3 V = normalize(uViewPos - wPos);
    if (dot(N, V) < 0.0) N = -N;
    vec3 L = normalize(vec3(0.0, 1.0, 0.15));
    float fres = pow(max(1.0 - max(dot(N, V), 0.0), 0.0), 3.0);
    float spec = pow(max(dot(N, normalize(L + V)), 0.0), 72.0);

    vec3 baseCol = mix(vec3(0.10, 0.46, 0.56), vec3(0.06, 0.18, 0.48), uNight);
    vec3 rimCol  = mix(vec3(0.55, 0.90, 0.96), vec3(0.28, 0.54, 0.96), uNight);
    vec3 col = mix(baseCol, rimCol, fres * 0.85) + vec3(0.92, 0.98, 1.0) * spec * 0.95;

    // Bright silvery meniscus ring hugging the tank edges
    float edgeX = smoothstep(5.20, 5.53, abs(wPos.x));
    float edgeZ = smoothstep(2.30, 2.63, abs(wPos.z));
    float edge = max(edgeX, edgeZ);
    col = mix(col, rimCol * 1.15, edge * 0.55);

    float alpha = clamp(0.16 + fres * 0.34 + edge * 0.25 + spec * 0.5, 0.12, 0.72);
    finalColor = vec4(col, alpha);
}
)";

// ============================================================================
// Procedural Nano-Aquarium Scape Builder
// ============================================================================

static constexpr float TANK_HALF_W = 5.55f;
static constexpr float TANK_HALF_D = 2.65f;
static constexpr float TANK_BOT_Y  = -2.10f;
static constexpr float TANK_TOP_Y  =  2.35f;
static constexpr float WATER_Y     =  2.00f;
static constexpr float FISH_SCALE  =  0.72f;

struct ScapeBuilder {
    std::vector<float> pos, nrm, uv;
    std::vector<unsigned char> col;

    void pushTri(Vector3 a, Vector3 b, Vector3 c,
                 Vector2 ua, Vector2 ub, Vector2 uc, Color color) {
        Vector3 n = Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a));
        float len = Vector3Length(n);
        n = (len > 1e-6f) ? Vector3Scale(n, 1.0f / len) : Vector3{0.0f, 1.0f, 0.0f};
        Vector3 pts[3] = {a, b, c};
        Vector2 uvs[3] = {ua, ub, uc};
        for (int i = 0; i < 3; ++i) {
            pos.insert(pos.end(), {pts[i].x, pts[i].y, pts[i].z});
            nrm.insert(nrm.end(), {n.x, n.y, n.z});
            uv.insert(uv.end(), {uvs[i].x, uvs[i].y});
            col.insert(col.end(), {color.r, color.g, color.b, color.a});
        }
    }

    void addRock(Vector3 center, Vector3 radii, float seed, Color baseCol) {
        int segU = 18, segV = 12;
        auto rockPt = [&](float u, float v) {
            float phi = u * 2.0f * PI;
            float lat = (v - 0.5f) * PI;
            float nx = cosf(lat) * cosf(phi);
            float ny = sinf(lat);
            float nz = cosf(lat) * sinf(phi);
            float bump = 1.0f + 0.14f * sinf(nx * 4.2f + seed) * cosf(nz * 3.8f - seed * 0.7f)
                              + 0.09f * cosf(ny * 5.1f + nx * 2.7f + seed * 1.3f);
            // Flatten bottom slightly so stone sits grounded in soil
            float y = ny * radii.y * bump;
            if (y < -radii.y * 0.48f) y = -radii.y * 0.48f;
            return Vector3{center.x + nx * radii.x * bump, center.y + y, center.z + nz * radii.z * bump};
        };
        for (int i = 0; i < segU; ++i) {
            float u0 = (float)i / segU, u1 = (float)(i + 1) / segU;
            for (int j = 0; j < segV; ++j) {
                float v0 = (float)j / segV, v1 = (float)(j + 1) / segV;
                Vector3 p00 = rockPt(u0, v0), p10 = rockPt(u1, v0);
                Vector3 p11 = rockPt(u1, v1), p01 = rockPt(u0, v1);
                pushTri(p00, p10, p11, {u0, v0}, {u1, v0}, {u1, v1}, baseCol);
                pushTri(p00, p11, p01, {u0, v0}, {u1, v1}, {u0, v1}, baseCol);
            }
        }
    }

    void addBranch(const std::function<Vector3(float)>& curve, float rStart, float rEnd, int segs, Color woodCol) {
        int sides = 10;
        for (int i = 0; i < segs; ++i) {
            float t0 = (float)i / segs, t1 = (float)(i + 1) / segs;
            Vector3 c0 = curve(t0), c1 = curve(t1);
            Vector3 tang = Vector3Normalize(Vector3Subtract(c1, c0));
            Vector3 ref = (fabsf(tang.y) < 0.9f) ? Vector3{0, 1, 0} : Vector3{1, 0, 0};
            Vector3 sideA = Vector3Normalize(Vector3CrossProduct(tang, ref));
            Vector3 sideB = Vector3CrossProduct(tang, sideA);
            float r0 = Lerp(rStart, rEnd, t0), r1 = Lerp(rStart, rEnd, t1);
            for (int k = 0; k < sides; ++k) {
                float a0 = (float)k / sides * 2.0f * PI;
                float a1 = (float)(k + 1) / sides * 2.0f * PI;
                Vector3 o0 = Vector3Add(Vector3Scale(sideA, cosf(a0)), Vector3Scale(sideB, sinf(a0)));
                Vector3 o1 = Vector3Add(Vector3Scale(sideA, cosf(a1)), Vector3Scale(sideB, sinf(a1)));
                Vector3 p00 = Vector3Add(c0, Vector3Scale(o0, r0));
                Vector3 p10 = Vector3Add(c0, Vector3Scale(o1, r0));
                Vector3 p11 = Vector3Add(c1, Vector3Scale(o1, r1));
                Vector3 p01 = Vector3Add(c1, Vector3Scale(o0, r1));
                pushTri(p00, p10, p11, {t0, (float)k / sides}, {t0, (float)(k + 1) / sides}, {t1, (float)(k + 1) / sides}, woodCol);
                pushTri(p00, p11, p01, {t0, (float)k / sides}, {t1, (float)(k + 1) / sides}, {t1, (float)k / sides}, woodCol);
            }
        }
    }

    // Plant blade with alpha=200 flag telling TANK_VS to gently sway it in the current
    void addBlade(Vector3 base, float yaw, float height, float width, float bend, Color leafCol) {
        int segs = 9;
        float cy = cosf(yaw), sy = sinf(yaw);
        Color swayCol = {leafCol.r, leafCol.g, leafCol.b, 200};
        for (int i = 0; i < segs; ++i) {
            float v0 = (float)i / segs, v1 = (float)(i + 1) / segs;
            float w0 = width * sinf(Clamp(v0 * 0.92f + 0.08f, 0.0f, 1.0f) * PI) * (1.0f - v0 * 0.25f);
            float w1 = width * sinf(Clamp(v1 * 0.92f + 0.08f, 0.0f, 1.0f) * PI) * (1.0f - v1 * 0.25f);
            float b0 = bend * v0 * v0, b1 = bend * v1 * v1;
            Vector3 c0 = {base.x + cy * b0, base.y + height * v0, base.z + sy * b0};
            Vector3 c1 = {base.x + cy * b1, base.y + height * v1, base.z + sy * b1};
            Vector3 lat = {-sy, 0.0f, cy};
            Vector3 p00 = Vector3Subtract(c0, Vector3Scale(lat, w0));
            Vector3 p10 = Vector3Add(c0, Vector3Scale(lat, w0));
            Vector3 p11 = Vector3Add(c1, Vector3Scale(lat, w1));
            Vector3 p01 = Vector3Subtract(c1, Vector3Scale(lat, w1));
            pushTri(p00, p10, p11, {0, v0}, {1, v0}, {1, v1}, swayCol);
            pushTri(p00, p11, p01, {0, v0}, {1, v1}, {0, v1}, swayCol);
        }
    }

    void addBox(Vector3 c, Vector3 size, Color color) {
        float x0 = c.x - size.x * 0.5f, x1 = c.x + size.x * 0.5f;
        float y0 = c.y - size.y * 0.5f, y1 = c.y + size.y * 0.5f;
        float z0 = c.z - size.z * 0.5f, z1 = c.z + size.z * 0.5f;
        auto quad = [&](Vector3 a, Vector3 b, Vector3 d, Vector3 e) {
            pushTri(a, b, d, {0, 0}, {1, 0}, {1, 1}, color);
            pushTri(a, d, e, {0, 0}, {1, 1}, {0, 1}, color);
        };
        quad({x0, y1, z0}, {x0, y1, z1}, {x1, y1, z1}, {x1, y1, z0}); // top
        quad({x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1}); // bot
        quad({x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}); // front
        quad({x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}); // back
        quad({x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}); // left
        quad({x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}); // right
    }

    Mesh upload() const {
        Mesh m = {0};
        m.vertexCount = (int)pos.size() / 3;
        m.triangleCount = m.vertexCount / 3;
        auto copy = [](const auto& s) {
            using T = typename std::decay_t<decltype(s)>::value_type;
            T* d = (T*)MemAlloc((unsigned)(s.size() * sizeof(T)));
            std::copy(s.begin(), s.end(), d);
            return d;
        };
        m.vertices = copy(pos);
        m.normals = copy(nrm);
        m.texcoords = copy(uv);
        m.colors = copy(col);
        UploadMesh(&m, false);
        return m;
    }
};

static float substrateHeight(float x, float z) {
    float backSlope = Lerp(0.0f, 0.36f, Clamp((1.8f - z) / 4.3f, 0.0f, 1.0f));
    float sideMound = 0.14f * expf(-powf((x + 2.8f) / 1.8f, 2.0f) - powf((z + 1.1f) / 1.6f, 2.0f))
                    + 0.12f * expf(-powf((x - 3.0f) / 1.7f, 2.0f) - powf((z + 1.2f) / 1.5f, 2.0f));
    float ripple = 0.04f * sinf(x * 1.1f) * cosf(z * 1.3f);
    return TANK_BOT_Y + 0.24f + backSlope + sideMound + ripple;
}

static Mesh buildAquariumScape() {
    ScapeBuilder b;

    // Matte dark walnut tabletop under the rimless nano-tank
    b.addBox({0.0f, TANK_BOT_Y - 0.22f, 0.0f}, {24.0f, 0.36f, 14.0f}, Color{46, 36, 30, 255});
    // Thin black leveling foam mat under the glass
    b.addBox({0.0f, TANK_BOT_Y - 0.025f, 0.0f}, {TANK_HALF_W * 2.0f + 0.10f, 0.05f, TANK_HALF_D * 2.0f + 0.10f}, Color{20, 22, 26, 255});

    // Subtle contoured substrate surface (dark basalt/river soil + warm sand edge)
    const int gx = 32, gz = 20;
    for (int i = 0; i < gx; ++i) {
        float x0 = Lerp(-TANK_HALF_W + 0.04f, TANK_HALF_W - 0.04f, (float)i / gx);
        float x1 = Lerp(-TANK_HALF_W + 0.04f, TANK_HALF_W - 0.04f, (float)(i + 1) / gx);
        for (int j = 0; j < gz; ++j) {
            float z0 = Lerp(-TANK_HALF_D + 0.04f, TANK_HALF_D - 0.04f, (float)j / gz);
            float z1 = Lerp(-TANK_HALF_D + 0.04f, TANK_HALF_D - 0.04f, (float)(j + 1) / gz);
            float sandMix = Clamp((z0 + 1.0f) / 3.5f, 0.0f, 1.0f);
            Color sc = {
                (unsigned char)Lerp(46.0f, 118.0f, sandMix),
                (unsigned char)Lerp(42.0f, 102.0f, sandMix),
                (unsigned char)Lerp(36.0f, 78.0f, sandMix),
                255
            };
            Vector3 p00 = {x0, substrateHeight(x0, z0), z0};
            Vector3 p10 = {x1, substrateHeight(x1, z0), z0};
            Vector3 p11 = {x1, substrateHeight(x1, z1), z1};
            Vector3 p01 = {x0, substrateHeight(x0, z1), z1};
            b.pushTri(p00, p01, p11, {0, 0}, {0, 1}, {1, 1}, sc);
            b.pushTri(p00, p11, p10, {0, 0}, {1, 1}, {1, 0}, sc);
        }
    }
    // Substrate vertical cross-section skirts visible through the glass walls
    Color soilSide = {34, 30, 26, 255};
    for (int i = 0; i < gx; ++i) {
        float x0 = Lerp(-TANK_HALF_W + 0.04f, TANK_HALF_W - 0.04f, (float)i / gx);
        float x1 = Lerp(-TANK_HALF_W + 0.04f, TANK_HALF_W - 0.04f, (float)(i + 1) / gx);
        float zf = TANK_HALF_D - 0.04f, zb = -TANK_HALF_D + 0.04f;
        b.pushTri({x0, TANK_BOT_Y, zf}, {x1, TANK_BOT_Y, zf}, {x1, substrateHeight(x1, zf), zf}, {0, 0}, {1, 0}, {1, 1}, soilSide);
        b.pushTri({x0, TANK_BOT_Y, zf}, {x1, substrateHeight(x1, zf), zf}, {x0, substrateHeight(x0, zf), zf}, {0, 0}, {1, 1}, {0, 1}, soilSide);
        b.pushTri({x1, TANK_BOT_Y, zb}, {x0, TANK_BOT_Y, zb}, {x0, substrateHeight(x0, zb), zb}, {0, 0}, {1, 0}, {1, 1}, soilSide);
        b.pushTri({x1, TANK_BOT_Y, zb}, {x0, substrateHeight(x0, zb), zb}, {x1, substrateHeight(x1, zb), zb}, {0, 0}, {1, 1}, {0, 1}, soilSide);
    }
    for (int j = 0; j < gz; ++j) {
        float z0 = Lerp(-TANK_HALF_D + 0.04f, TANK_HALF_D - 0.04f, (float)j / gz);
        float z1 = Lerp(-TANK_HALF_D + 0.04f, TANK_HALF_D - 0.04f, (float)(j + 1) / gz);
        float xl = -TANK_HALF_W + 0.04f, xr = TANK_HALF_W - 0.04f;
        b.pushTri({xl, TANK_BOT_Y, z0}, {xl, TANK_BOT_Y, z1}, {xl, substrateHeight(xl, z1), z1}, {0, 0}, {1, 0}, {1, 1}, soilSide);
        b.pushTri({xl, TANK_BOT_Y, z0}, {xl, substrateHeight(xl, z1), z1}, {xl, substrateHeight(xl, z0), z0}, {0, 0}, {1, 1}, {0, 1}, soilSide);
        b.pushTri({xr, TANK_BOT_Y, z1}, {xr, TANK_BOT_Y, z0}, {xr, substrateHeight(xr, z0), z0}, {0, 0}, {1, 0}, {1, 1}, soilSide);
        b.pushTri({xr, TANK_BOT_Y, z1}, {xr, substrateHeight(xr, z0), z0}, {xr, substrateHeight(xr, z1), z1}, {0, 0}, {1, 1}, {0, 1}, soilSide);
    }

    // Back-left & back-right dark slate river stones (pushed slightly outward for wide 3-fish stage)
    b.addRock({-3.95f, substrateHeight(-3.95f, -1.35f) + 0.26f, -1.35f}, {1.05f, 0.78f, 0.72f}, 1.2f, Color{62, 68, 72, 255});
    b.addRock({-2.75f, substrateHeight(-2.75f, -1.58f) + 0.14f, -1.58f}, {0.62f, 0.44f, 0.50f}, 3.1f, Color{72, 76, 78, 255});
    b.addRock({-4.45f, substrateHeight(-4.45f, -0.50f) + 0.10f, -0.50f}, {0.44f, 0.28f, 0.38f}, 4.7f, Color{84, 82, 76, 255});

    b.addRock({ 4.00f, substrateHeight( 4.00f, -1.45f) + 0.24f, -1.45f}, {0.88f, 0.60f, 0.66f}, 2.4f, Color{60, 65, 70, 255});
    b.addRock({ 2.95f, substrateHeight( 2.95f, -1.72f) + 0.10f, -1.72f}, {0.50f, 0.36f, 0.44f}, 5.5f, Color{76, 78, 74, 255});
    b.addRock({ 0.35f, substrateHeight( 0.35f, -1.72f) + 0.08f, -1.72f}, {0.58f, 0.24f, 0.38f}, 6.2f, Color{68, 72, 68, 255});

    // Small submerged river pebbles scattered near foreground
    for (int i = 0; i < 14; ++i) {
        float px = sinf(i * 4.3f) * 4.6f;
        float pz = 0.25f + cosf(i * 2.9f) * 1.55f;
        float py = substrateHeight(px, pz) + 0.015f;
        float pr = 0.08f + (i % 4) * 0.03f;
        b.addRock({px, py, pz}, {pr * 1.3f, pr * 0.55f, pr}, (float)i * 1.9f, Color{102, 96, 86, 255});
    }

    // Graceful arching spiderwood driftwood tucked in the back-left
    Color woodCol = {88, 56, 36, 255};
    b.addBranch([](float t) {
        return Vector3{Lerp(-4.05f, -1.15f, t),
                       Lerp(-1.45f,  0.58f, sinf(t * PI * 0.55f)) - 0.18f * t * t,
                       Lerp(-1.48f, -0.96f, t) + 0.20f * sinf(t * PI)};
    }, 0.20f, 0.055f, 18, woodCol);
    b.addBranch([](float t) {
        return Vector3{Lerp(-2.95f, -2.15f, t),
                       Lerp(-0.52f,  0.92f, t) + 0.12f * sinf(t * PI),
                       Lerp(-1.25f, -1.72f, t)};
    }, 0.11f, 0.030f, 12, woodCol);
    b.addBranch([](float t) {
        return Vector3{Lerp(-3.45f, -3.85f, t),
                       Lerp(-0.85f,  0.38f, t),
                       Lerp(-1.18f, -0.35f, t)};
    }, 0.095f, 0.025f, 10, woodCol);

    // Tall swaying Vallisneria clusters in back corners (leaving front/center clear!)
    Color grassDark = {24, 96, 48, 255};
    Color grassBright = {44, 134, 62, 255};
    auto addGrassClump = [&](float cx, float cz, int count, float minH, float maxH) {
        for (int i = 0; i < count; ++i) {
            float a = (float)i / count * 2.0f * PI + cx;
            float r = 0.12f + (i % 3) * 0.18f;
            float bx = cx + cosf(a) * r;
            float bz = cz + sinf(a) * r;
            float h = Lerp(minH, maxH, (float)((i * 7) % 11) / 10.0f);
            float bend = 0.26f + (i % 4) * 0.12f;
            b.addBlade({bx, substrateHeight(bx, bz) - 0.04f, bz}, a * 0.7f, h, 0.095f, bend,
                       (i % 2 == 0) ? grassDark : grassBright);
        }
    };
    addGrassClump(-4.55f, -1.90f, 13, 2.0f, 3.45f);
    addGrassClump(-3.15f, -1.98f, 9,  1.6f, 2.85f);
    addGrassClump( 4.55f, -1.86f, 12, 1.9f, 3.35f);
    addGrassClump( 3.25f, -2.02f, 8,  1.5f, 2.60f);

    // Lush low Anubias / Crypt rosettes tucked by the rocks
    Color leafCol = {22, 84, 42, 255};
    auto addRosette = [&](float cx, float cz, float scale) {
        float by = substrateHeight(cx, cz) + 0.02f;
        for (int i = 0; i < 6; ++i) {
            float yaw = (float)i / 6.0f * 2.0f * PI + cx * 0.5f;
            b.addBlade({cx, by, cz}, yaw, 0.58f * scale, 0.19f * scale, 0.52f * scale, leafCol);
        }
    };
    addRosette(-2.45f, -1.25f, 1.0f);
    addRosette( 2.65f, -1.45f, 0.94f);
    addRosette( 1.05f, -1.82f, 0.80f);

    // Small ceramic air-stone cylinder behind back-right rock
    b.addRock({4.25f, substrateHeight(4.25f, -1.68f) + 0.06f, -1.68f}, {0.18f, 0.11f, 0.18f}, 0.5f, Color{135, 148, 156, 255});

    // Sleek slim brushed-aluminum overhead LED light bar clamped cleanly onto the glass sides
    Color alu = {48, 52, 60, 255};
    b.addBox({0.0f, TANK_TOP_Y + 0.52f, 0.0f}, {TANK_HALF_W * 2.04f, 0.10f, 0.54f}, alu);
    b.addBox({-TANK_HALF_W - 0.02f, TANK_TOP_Y + 0.20f, 0.0f}, {0.10f, 0.68f, 0.16f}, alu);
    b.addBox({ TANK_HALF_W + 0.02f, TANK_TOP_Y + 0.20f, 0.0f}, {0.10f, 0.68f, 0.16f}, alu);
    // Small inner glass-clamp grip lips
    b.addBox({-TANK_HALF_W + 0.04f, TANK_TOP_Y - 0.06f, 0.0f}, {0.06f, 0.16f, 0.16f}, alu);
    b.addBox({ TANK_HALF_W - 0.04f, TANK_TOP_Y - 0.06f, 0.0f}, {0.06f, 0.16f, 0.16f}, alu);

    return b.upload();
}

static Mesh buildWaterSurface() {
    ScapeBuilder b;
    const int nx = 36, nz = 22;
    for (int i = 0; i < nx; ++i) {
        float x0 = Lerp(-TANK_HALF_W + 0.02f, TANK_HALF_W - 0.02f, (float)i / nx);
        float x1 = Lerp(-TANK_HALF_W + 0.02f, TANK_HALF_W - 0.02f, (float)(i + 1) / nx);
        for (int j = 0; j < nz; ++j) {
            float z0 = Lerp(-TANK_HALF_D + 0.02f, TANK_HALF_D - 0.02f, (float)j / nz);
            float z1 = Lerp(-TANK_HALF_D + 0.02f, TANK_HALF_D - 0.02f, (float)(j + 1) / nz);
            b.pushTri({x0, WATER_Y, z0}, {x0, WATER_Y, z1}, {x1, WATER_Y, z1}, {0, 0}, {0, 1}, {1, 1}, WHITE);
            b.pushTri({x0, WATER_Y, z0}, {x1, WATER_Y, z1}, {x1, WATER_Y, z0}, {0, 0}, {1, 1}, {1, 0}, WHITE);
        }
    }
    return b.upload();
}

// Crisp rimless glass frame edges + subtle low-iron glass tint panes
static void drawTankGlass(Vector3 camPos, bool nightMode, bool showGlass) {
    float w = TANK_HALF_W, d = TANK_HALF_D, y0 = TANK_BOT_Y, y1 = TANK_TOP_Y;

    // Glowing slim LED strip diffuser directly under the overhead bar
    Color ledGlow = nightMode ? Color{90, 145, 255, 255} : Color{235, 248, 255, 255};
    DrawCube({0.0f, TANK_TOP_Y + 0.455f, 0.0f}, TANK_HALF_W * 1.82f, 0.03f, 0.40f, ledGlow);

    if (showGlass) {
        struct Pane { Vector3 a, b, c, e; Vector3 center; float distSq; };
        Pane panes[4] = {
            {{-w, y0, -d}, { w, y0, -d}, { w, y1, -d}, {-w, y1, -d}, {0, 0.1f, -d}, 0}, // back
            {{-w, y0,  d}, { w, y0,  d}, { w, y1,  d}, {-w, y1,  d}, {0, 0.1f,  d}, 0}, // front
            {{-w, y0, -d}, {-w, y0,  d}, {-w, y1,  d}, {-w, y1, -d}, {-w, 0.1f, 0}, 0}, // left
            {{ w, y0, -d}, { w, y0,  d}, { w, y1,  d}, { w, y1, -d}, { w, 0.1f, 0}, 0}, // right
        };
        for (auto& p : panes) p.distSq = Vector3DistanceSqr(camPos, p.center);
        std::sort(panes, panes + 4, [](const Pane& A, const Pane& B) { return A.distSq > B.distSq; });

        rlDrawRenderBatchActive();
        rlDisableDepthMask();
        rlDisableBackfaceCulling();
        for (int i = 0; i < 4; ++i) {
            const auto& p = panes[i];
            unsigned char alpha = (i == 0 && p.center.z < 0.0f) ? 30 : 14;
            Color tint = nightMode ? Color{90, 145, 220, alpha} : Color{165, 232, 235, alpha};
            rlBegin(RL_TRIANGLES);
            rlColor4ub(tint.r, tint.g, tint.b, tint.a);
            rlVertex3f(p.a.x, p.a.y, p.a.z);
            rlVertex3f(p.b.x, p.b.y, p.b.z);
            rlVertex3f(p.c.x, p.c.y, p.c.z);
            rlVertex3f(p.a.x, p.a.y, p.a.z);
            rlVertex3f(p.c.x, p.c.y, p.c.z);
            rlVertex3f(p.e.x, p.e.y, p.e.z);
            rlEnd();
        }
        rlDrawRenderBatchActive();
        rlEnableDepthMask();
    }

    // Crisp rimless low-iron glass edge bevel lines
    Color edgeCol = nightMode ? Color{120, 180, 255, 165} : Color{185, 240, 240, 170};
    Vector3 c[8] = {
        {-w, y0, -d}, {w, y0, -d}, {w, y0, d}, {-w, y0, d},
        {-w, y1, -d}, {w, y1, -d}, {w, y1, d}, {-w, y1, d}
    };
    for (int i = 0; i < 4; ++i) {
        DrawLine3D(c[i], c[(i + 1) % 4], edgeCol);
        DrawLine3D(c[i + 4], c[(i + 1) % 4 + 4], edgeCol);
        DrawLine3D(c[i], c[i + 4], edgeCol);
    }
    // Delicate water-line rim around the 4 glass panes
    Color wlCol = nightMode ? Color{135, 195, 255, 130} : Color{210, 248, 255, 145};
    DrawLine3D({-w, WATER_Y, -d}, { w, WATER_Y, -d}, wlCol);
    DrawLine3D({ w, WATER_Y, -d}, { w, WATER_Y,  d}, wlCol);
    DrawLine3D({ w, WATER_Y,  d}, {-w, WATER_Y,  d}, wlCol);
    DrawLine3D({-w, WATER_Y,  d}, {-w, WATER_Y, -d}, wlCol);
}

// ============================================================================
// Main Combined Aquarium Application
// ============================================================================

struct FishState {
    Vector3 pos;
    float yaw;
    float pitch;
};

static FishState computeOrigState(float t, bool compareMode) {
    if (compareMode) {
        return {{-3.05f, 0.24f + sinf(t * 1.1f) * 0.05f, 0.48f}, sinf(t * 0.45f) * 0.08f, 0.0f};
    }
    // Gentle clear-water cruising loop across front-left lane
    float u = t * 0.32f;
    float x = -3.05f + sinf(u) * 0.82f;
    float z = 0.58f + cosf(u) * 0.42f;
    float y = 0.42f + sinf(u * 1.3f + 0.4f) * 0.24f;
    float vx = cosf(u) * 0.82f;
    float vz = -sinf(u) * 0.42f;
    return {{x, y, z}, atan2f(-vz, vx), cosf(u * 1.3f + 0.4f) * 0.05f};
}

static FishState computeRealState(float t, bool compareMode) {
    if (compareMode) {
        return {{0.05f, 0.22f + sinf(t * 1.0f + 0.9f) * 0.05f, 0.58f}, sinf(t * 0.38f + 0.3f) * 0.10f, 0.0f};
    }
    // Hero center-front cruising loop (clear open water showcasing all 3 fish!)
    float u = t * 0.28f + 1.2f;
    float x = 0.05f + sinf(u) * 0.88f;
    float z = 0.62f + cosf(u * 0.9f) * 0.38f;
    float y = 0.16f + sinf(u * 1.2f + 1.1f) * 0.26f;
    float vx = cosf(u) * 0.88f;
    float vz = -sinf(u * 0.9f) * 0.34f;
    return {{x, y, z}, atan2f(-vz, vx), cosf(u * 1.2f + 1.1f) * 0.045f};
}

static FishState computeAiState(float t, bool compareMode) {
    if (compareMode) {
        return {{3.15f, 0.24f + sinf(t * 1.1f + 1.4f) * 0.05f, 0.48f}, sinf(t * 0.45f + 0.8f) * 0.08f, 0.0f};
    }
    // Gentle clear-water counter-loop across front-right lane
    float u = t * 0.30f + 2.6f;
    float x = 3.10f + sinf(u) * 0.82f;
    float z = 0.34f + cosf(u) * 0.40f;
    float y = 0.34f + cosf(u * 1.3f) * 0.22f;
    float vx = cosf(u) * 0.82f;
    float vz = -sinf(u) * 0.40f;
    return {{x, y, z}, atan2f(-vz, vx), -sinf(u * 1.3f) * 0.05f};
}

static Matrix makeFishMatrix(const FishState& st) {
    Matrix s = MatrixScale(FISH_SCALE, FISH_SCALE, FISH_SCALE);
    Matrix r = MatrixMultiply(MatrixRotateZ(st.pitch), MatrixRotateY(st.yaw));
    return MatrixMultiply(MatrixMultiply(s, r), MatrixTranslate(st.pos.x, st.pos.y, st.pos.z));
}

int main() {
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(1280, 720, "Betta Nano-Aquarium - Sonnet 5.6 | Helium | Helium Critic");

    // Load exact Original "Bita" fish meshes & shader
    OrigFish::Builder origSb, origFb;
    OrigFish::buildFish(origSb, origFb);
    Mesh origSolid = origSb.upload();
    Mesh origFins  = origFb.upload();
    Shader origShader = LoadShaderFromMemory(OrigFish::VS, OrigFish::FS);
    int origTimeLoc = GetShaderLocation(origShader, "uTime");
    int origViewLoc = GetShaderLocation(origShader, "uViewPos");
    Material origMat = LoadMaterialDefault();
    origMat.shader = origShader;

    // Load exact AI Original Betta fish meshes & shader
    AiFish::FishMeshBuilder aiOb, aiFb;
    AiFish::buildHalfmoonBetta(aiOb, aiFb);
    Mesh aiSolid = aiOb.buildAndUpload();
    Mesh aiFins  = aiFb.buildAndUpload();
    Shader aiShader = LoadShaderFromMemory(AiFish::FISH_VS, AiFish::FISH_FS);
    int aiTimeLoc  = GetShaderLocation(aiShader, "uTime");
    int aiPhaseLoc = GetShaderLocation(aiShader, "uPhase");
    int aiFlareLoc = GetShaderLocation(aiShader, "uFlare");
    int aiViewLoc  = GetShaderLocation(aiShader, "uViewPos");
    Material aiMat = LoadMaterialDefault();
    aiMat.shader = aiShader;

    // Load Realistic Halfmoon Betta assets, baked PBR maps & shader
    RealFish::BettaAssets realBetta = RealFish::buildBettaAssets();
    Shader realShader = LoadShaderFromMemory(RealFish::FISH_VS, RealFish::FISH_FS);
    RealFish::FishShaderLocs realLocs = RealFish::bindFishLocs(realShader);
    Material realMat = LoadMaterialDefault();
    realMat.shader = realShader;

    // Load Aquarium Room, Scape & Water shaders/meshes
    Shader roomShader = LoadShaderFromMemory(ROOM_VS, ROOM_FS);
    int roomNightLoc = GetShaderLocation(roomShader, "uNight");

    Shader tankShader = LoadShaderFromMemory(TANK_VS, TANK_FS);
    int tankTimeLoc  = GetShaderLocation(tankShader, "uTime");
    int tankViewLoc  = GetShaderLocation(tankShader, "uViewPos");
    int tankNightLoc = GetShaderLocation(tankShader, "uNight");
    Material tankMat = LoadMaterialDefault();
    tankMat.shader = tankShader;
    Mesh scapeMesh = buildAquariumScape();

    Shader waterShader = LoadShaderFromMemory(WATER_VS, WATER_FS);
    int waterTimeLoc  = GetShaderLocation(waterShader, "uTime");
    int waterViewLoc  = GetShaderLocation(waterShader, "uViewPos");
    int waterNightLoc = GetShaderLocation(waterShader, "uNight");
    Material waterMat = LoadMaterialDefault();
    waterMat.shader = waterShader;
    Mesh waterMesh = buildWaterSurface();

    Camera3D cam = {{0.0f, 1.8f, 13.0f}, {0.0f, 0.05f, 0.0f}, {0.0f, 1.0f, 0.0f}, 40.0f, CAMERA_PERSPECTIVE};
    float yaw = 0.06f, pitch = 0.13f, dist = 13.4f;
    bool paused = false;
    bool compareMode = false;
    bool nightMode = false;
    bool showGlass = true;
    bool showLabels = true;
    bool flareTarget = false;
    float flareAmt = 0.0f;
    double simTime = 0.0;
    double lastFrame = GetTime();

    while (!WindowShouldClose()) {
        double now = GetTime();
        float dt = static_cast<float>(std::min(now - lastFrame, 0.1));
        lastFrame = now;
        if (!paused) simTime += dt;
        float t = static_cast<float>(simTime);

        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            Vector2 d = GetMouseDelta();
            yaw -= d.x * 0.0065f;
            pitch = Clamp(pitch + d.y * 0.0065f, -0.32f, 1.25f);
        }
        dist = Clamp(dist - GetMouseWheelMove() * 0.65f, 4.0f, 25.0f);
        if (IsKeyPressed(KEY_SPACE)) paused = !paused;
        if (IsKeyPressed(KEY_C)) compareMode = !compareMode;
        if (IsKeyPressed(KEY_L)) nightMode = !nightMode;
        if (IsKeyPressed(KEY_G)) showGlass = !showGlass;
        if (IsKeyPressed(KEY_T)) showLabels = !showLabels;
        if (IsKeyPressed(KEY_F)) flareTarget = !flareTarget;
        if (IsKeyPressed(KEY_R)) { yaw = 0.06f; pitch = 0.13f; dist = 13.4f; }

        flareAmt = Lerp(flareAmt, flareTarget ? 1.0f : 0.0f, Clamp(dt * 4.5f, 0.0f, 1.0f));
        float nightVal = nightMode ? 1.0f : 0.0f;

        cam.position = {
            sinf(yaw) * cosf(pitch) * dist,
            sinf(pitch) * dist,
            cosf(yaw) * cosf(pitch) * dist
        };

        // Update shader uniforms
        SetShaderValue(roomShader, roomNightLoc, &nightVal, SHADER_UNIFORM_FLOAT);

        SetShaderValue(tankShader, tankTimeLoc, &t, SHADER_UNIFORM_FLOAT);
        SetShaderValue(tankShader, tankViewLoc, &cam.position, SHADER_UNIFORM_VEC3);
        SetShaderValue(tankShader, tankNightLoc, &nightVal, SHADER_UNIFORM_FLOAT);

        SetShaderValue(waterShader, waterTimeLoc, &t, SHADER_UNIFORM_FLOAT);
        SetShaderValue(waterShader, waterViewLoc, &cam.position, SHADER_UNIFORM_VEC3);
        SetShaderValue(waterShader, waterNightLoc, &nightVal, SHADER_UNIFORM_FLOAT);

        SetShaderValue(origShader, origTimeLoc, &t, SHADER_UNIFORM_FLOAT);
        SetShaderValue(origShader, origViewLoc, &cam.position, SHADER_UNIFORM_VEC3);

        float aiPhase = 0.9f;
        SetShaderValue(aiShader, aiTimeLoc, &t, SHADER_UNIFORM_FLOAT);
        SetShaderValue(aiShader, aiPhaseLoc, &aiPhase, SHADER_UNIFORM_FLOAT);
        SetShaderValue(aiShader, aiFlareLoc, &flareAmt, SHADER_UNIFORM_FLOAT);
        SetShaderValue(aiShader, aiViewLoc, &cam.position, SHADER_UNIFORM_VEC3);

        float realPhase = 1.9f;
        float realFlare = 0.25f + flareAmt * 0.75f;
        float realBacklit = nightMode ? 0.42f : 0.12f;
        SetShaderValue(realShader, realLocs.time, &t, SHADER_UNIFORM_FLOAT);
        SetShaderValue(realShader, realLocs.phase, &realPhase, SHADER_UNIFORM_FLOAT);
        SetShaderValue(realShader, realLocs.flare, &realFlare, SHADER_UNIFORM_FLOAT);
        SetShaderValue(realShader, realLocs.view, &cam.position, SHADER_UNIFORM_VEC3);

        FishState origSt = computeOrigState(t, compareMode);
        FishState realSt = computeRealState(t, compareMode);
        FishState aiSt   = computeAiState(t, compareMode);
        Matrix origM = makeFishMatrix(origSt);
        Matrix realM = makeFishMatrix(realSt);
        Matrix aiM   = makeFishMatrix(aiSt);

        BeginDrawing();
        ClearBackground(BLACK);

        // 1. Cozy dimmed room backdrop
        rlDrawRenderBatchActive();
        rlDisableDepthTest();
        rlDisableDepthMask();
        BeginShaderMode(roomShader);
        rlBegin(RL_TRIANGLES);
        rlTexCoord2f(0.0f, 0.0f); rlVertex3f(-1.0f, -1.0f, 0.0f);
        rlTexCoord2f(1.0f, 0.0f); rlVertex3f( 1.0f, -1.0f, 0.0f);
        rlTexCoord2f(1.0f, 1.0f); rlVertex3f( 1.0f,  1.0f, 0.0f);
        rlTexCoord2f(0.0f, 0.0f); rlVertex3f(-1.0f, -1.0f, 0.0f);
        rlTexCoord2f(1.0f, 1.0f); rlVertex3f( 1.0f,  1.0f, 0.0f);
        rlTexCoord2f(0.0f, 1.0f); rlVertex3f(-1.0f,  1.0f, 0.0f);
        rlEnd();
        rlDrawRenderBatchActive();
        EndShaderMode();
        rlEnableDepthMask();
        rlEnableDepthTest();

        BeginMode3D(cam);

        // 2. Tabletop, substrate, river stones, driftwood, plants, light bar (opaque)
        rlDisableBackfaceCulling();
        DrawMesh(scapeMesh, tankMat, MatrixIdentity());

        // 3. Opaque bodies of ALL 3 fish (each with its exact own shader)
        DrawMesh(origSolid, origMat, origM);
        DrawMesh(aiSolid, aiMat, aiM);
        rlDrawRenderBatchActive();
        RealFish::drawBettaOpaque(realBetta, realShader, realLocs, realMat, realM, realBacklit);

        // 4. Air-stone bubble stream behind right rock + gentle drifting water motes
        for (int i = 0; i < 30; ++i) {
            float prog = fmodf(t * (0.48f + (i % 5) * 0.08f) + i * 0.13f, 1.0f);
            float y = Lerp(substrateHeight(4.25f, -1.68f) + 0.12f, WATER_Y - 0.04f, prog);
            float x = 4.25f + sinf(t * 3.8f + i * 1.9f) * (0.06f + prog * 0.16f);
            float z = -1.68f + cosf(t * 3.1f + i * 2.3f) * (0.05f + prog * 0.14f);
            float r = 0.018f + (i % 4) * 0.011f;
            DrawSphereWires({x, y, z}, r, 5, 8, Fade(nightMode ? SKYBLUE : Color{210, 245, 255, 255}, 0.42f));
        }
        for (int i = 0; i < 28; ++i) {
            float y = fmodf(t * 0.14f + i * 0.43f, 3.6f) - 1.75f;
            float x = sinf(i * 13.7f) * 4.9f + sinf(t * 0.7f + i) * 0.10f;
            float z = cosf(i * 9.1f) * 2.2f;
            DrawSphereWires({x, y, z}, 0.012f + (i % 3) * 0.006f, 4, 6, Fade(Color{165, 225, 245, 255}, 0.24f));
        }
        rlDrawRenderBatchActive();

        // 5. Translucent fins of ALL 3 fish, depth-sorted back-to-front
        struct TransPass { float d2; int kind; };
        TransPass passes[3] = {
            {Vector3DistanceSqr(cam.position, origSt.pos), 0},
            {Vector3DistanceSqr(cam.position, aiSt.pos),   1},
            {Vector3DistanceSqr(cam.position, realSt.pos), 2},
        };
        std::sort(passes, passes + 3, [](const TransPass& A, const TransPass& B) { return A.d2 > B.d2; });

        rlDisableDepthMask();
        for (const auto& tp : passes) {
            if (tp.kind == 0) { DrawMesh(origFins, origMat, origM); rlDrawRenderBatchActive(); }
            else if (tp.kind == 1) { DrawMesh(aiFins, aiMat, aiM); rlDrawRenderBatchActive(); }
            else RealFish::drawBettaTranslucents(realBetta, realShader, realLocs, realMat, realM, cam.position, realBacklit);
        }

        // 6. Rippling water surface meniscus plane
        DrawMesh(waterMesh, waterMat, MatrixIdentity());
        rlEnableDepthMask();

        // 7. Rimless glass walls & bright low-iron edge bevels
        drawTankGlass(cam.position, nightMode, showGlass);
        rlEnableBackfaceCulling();

        EndMode3D();

        // Optional subtle screen-projected name tags above each fish
        if (showLabels) {
            auto drawTag = [&](Vector3 worldPos, const char* text, Color accent) {
                Vector2 sc = GetWorldToScreen({worldPos.x, worldPos.y + 0.92f, worldPos.z}, cam);
                if (sc.x > 0 && sc.x < GetScreenWidth() && sc.y > 0 && sc.y < GetScreenHeight()) {
                    int tw = MeasureText(text, 16);
                    int x = (int)sc.x - tw / 2;
                    int y = (int)sc.y - 10;
                    DrawRectangleRounded({(float)(x - 8), (float)(y - 3), (float)(tw + 16), 22.0f}, 0.45f, 6, Fade(BLACK, 0.52f));
                    DrawText(text, x, y, 16, accent);
                }
            };
            drawTag(origSt.pos, "Sonnet 5.6", Color{170, 215, 255, 240});
            drawTag(realSt.pos, "Helium Critic", Color{125, 245, 215, 250});
            drawTag(aiSt.pos, "Helium", Color{255, 165, 190, 240});
        }

        // Minimal HUD
        double cpuMs = (GetTime() - now) * 1000.0;
        DrawText(TextFormat("FPS %d | CPU %.2f ms%s%s%s",
                            GetFPS(), cpuMs,
                            compareMode ? " [COMPARE HOLD]" : "",
                            nightMode ? " [MOONLIGHT]" : "",
                            paused ? " [PAUSED]" : ""),
                 16, 14, 20, RAYWHITE);
        DrawText("Drag: orbit | Wheel: zoom | C: compare hold | F: flare | L: day/night | G: glass | T: tags | Space: pause | R: reset",
                 16, 40, 16, Color{195, 215, 228, 225});
        EndDrawing();
    }

    UnloadMesh(origSolid);
    UnloadMesh(origFins);
    UnloadMaterial(origMat);
    UnloadMesh(aiSolid);
    UnloadMesh(aiFins);
    UnloadMaterial(aiMat);
    realBetta.unload();
    UnloadMaterial(realMat);
    UnloadMesh(scapeMesh);
    UnloadMaterial(tankMat);
    UnloadMesh(waterMesh);
    UnloadMaterial(waterMat);
    UnloadShader(roomShader);
    CloseWindow();
    return 0;
}
