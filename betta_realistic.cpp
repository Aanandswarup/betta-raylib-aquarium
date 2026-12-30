#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

// ============================================================================
// Realistic Halfmoon Betta splendens (Macro Studio Edition) - Iteration 15
// High-end Look-Dev Architecture:
//  - 1536x768 seamless mipmapped PBR body atlas with organic staggered cycloid
//    scales (no heavy mortar grid!), smooth forehead-to-snout dermal armor fade,
//    gracefully curved operculum flap, delicate tubular nares, brow-shaded eye
//    socket (no blister ring!), and taller tapered caudal peduncle blend.
//  - 1536x768 spline-traced 3D lepidotrichia rays with transverse joint nodes,
//    smooth organic D-plume curves, darker silhouette rays under backlight, and
//    true deep ruby-scarlet Beer-Lambert webbing transmission (zero salmon!).
//  - Broad rounded gossamer hyaline pectoral paddles + soft-edged silk drape.
//  - Offscreen RenderTexture2D macro post-process: bloom, peripheral DOF, dust.
// ============================================================================

namespace RealFish {

static inline float h2(int x, int y) {
    unsigned int n = (unsigned int)(x * 374761393 + y * 668265263);
    n = (n ^ (n >> 13)) * 1274126177u;
    return ((n ^ (n >> 16)) & 0xFFFFFF) / (float)0x1000000;
}

static float vNoise(float x, float y) {
    int ix = (int)floorf(x), iy = (int)floorf(y);
    float fx = x - ix, fy = y - iy;
    float ux = fx * fx * (3.0f - 2.0f * fx);
    float uy = fy * fy * (3.0f - 2.0f * fy);
    return Lerp(Lerp(h2(ix, iy), h2(ix + 1, iy), ux),
                Lerp(h2(ix, iy + 1), h2(ix + 1, iy + 1), ux), uy);
}

static float fbmCpu(float x, float y, int oct = 4) {
    float v = 0.0f, a = 0.5f;
    for (int i = 0; i < oct; ++i) {
        v += a * vNoise(x, y);
        x = x * 2.04f + 13.7f;
        y = y * 2.04f + 7.1f;
        a *= 0.5f;
    }
    return v;
}

static float sstep(float e0, float e1, float x) {
    float t = Clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static Texture2D uploadRGBA(const std::vector<unsigned char>& px, int w, int h, bool repeat) {
    Image img = {};
    img.data = MemAlloc((unsigned int)px.size());
    std::memcpy(img.data, px.data(), px.size());
    img.width = w; img.height = h; img.mipmaps = 1;
    img.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    Texture2D tex = LoadTextureFromImage(img);
    UnloadImage(img);
    GenTextureMipmaps(&tex);
    SetTextureFilter(tex, TEXTURE_FILTER_ANISOTROPIC_16X);
    SetTextureWrap(tex, repeat ? TEXTURE_WRAP_REPEAT : TEXTURE_WRAP_CLAMP);
    return tex;
}

struct BodyMaps { Texture2D albedo, normal, pbr; };

static BodyMaps bakeBodyMaps() {
    const int W = 1536, H = 768;
    std::vector<float> height(W * H, 0.0f);
    std::vector<unsigned char> alb(W * H * 4), nrm(W * H * 4), pbr(W * H * 4);

    auto sampleScales = [&](float u, float v, float freqX, float freqY, float jitter,
                            float& outH, float& outRimAO, float& outSeed, float& outSeed2, float& outCrown, float& outBorder) {
        float px = u * freqX, py = v * freqY;
        float bestH = -10.0f, bestAO = 1.0f, bestSeed = 0.5f, bestSeed2 = 0.5f, bestCrown = 0.0f, bestBorder = 0.0f;
        int ic = (int)floorf(px);
        for (int dc = -1; dc <= 1; ++dc) {
            int col = ic + dc;
            float stagger = ((col & 1) != 0) ? 0.5f : 0.0f;
            int ir = (int)floorf(py - stagger);
            for (int dr = -1; dr <= 1; ++dr) {
                int row = ir + dr;
                int rowW = ((row % (int)freqY) + (int)freqY) % (int)freqY;
                float seed  = h2(col * 3 + 7, rowW * 5 + 13);
                float seed2 = h2(col * 11 + 3, rowW * 7 + 19);
                float cx = col + 0.5f + (seed - 0.5f) * jitter;
                float cy = row + stagger + 0.5f + (seed2 - 0.5f) * jitter;
                float dx = px - cx;
                float dy = py - cy;
                while (dy >  0.5f * freqY) dy -= freqY;
                while (dy < -0.5f * freqY) dy += freqY;

                // True overlapping diamond-crescent cycloid shingle with circuli growth rings!
                float diamond = fabsf(dx * 0.92f) + fabsf(dy * 0.80f) * 0.38f;
                float sx = dx * 1.06f, sy = dy * 0.96f;
                float r = sqrtf(sx * sx + sy * sy) * 0.78f + diamond * 0.25f;
                float rad = 0.71f + (seed - 0.5f) * 0.055f;
                if (r < rad) {
                    float t = r / rad;
                    // Sleek overlapping crescent cycloid shingle (soft bevel, zero black mortar grid!)
                    float ramp = Clamp((sx / rad + 0.85f) * 0.60f, 0.0f, 1.0f);
                    float order = (1.0f - cx / freqX) * 0.42f;
                    float bevel = sstep(0.0f, 0.28f, 1.0f - t);
                    float trailLip = expf(-powf((t - 0.82f) / 0.11f, 2.0f)) * sstep(-0.20f, 0.45f, sx / rad) * 0.11f;
                    float dome = (0.42f + 0.58f * ramp) * bevel + trailLip;
                    float h = dome * 0.76f + order * 0.24f;
                    if (h > bestH) {
                        bestH = h; bestSeed = seed; bestSeed2 = seed2;
                        bestCrown = Clamp(0.46f + 0.54f * ramp - 0.12f * t * t + trailLip * 0.4f, 0.0f, 1.0f);
                        float postEdge = sstep(0.72f, 0.99f, t) * sstep(-0.30f, 0.40f, sx / rad);
                        bestBorder = sstep(0.80f, 0.99f, t);
                        bestAO = 1.0f - Clamp(0.38f * postEdge + 0.12f * bestBorder, 0.0f, 0.46f);
                    }
                }
            }
        }
        outH = fmaxf(bestH, 0.0f);
        outRimAO = bestAO; outSeed = bestSeed; outSeed2 = bestSeed2; outCrown = bestCrown; outBorder = bestBorder;
    };

    for (int y = 0; y < H; ++y) {
        float v = (y + 0.5f) / H;
        // Seam cleanly on bottom belly keel (-PI/2)
        float th = v * 2.0f * PI - 0.5f * PI;
        float sy = sinf(th), cz = cosf(th);
        float absSy = fabsf(sy);

        for (int x = 0; x < W; ++x) {
            float u = (x + 0.5f) / W;

            // Gracefully swept backward-curved operculum margin (no stiff straight vertical slice!)
            float gillU = 0.282f + 0.112f * sy * sy + 0.048f * fmaxf(sy, 0.0f) - 0.040f * fmaxf(-sy, 0.0f);
            float preOpU = gillU - 0.072f + 0.024f * sy * sy;
            float opercArc = sstep(0.95f, 0.28f, absSy);

            // Curved overlapping caudal peduncle scale arc (eliminates vertical butt-cap seam!)
            float pedEdge = 0.89f - 0.055f * sy * sy + 0.014f * sinf(th * 6.0f);
            float bodyScaleMask = sstep(gillU - 0.036f, gillU + 0.042f, u) * (1.0f - sstep(pedEdge, pedEdge + 0.11f, u));
            float headMask = 1.0f - sstep(gillU - 0.036f, gillU + 0.042f, u);
            float snoutMask = 1.0f - sstep(0.030f, 0.125f, u);

            float gillCrease = expf(-powf((u - gillU) / 0.0085f, 2.0f)) * opercArc;
            float gillLip    = expf(-powf((u - (gillU - 0.012f)) / 0.012f, 2.0f)) * opercArc;
            float preOp      = expf(-powf((u - preOpU) / 0.011f, 2.0f)) * sstep(0.82f, 0.24f, absSy) * sstep(0.18f, -0.18f, sy);

            float hB, aoB, sB, s2B, crB, bdB;
            sampleScales(u, v, 31.0f, 25.0f, 0.14f, hB, aoB, sB, s2B, crB, bdB);

            // Fine organic iridescent armor scales sweeping smoothly forward across cheek, crown & brow!
            float hH, aoH, sH, s2H, crH, bdH;
            sampleScales(u, v, 39.0f, 32.0f, 0.26f, hH, aoH, sH, s2H, crH, bdH);
            float armorNoise = fbmCpu(u * 22.0f, sy * 10.0f, 3);
            float headArmor = headMask * sstep(0.025f, 0.135f, u + (armorNoise - 0.5f) * 0.055f)
                            * (0.45f + 0.40f * sstep(0.0f, 0.85f, 1.0f - absSy * 0.65f));

            float skinN = fbmCpu(u * 46.0f, sy * 9.0f + cz * 9.0f, 4);
            float poreN = fbmCpu(u * 175.0f, sy * 36.0f + cz * 36.0f, 3);
            float microPore = sstep(0.56f, 0.84f, poreN) * snoutMask;

            // Delicate tiny paired tubular nares ahead of the eye (no giant punched hole!)
            float dNx = (u - 0.088f) / 0.0046f, dNy = (sy - 0.26f) / 0.032f;
            float rNos = dNx * dNx + dNy * dNy;
            float nostril = expf(-rNos) * sstep(0.36f, 0.78f, fabsf(cz));

            // Soft natural socket shading (NO glossy blister ring under the eye!)
            float dEye = sqrtf(powf((u - 0.132f) / 0.035f, 2.0f) + powf((sy - 0.21f) / 0.150f, 2.0f));

            float mouthLine = 0.052f - u * 0.40f;
            float dMouth = fabsf(sy - mouthLine);
            float mouthCleft = (1.0f - sstep(0.015f, 0.098f, u)) * expf(-powf(dMouth / 0.022f, 2.0f));
            float lipRoll    = (1.0f - sstep(0.015f, 0.108f, u)) * expf(-powf((dMouth - 0.050f) / 0.028f, 2.0f));

            float latY = 0.25f + 0.055f * sinf(u * 6.2f);
            float poreDot = sstep(0.62f, 0.94f, sinf(u * 165.0f));
            float latLine = expf(-powf((sy - latY) / 0.018f, 2.0f)) * bodyScaleMask * (1.0f - sstep(0.84f, 0.96f, u)) * poreDot;

            float totalH = hB * 0.85f * bodyScaleMask
                         + hH * 0.40f * headArmor
                         + (skinN - 0.5f) * 0.055f
                         + (poreN - 0.5f) * (0.045f + 0.095f * snoutMask) - microPore * 0.10f
                         + gillLip * 0.36f - gillCrease * 0.48f - preOp * 0.20f
                         + lipRoll * 0.30f - mouthCleft * 0.52f - nostril * 0.45f - latLine * 0.18f;
            float peduncleMask = sstep(pedEdge, 1.0f, u);
            totalH *= (1.0f - 0.46f * peduncleMask);
            height[y * W + x] = totalH;

            // Coherent jewel iridescence: smooth flank-driven royal sapphire <-> emerald-teal <-> deep indigo
            float seed  = Lerp(sB, sH, headMask);
            float cr    = Lerp(crB, crH, headMask * 0.5f);
            float bd    = Lerp(bdB, bdH * 0.45f, headMask);
            float ao    = Lerp(aoB, Lerp(1.0f, aoH, headArmor * 0.65f), headMask);

            float dorsalMel = sstep(0.32f, 0.94f, sy);
            float bellyFade = sstep(-0.36f, -0.92f, sy);
            float midFlank = expf(-powf((sy + 0.02f) / 0.52f, 2.0f));
            float lowFlow = fbmCpu(u * 6.5f + 2.1f, sy * 3.2f, 3);
            float tealFlow = Clamp(midFlank * 0.62f + (lowFlow - 0.5f) * 0.36f + (seed - 0.5f) * 0.14f, 0.0f, 1.0f);
            float pR = Lerp(10.0f, 16.0f, tealFlow);
            float pG = Lerp(46.0f, 108.0f, tealFlow);
            float pB = Lerp(126.0f, 164.0f, tealFlow);

            // Soft natural scale edges (zero harsh black chainmail grid lines!)
            float bR = Lerp(8.0f,  pR, 0.46f + 0.54f * cr * (1.0f - bd * 0.42f));
            float bG = Lerp(16.0f, pG, 0.44f + 0.56f * cr * (1.0f - bd * 0.44f));
            float bB = Lerp(36.0f, pB, 0.48f + 0.52f * cr * (1.0f - bd * 0.36f));

            // Dorsal obsidian saddle & warm slate-violet belly
            bR = Lerp(bR, 12.0f, dorsalMel * 0.72f);
            bG = Lerp(bG, 20.0f, dorsalMel * 0.72f);
            bB = Lerp(bB, 38.0f, dorsalMel * 0.58f);
            bR = Lerp(bR, bR * 0.82f + 8.0f, bellyFade * 0.38f);
            bG = Lerp(bG, bG * 0.76f + 5.0f, bellyFade * 0.38f);
            bB = Lerp(bB, bB * 0.86f + 14.0f, bellyFade * 0.28f);

            // Seamless organic transition to deep indigo-cobalt sheath over caudal root
            float collar = sstep(pedEdge - 0.06f, 1.0f, u);
            bR = Lerp(bR, 10.0f, collar * 0.86f);
            bG = Lerp(bG, 28.0f, collar * 0.86f);
            bB = Lerp(bB, 98.0f, collar * 0.86f);

            // Smooth coherent iridescent head plates (tight ±6% variance, ZERO camo confetti!) fading into dark lips
            float snoutDark = sstep(0.18f, 0.025f, u);
            float hTone = Lerp(0.62f, 0.94f, headArmor * crH * (0.90f + 0.10f * sH));
            float hdR = Lerp(10.0f, Lerp(12.0f, 15.0f, sH), hTone);
            float hdG = Lerp(24.0f, Lerp(56.0f, 68.0f, sH), hTone);
            float hdB = Lerp(54.0f, Lerp(116.0f, 130.0f, sH), hTone);
            hdR = Lerp(hdR, 12.0f, snoutDark * 0.82f);
            hdG = Lerp(hdG, 14.0f, snoutDark * 0.82f);
            hdB = Lerp(hdB, 28.0f, snoutDark * 0.74f);

            float outR = Lerp(bR, hdR, headMask);
            float outG = Lerp(bG, hdG, headMask);
            float outB = Lerp(bB, hdB, headMask);

            float darkAO = ao * (1.0f - 0.44f * gillCrease - 0.20f * preOp
                                      - 0.74f * mouthCleft - 0.62f * nostril - 0.24f * latLine);
            outR *= darkAO; outG *= darkAO; outB *= darkAO;

            // Gentle tight upper-socket brow darkening around eye (no bruise, no blister!)
            float eyeAO = sstep(0.76f, 0.96f, dEye);
            float eyeMask = Lerp(0.55f, 1.0f, Lerp(1.0f, eyeAO, sstep(0.45f, 0.80f, fabsf(cz))));
            outR *= eyeMask; outG *= eyeMask; outB *= eyeMask;

            float iridMask = Clamp((bodyScaleMask * (0.45f + 0.55f * crB) + headArmor * 0.72f) * (1.0f - snoutMask * 0.82f), 0.0f, 1.0f);
            float rough = Lerp(0.40f, 0.22f, iridMask * (0.72f + 0.28f * seed));
            rough = Lerp(rough, 0.52f, snoutMask * 0.82f);
            rough = Clamp(rough + (poreN - 0.5f) * 0.08f + microPore * 0.06f, 0.20f, 0.66f);

            int idx = (y * W + x) * 4;
            alb[idx + 0] = (unsigned char)Clamp(outR, 0, 255);
            alb[idx + 1] = (unsigned char)Clamp(outG, 0, 255);
            alb[idx + 2] = (unsigned char)Clamp(outB, 0, 255);
            alb[idx + 3] = (unsigned char)Clamp(iridMask * 255.0f, 0, 255);
            pbr[idx + 0] = (unsigned char)Clamp(rough * 255.0f, 0, 255);
            pbr[idx + 1] = (unsigned char)Clamp(darkAO * 255.0f, 0, 255);
            pbr[idx + 2] = (unsigned char)Clamp(snoutMask * 255.0f, 0, 255);
            pbr[idx + 3] = 255;
        }
    }

    const float bumpScale = 3.6f;
    for (int y = 0; y < H; ++y) {
        int ym = (y - 1 + H) % H, yp = (y + 1) % H;
        for (int x = 0; x < W; ++x) {
            int xm = std::max(x - 1, 0), xp = std::min(x + 1, W - 1);
            float dx = (height[y * W + xp] - height[y * W + xm]) * bumpScale;
            float dy = (height[yp * W + x] - height[ym * W + x]) * bumpScale;
            Vector3 n = Vector3Normalize({-dx, -dy, 1.0f});
            int idx = (y * W + x) * 4;
            nrm[idx + 0] = (unsigned char)Clamp((n.x * 0.5f + 0.5f) * 255.0f, 0, 255);
            nrm[idx + 1] = (unsigned char)Clamp((n.y * 0.5f + 0.5f) * 255.0f, 0, 255);
            nrm[idx + 2] = (unsigned char)Clamp((n.z * 0.5f + 0.5f) * 255.0f, 0, 255);
            nrm[idx + 3] = 255;
        }
    }

    return {uploadRGBA(alb, W, H, true), uploadRGBA(nrm, W, H, true), uploadRGBA(pbr, W, H, true)};
}

struct FinMaps {
    Texture2D albedo, normal, sss;
    std::vector<float> rimScallop;
};

static FinMaps bakeFinMaps(int nPrimary, float colorSplitBias) {
    const int W = 1536, H = 768;
    std::vector<float> rayField(W * H, 0.0f);
    std::vector<float> jointField(W * H, 1.0f);
    std::vector<float> rayTips;

    auto addBranch = [&](float u0, float v0, float u1, float v1, float w0, float w1, float phase) {
        int steps = std::max((int)((v1 - v0) * H * 1.4f), 16);
        for (int s = 0; s <= steps; ++s) {
            float t = (float)s / steps;
            float v = Lerp(v0, v1, t);
            float curve = sinf(t * PI) * sinf(phase) * 0.0040f + sinf(v * 4.5f + phase) * 0.0028f * v;
            float u = Lerp(u0, u1, t * t * (1.35f - 0.35f * t)) + curve;
            float w = Lerp(w0, w1, t);
            // Distinct gentle bamboo-like lepidotrichia joint nodes (swollen annuli every ~5.5%!)
            float annWave = sinf(v * 110.0f + phase);
            float ann = 0.88f + 0.12f * sstep(-0.20f, 0.65f, annWave);
            float wNode = w * (1.0f + 0.08f * sstep(0.65f, 1.0f, annWave));

            int py = (int)(v * (H - 1));
            int pxC = (int)(u * (W - 1));
            int rad = (int)ceilf(wNode * W * 1.5f) + 2;
            for (int dx = -rad; dx <= rad; ++dx) {
                int px = pxC + dx;
                if (px < 0 || px >= W || py < 0 || py >= H) continue;
                float d = fabsf((float)dx / W) / fmaxf(wNode, 0.0007f);
                if (d < 1.15f) {
                    float profile = sqrtf(fmaxf(1.0f - fminf(d, 1.0f) * fminf(d, 1.0f), 0.0f));
                    int idx = py * W + px;
                    if (profile > rayField[idx]) {
                        rayField[idx] = profile;
                        jointField[idx] = ann;
                    }
                }
            }
        }
    };

    for (int i = 0; i < nPrimary; ++i) {
        float uBase = (i + 0.5f) / nPrimary;
        float seed = h2(i * 17 + 3, nPrimary * 5 + 9);
        float spread = (0.48f / nPrimary) * (0.86f + 0.28f * seed);
        // Organically staggered Y-fork radii per ray (no stamped chevron ring!)
        float f1v = 0.17f + seed * 0.24f;
        float uSplit = uBase + (seed - 0.5f) * 0.012f;
        addBranch(uBase, 0.0f, uSplit, f1v, 0.0125f, 0.0085f, seed * 6.28f);

        for (int s2 : {-1, 1}) {
            float sSeed = h2(i * 31 + s2 + 11, 29);
            float f2v = f1v + 0.20f + sSeed * 0.24f;
            float u2 = uSplit + s2 * spread * (0.46f + 0.12f * sSeed);
            addBranch(uSplit, f1v - 0.02f, u2, f2v, 0.0080f, 0.0050f, sSeed * 6.28f);
            for (int s3 : {-1, 1}) {
                float tSeed = h2(i * 53 + s2 * 7 + s3 + 19, 43);
                float u3 = u2 + s3 * spread * (0.24f + 0.07f * tSeed);
                addBranch(u2, f2v - 0.02f, u3, 1.0f, 0.0048f, 0.0024f, tSeed * 6.28f);
                rayTips.push_back(u3);
            }
        }
    }

    const int rimSamples = 256;
    std::vector<float> rimScallop(rimSamples, 0.97f);
    for (int i = 0; i < rimSamples; ++i) {
        float u = (float)i / (rimSamples - 1);
        float minD = 10.0f;
        for (float tip : rayTips) minD = std::min(minD, fabsf(u - tip));
        float span = 0.5f / (nPrimary * 4.0f);
        // Smooth semicircular convex arches stretched cleanly between ray tips!
        float normD = Clamp(minD / fmaxf(span * 1.15f, 0.004f), 0.0f, 1.0f);
        float arch = sqrtf(fmaxf(1.0f - normD * normD, 0.0f));
        float cluster = 0.972f + 0.009f * sinf(u * nPrimary * PI * 2.0f + 1.1f);
        rimScallop[i] = cluster + 0.022f * arch;
    }

    std::vector<unsigned char> alb(W * H * 4), nrm(W * H * 4), sss(W * H * 4);
    std::vector<float> silkH(W * H, 0.0f);

    for (int y = 0; y < H; ++y) {
        float v = (y + 0.5f) / H;
        for (int x = 0; x < W; ++x) {
            float u = (x + 0.5f) / W;
            int idx = y * W + x;
            float rVal = rayField[idx];
            float jVal = jointField[idx];
            float n1 = fbmCpu(u * 20.0f, v * 11.0f, 4);
            float n2 = fbmCpu(u * 62.0f, v * 32.0f, 3);
            float collagen = sinf(v * 124.0f + n1 * 4.5f) * 0.5f + 0.5f;
            silkH[idx] = rVal * 1.18f * jVal + (collagen - 0.5f) * 0.07f * (1.0f - rVal);

            // Luminous organic flame transition: iridescent cobalt -> rich violet-wine -> translucent crimson
            // (Eliminates muddy dark stripe AND keeps rays glowing like sculpted glossy bony ribs, NEVER black sharpie!)
            float rayStreak = fbmCpu(u * 34.0f, 2.3f, 3) * 0.34f;
            float flame = sstep(0.14f + colorSplitBias, 0.84f + colorSplitBias,
                                v + (n1 - 0.5f) * 0.24f + (rayStreak - 0.17f) - rVal * 0.28f);

            // Rich jewel linear-intended hues (royal cobalt, deep berry-violet mid, saturated crimson-ruby edge)
            float wR = Lerp(Lerp(14.0f, 76.0f, sstep(0.0f, 0.52f, flame)), 162.0f, sstep(0.32f, 0.96f, flame));
            float wG = Lerp(Lerp(48.0f, 24.0f, sstep(0.0f, 0.55f, flame)),  18.0f, sstep(0.35f, 0.96f, flame));
            float wB = Lerp(Lerp(146.0f, 92.0f, sstep(0.0f, 0.58f, flame)), 34.0f, sstep(0.38f, 0.96f, flame));

            float speck = sstep(0.62f, 0.88f, n2) * (1.0f - flame * 0.35f);
            float valleyAO = 0.82f + 0.18f * rVal;
            wR *= valleyAO * (1.0f - 0.22f * speck);
            wG *= valleyAO * (1.0f - 0.22f * speck);
            wB *= valleyAO * (1.0f - 0.22f * speck);

            // Subtle darker melanistic edge rim + gossamer iridescent tip
            float darkTip = sstep(0.88f, 0.97f, v);
            wR = Lerp(wR, wR * 0.68f, darkTip * 0.48f);
            wG = Lerp(wG, wG * 0.62f, darkTip * 0.48f);
            wB = Lerp(wB, wB * 0.72f, darkTip * 0.40f);
            float edgeTip = sstep(0.96f, 1.0f, v);
            wR = Lerp(wR, 142.0f, edgeTip * 0.22f);
            wG = Lerp(wG, 152.0f, edgeTip * 0.20f);
            wB = Lerp(wB, 178.0f, edgeTip * 0.24f);

            // Plump glossy 3D bony rays: luminous metallic teal-cobalt -> glowing ruby-rose bone ridge (NO black lines!)
            float rBlend = sstep(0.28f, 0.90f, flame);
            float bR = Lerp(28.0f, 148.0f, rBlend) * (0.86f + 0.14f * jVal);
            float bG = Lerp(92.0f,  34.0f, rBlend) * (0.86f + 0.14f * jVal);
            float bB = Lerp(178.0f, 44.0f, rBlend) * (0.86f + 0.14f * jVal);
            float outR = Lerp(wR, bR, rVal * 0.62f);
            float outG = Lerp(wG, bG, rVal * 0.62f);
            float outB = Lerp(wB, bB, rVal * 0.62f);

            // Overlapping fleshy peduncle scale sheath along v = 0..0.18!
            float collar = 1.0f - sstep(0.0f, 0.18f, v);
            float collarSc = 0.5f + 0.5f * sinf(u * nPrimary * PI * 2.0f + sinf(v * 38.0f) * 0.25f);
            float cMask = collar * sstep(0.16f, 0.60f, collarSc * (1.0f - v * 4.5f) + collar * 0.64f);
            outR = Lerp(outR, 12.0f, cMask * 0.94f);
            outG = Lerp(outG, 36.0f, cMask * 0.94f);
            outB = Lerp(outB, 102.0f, cMask * 0.94f);

            float rootAO = Lerp(0.68f, 1.0f, sstep(0.0f, 0.16f, v));
            outR *= rootAO; outG *= rootAO; outB *= rootAO;

            // Smooth anti-aliased semicircular outer scallop alpha cutout aligned tightly to terminal ray tips
            float tipPos = rimScallop[(int)Clamp(u * (rimSamples - 1), 0.0f, (float)(rimSamples - 1))];
            float scallopCut = 1.0f - sstep(tipPos - 0.014f, tipPos + 0.002f, v);

            // Thick velvety inner base -> gossamer translucent outer silk fringe
            float webAlpha = Lerp(0.99f, 0.56f, sstep(0.36f, 0.98f, v));
            float alpha = Clamp((webAlpha + rVal * 0.28f + cMask * 0.45f) * scallopCut, 0.0f, 0.995f);

            // Physically true ray/webbing thickness: thick darker rays block backlight -> thin ruby webbing glows!
            float thickness = Clamp(0.10f + rVal * 0.78f + (1.0f - v) * 0.24f + cMask * 0.38f, 0.0f, 1.0f);
            float rough = Lerp(0.42f, 0.34f, rVal);

            int p = idx * 4;
            alb[p + 0] = (unsigned char)Clamp(outR, 0, 255);
            alb[p + 1] = (unsigned char)Clamp(outG, 0, 255);
            alb[p + 2] = (unsigned char)Clamp(outB, 0, 255);
            alb[p + 3] = (unsigned char)Clamp(alpha * 255.0f, 0, 255);
            sss[p + 0] = (unsigned char)Clamp(thickness * 255.0f, 0, 255);
            sss[p + 1] = (unsigned char)Clamp(rVal * 255.0f, 0, 255);
            sss[p + 2] = (unsigned char)Clamp(rough * 255.0f, 0, 255);
            sss[p + 3] = 255;
        }
    }

    const float bScale = 1.95f;
    for (int y = 0; y < H; ++y) {
        int ym = std::max(y - 1, 0), yp = std::min(y + 1, H - 1);
        for (int x = 0; x < W; ++x) {
            int xm = std::max(x - 1, 0), xp = std::min(x + 1, W - 1);
            float dx = (silkH[y * W + xp] - silkH[y * W + xm]) * bScale;
            float dy = (silkH[yp * W + x] - silkH[ym * W + x]) * bScale;
            Vector3 n = Vector3Normalize({-dx, -dy, 1.0f});
            int p = (y * W + x) * 4;
            nrm[p + 0] = (unsigned char)Clamp((n.x * 0.5f + 0.5f) * 255.0f, 0, 255);
            nrm[p + 1] = (unsigned char)Clamp((n.y * 0.5f + 0.5f) * 255.0f, 0, 255);
            nrm[p + 2] = (unsigned char)Clamp((n.z * 0.5f + 0.5f) * 255.0f, 0, 255);
            nrm[p + 3] = 255;
        }
    }

    return {uploadRGBA(alb, W, H, false), uploadRGBA(nrm, W, H, false), uploadRGBA(sss, W, H, false), rimScallop};
}

// Dedicated 512x512 hyaline pectoral glass-fan map with soft feathery margins (kills mosquito-net decal!)
static Texture2D bakePectoralTexture() {
    const int S = 512;
    std::vector<unsigned char> px(S * S * 4);
    std::vector<float> rayF(S * S, 0.0f);

    for (int i = 0; i < 9; ++i) {
        float u0 = (i + 0.5f) / 9.0f;
        for (int s2 : {-1, 1}) {
            float u1 = u0 + s2 * 0.028f;
            // 1200 steps (>2x S=512!) -> ZERO skipped rows, silky continuous glass rays!
            int steps = 1200;
            for (int k = 0; k <= steps; ++k) {
                float t = (float)k / steps;
                float v = t;
                float u = (v < 0.42f) ? Lerp(u0, u0 + (s2 * 0.004f), v / 0.42f)
                                      : Lerp(u0 + (s2 * 0.004f), u1, (v - 0.42f) / 0.58f);
                u += sinf(v * 3.8f + i * 0.9f) * 0.007f * v;
                float w = Lerp(0.015f, 0.0068f, v);
                int py = (int)(v * (S - 1)), pxC = (int)(u * (S - 1));
                int rad = (int)ceilf(w * S * 1.4f) + 2;
                for (int dx = -rad; dx <= rad; ++dx) {
                    int pxx = pxC + dx;
                    if (pxx < 0 || pxx >= S || py < 0 || py >= S) continue;
                    float d = fabsf((float)dx / S) / w;
                    if (d < 1.0f) {
                        float prof = sqrtf(1.0f - d * d);
                        rayF[py * S + pxx] = std::max(rayF[py * S + pxx], prof);
                    }
                }
            }
        }
    }

    for (int y = 0; y < S; ++y) {
        float v = (y + 0.5f) / S;
        for (int x = 0; x < S; ++x) {
            float u = (x + 0.5f) / S;
            // Soft feathered ray profile (prevents harsh bright comb aliasing in top_down!)
            float r = powf(rayF[y * S + x], 1.35f);
            float edgeSoft = sstep(0.0f, 0.16f, u) * sstep(1.0f, 0.84f, u) * sstep(1.0f, 0.80f, v);
            float baseLobe = 1.0f - sstep(0.0f, 0.14f, v);
            // Crystal-clear gossamer hyaline glass membrane + delicate pearl rays + fleshy indigo stalk
            float oR = Lerp(22.0f,  92.0f, r * 0.60f + (1.0f - v) * 0.14f);
            float oG = Lerp(46.0f, 118.0f, r * 0.60f + (1.0f - v) * 0.14f);
            float oB = Lerp(72.0f, 146.0f, r * 0.55f + (1.0f - v) * 0.20f);
            oR = Lerp(oR, 14.0f, baseLobe * 0.92f);
            oG = Lerp(oG, 36.0f, baseLobe * 0.92f);
            oB = Lerp(oB, 84.0f, baseLobe * 0.92f);
            float a = Clamp((0.10f * (1.0f - v * 0.55f) + r * 0.24f + baseLobe * 0.82f) * edgeSoft, 0.0f, 0.92f);
            int p = (y * S + x) * 4;
            px[p + 0] = (unsigned char)Clamp(oR, 0, 255);
            px[p + 1] = (unsigned char)Clamp(oG, 0, 255);
            px[p + 2] = (unsigned char)Clamp(oB, 0, 255);
            px[p + 3] = (unsigned char)Clamp(a * 255.0f, 0, 255);
        }
    }
    return uploadRGBA(px, S, S, false);
}

static Texture2D bakeIrisTexture() {
    const int S = 512;
    std::vector<unsigned char> px(S * S * 4);
    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            float dx = ((x + 0.5f) / S - 0.5f) * 2.0f;
            float dy = ((y + 0.5f) / S - 0.5f) * 2.0f;
            float r = sqrtf(dx * dx + dy * dy);
            float ang = atan2f(dy, dx);
            float warp = fbmCpu(cosf(ang) * 2.5f + r * 3.0f, sinf(ang) * 2.5f + r * 3.0f, 4);
            float fiber1 = fbmCpu(ang * 14.0f + warp * 2.4f, r * 7.8f, 4);
            float fiber2 = fbmCpu(cosf(ang) * 6.0f + 1.1f, sinf(ang) * 6.0f + r * 4.2f, 3);
            float mottle = fbmCpu(dx * 5.2f + 4.3f, dy * 5.2f + 2.1f, 3);
            float pupil = 1.0f - sstep(0.39f, 0.44f, r);
            float collarette = expf(-powf((r - 0.47f) / 0.06f, 2.0f));
            float limbus = sstep(0.60f, 0.94f, r);

            float f = Clamp(fiber1 * 0.65f + fiber2 * 0.35f, 0.0f, 1.0f);
            float iR = Lerp(58.0f, 162.0f, f);
            float iG = Lerp(34.0f, 114.0f, f);
            float iB = Lerp(10.0f,  38.0f, f);
            float teal = sstep(0.55f, 0.84f, mottle) * sstep(0.50f, 0.80f, r);
            iR = Lerp(iR, 20.0f, teal * 0.58f);
            iG = Lerp(iG, 68.0f, teal * 0.58f);
            iB = Lerp(iB, 82.0f, teal * 0.58f);
            iR = Lerp(iR, 210.0f, collarette * 0.40f);
            iG = Lerp(iG, 140.0f, collarette * 0.32f);
            iB = Lerp(iB,  48.0f, collarette * 0.22f);
            iR = Lerp(iR, 10.0f, limbus * 0.94f);
            iG = Lerp(iG, 16.0f, limbus * 0.94f);
            iB = Lerp(iB, 26.0f, limbus * 0.94f);
            iR = Lerp(iR, 3.0f, pupil); iG = Lerp(iG, 4.0f, pupil); iB = Lerp(iB, 7.0f, pupil);
            int p = (y * S + x) * 4;
            px[p + 0] = (unsigned char)Clamp(iR, 0, 255);
            px[p + 1] = (unsigned char)Clamp(iG, 0, 255);
            px[p + 2] = (unsigned char)Clamp(iB, 0, 255);
            px[p + 3] = 255;
        }
    }
    return uploadRGBA(px, S, S, false);
}

// ============================================================================
// Shaders (Studio Backdrop, PBR Fish, Macro Optical Post-Process)
// ============================================================================

static const char* STUDIO_VS = R"(
#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
out vec2 vUv;
void main() {
    vUv = vertexTexCoord;
    gl_Position = vec4(vertexPosition.xy, 0.9999, 1.0);
}
)";

static const char* STUDIO_FS = R"(
#version 330
in vec2 vUv;
uniform float uTime;
uniform float uBacklitMode;
uniform float uCamYaw;
out vec4 finalColor;

float hash21(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 34.23);
    return fract(p.x * p.y);
}

void main() {
    vec2 uv = vUv;
    vec2 aspect = vec2(1.777, 1.0);

    // Rich deep darkroom aquarium backdrop (dramatic contrast makes jewel Betta pop!)
    vec3 bot = mix(vec3(0.002, 0.004, 0.009), vec3(0.001, 0.002, 0.004), uBacklitMode);
    vec3 mid = mix(vec3(0.005, 0.017, 0.028), vec3(0.002, 0.008, 0.014), uBacklitMode);
    vec3 top = mix(vec3(0.014, 0.048, 0.068), vec3(0.008, 0.026, 0.038), uBacklitMode);
    vec3 col = mix(bot, mid, smoothstep(0.0, 0.56, uv.y));
    col = mix(col, top, smoothstep(0.42, 1.06, uv.y));

    vec2 cGlow = (uv - vec2(0.45, 0.50)) * aspect;
    col += mix(vec3(0.022, 0.068, 0.088), vec3(0.24, 0.34, 0.36), uBacklitMode)
         * exp(-dot(cGlow, cGlow) * mix(1.85, 2.35, uBacklitMode));

    // Soft overhead directional caustic glow shafts
    float rc = (uv.x - 0.45) * 3.0 + (1.0 - uv.y) * 1.1;
    float w1 = sin(rc * 2.0 + uTime * 0.12) * 0.5 + 0.5;
    float w2 = sin(rc * 3.5 - uTime * 0.09 + 1.4) * 0.5 + 0.5;
    float beam = (w1 * w1 * w1 * w1) * 0.65 + (w2 * w2 * w2 * w2) * 0.35;
    col += vec3(0.016, 0.052, 0.066) * beam * smoothstep(0.20, 1.0, uv.y) * 0.40;

    // Multi-scale soft depth-of-field aquatic bokeh + fine suspended marine dust motes!
    for (int i = 0; i < 16; ++i) {
        float fi = float(i);
        float depth = mix(0.25, 1.35, hash21(vec2(fi, 6.1)));
        float px = fract(hash21(vec2(fi, 2.3)) * 1.9 - uCamYaw * 0.35 * depth + sin(uTime * 0.03 + fi) * 0.012);
        float py = fract(hash21(vec2(fi, 8.7)) + uTime * (0.005 + mod(fi, 4.0) * 0.002));
        float rad = mix(0.006, 0.075, pow(hash21(vec2(fi, 4.1)), 2.2));
        float d = length((uv - vec2(px, py)) * aspect);
        float disc = smoothstep(rad, rad * 0.25, d);
        float a = mix(0.010, 0.044, hash21(vec2(fi, 9.7))) * smoothstep(0.003, 0.028, rad);
        vec3 bCol = mix(vec3(0.03, 0.13, 0.18), vec3(0.12, 0.24, 0.28), hash21(vec2(fi, 5.2)));
        col += bCol * disc * a;
    }
    for (int i = 0; i < 28; ++i) {
        float fi = float(i) + 40.0;
        float depth = mix(0.4, 1.6, hash21(vec2(fi, 3.7)));
        float px = fract(hash21(vec2(fi, 1.9)) * 2.1 - uCamYaw * 0.50 * depth + sin(uTime * 0.08 + fi) * 0.008);
        float py = fract(hash21(vec2(fi, 5.3)) + uTime * (0.008 + mod(fi, 5.0) * 0.003));
        float rad = mix(0.0014, 0.0042, hash21(vec2(fi, 7.1)));
        float d = length((uv - vec2(px, py)) * aspect);
        col += vec3(0.12, 0.24, 0.28) * smoothstep(rad, 0.0, d) * mix(0.03, 0.12, hash21(vec2(fi, 9.1)));
    }

    float vig = smoothstep(1.36, 0.18, length((uv - 0.5) * vec2(1.18, 1.05)));
    col *= mix(0.32, 1.0, vig);
    col = pow(max(col, 0.0), vec3(1.0 / 2.2));
    col += (hash21(gl_FragCoord.xy + fract(uTime) * 13.7) - 0.5) * (1.5 / 255.0);
    finalColor = vec4(col, 1.0);
}
)";

// Subtle photographic macro post-process: soft specular bloom + gentle peripheral DOF + subtle film grain!
static const char* POST_FS = R"(
#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec2 uRes;
uniform float uDofAmt;
out vec4 finalColor;

float hash21(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 34.23);
    return fract(p.x * p.y);
}

void main() {
    vec2 uv = fragTexCoord;
    vec2 texel = 1.0 / uRes;
    vec3 center = texture(texture0, uv).rgb;

    // Soft peripheral shallow macro DOF blur (keeps central fish head/scales razor sharp!)
    float radFromFocus = length((uv - vec2(0.56, 0.50)) * vec2(1.45, 1.15));
    float blur = smoothstep(0.28, 0.92, radFromFocus) * uDofAmt;
    vec3 dof = center;
    if (blur > 0.01) {
        vec3 acc = center * 0.22;
        vec2 r = texel * (1.0 + blur * 5.2);
        acc += texture(texture0, uv + vec2( r.x,  0.0)).rgb * 0.13;
        acc += texture(texture0, uv + vec2(-r.x,  0.0)).rgb * 0.13;
        acc += texture(texture0, uv + vec2( 0.0,  r.y)).rgb * 0.13;
        acc += texture(texture0, uv + vec2( 0.0, -r.y)).rgb * 0.13;
        acc += texture(texture0, uv + vec2( r.x,  r.y) * 0.72).rgb * 0.065;
        acc += texture(texture0, uv + vec2(-r.x,  r.y) * 0.72).rgb * 0.065;
        acc += texture(texture0, uv + vec2( r.x, -r.y) * 0.72).rgb * 0.065;
        acc += texture(texture0, uv + vec2(-r.x, -r.y) * 0.72).rgb * 0.065;
        dof = acc;
    }

    // Subtle photographic halation bloom on bright wet highlights & glowing crimson fin edges
    vec3 bloom = vec3(0.0);
    for (int i = 0; i < 8; ++i) {
        float ang = float(i) * 0.785398;
        vec2 off = vec2(cos(ang), sin(ang)) * texel * 6.5;
        vec3 s = texture(texture0, uv + off).rgb;
        float lum = dot(s, vec3(0.299, 0.587, 0.114));
        bloom += s * smoothstep(0.55, 1.0, lum);
    }
    bloom *= (1.0 / 8.0) * 0.18;

    vec3 outCol = dof + bloom;
    // Whisper of organic film grain
    outCol += (hash21(gl_FragCoord.xy) - 0.5) * (2.2 / 255.0);
    finalColor = vec4(clamp(outCol, 0.0, 1.0), 1.0);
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
out vec3 lPos;
out vec2 vUv;
flat out int vPart;
out float vFlex;
out float vSide;

void main() {
    vPart = int(floor(vertexColor.r * 255.0 + 0.5));
    vFlex = vertexColor.g;
    vSide = vertexColor.b * 2.0 - 1.0;
    vUv = vertexTexCoord;
    lPos = vertexPosition;

    vec3 p = vertexPosition;
    vec3 n = vertexNormal;
    float t = uTime + uPhase;

    float s = clamp((1.16 - p.x) / 2.04, 0.0, 1.90);
    float bodyFlex = s * s;

    if (vPart == 1 || vPart == 2) {
        p.y *= (1.0 + uFlare * 0.055 * vFlex);
    } else if (vPart == 7) {
        p.z += sign(p.z) * uFlare * 0.048 * vFlex;
        p.y -= uFlare * 0.020 * vFlex;
    }

    float waveNum = 2.30;
    float omega = 2.85;
    float ph = t * omega - s * waveNum * 2.04;
    float amp = 0.040 + uFlare * 0.014;
    float env = mix(0.005, amp * 1.32, min(bodyFlex, 1.50));
    float oz = env * sin(ph);
    float doz = -env * waveNum * cos(ph) * 0.42;

    if (vPart == 1) {
        float w1 = sin(t * 3.3 - vUv.y * 4.4 + vUv.x * 8.5);
        float w2 = sin(t * 5.2 - vUv.y * 7.2 - vUv.x * 16.0) * 0.22;
        oz += (w1 + w2) * 0.115 * vFlex * vFlex;
        doz += cos(t * 3.3 - vUv.y * 4.4 + vUv.x * 8.5) * 0.14 * vFlex;
    } else if (vPart == 2) {
        float w1 = sin(t * 3.0 - vUv.y * 4.2 + vUv.x * 7.0);
        float w2 = sin(t * 4.8 - vUv.y * 6.8 + vUv.x * 14.0) * 0.18;
        oz += (w1 + w2) * 0.095 * vFlex * vFlex;
        doz += cos(t * 3.0 - vUv.y * 4.2 + vUv.x * 7.0) * 0.11 * vFlex;
    } else if (vPart == 3) {
        oz += sin(t * 2.9 - vUv.y * 4.8 + vSide * 1.5) * 0.08 * vFlex * vFlex;
        p.x += sin(t * 2.9 - vUv.y * 3.6 + vSide) * 0.03 * vFlex;
    } else if (vPart == 4) {
        float beat = sin(t * 7.8 + (vSide > 0.0 ? 0.0 : 1.0) - vUv.y * 1.8);
        p.z += (beat * 0.34 + 0.05) * vFlex * vSide * 0.24;
        p.x -= abs(beat) * 0.025 * vFlex;
    }

    p.z += oz;
    n.x -= doz * n.z;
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
in vec3 lPos;
in vec2 vUv;
flat in int vPart;
in float vFlex;
in float vSide;

uniform vec3 uViewPos;
uniform float uTime;
uniform float uBacklitMode;

uniform sampler2D uBodyAlb;
uniform sampler2D uBodyNrm;
uniform sampler2D uBodyPbr;
uniform sampler2D uFinAlb;
uniform sampler2D uFinNrm;
uniform sampler2D uFinSss;
uniform sampler2D uIrisTex;
uniform sampler2D uPecTex;

out vec4 finalColor;

const float PI = 3.14159265;

float D_GGX(float ndh, float rough) {
    float a = rough * rough;
    float a2 = a * a;
    float d = ndh * ndh * (a2 - 1.0) + 1.0;
    return a2 / max(PI * d * d, 1e-5);
}

float G_Smith(float ndv, float ndl, float rough) {
    float r = rough + 1.0;
    float k = (r * r) / 8.0;
    return (ndv / (ndv * (1.0 - k) + k)) * (ndl / (ndl * (1.0 - k) + k));
}

vec3 fresnelSchlick(float cosT, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosT, 0.0, 1.0), 5.0);
}

vec3 toLinear(vec3 srgb) { return pow(max(srgb, 0.0), vec3(2.2)); }

vec3 acesToneMap(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

// Structural thin-film iridescence shifting emerald-teal <-> turquoise <-> royal cobalt <-> violet!
vec3 bettaIrid(float ndv, float shift) {
    float f = fract(pow(clamp(1.0 - ndv, 0.0, 1.0), 0.85) * 0.65 + shift);
    vec3 c1 = vec3(0.012, 0.065, 0.38); // deep cobalt
    vec3 c2 = vec3(0.016, 0.32,  0.46); // metallic turquoise
    vec3 c3 = vec3(0.025, 0.38,  0.28); // emerald-teal glint
    vec3 c4 = vec3(0.11,  0.045, 0.32); // deep violet rim
    if (f < 0.35) return mix(c1, c2, f / 0.35);
    if (f < 0.68) return mix(c2, c3, (f - 0.35) / 0.33);
    return mix(c3, c4, (f - 0.68) / 0.32);
}

void computeTBN(vec3 N, vec3 dp1, vec3 dp2, vec2 duv1, vec2 duv2, out vec3 T, out vec3 B) {
    float det = duv1.x * duv2.y - duv1.y * duv2.x;
    float invDet = (abs(det) > 1e-8) ? 1.0 / det : 0.0;
    vec3 t = (dp1 * duv2.y - dp2 * duv1.y) * invDet;
    vec3 b = (-dp1 * duv2.x + dp2 * duv1.x) * invDet;
    T = normalize(t - N * dot(N, t) + vec3(1e-5, 0.0, 0.0));
    B = normalize(cross(N, T));
    if (dot(B, b) < 0.0) B = -B;
}

void main() {
    vec3 N = normalize(wNormal);
    vec3 V = normalize(uViewPos - wPos);
    if (dot(N, V) < 0.0) N = -N;

    vec3 Lkey   = normalize(vec3(0.32, 0.88, 0.56));
    vec3 Lfill  = normalize(vec3(0.28, -0.72, 0.62));
    vec3 Lrim   = normalize(vec3(-0.74, 0.46, -0.48));
    vec3 Lback  = normalize(mix(vec3(-0.35, 0.35, -0.87), vec3(-0.18, 0.32, 0.93), uBacklitMode));
    vec3 Lface  = normalize(vec3(0.25, 0.35, -0.90));

    vec3 Ckey   = vec3(2.45, 2.55, 2.68) * mix(1.0, 0.18, uBacklitMode);
    vec3 Cfill  = vec3(0.40, 0.64, 0.78) * mix(1.0, 0.25, uBacklitMode);
    vec3 Crim   = vec3(1.10, 1.48, 1.75) * mix(1.0, 2.15, uBacklitMode);
    vec3 CwarmRim = vec3(1.85, 1.22, 0.78) * uBacklitMode;

    vec3 Hkey = normalize(Lkey + V);
    vec3 Hrim = normalize(Lrim + V);
    float ndl = max(dot(N, Lkey), 0.0);
    float ndv = max(dot(N, V), 0.0);
    float ndh = max(dot(N, Hkey), 0.0);
    float fres = pow(max(1.0 - ndv, 0.0), 3.0);

    vec3 col = vec3(0.0);
    float alpha = 1.0;

    if (vPart == 0) {
        vec2 bUv = vec2(clamp(vUv.x, 0.001, 0.999), vUv.y);
        vec4 albSample = texture(uBodyAlb, bUv);
        vec3 nTex = texture(uBodyNrm, bUv).rgb * 2.0 - 1.0;
        vec3 pbrSample = texture(uBodyPbr, bUv).rgb;

        vec3 albedo = toLinear(albSample.rgb);
        float iridMask = albSample.a;
        float rough = clamp(pbrSample.r, 0.20, 0.68);
        float ao = pbrSample.g;
        float snoutMask = pbrSample.b;

        vec3 T, B;
        computeTBN(N, dFdx(wPos), dFdy(wPos), dFdx(vUv), dFdy(vUv), T, B);
        vec3 sN = normalize(T * nTex.x * 1.15 + B * nTex.y * 1.15 + N * nTex.z);
        if (dot(sN, V) < 0.0) sN = normalize(mix(sN, N, 0.5));

        float sNdl = max(dot(sN, Lkey), 0.0);
        float sNdv = max(dot(sN, V), 0.0);
        float sNdh = max(dot(sN, Hkey), 0.0);
        float sRim = max(dot(sN, Lrim), 0.0);
        float sFace = max(dot(sN, Lface), 0.0) * uBacklitMode;

        // Angle-shifting structural thin-film iridescence (subtle emerald-teal <-> cobalt <-> violet!)
        vec3 irid = bettaIrid(sNdv, vUv.x * 0.45 + vUv.y * 0.30);
        albedo = mix(albedo, mix(albedo, irid * 0.85, 0.42), iridMask * (0.24 + 0.58 * fres));

        // Dual-lobe biological slime-coat BRDF driven by perturbed scale normal (breaks up tube highlight!)
        vec3 F0 = mix(vec3(0.032), vec3(0.055, 0.098, 0.130), iridMask);
        vec3 F = fresnelSchlick(sNdv, F0);
        vec3 specScale = (D_GGX(sNdh, rough) * G_Smith(sNdv, sNdl, rough) * F) / max(4.0 * sNdv * sNdl, 0.001);

        // Gentle wet mucus clearcoat driven by scale normal, suppressed on snout & tail (no plastic dot!)
        float Dcoat = D_GGX(sNdh, 0.28);
        float Gcoat = G_Smith(sNdv, sNdl, 0.28);
        float coatMask = (1.0 - snoutMask * 0.90) * (1.0 - smoothstep(0.75, 0.96, vUv.x) * 0.65);
        vec3 specCoat = (Dcoat * Gcoat * fresnelSchlick(sNdv, vec3(0.022))) / max(4.0 * sNdv * sNdl, 0.001) * coatMask;

        // Subtle underwater caustic ripple on upper dorsal flank
        float cA = sin(wPos.x * 4.5 + uTime * 0.9) * cos(wPos.z * 4.2 - uTime * 0.7);
        float caustic = pow(max(1.0 - abs(cA), 0.0), 6.0) * smoothstep(0.22, 0.95, sN.y) * 0.09 * (1.0 - uBacklitMode * 0.7);

        vec3 amb = vec3(0.028, 0.052, 0.072) * ao;
        // Subtle aquarium bounce lighting so backlit head/jaw keep rich readable relief
        vec3 diff = albedo * (1.0 - F) * (Ckey * sNdl * 0.92 + Cfill * max(dot(sN, Lfill), 0.0) * 1.15
                                        + Crim * sRim * 0.42 + vec3(0.75, 1.05, 1.25) * sFace * 1.12 + amb);
        col = diff
            + Ckey * (specScale * 0.34 + specCoat * 0.045) * sNdl
            + vec3(0.28, 0.72, 0.85) * caustic
            + (Crim * 0.48 + CwarmRim * 0.40) * fres * 0.26 * mix(vec3(0.5, 0.78, 1.0), irid, 0.65)
            + Crim * D_GGX(max(dot(sN, Hrim), 0.0), 0.34) * fres * 0.08 * coatMask;

    } else if (vPart == 1 || vPart == 2) {
        vec4 fAlb = texture(uFinAlb, vUv);
        vec3 nTex = texture(uFinNrm, vUv).rgb * 2.0 - 1.0;
        vec3 fSss = texture(uFinSss, vUv).rgb;

        vec3 albedo = toLinear(fAlb.rgb);
        float baseAlpha = fAlb.a;
        float thickness = fSss.r;
        float rayMask   = fSss.g;
        float rough     = clamp(fSss.b, 0.22, 0.40);

        vec3 T, B;
        computeTBN(N, dFdx(wPos), dFdy(wPos), dFdx(vUv), dFdy(vUv), T, B);
        vec3 rN = normalize(T * nTex.x * 0.95 + B * nTex.y * 0.95 + N * nTex.z);

        float rNdl = max(dot(rN, Lkey), 0.0);
        float rNdh = max(dot(rN, Hkey), 0.0);
        float rNdv = max(dot(rN, V), 0.0);

        // Physically grounded Beer-Lambert backlit SSS:
        // Thin webbing glows rich JEWEL RUBY-SCARLET (zero salmon/peach!), thicker bony rays read deep translucent burgundy!
        vec3 Lt = normalize(Lback + rN * 0.20);
        float isBack = pow(max(dot(V, -Lt), 0.0), 1.45);
        float sssWrap = pow(max(1.0 - abs(dot(rN, Lback)), 0.0), 1.8) * 0.26;
        vec3 sigma = mix(vec3(4.8, 2.0, 0.55), vec3(0.38, 8.8, 13.5), smoothstep(0.24, 0.72, vUv.y));
        vec3 transmittance = exp(-sigma * (0.24 + thickness * 1.45));
        float rayBlock = 1.0 - rayMask * mix(0.14, 0.42, uBacklitMode);
        float backStrength = (isBack * mix(0.20, 1.55, uBacklitMode) + sssWrap * mix(0.12, 0.45, uBacklitMode)) * rayBlock;
        vec3 sss = transmittance * backStrength * vec3(1.52, 0.20, 0.26);

        // Deepen albedo moderately on thick backlit rays so they read warm deep burgundy (never #000 pen ink!)
        vec3 backAlbedo = mix(albedo, albedo * vec3(0.62, 0.34, 0.40), uBacklitMode * (0.22 + 0.45 * rayMask));

        // Inter-fin proximity AO darkening where dorsal/anal fins overlap caudal webbing
        float overlapAO = (vPart == 2) ? mix(1.0, 0.58, smoothstep(0.66, 1.0, vUv.x)) : 1.0;

        // Soft satin wet-silk sheen (eliminates white cellophane glare streaks & sparkling ray aliasing!)
        vec3 spec = Ckey * D_GGX(rNdh, max(rough, 0.38)) * mix(0.008, 0.028, rayMask) * rNdl * (1.0 - uBacklitMode * 0.65);
        vec3 irid = bettaIrid(rNdv, 0.14 + rayMask * 0.26);

        col = (backAlbedo * (Ckey * (0.20 + 0.56 * rNdl) + Cfill * 0.44 + Crim * 0.18 * max(dot(rN, Lrim), 0.0))
             + sss
             + irid * fres * (0.10 + 0.12 * rayMask) * (1.0 - uBacklitMode * 0.5)
             + spec) * overlapAO;

        // Preserve smooth crisp alpha-cutout scallop rim from baked map!
        alpha = clamp(baseAlpha, 0.0, 0.995);

    } else if (vPart == 3) {
        // === VENTRAL (PELVIC) RIBBON FINS (rayed, glossy white-blue leading spine, pure ruby-crimson!) ===
        float u = vUv.x, v = vUv.y;
        float leadSpine = 1.0 - smoothstep(0.05, 0.20, u);
        float ray = texture(uFinSss, vec2(u * 0.35 + 0.32, v)).g;
        float isRed = smoothstep(0.18, 0.48, v);
        vec3 base = mix(vec3(0.008, 0.032, 0.18), vec3(0.18, 0.005, 0.010), isRed);
        base = mix(base, vec3(0.30, 0.38, 0.52), leadSpine * 0.24 + smoothstep(0.86, 1.0, v) * 0.24);
        base *= (0.78 + 0.22 * ray);
        vec3 trans = exp(-vec3(0.45, 7.8, 11.5) * (0.35 + leadSpine * 1.2)) * pow(max(dot(V, -Lback), 0.0), 1.6);
        col = base * (Ckey * (0.18 + 0.58 * ndl) + Cfill * 0.42 + Crim * 0.20)
            + trans * mix(0.20, 1.05, uBacklitMode) * isRed * vec3(1.15, 0.24, 0.30)
            + Ckey * D_GGX(ndh, 0.32) * (0.03 + 0.03 * leadSpine) * ndl;
        alpha = clamp(mix(0.96, 0.58, v) + leadSpine * 0.20 + ray * 0.12, 0.0, 0.98);

    } else if (vPart == 4) {
        // === PECTORAL HYALINE GLASS FANS (crystal-clear translucent membrane + rim catch!) ===
        vec4 pSample = texture(uPecTex, vUv);
        vec3 base = toLinear(pSample.rgb);
        col = base * (Ckey * (0.28 + 0.56 * ndl) + Cfill * 0.55 + Crim * 0.38)
            + Ckey * D_GGX(ndh, 0.20) * 0.08 * ndl
            + (Crim * 0.55 + CwarmRim * 0.35) * fres * 0.28;
        alpha = pSample.a;

    } else if (vPart == 5) {
        // === EYE IRIS: Mipmapped multi-octave fibrous copper/gold/teal iris + dark limbus ===
        vec2 iUv = (lPos.xy - vec2(0.865, 0.095)) / (0.068 * 2.0) + 0.5;
        vec3 irisCol = toLinear(texture(uIrisTex, clamp(iUv, 0.0, 1.0)).rgb);
        float lidAO = smoothstep(0.062, -0.036, lPos.y - 0.095);
        float eLit = max(dot(N, Lkey), 0.0);
        float eFace = max(dot(N, Lface), 0.0) * uBacklitMode;
        float eRim = max(dot(N, Lrim), 0.0);
        col = irisCol * (Ckey * (0.14 + 0.68 * eLit) + Crim * eRim * 0.35 + vec3(0.45, 0.68, 0.85) * eFace * 0.65 + Cfill * 0.36)
            * mix(0.46, 1.0, lidAO);

    } else if (vPart == 8) {
        // === CLEAR GLASSY CORNEA DOME: Crisp curved studio softbox reflection visible from ALL angles ===
        vec3 eyeCtr = vec3(0.865, 0.095, (vSide > 0.0 ? 1.0 : -1.0) * 0.118);
        vec3 eN = normalize(lPos - eyeCtr);
        vec3 R = reflect(-V, eN);
        vec3 Lbar = normalize(vec3(0.24, 0.42, 0.87));
        vec3 Ubar = normalize(cross(vec3(0.0, 0.0, 1.0), Lbar));
        vec3 Sbar = cross(Lbar, Ubar);
        float dxR = dot(R, Sbar), dyR = dot(R, Ubar), dzR = dot(R, Lbar);
        float softbox = smoothstep(0.26, 0.14, abs(dxR)) * smoothstep(0.11, 0.055, abs(dyR)) * smoothstep(0.68, 0.86, dzR) * 1.65;
        // View-following overhead wet dome glint ensures glossy top-down & 3/4 alive catchlight!
        vec3 Hwet = normalize(normalize(vec3(0.22, 0.86, 0.45)) + V);
        float wetSpec = D_GGX(max(dot(eN, Hwet), 0.0), 0.055) * 0.16;
        vec3 Lbot = normalize(vec3(0.12, -0.58, 0.80));
        float bounce = smoothstep(0.94, 0.990, dot(R, Lbot)) * 0.50;
        float wetRim = pow(max(1.0 - max(dot(eN, V), 0.0), 0.0), 3.4) * 0.28;
        float edgeFade = smoothstep(0.08, 0.30, max(dot(eN, V), 0.0));
        col = vec3(1.0, 1.03, 1.08) * (softbox + wetSpec) + vec3(0.42, 0.72, 0.88) * (bounce + wetRim);
        alpha = clamp((softbox * 0.90 + wetSpec * 0.72 + bounce * 0.42 + wetRim * 0.40) * edgeFade, 0.0, 0.94);

    } else {
        // Flush dark obsidian-indigo branchiostegal throat fold (no protruding purple shard!)
        float pleat = 0.78 + 0.22 * sin(vUv.x * 26.0);
        vec3 beard = vec3(0.008, 0.011, 0.022) * pleat;
        col = beard * (Ckey * (0.16 + 0.52 * ndl) + Cfill * 0.45 + Crim * 0.22)
            + Ckey * D_GGX(ndh, 0.28) * 0.04 * ndl;
    }

    // Subtle filmic saturation balance + ACES tone map
    float luma = dot(col, vec3(0.2126, 0.7152, 0.0722));
    col = mix(vec3(luma), col, 0.92);
    col = acesToneMap(col * 0.94);
    col = pow(max(col, 0.0), vec3(1.0 / 2.2));
    finalColor = vec4(col, alpha);
}
)";

struct MeshBuilder {
    std::vector<float> vertices, normals, texcoords;
    std::vector<unsigned char> colors;
    void clear() { vertices.clear(); normals.clear(); texcoords.clear(); colors.clear(); }

    void addPatch(int segU, int segV, int partId, float sideSign,
                  const std::function<Vector3(float, float)>& eval,
                  const std::function<float(float, float)>& flexFn) {
        const float eps = 0.0015f;
        const unsigned char bPart = static_cast<unsigned char>(partId);
        const unsigned char bSide = static_cast<unsigned char>(sideSign < 0.0f ? 0 : 255);
        auto emit = [&](float u, float v) {
            Vector3 p = eval(u, v);
            float cu = Clamp(u, 0.003f, 0.997f), cv = Clamp(v, 0.003f, 0.997f);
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
            float u0 = (float)i / segU, u1 = (float)(i + 1) / segU;
            for (int j = 0; j < segV; ++j) {
                float v0 = (float)j / segV, v1 = (float)(j + 1) / segV;
                emit(u0, v0); emit(u1, v0); emit(u1, v1);
                emit(u0, v0); emit(u1, v1); emit(u0, v1);
            }
        }
    }

    Mesh upload() const {
        Mesh m = {0};
        m.vertexCount = (int)vertices.size() / 3;
        m.triangleCount = m.vertexCount / 3;
        auto copy = [](const auto& s) {
            using T = typename std::decay_t<decltype(s)>::value_type;
            T* d = (T*)MemAlloc((unsigned)(s.size() * sizeof(T)));
            std::copy(s.begin(), s.end(), d);
            return d;
        };
        m.vertices = copy(vertices); m.normals = copy(normals);
        m.texcoords = copy(texcoords); m.colors = copy(colors);
        UploadMesh(&m, false);
        return m;
    }
};

struct BodySample { float x, yTop, yBot, halfW; };

static BodySample sampleBody(float u) {
    u = Clamp(u, 0.0f, 1.0f);
    BodySample b;
    b.x = Lerp(1.16f, -0.88f, u);
    float env = powf(fmaxf(sinf(PI * powf(u, 0.58f)), 0.0f), 0.76f);
    // Sleeker fighting-fish forehead dip & taller blended caudal peduncle (no bulbous nose or pipe stub!)
    float browDip = -0.048f * expf(-powf((u - 0.13f) / 0.09f, 2.0f));
    float dorsalArch = 0.088f * expf(-powf((u - 0.48f) / 0.26f, 2.0f));
    float chest = 0.072f * expf(-powf((u - 0.29f) / 0.17f, 2.0f));
    float pedunclePinch = 1.0f - 0.19f * sstep(0.62f, 0.90f, u) + 0.09f * sstep(0.84f, 1.0f, u);
    float peduncleBase = 0.118f * sstep(0.58f, 1.0f, u);
    float yCenter = 0.074f * powf(1.0f - u, 3.4f) - 0.012f * sinf(PI * u);
    float hTop = (0.010f + 0.232f * env + browDip + dorsalArch + peduncleBase) * pedunclePinch;
    float hBot = (0.010f + 0.272f * env + chest + peduncleBase * 0.90f) * pedunclePinch;
    b.yTop = yCenter + fmaxf(hTop, 0.015f);
    b.yBot = yCenter - fmaxf(hBot, 0.015f);
    float wBase = 0.010f + 0.192f * powf(fmaxf(sinf(PI * powf(u, 0.62f)), 0.0f), 0.66f);
    float shoulder = 0.018f * expf(-powf((u - 0.33f) / 0.18f, 2.0f));
    b.halfW = (wBase + shoulder) * (1.0f - 0.90f * sstep(0.68f, 1.0f, u));
    return b;
}

struct BettaAssets {
    Mesh opaque, caudal, dorsal, anal, ventralL, ventralR, pectoralL, pectoralR, corneaL, corneaR;
    Vector3 centerPecL, centerPecR, centerVenL, centerVenR, centerCorL, centerCorR;
    BodyMaps bodyMaps;
    FinMaps caudalMaps, curtainMaps;
    Texture2D irisTex, pecTex;

    void unload() {
        UnloadMesh(opaque); UnloadMesh(caudal); UnloadMesh(dorsal); UnloadMesh(anal);
        UnloadMesh(ventralL); UnloadMesh(ventralR); UnloadMesh(pectoralL); UnloadMesh(pectoralR);
        UnloadMesh(corneaL); UnloadMesh(corneaR);
        UnloadTexture(bodyMaps.albedo); UnloadTexture(bodyMaps.normal); UnloadTexture(bodyMaps.pbr);
        UnloadTexture(caudalMaps.albedo); UnloadTexture(caudalMaps.normal); UnloadTexture(caudalMaps.sss);
        UnloadTexture(curtainMaps.albedo); UnloadTexture(curtainMaps.normal); UnloadTexture(curtainMaps.sss);
        UnloadTexture(irisTex); UnloadTexture(pecTex);
    }
};

static BettaAssets buildBettaAssets() {
    BettaAssets a = {};
    a.bodyMaps    = bakeBodyMaps();
    a.caudalMaps  = bakeFinMaps(13, 0.02f);
    a.curtainMaps = bakeFinMaps(10, 0.06f);
    a.irisTex     = bakeIrisTexture();
    a.pecTex      = bakePectoralTexture();

    MeshBuilder mb;
    mb.addPatch(152, 76, 0, 1.0f,
        [](float u, float v) {
            BodySample b = sampleBody(u);
            float th = v * 2.0f * PI - 0.5f * PI;
            float sy = sinf(th), cz = cosf(th);
            float yMid = 0.5f * (b.yTop + b.yBot), yRad = 0.5f * (b.yTop - b.yBot);
            float keel = 1.0f - 0.05f * sy * sy;
            float x = b.x, y = yMid + sy * yRad, z = cz * b.halfW * keel;

            if (u < 0.12f) {
                float m = 1.0f - u / 0.12f;
                float isLower = sstep(0.08f, -0.22f, sy);
                float lipGroove = expf(-powf((sy - 0.08f) / 0.18f, 2.0f));
                x += (0.028f * isLower - 0.020f * lipGroove) * m * m;
                y += 0.012f * isLower * m * m;
            }
            float dxE = x - 0.865f, dyE = y - 0.095f;
            float socket = expf(-(dxE * dxE + dyE * dyE) / (0.092f * 0.092f));
            z *= (1.0f - 0.28f * socket * fabsf(cz));

            float gillU = 0.282f + 0.112f * sy * sy + 0.048f * fmaxf(sy, 0.0f) - 0.040f * fmaxf(-sy, 0.0f);
            float opercFull = expf(-powf((u - (gillU - 0.035f)) / 0.065f, 2.0f)) * sstep(gillU + 0.045f, gillU - 0.025f, u);
            z += (cz > 0.0f ? 1.0f : -1.0f) * 0.011f * opercFull * sstep(0.92f, 0.25f, fabsf(sy)) * fabsf(cz);

            float dxP = u - 0.33f, dyP = sy - (-0.08f);
            float pecLobe = expf(-(dxP * dxP / (0.030f * 0.030f) + dyP * dyP / (0.18f * 0.18f))) * sstep(0.25f, 0.75f, fabsf(cz));
            z += (cz > 0.0f ? 1.0f : -1.0f) * 0.016f * pecLobe;
            return Vector3{x, y, z};
        },
        [](float u, float) { return u; });

    auto addEyeSphere = [](MeshBuilder& dst, int part, float side, float ex, float ey, float ez, float r) {
        dst.addPatch(36, 24, part, side,
            [=](float u, float v) {
                float phi = u * 2.0f * PI, lat = (v - 0.5f) * PI;
                return Vector3{ex + r * cosf(lat) * cosf(phi), ey + r * sinf(lat), side * ez + r * cosf(lat) * sinf(phi)};
            },
            [](float, float) { return 0.0f; });
    };
    const float eyeX = 0.865f, eyeY = 0.095f;
    BodySample ebp = sampleBody((1.16f - eyeX) / 2.04f);
    float socketZ = ebp.halfW * 0.55f;
    for (float side : {-1.0f, 1.0f}) addEyeSphere(mb, 5, side, eyeX, eyeY, socketZ, 0.068f);

    a.opaque = mb.upload();

    mb.clear(); addEyeSphere(mb, 8, -1.0f, eyeX + 0.005f, eyeY, socketZ + 0.024f, 0.076f); a.corneaL = mb.upload(); a.centerCorL = {eyeX, eyeY, -socketZ};
    mb.clear(); addEyeSphere(mb, 8,  1.0f, eyeX + 0.005f, eyeY, socketZ + 0.024f, 0.076f); a.corneaR = mb.upload(); a.centerCorR = {eyeX, eyeY,  socketZ};

    // High-resolution Halfmoon caudal (240x72) -> rounded organic D-plume with billowing silk drape!
    mb.clear();
    mb.addPatch(240, 72, 1, 1.0f,
        [&](float u, float v) {
            float angle = Lerp(-82.0f, 82.0f, u) * DEG2RAD;
            float baseOffY = (u - 0.5f) * 0.16f;
            float dShape = 0.78f + 0.26f * powf(sinf(u * PI), 0.82f);
            float edgeSoft = 1.0f - 0.24f * powf(fabsf(u * 2.0f - 1.0f), 2.3f);
            float r = 1.50f * dShape * edgeSoft * v;
            float pleat = sinf(u * 4.5f * PI + 0.4f) * 0.068f * powf(v, 1.45f) + sinf(u * 9.0f * PI) * 0.014f * powf(v, 1.85f);
            return Vector3{-0.73f - cosf(angle) * r, baseOffY + sinf(angle) * r - 0.045f * v * v, pleat};
        },
        [](float, float v) { return v; });
    a.caudal = mb.upload();

    auto buildCurtain = [&](float sideY, float u0, float u1, float len0, float len1, float sweep, float zBias) {
        mb.clear();
        mb.addPatch(140, 44, 2, sideY,
            [&](float u, float v) {
                float bu = Lerp(u0, u1, u);
                BodySample b = sampleBody(bu);
                float rootY = (sideY > 0.0f) ? b.yTop * 0.86f : b.yBot * 0.86f;
                float tilt = Lerp(10.0f, sweep, powf(u, 0.78f)) * DEG2RAD;
                float frontRound = Lerp(0.62f, 1.0f, sstep(0.0f, 0.16f, u));
                float roundRear = 1.0f - 0.24f * powf(u, 2.8f);
                float len = Lerp(len0, len1, powf(u, 0.62f)) * frontRound * roundRear * v;
                float pleat = sinf(u * 7.5f * PI + sideY) * 0.056f * powf(v, 1.48f) * sstep(0.0f, 0.14f, u);
                return Vector3{b.x - sinf(tilt) * len, rootY + sideY * cosf(tilt) * len, pleat + zBias * v * (0.10f + 0.90f * u)};
            },
            [](float, float v) { return v; });
        return mb.upload();
    };
    a.dorsal = buildCurtain( 1.0f, 0.36f, 0.96f, 0.48f, 1.08f, 65.0f,  0.048f);
    a.anal   = buildCurtain(-1.0f, 0.33f, 0.97f, 0.56f, 1.22f, 72.0f, -0.048f);

    auto buildVentral = [&](float side, Vector3& center) {
        mb.clear();
        BodySample vbp = sampleBody(0.28f);
        float ls = (side > 0.0f) ? 1.0f : 0.86f;
        center = {vbp.x - 0.34f, vbp.yBot - 0.58f, side * 0.14f};
        mb.addPatch(20, 40, 3, side,
            [=](float u, float v) {
                float w = 0.24f * sinf(Clamp(v * 0.84f + 0.16f, 0.0f, 1.0f) * PI) * (1.0f - 0.72f * v);
                float sweepBack = -0.92f * powf(v, 1.42f);
                float sCurve = sinf(v * 4.8f + side) * 0.055f * side * v;
                return Vector3{vbp.x + (0.5f - u) * w + sweepBack, vbp.yBot * 0.88f - 1.32f * ls * v + 0.14f * v * v * v,
                               side * (0.042f + 0.155f * powf(v, 0.9f)) + sCurve};
            },
            [](float, float v) { return v; });
        return mb.upload();
    };
    a.ventralL = buildVentral(-1.0f, a.centerVenL);
    a.ventralR = buildVentral( 1.0f, a.centerVenR);

    auto buildPectoral = [&](float side, Vector3& center) {
        mb.clear();
        BodySample pbp = sampleBody(0.33f);
        float rootZ = pbp.halfW * 0.95f;
        center = {pbp.x - 0.16f, -0.02f, side * (rootZ + 0.24f)};
        mb.addPatch(48, 24, 4, side,
            [=](float u, float v) {
                float fan = Lerp(-56.0f, 52.0f, u) * DEG2RAD;
                float pad = sinf(u * PI);
                float r = 0.54f * (0.56f + 0.44f * pad) * v;
                float rootSpread = (u - 0.5f) * 0.082f * (1.0f - v * 0.35f);
                float cup = sinf((u - 0.5f) * PI) * 0.045f * v;
                return Vector3{pbp.x - cosf(fan) * r * 0.90f, -0.02f + rootSpread + sinf(fan) * r * 0.96f + cup,
                               side * (rootZ + 0.015f + 0.52f * r + 0.032f * pad * v * v)};
            },
            [](float, float v) { return v; });
        return mb.upload();
    };
    a.pectoralL = buildPectoral(-1.0f, a.centerPecL);
    a.pectoralR = buildPectoral( 1.0f, a.centerPecR);
    return a;
}

struct FishShaderLocs {
    int time, phase, flare, view, backlit;
    int bodyAlb, bodyNrm, bodyPbr, finAlb, finNrm, finSss, irisTex, pecTex;
};

static FishShaderLocs bindFishLocs(Shader sh) {
    FishShaderLocs l;
    l.time    = GetShaderLocation(sh, "uTime");
    l.phase   = GetShaderLocation(sh, "uPhase");
    l.flare   = GetShaderLocation(sh, "uFlare");
    l.view    = GetShaderLocation(sh, "uViewPos");
    l.backlit = GetShaderLocation(sh, "uBacklitMode");
    l.bodyAlb = GetShaderLocation(sh, "uBodyAlb");
    l.bodyNrm = GetShaderLocation(sh, "uBodyNrm");
    l.bodyPbr = GetShaderLocation(sh, "uBodyPbr");
    l.finAlb  = GetShaderLocation(sh, "uFinAlb");
    l.finNrm  = GetShaderLocation(sh, "uFinNrm");
    l.finSss  = GetShaderLocation(sh, "uFinSss");
    l.irisTex = GetShaderLocation(sh, "uIrisTex");
    l.pecTex  = GetShaderLocation(sh, "uPecTex");
    int u[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    SetShaderValue(sh, l.bodyAlb, &u[0], SHADER_UNIFORM_INT);
    SetShaderValue(sh, l.bodyNrm, &u[1], SHADER_UNIFORM_INT);
    SetShaderValue(sh, l.bodyPbr, &u[2], SHADER_UNIFORM_INT);
    SetShaderValue(sh, l.finAlb,  &u[3], SHADER_UNIFORM_INT);
    SetShaderValue(sh, l.finNrm,  &u[4], SHADER_UNIFORM_INT);
    SetShaderValue(sh, l.finSss,  &u[5], SHADER_UNIFORM_INT);
    SetShaderValue(sh, l.irisTex, &u[6], SHADER_UNIFORM_INT);
    SetShaderValue(sh, l.pecTex,  &u[7], SHADER_UNIFORM_INT);
    return l;
}

static void bindAllUnits(const BettaAssets& a, const FinMaps& fm) {
    rlActiveTextureSlot(1); rlEnableTexture(a.bodyMaps.albedo.id);
    rlActiveTextureSlot(2); rlEnableTexture(a.bodyMaps.normal.id);
    rlActiveTextureSlot(3); rlEnableTexture(a.bodyMaps.pbr.id);
    rlActiveTextureSlot(4); rlEnableTexture(fm.albedo.id);
    rlActiveTextureSlot(5); rlEnableTexture(fm.normal.id);
    rlActiveTextureSlot(6); rlEnableTexture(fm.sss.id);
    rlActiveTextureSlot(7); rlEnableTexture(a.irisTex.id);
    rlActiveTextureSlot(8); rlEnableTexture(a.pecTex.id);
    rlActiveTextureSlot(0);
}

static void unbindAllUnits() {
    for (int s = 1; s <= 8; ++s) { rlActiveTextureSlot(s); rlDisableTexture(); }
    rlActiveTextureSlot(0);
}

static void drawBettaOpaque(const BettaAssets& a, Shader sh, const FishShaderLocs& l, Material mat,
                            const Matrix& model, float backlitMode) {
    SetShaderValue(sh, l.backlit, &backlitMode, SHADER_UNIFORM_FLOAT);
    bindAllUnits(a, a.caudalMaps);
    DrawMesh(a.opaque, mat, model);
    rlDrawRenderBatchActive();
    unbindAllUnits();
}

static void drawBettaTranslucents(const BettaAssets& a, Shader sh, const FishShaderLocs& l, Material mat,
                                  const Matrix& model, Vector3 camPos, float backlitMode) {
    SetShaderValue(sh, l.backlit, &backlitMode, SHADER_UNIFORM_FLOAT);
    struct Item { const Mesh* mesh; const FinMaps* fm; Vector3 localPos; float d2; };
    Item items[9] = {
        {&a.pectoralL, &a.curtainMaps, a.centerPecL, 0},
        {&a.pectoralR, &a.curtainMaps, a.centerPecR, 0},
        {&a.ventralL,  &a.curtainMaps, a.centerVenL, 0},
        {&a.ventralR,  &a.curtainMaps, a.centerVenR, 0},
        {&a.dorsal,    &a.curtainMaps, {-0.35f,  0.55f,  0.048f}, 0},
        {&a.anal,      &a.curtainMaps, {-0.30f, -0.58f, -0.048f}, 0},
        {&a.caudal,    &a.caudalMaps,  {-1.45f,  0.00f,  0.00f}, 0},
        {&a.corneaL,   &a.caudalMaps,  a.centerCorL, 0},
        {&a.corneaR,   &a.caudalMaps,  a.centerCorR, 0},
    };
    for (auto& it : items) it.d2 = Vector3DistanceSqr(camPos, Vector3Transform(it.localPos, model));
    std::sort(items, items + 9, [](const Item& A, const Item& B) { return A.d2 > B.d2; });

    for (const auto& it : items) {
        bindAllUnits(a, *it.fm);
        DrawMesh(*it.mesh, mat, model);
    }
    rlDrawRenderBatchActive();
    unbindAllUnits();
}

static void drawBettaSorted(const BettaAssets& a, Shader sh, const FishShaderLocs& l, Material mat,
                            const Matrix& model, Vector3 camPos, float backlitMode) {
    drawBettaOpaque(a, sh, l, mat, model, backlitMode);
    rlDisableDepthMask();
    drawBettaTranslucents(a, sh, l, mat, model, camPos, backlitMode);
    rlEnableDepthMask();
}

} // namespace RealFish

#ifndef BETTA_REALISTIC_AS_LIB

struct ViewPreset {
    const char* filename;
    float yaw, pitch, dist;
    Vector3 target;
    float fovy, flare, backlit, dof;
};

int main(int argc, char** argv) {
    std::string captureDir;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--capture") == 0) captureDir = argv[i + 1];
    }

    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(1280, 720, "Realistic Betta (Macro Studio) - Iter 16");
    if (!captureDir.empty()) SetTargetFPS(0);

    Shader studioShader = LoadShaderFromMemory(RealFish::STUDIO_VS, RealFish::STUDIO_FS);
    int studioTimeLoc = GetShaderLocation(studioShader, "uTime");
    int studioBackLoc = GetShaderLocation(studioShader, "uBacklitMode");
    int studioYawLoc  = GetShaderLocation(studioShader, "uCamYaw");

    Shader postShader = LoadShaderFromMemory(nullptr, RealFish::POST_FS);
    int postResLoc = GetShaderLocation(postShader, "uRes");
    int postDofLoc = GetShaderLocation(postShader, "uDofAmt");

    RealFish::BettaAssets betta = RealFish::buildBettaAssets();
    Shader fishShader = LoadShaderFromMemory(RealFish::FISH_VS, RealFish::FISH_FS);
    RealFish::FishShaderLocs locs = RealFish::bindFishLocs(fishShader);
    Material mat = LoadMaterialDefault();
    mat.shader = fishShader;

    RenderTexture2D rt = LoadRenderTexture(1280, 720);
    SetTextureFilter(rt.texture, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(rt.texture, TEXTURE_WRAP_CLAMP);

    Camera3D cam = {{0, 0, 5.8f}, {-0.12f, 0, 0}, {0, 1, 0}, 38.0f, CAMERA_PERSPECTIVE};
    float yaw = 0.78f, pitch = 0.16f, dist = 5.1f;
    bool paused = false, flareOn = true;
    float flareAmt = 0.55f, backlitAmt = 0.0f, dofAmt = 0.50f;
    double simTime = 1.65, lastFrame = GetTime();

    const ViewPreset presets[5] = {
        {"hero_3q.png",      0.78f,  0.16f, 5.1f, {-0.08f,  0.00f, 0.0f}, 38.0f, 0.55f, 0.0f, 0.45f},
        {"side_profile.png", 0.00f,  0.00f, 5.5f, {-0.18f,  0.00f, 0.0f}, 38.0f, 0.45f, 0.0f, 0.25f},
        {"head_closeup.png", 0.54f,  0.09f, 1.88f,{ 0.62f,  0.04f, 0.0f}, 33.0f, 0.65f, 0.0f, 0.85f},
        {"top_down.png",     0.00f,  1.42f, 5.1f, {-0.16f,  0.00f, 0.0f}, 38.0f, 0.50f, 0.0f, 0.30f},
        {"backlit_fins.png", 2.86f,  0.14f, 5.2f, {-0.22f,  0.02f, 0.0f}, 38.0f, 0.60f, 1.0f, 0.40f},
    };
    int shotIdx = 0, warmup = 0;

    while (!WindowShouldClose()) {
        double now = GetTime();
        float dt = (float)std::min(now - lastFrame, 0.1);
        lastFrame = now;

        if (GetScreenWidth() != rt.texture.width || GetScreenHeight() != rt.texture.height) {
            if (GetScreenWidth() > 0 && GetScreenHeight() > 0) {
                UnloadRenderTexture(rt);
                rt = LoadRenderTexture(GetScreenWidth(), GetScreenHeight());
                SetTextureFilter(rt.texture, TEXTURE_FILTER_BILINEAR);
                SetTextureWrap(rt.texture, TEXTURE_WRAP_CLAMP);
            }
        }

        if (!captureDir.empty()) {
            const ViewPreset& vp = presets[shotIdx];
            yaw = vp.yaw; pitch = vp.pitch; dist = vp.dist;
            cam.target = vp.target; cam.fovy = vp.fovy;
            flareAmt = vp.flare; backlitAmt = vp.backlit; dofAmt = vp.dof;
            simTime = 1.65;
        } else {
            if (!paused) simTime += dt;
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                Vector2 d = GetMouseDelta();
                yaw -= d.x * 0.0065f;
                pitch = Clamp(pitch + d.y * 0.0065f, -1.45f, 1.45f);
            }
            dist = Clamp(dist - GetMouseWheelMove() * 0.35f, 1.6f, 18.0f);
            if (IsKeyPressed(KEY_SPACE)) paused = !paused;
            if (IsKeyPressed(KEY_F)) flareOn = !flareOn;
            if (IsKeyPressed(KEY_R)) { yaw = 0.78f; pitch = 0.16f; dist = 5.1f; cam.target = {-0.08f, 0, 0}; cam.fovy = 38.0f; backlitAmt = 0.0f; dofAmt = 0.45f; }
            for (int k = 0; k < 5; ++k) {
                if (IsKeyPressed(KEY_ONE + k)) {
                    yaw = presets[k].yaw; pitch = presets[k].pitch; dist = presets[k].dist;
                    cam.target = presets[k].target; cam.fovy = presets[k].fovy;
                    backlitAmt = presets[k].backlit; dofAmt = presets[k].dof;
                }
            }
            flareAmt = Lerp(flareAmt, flareOn ? 0.60f : 0.0f, Clamp(dt * 4.0f, 0.0f, 1.0f));
        }

        float t = (float)simTime, zeroPhase = 0.0f;
        cam.position = {
            cam.target.x + sinf(yaw) * cosf(pitch) * dist,
            cam.target.y + sinf(pitch) * dist,
            cam.target.z + cosf(yaw) * cosf(pitch) * dist
        };

        SetShaderValue(studioShader, studioTimeLoc, &t, SHADER_UNIFORM_FLOAT);
        SetShaderValue(studioShader, studioBackLoc, &backlitAmt, SHADER_UNIFORM_FLOAT);
        SetShaderValue(studioShader, studioYawLoc, &yaw, SHADER_UNIFORM_FLOAT);
        SetShaderValue(fishShader, locs.time, &t, SHADER_UNIFORM_FLOAT);
        SetShaderValue(fishShader, locs.phase, &zeroPhase, SHADER_UNIFORM_FLOAT);
        SetShaderValue(fishShader, locs.flare, &flareAmt, SHADER_UNIFORM_FLOAT);
        SetShaderValue(fishShader, locs.view, &cam.position, SHADER_UNIFORM_VEC3);

        // Pass 1: Render scene into offscreen RenderTexture2D
        BeginTextureMode(rt);
        ClearBackground(BLACK);
        rlDrawRenderBatchActive();
        rlDisableDepthTest(); rlDisableDepthMask();
        BeginShaderMode(studioShader);
        rlBegin(RL_TRIANGLES);
        rlTexCoord2f(0, 0); rlVertex3f(-1, -1, 0);
        rlTexCoord2f(1, 0); rlVertex3f( 1, -1, 0);
        rlTexCoord2f(1, 1); rlVertex3f( 1,  1, 0);
        rlTexCoord2f(0, 0); rlVertex3f(-1, -1, 0);
        rlTexCoord2f(1, 1); rlVertex3f( 1,  1, 0);
        rlTexCoord2f(0, 1); rlVertex3f(-1,  1, 0);
        rlEnd();
        rlDrawRenderBatchActive();
        EndShaderMode();
        rlEnableDepthMask(); rlEnableDepthTest();

        BeginMode3D(cam);
        rlDisableBackfaceCulling();
        RealFish::drawBettaSorted(betta, fishShader, locs, mat, MatrixIdentity(), cam.position, backlitAmt);
        rlEnableBackfaceCulling();
        EndMode3D();
        EndTextureMode();

        // Pass 2: Macro optical post-process (soft bloom + peripheral DOF + subtle film grain)
        float res[2] = {(float)rt.texture.width, (float)rt.texture.height};
        SetShaderValue(postShader, postResLoc, res, SHADER_UNIFORM_VEC2);
        SetShaderValue(postShader, postDofLoc, &dofAmt, SHADER_UNIFORM_FLOAT);

        BeginDrawing();
        ClearBackground(BLACK);
        BeginShaderMode(postShader);
        DrawTextureRec(rt.texture, {0, 0, (float)rt.texture.width, -(float)rt.texture.height}, {0, 0}, WHITE);
        EndShaderMode();
        if (captureDir.empty()) {
            DrawText(TextFormat("FPS %d | Iter 16 | 1-5: views | F: flare | Space: pause | R: reset", GetFPS()),
                     16, 16, 18, RAYWHITE);
        }
        EndDrawing();

        if (!captureDir.empty()) {
            warmup++;
            if (warmup >= 3) {
                Image img = LoadImageFromScreen();
                std::string path = captureDir + "/" + presets[shotIdx].filename;
                ExportImage(img, path.c_str());
                UnloadImage(img);
                shotIdx++; warmup = 0;
                if (shotIdx >= 5) break;
            }
        }
    }

    UnloadRenderTexture(rt);
    betta.unload();
    UnloadMaterial(mat);
    UnloadShader(studioShader);
    UnloadShader(postShader);
    CloseWindow();
    return 0;
}

#endif
