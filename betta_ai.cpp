#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <vector>

// ============================================================================
// Shaders: Backdrop (Volumetric Underwater Studio) + Betta Fish (Silk & Scales)
// ============================================================================

static const char* BACKDROP_VS = R"(
#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
out vec2 vUv;
void main() {
    vUv = vertexTexCoord;
    gl_Position = vec4(vertexPosition.xy, 0.9999, 1.0);
}
)";

static const char* BACKDROP_FS = R"(
#version 330
in vec2 vUv;
uniform float uTime;
out vec4 finalColor;

float hash21(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 34.23);
    return fract(p.x * p.y);
}

void main() {
    vec2 uv = vUv;
    // Deep studio aquarium gradient: dark sapphire abyss -> muted teal canopy
    vec3 abyss = vec3(0.008, 0.025, 0.062);
    vec3 mid   = vec3(0.018, 0.115, 0.185);
    vec3 top   = vec3(0.055, 0.255, 0.335);

    float h = clamp(uv.y, 0.0, 1.0);
    vec3 col = mix(abyss, mid, smoothstep(0.0, 0.58, h));
    col = mix(col, top, smoothstep(0.45, 1.05, h));

    // Soft studio radial spotlight behind the hero fish
    vec2 center = vec2(0.50, 0.53);
    vec2 aspect = vec2(1.78, 1.0);
    float d = length((uv - center) * aspect);
    col += vec3(0.04, 0.16, 0.22) * exp(-d * d * 2.4);

    // Subtle angled caustic god-ray shafts descending from the water surface
    float rayCoord = (uv.x - 0.5) * 4.2 + (1.0 - uv.y) * 1.45;
    float s1 = sin(rayCoord * 2.6 + uTime * 0.22) * 0.5 + 0.5;
    float s2 = sin(rayCoord * 4.3 - uTime * 0.17 + 1.9) * 0.5 + 0.5;
    float shaft1 = (s1 * s1) * (s1 * s1);
    float s2_2 = s2 * s2;
    float shaft2 = s2_2 * s2_2 * s2_2;
    float rayFade = smoothstep(0.18, 1.0, uv.y) * (1.0 - smoothstep(0.0, 1.15, abs(uv.x - 0.52) * 1.6));
    col += vec3(0.08, 0.24, 0.29) * (shaft1 * 0.24 + shaft2 * 0.16) * rayFade;

    // Gentle vignette & micro dither to prevent gradient banding
    float vig = smoothstep(1.38, 0.28, length((uv - 0.5) * vec2(1.18, 1.05)));
    col *= mix(0.62, 1.0, vig);
    col += (hash21(gl_FragCoord.xy) - 0.5) / 255.0;

    finalColor = vec4(col, 1.0);
}
)";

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

    // Head-to-tail coordinate: 0 at snout (+1.22), 1 at peduncle (-0.90), >1 along tail silk
    float s = clamp((1.22 - p.x) / 2.12, 0.0, 1.85);
    float bodyFlex = s * s;

    // Subtle flare posture spreads the caudal/dorsal/anal fins wider when toggled
    if (vPart == 1 || vPart == 2) {
        float spread = uFlare * 0.095 * vFlex;
        p.y *= (1.0 + spread);
    } else if (vPart == 7) {
        // Gill/beard flare subtly expands forward-outward
        p.z += sign(p.z) * uFlare * 0.055 * vFlex;
        p.y -= uFlare * 0.032 * vFlex;
    }

    // Primary graceful Betta S-curve undulation (anchored poise at head, sweeping tail)
    float k = 2.75;
    float w = 3.85;
    float wavePhase = t * w - s * k * 2.10;
    float amp = 0.055 + uFlare * 0.025;
    // Slight counter-head poise so the fish feels self-propelled
    float env = mix(0.014, amp * 1.45, min(bodyFlex, 1.65));
    float offsetZ = env * sin(wavePhase);
    float dOffsetDx = -env * (k) * cos(wavePhase) * 0.48;

    // Secondary silky ripple traveling outward along fin rays (stronger near trailing edge)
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
        // Fast alternating butterfly flutter of pectoral fins
        float beat = sin(t * 9.5 + (vSide > 0.0 ? 0.0 : 0.85) - vUv.y * 2.1);
        float flutterAngle = (beat * 0.42 + 0.10) * vFlex * vSide;
        p.z += flutterAngle * 0.24;
        p.x -= abs(beat) * 0.04 * vFlex;
        p.y += cos(t * 9.5 + vSide) * 0.025 * vFlex;
    }

    p.z += offsetZ;
    // Rotate normal smoothly to match local slope of the spine wave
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

// Subtle thin-film iridescence palette tuned for Royal Blue / Turquoise / Violet Betta
vec3 iridescence(float t) {
    return 0.5 + 0.5 * cos(6.28318 * (t + vec3(0.56, 0.34, 0.14)));
}

// Lightweight animated water caustics projected onto the fish
float causticPattern(vec2 p, float t) {
    float a = sin(p.x * 3.8 + t * 1.15) * cos(p.y * 3.4 - t * 0.90);
    float b = sin((p.x + p.y) * 5.2 - t * 1.45) * 0.5;
    float c = abs(a + b);
    return pow(max(1.0 - c, 0.0), 5.0);
}

void main() {
    vec3 N = normalize(wNormal);
    vec3 V = normalize(uViewPos - wPos);
    if (dot(N, V) < 0.0) N = -N; // Crisp two-sided silk shading

    // Three-point aquarium lighting
    vec3 Lkey  = normalize(vec3(0.32, 0.92, 0.58));  // overhead LED key
    vec3 Lback = normalize(vec3(-0.42, 0.48, -0.78)); // warm-neutral backlight for silk translucency
    vec3 Lfill = normalize(vec3(0.15, -0.92, 0.30));  // sea-floor teal bounce

    float ndl     = max(dot(N, Lkey), 0.0);
    float fill    = max(dot(N, Lfill), 0.0);
    float ndv     = max(dot(N, V), 0.0);
    float fresnel = pow(max(1.0 - ndv, 0.0), 2.8);

    vec3 Hkey = normalize(Lkey + V);
    float spec = pow(max(dot(N, Hkey), 0.0), 64.0);
    float specSoft = pow(max(dot(N, Hkey), 0.0), 16.0);

    // Subsurface glow when light passes through thin fins from behind
    float sss = pow(max(dot(V, -Lback), 0.0), 3.0) * 0.55 +
                pow(max(1.0 - abs(dot(N, Lback)), 0.0), 2.0) * 0.35;

    float caustic = causticPattern(wPos.xz * 1.25 + wPos.y * 0.35, uTime) * smoothstep(-0.2, 0.95, N.y);

    vec3 irid = iridescence(fresnel * 0.85 + vUv.x * 0.35 - vUv.y * 0.15);

    vec3 col = vec3(0.0);
    float alpha = 1.0;

    if (vPart == 0) {
        // === BODY: Overlapping dragon-scales fading into velvety obsidian-indigo head ===
        // Scale coordinate: stretched nicely along body flank
        vec2 scUv = vec2(vUv.x * 36.0, vUv.y * 32.0);
        float rowIdx = floor(scUv.x);
        scUv.y += mod(rowIdx, 2.0) * 0.5;
        vec2 cell = fract(scUv) - vec2(0.28, 0.5);
        float dist = length(cell * vec2(1.0, 1.15));

        float scaleMask = smoothstep(0.11, 0.25, vUv.x) * (1.0 - smoothstep(0.95, 1.0, vUv.x));
        float scaleEdge = smoothstep(0.32, 0.62, dist);
        float scaleCrown = 1.0 - smoothstep(0.0, 0.52, dist);

        // Micro normal tilt per scale so specular glints dance across individual scales
        vec3 sN = normalize(N + vec3(-cell.x, -cell.y, 0.0) * 0.48 * scaleMask);
        float sNdl = max(dot(sN, Lkey), 0.0);
        float sSpec = pow(max(dot(sN, Hkey), 0.0), 52.0);

        // Classic Royal Blue / Electric Turquoise Halfmoon flank gradient
        float bellyMask = smoothstep(-0.55, 0.45, wNormal.y);
        vec3 deepIndigo = vec3(0.025, 0.055, 0.27);
        vec3 royalBlue  = vec3(0.018, 0.26, 0.68);
        vec3 aquaSheen  = vec3(0.04, 0.62, 0.80);

        vec3 scaleCol = mix(royalBlue, aquaSheen, scaleCrown * 0.72 + bellyMask * 0.18);
        scaleCol = mix(deepIndigo, scaleCol, 0.55 + 0.45 * (1.0 - scaleEdge));

        // Dark velvety face/head armor with subtle magenta-plum undertone
        vec3 headCol = vec3(0.055, 0.022, 0.075);
        float gillSheen = exp(-pow((vUv.x - 0.21) * 18.0, 2.0)) * 0.35;
        headCol += vec3(0.04, 0.32, 0.55) * gillSheen;

        vec3 base = mix(headCol, scaleCol, smoothstep(0.09, 0.29, vUv.x));
        // Subtle dark outlining along overlapping scale rims
        base *= (1.0 - 0.38 * scaleEdge * scaleMask);

        // Seamless royal-blue transition into the caudal fin root at tail base
        float tailBlend = smoothstep(0.82, 0.99, vUv.x);
        base = mix(base, vec3(0.03, 0.14, 0.68), tailBlend * 0.65);

        // Delicate dark upturned mouth lip seam near the snout tip
        float mouthMask = (1.0 - smoothstep(0.0, 0.06, vUv.x)) * exp(-pow((wNormal.y - 0.05) * 4.0, 2.0));
        base *= (1.0 - 0.42 * mouthMask);

        col = base * (0.28 + 0.82 * sNdl)
            + vec3(0.03, 0.15, 0.22) * fill * 0.55
            + irid * fresnel * (0.45 + 0.35 * scaleMask)
            + vec3(0.85, 0.96, 1.0) * sSpec * (0.35 + 0.55 * scaleMask)
            + vec3(0.28, 0.75, 0.85) * caustic * 0.14;

    } else if (vPart == 1 || vPart == 2) {
        // === HALFMOON TAIL (1) & DORSAL/ANAL CURTAINS (2): Dichotomous branching rays ===
        float baseFreq = (vPart == 1) ? 42.0 : 28.0;
        // Rays branch into finer secondary rays roughly halfway toward the outer rim
        float r1 = abs(sin(vUv.x * baseFreq + sin(vUv.y * 4.5) * 0.20));
        float r2 = abs(sin(vUv.x * baseFreq * 2.0 + sin(vUv.y * 7.5) * 0.28));
        float rayPrimary = pow(max(r1, 0.0), 14.0);
        float rayBranch  = pow(max(r2, 0.0), 18.0);
        float branchMix  = smoothstep(0.32, 0.72, vUv.y);
        float ray = mix(rayPrimary, max(rayPrimary * 0.82, rayBranch * 0.95), branchMix);
        // Subtle dark valleys between ray bundles for crisp silk depth
        float groove = 1.0 - smoothstep(0.0, 0.38, mix(r1, r2, branchMix));

        // Delicate concentric membrane micro-folds
        float silkMicro = 0.5 + 0.5 * sin(vUv.y * 62.0 + sin(vUv.x * 20.0) * 0.7);

        // Iconic royal blue ray-burst transitioning into rich velvety crimson silk
        float colorSplit = smoothstep(0.16, 0.70, vUv.y - ray * 0.14 + sin(vUv.x * 18.0) * 0.045);
        vec3 rootBlue  = vec3(0.025, 0.16, 0.76);
        vec3 violetMid = vec3(0.26, 0.05, 0.45);
        vec3 crimson   = vec3(0.90, 0.042, 0.16);
        vec3 pearlEdge = vec3(0.74, 0.84, 1.0);

        vec3 finCol = mix(rootBlue, violetMid, smoothstep(0.10, 0.42, colorSplit));
        finCol = mix(finCol, crimson, smoothstep(0.30, 0.86, colorSplit));
        // Subtle icy butterfly-edge highlight along outermost silk rim
        float edgeRim = smoothstep(0.89, 1.0, vUv.y);
        finCol = mix(finCol, pearlEdge, edgeRim * 0.30);

        // Crisp glossy radiating filaments + subtle shadowed valleys
        finCol *= (1.0 - 0.18 * groove * (0.4 + 0.6 * vUv.y));
        finCol += mix(vec3(0.12, 0.34, 0.72), vec3(0.38, 0.12, 0.22), colorSplit) * ray * 0.72;
        finCol *= (0.94 + 0.08 * silkMicro);

        // Backlit subsurface scattering makes crimson membrane glow like silk glass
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
        // === VENTRAL (PELVIC) RIBBON FINS ===
        float ray = pow(max(abs(sin(vUv.x * 16.0)), 0.0), 8.0);
        vec3 baseCol = mix(vec3(0.04, 0.12, 0.62), vec3(0.84, 0.06, 0.22), smoothstep(0.18, 0.78, vUv.y));
        baseCol = mix(baseCol, vec3(0.82, 0.88, 1.0), smoothstep(0.82, 1.0, vUv.y) * 0.45);
        col = baseCol * (0.50 + 0.60 * ndl) + baseCol * sss * 0.35 + irid * fresnel * 0.32 + spec * 0.22;
        alpha = clamp(mix(0.95, 0.66, vUv.y) + ray * 0.12, 0.0, 0.96);

    } else if (vPart == 4) {
        // === PECTORAL BUTTERFLY FINS (delicate translucent glass fans) ===
        float ray = pow(max(abs(sin(vUv.x * 36.0)), 0.0), 10.0);
        vec3 pCol = mix(vec3(0.08, 0.28, 0.72), vec3(0.76, 0.22, 0.36), smoothstep(0.20, 0.82, vUv.y));
        pCol = mix(pCol, vec3(0.86, 0.94, 1.0), smoothstep(0.78, 1.0, vUv.y) * 0.40);
        col = pCol * (0.55 + 0.55 * ndl) + ray * 0.18 + irid * fresnel * 0.40 + spec * 0.28;
        alpha = clamp((mix(0.68, 0.26, vUv.y) + ray * 0.16), 0.10, 0.78);

    } else if (vPart == 5) {
        // === EYE IRIS: Metallic copper-gold ring with subtle radial texture ===
        float fiber = 0.85 + 0.15 * sin(vUv.x * 48.0);
        vec3 gold = mix(vec3(0.55, 0.32, 0.08), vec3(0.96, 0.76, 0.24), fiber);
        col = gold * (0.38 + 0.80 * ndl) + irid * fresnel * 0.25 + vec3(1.0) * spec * 0.95;

    } else if (vPart == 6) {
        // === EYE PUPIL / GLOSSY CORNEA ===
        float glint = pow(max(dot(N, Hkey), 0.0), 140.0);
        col = vec3(0.012, 0.015, 0.022) + vec3(1.0, 0.98, 0.95) * glint * 1.9 + irid * fresnel * 0.18;

    } else {
        // === LIPS / CHIN BEARD / OPERCULUM TRIM ===
        vec3 beard = vec3(0.07, 0.02, 0.08);
        col = beard * (0.35 + 0.75 * ndl) + vec3(0.06, 0.35, 0.62) * fresnel * 0.55 + spec * 0.45;
    }

    finalColor = vec4(col, alpha);
}
)";

// ============================================================================
// Procedural Mesh Builder
// ============================================================================

struct FishMeshBuilder {
    std::vector<float> vertices;
    std::vector<float> normals;
    std::vector<float> texcoords;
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

            float flex = Clamp(flexFn(u, v), 0.0f, 1.0f);
            unsigned char bFlex = static_cast<unsigned char>(flex * 255.0f + 0.5f);

            vertices.push_back(p.x);
            vertices.push_back(p.y);
            vertices.push_back(p.z);
            normals.push_back(n.x);
            normals.push_back(n.y);
            normals.push_back(n.z);
            texcoords.push_back(u);
            texcoords.push_back(v);
            colors.push_back(bPart);
            colors.push_back(bFlex);
            colors.push_back(bSide);
            colors.push_back(255);
        };

        for (int i = 0; i < segU; ++i) {
            float u0 = static_cast<float>(i) / segU;
            float u1 = static_cast<float>(i + 1) / segU;
            for (int j = 0; j < segV; ++j) {
                float v0 = static_cast<float>(j) / segV;
                float v1 = static_cast<float>(j + 1) / segV;
                emitVertex(u0, v0);
                emitVertex(u1, v0);
                emitVertex(u1, v1);
                emitVertex(u0, v0);
                emitVertex(u1, v1);
                emitVertex(u0, v1);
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

// ============================================================================
// Anatomically Proportioned Halfmoon Betta Geometry
// ============================================================================

struct BodyProfile {
    float x;
    float yTop;
    float yBot;
    float halfW;
};

static float smoothstepf(float edge0, float edge1, float x) {
    float t = Clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static BodyProfile sampleBody(float u) {
    u = Clamp(u, 0.0f, 1.0f);
    BodyProfile bp;
    bp.x = Lerp(1.22f, -0.90f, u);

    // Classic Betta contour: sleek tapered snout with upturned mouth, deep chest, slender peduncle
    float snoutTaper = powf(fmaxf(sinf(PI * powf(u, 0.62f)), 0.0f), 0.78f);
    float tailPinch = 1.0f - 0.18f * smoothstepf(0.75f, 1.0f, u);
    float yCenter = 0.075f * powf(1.0f - u, 3.2f) - 0.012f * sinf(PI * u);

    // Flatter dorsal forehead slope with slight rise toward dorsal fin base
    float hTop = (0.010f + 0.31f * snoutTaper + 0.085f * smoothstepf(0.65f, 1.0f, u)) * tailPinch;
    // Deeper rounded throat/belly tapering smoothly toward tail stem
    float hBot = (0.010f + 0.40f * snoutTaper * (0.86f + 0.22f * powf(1.0f - u, 0.75f)) + 0.085f * smoothstepf(0.65f, 1.0f, u)) * tailPinch;

    bp.yTop = yCenter + hTop;
    bp.yBot = yCenter - hBot;

    // Laterally compressed Betta flank with subtle gill-cover bulge, sleekly pinching into tail fin
    float gillBulge = 0.022f * expf(-powf((u - 0.22f) / 0.072f, 2.0f));
    float widthBase = 0.008f + 0.188f * snoutTaper + 0.022f * smoothstepf(0.55f, 0.92f, u) + gillBulge;
    bp.halfW = widthBase * (1.0f - 0.68f * smoothstepf(0.84f, 1.0f, u));
    return bp;
}

static void buildHalfmoonBetta(FishMeshBuilder& opaque, FishMeshBuilder& fins) {
    // 1. Sculpted body & head loft
    opaque.addPatch(88, 52, 0, 1.0f,
        [](float u, float v) {
            BodyProfile bp = sampleBody(u);
            float theta = v * 2.0f * PI;
            float sy = sinf(theta);
            float cz = cosf(theta);
            float yMid = 0.5f * (bp.yTop + bp.yBot);
            float yRad = 0.5f * (bp.yTop - bp.yBot);
            // Slightly sharper dorsal/ventral keel
            float pinch = 1.0f - 0.08f * sy * sy;
            return Vector3{bp.x, yMid + sy * yRad, cz * bp.halfW * pinch};
        },
        [](float u, float) { return u; });

    // 2. Socketed eyes (computed directly from bodyHalfWidth so they sit flush)
    const float eyeU = 0.135f;
    BodyProfile eyeBp = sampleBody(eyeU);
    float eyeY = 0.5f * (eyeBp.yTop + eyeBp.yBot) + 0.045f;
    float eyeZBase = eyeBp.halfW * 0.80f;

    for (float side : {-1.0f, 1.0f}) {
        auto addSphere = [&](int partId, float r, float xOff, float yOff, float zOff) {
            opaque.addPatch(18, 12, partId, side,
                [=](float u, float v) {
                    float phi = u * 2.0f * PI;
                    float lat = (v - 0.5f) * PI;
                    return Vector3{
                        eyeBp.x + xOff + r * cosf(lat) * cosf(phi),
                        eyeY + yOff + r * sinf(lat),
                        side * (eyeZBase + zOff) + r * cosf(lat) * sinf(phi)
                    };
                },
                [](float, float) { return 0.0f; });
        };
        addSphere(5, 0.072f, 0.0f, 0.0f, 0.005f);   // Copper-gold iris sphere
        addSphere(6, 0.044f, 0.006f, 0.0f, 0.046f); // Glossy dark cornea/pupil
    }

    // 3. Subtle chin beard / gill flare membrane (classic Betta silhouette detail)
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

    // 4. Halfmoon Caudal (Tail) Fin: 180-degree fan emerging seamlessly from sleek peduncle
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

    // 5. Dorsal & Anal Curtain Fins (long sweeping drapes overlapping the peduncle smoothly)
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
    addCurtainFin(1.0f, 0.36f, 0.96f, 0.50f, 1.12f, 70.0f);  // Dorsal
    addCurtainFin(-1.0f, 0.33f, 0.97f, 0.58f, 1.24f, 76.0f); // Anal

    // 6. Ventral (Pelvic) Ribbon Fins & Pectoral Butterfly Fans
    for (float side : {-1.0f, 1.0f}) {
        BodyProfile vbp = sampleBody(0.25f);
        float lenScale = (side > 0.0f) ? 1.0f : 0.92f;
        fins.addPatch(8, 24, 3, side,
            [=](float u, float v) {
                float w = 0.17f * (1.0f - v * 0.85f);
                float sweepBack = -0.58f * powf(v, 1.32f);
                float curveOut = side * (0.045f + 0.125f * powf(v, 0.92f));
                return Vector3{
                    vbp.x + (u - 0.5f) * w + sweepBack,
                    vbp.yBot * 0.84f - 0.96f * lenScale * v,
                    curveOut + sinf(v * PI) * 0.024f * side
                };
            },
            [](float, float v) { return v; });

        BodyProfile pbp = sampleBody(0.25f);
        fins.addPatch(18, 12, 4, side,
            [=](float u, float v) {
                float fan = Lerp(-58.0f, 40.0f, u) * DEG2RAD;
                float edge = 1.0f + 0.04f * sinf(u * 10.0f * PI);
                float r = 0.42f * edge * v;
                return Vector3{
                    pbp.x - 0.04f - cosf(fan) * r,
                    -0.06f + sinf(fan) * r,
                    side * (pbp.halfW * 0.72f + 0.52f * r)
                };
            },
            [](float, float v) { return v; });
    }
}

// ============================================================================
// Main Application
// ============================================================================

int main() {
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(1280, 720, "Betta (AI Original) - C++ / raylib");

    // Fullscreen quad for volumetric underwater studio backdrop
    Shader bgShader = LoadShaderFromMemory(BACKDROP_VS, BACKDROP_FS);
    int bgTimeLoc = GetShaderLocation(bgShader, "uTime");

    // Procedural Halfmoon Betta meshes
    FishMeshBuilder opaqueBuilder, finBuilder;
    buildHalfmoonBetta(opaqueBuilder, finBuilder);
    Mesh opaqueMesh = opaqueBuilder.buildAndUpload();
    Mesh finMesh = finBuilder.buildAndUpload();

    Shader fishShader = LoadShaderFromMemory(FISH_VS, FISH_FS);
    int fishTimeLoc  = GetShaderLocation(fishShader, "uTime");
    int fishPhaseLoc = GetShaderLocation(fishShader, "uPhase");
    int fishFlareLoc = GetShaderLocation(fishShader, "uFlare");
    int fishViewLoc  = GetShaderLocation(fishShader, "uViewPos");

    Material fishMat = LoadMaterialDefault();
    fishMat.shader = fishShader;

    Camera3D cam = {{0.0f, 0.0f, 6.2f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, 42.0f, CAMERA_PERSPECTIVE};
    float yaw = 0.32f, pitch = 0.10f, dist = 6.2f;
    int fishCount = 1;
    bool paused = false;
    bool flareTarget = false;
    float flareAmt = 0.0f;
    double simTime = 0.0;
    double lastFrame = GetTime();

    auto fishTransform = [&](int i, float t) {
        if (i == 0) {
            float bob = sinf(t * 1.15f) * 0.085f;
            float swayYaw = sinf(t * 0.55f) * 0.14f;
            float tiltZ = sinf(t * 0.85f) * 0.03f;
            Matrix r = MatrixMultiply(MatrixRotateZ(tiltZ), MatrixRotateY(swayYaw));
            return MatrixMultiply(r, MatrixTranslate(0.0f, bob, 0.0f));
        }
        int cols = 8;
        float col = static_cast<float>((i + 3) % cols) - 3.0f;
        float row = static_cast<float>((i / cols + 2) % 5) - 2.0f;
        float depth = -3.4f - static_cast<float>(i / 40) * 2.8f;
        float x = col * 3.4f + sinf(t * 0.4f + i * 1.7f) * 0.18f;
        float y = row * 2.3f + sinf(t * 1.1f + i * 1.3f) * 0.12f;
        float sway = sinf(t * 0.6f + i * 2.1f) * 0.20f;
        return MatrixMultiply(MatrixRotateY(sway), MatrixTranslate(x, y, depth));
    };

    while (!WindowShouldClose()) {
        double now = GetTime();
        float dt = static_cast<float>(std::min(now - lastFrame, 0.1));
        lastFrame = now;
        if (!paused) simTime += dt;
        float t = static_cast<float>(simTime);

        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            Vector2 delta = GetMouseDelta();
            yaw -= delta.x * 0.0065f;
            pitch = Clamp(pitch + delta.y * 0.0065f, -1.28f, 1.28f);
        }
        dist = Clamp(dist - GetMouseWheelMove() * 0.42f, 2.6f, 24.0f);
        if (IsKeyPressed(KEY_UP)) fishCount = (fishCount < 512) ? fishCount * 2 : 512;
        if (IsKeyPressed(KEY_DOWN)) fishCount = (fishCount > 1) ? fishCount / 2 : 1;
        if (IsKeyPressed(KEY_SPACE)) paused = !paused;
        if (IsKeyPressed(KEY_F)) flareTarget = !flareTarget;
        if (IsKeyPressed(KEY_R)) { yaw = 0.32f; pitch = 0.10f; dist = 6.2f; }

        flareAmt = Lerp(flareAmt, flareTarget ? 1.0f : 0.0f, Clamp(dt * 4.5f, 0.0f, 1.0f));

        cam.position = {
            sinf(yaw) * cosf(pitch) * dist,
            sinf(pitch) * dist,
            cosf(yaw) * cosf(pitch) * dist
        };

        SetShaderValue(bgShader, bgTimeLoc, &t, SHADER_UNIFORM_FLOAT);
        SetShaderValue(fishShader, fishTimeLoc, &t, SHADER_UNIFORM_FLOAT);
        SetShaderValue(fishShader, fishFlareLoc, &flareAmt, SHADER_UNIFORM_FLOAT);
        SetShaderValue(fishShader, fishViewLoc, &cam.position, SHADER_UNIFORM_VEC3);

        BeginDrawing();
        ClearBackground(BLACK);

        // Fullscreen volumetric underwater backdrop
        rlDrawRenderBatchActive();
        rlDisableDepthTest();
        rlDisableDepthMask();
        BeginShaderMode(bgShader);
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
        rlDisableBackfaceCulling();

        // Pass 1: Opaque body, eyes, and gill armor
        for (int i = 0; i < fishCount; ++i) {
            float phase = i * 1.37f;
            SetShaderValue(fishShader, fishPhaseLoc, &phase, SHADER_UNIFORM_FLOAT);
            DrawMesh(opaqueMesh, fishMat, fishTransform(i, t));
        }

        // Ambient micro-bubbles & plankton motes
        for (int i = 0; i < 48; ++i) {
            float speed = 0.22f + (i % 6) * 0.06f;
            float y = fmodf(t * speed + i * 0.41f, 6.4f) - 3.2f;
            float x = sinf(i * 11.7f) * 4.5f + sinf(t * 1.4f + i) * 0.08f;
            float z = cosf(i * 8.3f) * 2.5f - 1.1f;
            float radius = 0.012f + (i % 3) * 0.009f;
            DrawSphereWires({x, y, z}, radius, 5, 8, Fade(Color{150, 225, 255, 255}, 0.28f));
        }
        rlDrawRenderBatchActive();

        // Pass 2: Translucent silk fins (depth writes disabled for smooth layering)
        rlDisableDepthMask();
        for (int i = fishCount - 1; i >= 0; --i) {
            float phase = i * 1.37f;
            SetShaderValue(fishShader, fishPhaseLoc, &phase, SHADER_UNIFORM_FLOAT);
            DrawMesh(finMesh, fishMat, fishTransform(i, t));
        }
        rlEnableDepthMask();
        rlEnableBackfaceCulling();
        EndMode3D();

        double cpuMs = (GetTime() - now) * 1000.0;
        DrawText(TextFormat("FPS %d | fish %d | CPU %.2f ms%s%s",
                            GetFPS(), fishCount, cpuMs,
                            paused ? " [PAUSED]" : "",
                            flareTarget ? " [FLARE]" : ""),
                 16, 16, 20, RAYWHITE);
        DrawText("Drag: orbit | Wheel: zoom | Up/Down: count | F: flare | Space: pause | R: reset",
                 16, 42, 17, Color{180, 205, 220, 220});
        EndDrawing();
    }

    UnloadMesh(opaqueMesh);
    UnloadMesh(finMesh);
    UnloadMaterial(fishMat);
    UnloadShader(bgShader);
    CloseWindow();
    return 0;
}
