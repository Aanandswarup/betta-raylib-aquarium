#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <cmath>
#include <functional>
#include <vector>

// ---------- Shaders ----------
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

// ---------- Procedural geometry ----------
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

    // Eyes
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

    // Halfmoon tail
    fins.surface(70, 30, 1, [](float u, float v) {
        float th = Lerp(-85.0f, 85.0f, u) * DEG2RAD;
        float len = 1.25f * (1.0f + 0.035f * sinf(u * 55.0f) + 0.05f * sinf(u * 17.0f));
        return Vector3{-0.86f - cosf(th) * len * v,
                       (u - 0.5f) * 0.26f + sinf(th) * len * v - 0.15f * v * v, 0.0f};
    });

    // Dorsal (top) and anal (bottom) fins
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
        // Long ventral fins
        fins.surface(6, 24, 1, [=](float u, float v) {
            float width = 0.14f * (1.0f - v * 0.8f);
            return Vector3{bodyX(0.3f) + (u - 0.5f) * width - 0.4f * v * v,
                           -bodyH(0.3f) * 0.85f - 0.85f * v,
                           s * (0.07f + 0.10f * v)};
        });
        // Pectoral fins
        fins.surface(16, 10, 4, [=](float u, float v) {
            float th = Lerp(-55.0f, 35.0f, u) * DEG2RAD, len = 0.36f * v;
            return Vector3{0.60f - cosf(th) * len, -0.08f + sinf(th) * len,
                           s * (bodyH(0.29f) * 0.48f + 0.55f * len)};
        });
    }
}

int main() {
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(1280, 720, "Bita - C++ / raylib");

    Builder sb, fb;
    buildFish(sb, fb);
    Mesh solid = sb.upload(), fins = fb.upload();

    Shader shader = LoadShaderFromMemory(VS, FS);
    int timeLoc = GetShaderLocation(shader, "uTime");
    int viewLoc = GetShaderLocation(shader, "uViewPos");
    Material mat = LoadMaterialDefault();
    mat.shader = shader;

    Camera3D cam = {{0, 0, 6}, {0, 0, 0}, {0, 1, 0}, 45.0f, CAMERA_PERSPECTIVE};
    float yaw = 0.3f, pitch = 0.1f, dist = 6.0f;
    int count = 1;

    while (!WindowShouldClose()) {
        double start = GetTime();
        float t = (float)start;

        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            yaw -= GetMouseDelta().x * 0.006f;
            pitch = Clamp(pitch + GetMouseDelta().y * 0.006f, -1.3f, 1.3f);
        }
        dist = Clamp(dist - GetMouseWheelMove() * 0.4f, 2.5f, 25.0f);
        if (IsKeyPressed(KEY_UP)) count = count < 512 ? count * 2 : count;
        if (IsKeyPressed(KEY_DOWN)) count = count > 1 ? count / 2 : 1;

        cam.position = {sinf(yaw) * cosf(pitch) * dist, sinf(pitch) * dist,
                        cosf(yaw) * cosf(pitch) * dist};
        SetShaderValue(shader, timeLoc, &t, SHADER_UNIFORM_FLOAT);
        SetShaderValue(shader, viewLoc, &cam.position, SHADER_UNIFORM_VEC3);

        auto place = [&](int i) {
            float col = (float)((i + 3) % 8) - 3, row = (float)((i / 8 + 2) % 5) - 2;
            Vector3 p = i == 0 ? Vector3{0, 0, 0}
                               : Vector3{col * 3.2f, row * 2.2f, -3.0f - (i / 40) * 2.5f};
            p.y += sinf(t * 1.3f + i) * 0.08f;
            return MatrixMultiply(MatrixRotateY(sinf(t * 0.5f + i) * 0.15f),
                                  MatrixTranslate(p.x, p.y, p.z));
        };

        BeginDrawing();
        ClearBackground(BLACK);
        DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(),
                               {10, 55, 80, 255}, {2, 8, 18, 255});
        BeginMode3D(cam);
        rlDisableBackfaceCulling();

        for (int i = 0; i < count; i++) DrawMesh(solid, mat, place(i));

        for (int i = 0; i < 40; i++) {
            float y = fmodf(t * (0.3f + (i % 5) * 0.08f) + i * 0.37f, 6.0f) - 3.0f;
            Vector3 p = {sinf(i * 12.9f) * 4 + sinf(t * 2 + i) * 0.05f, y, cosf(i * 7.7f) * 2 - 1};
            DrawSphereWires(p, 0.015f + (i % 3) * 0.008f, 5, 8, Fade(SKYBLUE, 0.35f));
        }
        rlDrawRenderBatchActive();

        rlDisableDepthMask();   // translucent fins go last
        for (int i = count - 1; i >= 0; i--) DrawMesh(fins, mat, place(i));
        rlEnableDepthMask();
        EndMode3D();

        DrawText(TextFormat("FPS %d | fish %d | CPU %.2f ms", GetFPS(), count,
                            (GetTime() - start) * 1000.0), 16, 16, 20, RAYWHITE);
        DrawText("Drag: orbit | Wheel: zoom | Up/Down: more/less fish", 16, 42, 18, GRAY);
        EndDrawing();
    }

    UnloadMesh(solid);
    UnloadMesh(fins);
    UnloadMaterial(mat);   // also unloads the shader
    CloseWindow();
}
