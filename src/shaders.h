#pragma once

// All motion that would normally be expensive on the CPU (the wave aura, the
// extruded ASCII title, covers and mood orbs) is evaluated in these pixel
// shaders. The CPU only updates a handful of uniforms per frame.

static const char* kShapeVS = R"HLSL(
cbuffer FrameCB : register(b0) { float4 uView; };
struct In {
    float2 pos : POSITION;
    float2 local : TEXCOORD0;
    float2 halfSize : TEXCOORD1;
    float radius : TEXCOORD2;
    float border : TEXCOORD3;
    float4 colA : COLOR0;
    float4 colB : COLOR1;
    float4 colBorder : COLOR2;
};
struct Out {
    float4 pos : SV_POSITION;
    float2 local : TEXCOORD0;
    float2 halfSize : TEXCOORD1;
    float radius : TEXCOORD2;
    float border : TEXCOORD3;
    float4 colA : COLOR0;
    float4 colB : COLOR1;
    float4 colBorder : COLOR2;
};
Out main(In i) {
    Out o;
    o.pos = float4(i.pos.x / uView.x * 2.0 - 1.0, 1.0 - i.pos.y / uView.y * 2.0, 0.0, 1.0);
    o.local = i.local;
    o.halfSize = i.halfSize;
    o.radius = i.radius;
    o.border = i.border;
    o.colA = i.colA;
    o.colB = i.colB;
    o.colBorder = i.colBorder;
    return o;
}
)HLSL";

static const char* kShapePS = R"HLSL(
struct In {
    float4 pos : SV_POSITION;
    float2 local : TEXCOORD0;
    float2 halfSize : TEXCOORD1;
    float radius : TEXCOORD2;
    float border : TEXCOORD3;
    float4 colA : COLOR0;
    float4 colB : COLOR1;
    float4 colBorder : COLOR2;
};
float4 main(In i) : SV_TARGET {
    float2 q = abs(i.local) - (i.halfSize - i.radius);
    float dist = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - i.radius;
    float aa = max(fwidth(dist), 0.0001);
    float cov = smoothstep(aa * 0.75, -aa * 0.75, dist);
    float ty = saturate(i.local.y / max(i.halfSize.y * 2.0, 1.0) + 0.5);
    float4 fill = lerp(i.colA, i.colB, ty);
    float bt = 0.0;
    if (i.border > 0.0) {
        bt = smoothstep(-i.border - aa * 0.7, -i.border + aa * 0.7, dist);
    }
    float4 col = lerp(fill, i.colBorder, bt);
    float a = col.a * cov;
    return float4(col.rgb * a, a);
}
)HLSL";

static const char* kGlyphVS = R"HLSL(
cbuffer FrameCB : register(b0) { float4 uView; };
struct In {
    float2 pos : POSITION;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
};
struct Out {
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
};
Out main(In i) {
    Out o;
    o.pos = float4(i.pos.x / uView.x * 2.0 - 1.0, 1.0 - i.pos.y / uView.y * 2.0, 0.0, 1.0);
    o.uv = i.uv;
    o.color = i.color;
    return o;
}
)HLSL";

static const char* kGlyphPS = R"HLSL(
Texture2D<float> atlasTex : register(t0);
SamplerState sampLin : register(s0);
struct In {
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
};
float4 main(In i) : SV_TARGET {
    float g = atlasTex.Sample(sampLin, i.uv).r;
    float a = g * i.color.a;
    return float4(i.color.rgb * a, a);
}
)HLSL";

static const char* kArtCommon = R"HLSL(
cbuffer ArtCB : register(b0) {
    float4 uRect;
    float4 uP0; // x = time, y = reveal, z = alpha, w = pulse
    float4 uP1; // x = aura pass, z = cover kind, w = corner radius
    float4 uP2; // x/y = pointer or seed, z = cell scale, w = spare
    float4 uPal0; // highlight
    float4 uPal1; // mid
    float4 uPal2; // low
    float4 uPal3; // background
    float4 uView;
};
Texture2D<float> atlasTex : register(t0);
Texture2D<float> titleMask : register(t1);
SamplerState sampLin : register(s0);

float hash21(float2 p) {
    return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453123);
}

float atlasGlyph(int gi, float2 f) {
    int gx = gi % 16;
    int gy = gi / 16;
    float2 uv = (float2(gx, gy) + clamp(f, 0.002, 0.998)) / float2(16.0, 11.0);
    return atlasTex.Sample(sampLin, uv).r;
}

// The atlas was generated in ASCII order first, so code - 32 is the slot.
int rampCode(int i) {
    if (i <= 1) return 46;  // .
    if (i == 2) return 58;  // :
    if (i == 3) return 45;  // -
    if (i == 4) return 61;  // =
    if (i == 5) return 43;  // +
    if (i == 6) return 42;  // *
    if (i == 7) return 35;  // #
    if (i == 8) return 37;  // %
    return 64;              // @
}

float3 fireColor(float t) {
    t = saturate(t);
    float3 c0 = float3(0.11, 0.015, 0.16);
    float3 c1 = float3(0.44, 0.035, 0.38);
    float3 c2 = float3(0.90, 0.08, 0.55);
    float3 c3 = float3(1.00, 0.25, 0.46);
    float3 c4 = float3(1.00, 0.55, 0.13);
    float3 c5 = float3(1.00, 0.86, 0.14);
    float3 c6 = float3(1.00, 0.97, 0.66);
    if (t < 0.22) return lerp(c0, c1, t / 0.22);
    if (t < 0.42) return lerp(c1, c2, (t - 0.22) / 0.20);
    if (t < 0.62) return lerp(c2, c3, (t - 0.42) / 0.20);
    if (t < 0.78) return lerp(c3, c4, (t - 0.62) / 0.16);
    if (t < 0.92) return lerp(c4, c5, (t - 0.78) / 0.14);
    return lerp(c5, c6, (t - 0.92) / 0.08);
}

float3 palColor(float t) {
    t = saturate(t);
    if (t < 0.5) return lerp(uPal2.rgb, uPal1.rgb, t * 2.0);
    return lerp(uPal1.rgb, uPal0.rgb, (t - 0.5) * 2.0);
}

void comp(inout float4 acc, float ga, float3 col) {
    acc.rgb = col * ga + acc.rgb * (1.0 - ga);
    acc.a = ga + acc.a * (1.0 - ga);
}

float sdSeg(float2 p, float2 a, float2 b) {
    float2 pa = p - a;
    float2 ba = b - a;
    float h = saturate(dot(pa, ba) / dot(ba, ba));
    return length(pa - ba * h);
}
)HLSL";

static const char* kArtVS = R"HLSL(
cbuffer ArtCB : register(b0) {
    float4 uRect;
    float4 uP0;
    float4 uP1;
    float4 uP2;
    float4 uPal0;
    float4 uPal1;
    float4 uPal2;
    float4 uPal3;
    float4 uView;
};
struct Out {
    float4 pos : SV_POSITION;
    float2 local : TEXCOORD0;
};
Out main(uint id : SV_VertexID) {
    float2 corners[4] = { float2(0, 0), float2(1, 0), float2(0, 1), float2(1, 1) };
    float2 c = corners[id];
    float2 px = uRect.xy + c * uRect.zw;
    Out o;
    o.pos = float4(px.x / uView.x * 2.0 - 1.0, 1.0 - px.y / uView.y * 2.0, 0.0, 1.0);
    o.local = c * uRect.zw;
    return o;
}
)HLSL";

static const char* kAuraPS = R"HLSL(
struct In {
    float4 pos : SV_POSITION;
    float2 local : TEXCOORD0;
};
float4 main(In i) : SV_TARGET {
    float2 R = uRect.zw;
    float t = uP0.x;
    float globalA = uP0.z;
    float pulse = uP0.w;
    int layerPass = int(uP1.x + 0.5);
    float activity = saturate(uP1.y);
    float idle = 1.0 - activity;
    float beat = saturate(uP1.z);

    float cellH = max(4.4, R.y / 140.0);
    cellH = clamp(cellH, 4.4, 11.5) * uP2.z;
    if (layerPass == 0) cellH *= 1.55;
    float cellW = cellH * 0.6875;
    float2 g = i.local / float2(cellW, cellH);
    float2 ci = floor(g);
    float2 cf = frac(g);
    float2 center = (ci + 0.5) * float2(cellW, cellH);
    float2 n = (center - 0.5 * R) / (0.5 * R.y);
    n -= uP2.xy * float2(0.07, 0.055) * (layerPass == 0 ? 0.5 : 1.0);

    float tt = t + (layerPass == 0 ? 1.7 : 0.0);
    float breath = 1.0 + 0.028 * sin(tt * 1.05) + 0.05 * pulse +
                   idle * 0.028 * sin(uP2.w * 1.25 + 0.6) + beat * 0.060;
    float2 p = n / breath * 0.76;
    float flow = sin(p.x * 1.9 + tt * 0.23 + sin(p.y * 2.3 - tt * 0.17) * 1.35) +
                 cos(p.y * 2.5 - tt * 0.19 + sin(p.x * 1.8 + tt * 0.12) * 1.1);
    float2 q = p + 0.05 * float2(flow, cos(p.x * 2.0 + tt * 0.16 - p.y * 1.2));
    q += 0.045 * pulse * float2(sin(p.y * 5.0 + tt * 4.0), cos(p.x * 5.0 - tt * 3.2));

    float2 yc = float2(-0.24 + 0.035 * sin(tt * 0.31), 0.03 + 0.03 * cos(tt * 0.27));
    float2 dy = (q - yc) * float2(0.94, 1.06);
    float ay = atan2(dy.y, dy.x);
    float dY = length(dy) + 0.035 * sin(ay * 3.0 + tt * 0.8 + length(dy) * 4.0);
    float rY = 0.50 + 0.028 * sin(tt * 1.15);
    float Iy = exp(-pow(dY / max(rY, 0.01), 2.0) * 2.15);
    float core = exp(-pow(length(q - yc) / 0.20, 2.0) * 1.8);

    float2 mc = float2(0.18 + 0.035 * sin(tt * 0.24 + 0.5),
                       0.12 + 0.035 * cos(tt * 0.29));
    float2 dm = (q - mc) * float2(0.80, 1.03);
    float rm = length(dm);
    float am = atan2(dm.y, dm.x);
    float dmw = rm + 0.065 * sin(am * 4.0 - tt * 0.35 + rm * 3.0);
    float rM = 0.86 + 0.03 * sin(tt * 0.9 + 1.0);
    float Im = exp(-pow(dmw / rM, 2.0) * 1.75);

    float haze = exp(-pow(length(q) / 1.36, 2.0) * 1.45) *
                 (0.5 + 0.5 * sin(q.x * 3.0 + tt * 0.2 + sin(q.y * 2.4 - tt * 0.25) * 1.4));

    float ridge = pow(max(0.0, cos(am * 5.0 + tt * 0.15 + sin(am * 3.0 - tt * 0.23) * 1.1)), 5.0) * 0.92 +
                  pow(max(0.0, cos(am * 9.0 - tt * 0.12 + sin(am * 2.0 + tt * 0.17))), 8.0) * 0.66 +
                  pow(max(0.0, cos(am * 14.0 + tt * 0.1 + 1.0)), 11.0) * 0.44;
    float rayR = exp(-pow((dmw - 0.98) / 0.38, 2.0));
    float Irays = ridge * rayR;

    float hsh = hash21(ci + float2(layerPass * 37.0, 11.0));
    float flick = 0.94 + 0.06 * sin(tt * 9.0 + center.x * 0.07 + center.y * 0.05);
    float D = (Iy * 1.20 + Im * 0.95 + Irays * 1.12 + haze * 0.30) * flick *
              (1.0 + beat * 0.20);
    float tone = saturate(Iy * 1.28 + core * 0.75 - Im * 0.22 + 0.05 + 0.07 * flow +
                          beat * 0.060);

    int code = 32;
    float3 col = float3(0.0, 0.0, 0.0);
    float a = 0.0;
    if (layerPass == 0) {
        float rr = length(n * float2(0.64, 0.80));
        float wall = smoothstep(1.08, 0.40, rr);
        int bgCode = (hsh < 0.22) ? 58 : ((hsh < 0.48) ? 59 : ((hsh < 0.71) ? 43 : ((hsh < 0.88) ? 42 : 35)));
        code = bgCode;
        col = lerp(uPal3.rgb, palColor(tone) * 0.88, saturate(0.10 + tone * 0.62));
        a = wall * (0.36 + 0.34 * saturate(tone * 1.6));
        if (D > 0.035) {
            int idx = 1 + int(floor(pow(saturate(D * 0.85), 0.58) * 5.6 + (hsh - 0.5)));
            idx = clamp(idx, 1, 6);
            code = rampCode(idx);
            col = palColor(tone) * 0.93;
            a = max(a, pow(saturate(D * 0.85), 0.55) * 0.86);
        }
        a *= globalA;
    } else {
        if (D <= 0.028) return float4(0.0, 0.0, 0.0, 0.0);
        int idx = 1 + int(floor(pow(saturate(D), 0.60) * 8.6 + (hsh - 0.5) * 0.9));
        idx = clamp(idx, 1, 9);
        code = rampCode(idx);
        col = palColor(tone);
        col = lerp(col, lerp(uPal0.rgb, float3(1.0, 0.96, 0.70), 0.55),
                   saturate(core * 0.78 + (Iy - Im) * 0.35) * 0.65);
        a = saturate(pow(saturate(D), 0.55) * 1.42) * globalA;
    }
    float intro = uView.z;
    if (intro < 1.9) {
        // Intro: the whole field fades in scrambled, then cells lock into the wave.
        float fadeIn = saturate(intro * 4.0);
        float settle = 1.0 - saturate((intro - 0.80) / 0.20);
        if (layerPass == 0) {
            float floorA = 0.30 * (0.65 + 0.35 * hsh) * settle;
            if (floorA > 0.001) {
                a = max(a, floorA * globalA);
                col = lerp(col, palColor(0.30 + 0.24 * hsh) * 0.90, settle * 0.85);
            }
        }
        if (intro * 1.6 < 0.55 + hsh * 0.85) {
            float scramble = hash21(ci + float2(floor(tt * 24.0), layerPass * 19.0));
            code = rampCode(1 + int(floor(scramble * 8.0)));
            a *= 0.80;
        }
        a *= fadeIn;
    }
    float glyph = atlasGlyph(code - 32, cf);
    a *= glyph;
    if (a <= 0.002) return float4(0.0, 0.0, 0.0, 0.0);
    float3 outCol = col * (0.92 + 0.08 * sin(tt * 4.0 + center.y * 0.03));
    outCol *= 1.0 + beat * 0.14;
    float lum = dot(outCol, float3(0.2126, 0.7152, 0.0722));
    outCol = lerp(outCol, float3(lum, lum, lum), idle * 0.86);
    outCol *= lerp(0.64, 1.0, activity);
    outCol *= 1.0 + idle * 0.065 * sin(uP2.w * 1.25 + 0.6);
    outCol *= 1.035;
    a *= lerp(0.68, 1.0, activity);
    return float4(outCol * a, a);
}
)HLSL";

static const char* kTitlePS = R"HLSL(
struct In {
    float4 pos : SV_POSITION;
    float2 local : TEXCOORD0;
};
float sampleMaskPx(float2 p) {
    float2 R = uRect.zw;
    float2 uv = p / R;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) return 0.0;
    return titleMask.Sample(sampLin, uv).r;
}
float4 main(In i) : SV_TARGET {
    float2 R = uRect.zw;
    float t = uP0.x;
    float alpha = uP0.z;
    float pulse = uP0.w;
    float2 p = i.local;

    // Rare, brief scan-slice glitch while the wave refreshes.
    float band = floor(p.y / 7.0);
    float jitter = (hash21(float2(band, floor(t * 29.0))) - 0.5) * 9.0;
    p.x += jitter * pulse * step(0.88, hash21(float2(band * 0.37, floor(t * 23.0))));

    float4 acc = float4(0.0, 0.0, 0.0, 0.0);
    // Extruded normal-font title, three offset shadows.
    float m3 = sampleMaskPx(p - float2(10.0, 11.0));
    float m2 = sampleMaskPx(p - float2(6.5, 7.5));
    float m1 = sampleMaskPx(p - float2(3.0, 4.0));
    if (m3 > 0.01) comp(acc, m3 * 0.82, saturate(uPal2.rgb));
    if (m2 > 0.01) comp(acc, m2 * 0.9, saturate(uPal1.rgb * 1.45));
    if (m1 > 0.01) comp(acc, m1 * 0.95, saturate(uPal0.rgb * 1.55));

    float m = sampleMaskPx(p);
    if (m > 0.004) {
        float sweep = fmod(t * 92.0, R.x + 260.0) - 130.0;
        float hl = smoothstep(110.0, 0.0, abs(p.x - sweep));
        float3 topCol = lerp(saturate(uPal0.rgb * 1.85), float3(1.0, 1.0, 1.0), 0.28);
        float3 bottomCol = lerp(saturate(uPal1.rgb * 2.1), float3(1.0, 1.0, 1.0), 0.36);
        float3 col = lerp(bottomCol, topCol, saturate(1.0 - p.y / R.y));
        col = lerp(col, float3(1.0, 0.995, 0.92), hl * 0.35) * (1.0 + 0.055 * hl);
        comp(acc, m, col);
    }
    // Darker overall, and dimmed further on pause together with the wave.
    acc.rgb *= 0.7225;
    float activity = saturate(uP1.y);
    float idle = 1.0 - activity;
    float lum = dot(acc.rgb, float3(0.2126, 0.7152, 0.0722));
    acc.rgb = lerp(acc.rgb, float3(lum, lum, lum), idle * 0.86);
    acc.rgb *= lerp(0.64, 1.0, activity);
    acc.a *= lerp(0.68, 1.0, activity);
    return acc * alpha;
}
)HLSL";

static const char* kCoverPS = R"HLSL(
struct In {
    float4 pos : SV_POSITION;
    float2 local : TEXCOORD0;
};

float2 artField(int kind, float2 p, float t, float seed) {
    float r = length(p);
    float a = atan2(p.y, p.x);

    if (kind == 0) { // heart
        float2 q = p;
        q.y -= 0.02;
        float hx = q.x * 0.92;
        float hy = -q.y * 0.92;
        float v = hx * hx + hy * hy - 1.0;
        float f = v * v * v - hx * hx * hy * hy * hy;
        if (f < 0.0) {
            float2 hp = q + float2(0.27, 0.30);
            float tone = saturate(0.56 - q.x * 0.26 - q.y * 0.36 + (-f) * 0.30 +
                             0.40 * exp(-dot(hp, hp) * 5.0));
            return float2(1.0, clamp(tone, 0.12, 1.0));
        }
    }
    if (kind == 1) { // bloom
        float R = 0.46 + 0.20 * cos(a * 5.0 + t * 0.30 + 0.8 * sin(r * 5.0 + t * 0.2)) +
                  0.07 * cos(a * 3.0 - t * 0.22 + 1.0);
        if (r < R && r < 0.86) {
            float tone = saturate(0.82 - r * 0.75 + 0.16 * cos(a * 5.0 + t * 0.30) +
                             0.10 * sin(r * 12.0 - t * 0.6));
            return float2(1.0, clamp(tone, 0.15, 1.0));
        }
    }
    if (kind == 2) { // snow
        float aa = atan2(p.y, p.x) + t * 0.08;
        float c = abs(cos(3.0 * aa));
        float R = 0.14 + 0.69 * pow(c, 12.0) +
                  0.17 * pow(c, 3.0) * smoothstep(0.88, 0.20, r);
        if (r < R && r < 0.90) {
            float tone = saturate(0.93 - r * 0.45 + 0.15 * sin(aa * 6.0 + t * 0.4));
            return float2(1.0, clamp(tone, 0.20, 1.0));
        }
    }
    if (kind == 3) { // flame
        float h = saturate((1.0 - p.y) * 0.5);
        if (h > 0.035 && h < 0.97) {
            float cx = 0.12 * sin(h * 4.7 + t * 1.2 + seed) +
                       0.10 * sin(p.y * 9.0 - t * 2.3 + seed * 2.0);
            float env = pow(sin(3.14159 * saturate(h * 0.93 + 0.04)), 0.72);
            float w = 0.56 * env * (0.83 + 0.17 * sin(h * 14.0 - t * 2.0 + p.x * 4.0));
            if (abs(p.x - cx) < w && w > 0.01) {
                float inner = 1.0 - abs(p.x - cx) / w;
                return float2(1.0, saturate(0.28 + 0.66 * inner + 0.20 * h));
            }
        }
    }
    if (kind == 4) { // mountain
        float ridge = -0.10 + 0.36 * cos(p.x * 2.0 + 0.35) + 0.12 * cos(p.x * 5.1 + seed) +
                      0.045 * sin(p.x * 14.0 + seed);
        if (p.y > ridge) {
            float d = p.y - ridge;
            float cap = smoothstep(0.18, 0.02, d);
            float tone = saturate(0.38 + 0.40 * cap + 0.22 * sin(p.x * 11.0 + seed) * sin(p.y * 7.0) +
                             0.16 * (1.0 - d));
            return float2(1.0, tone);
        }
    }
    if (kind == 5 || kind == 7) { // night / sleep
        float2 m = p - float2(-0.14, -0.12);
        float d1 = length(m);
        float2 cut = p - float2(0.05, -0.27);
        float d2 = length(cut);
        if (d1 < 0.56 && d2 > 0.47) {
            float tone = saturate(0.92 - d1 * 0.32 - 0.10 * abs(p.x + 0.35));
            return float2(1.0, tone);
        }
        if (kind == 7 && p.y > 0.36) {
            float w1 = 0.09 * sin(p.x * 4.4 + t * 0.45 + seed);
            if (abs(p.y - (0.48 + w1)) < 0.038 || abs(p.y - (0.62 + w1 * 0.7)) < 0.030) {
                return float2(1.0, saturate(0.78 - abs(p.x) * 0.22));
            }
        }
        float2 st = abs(p - float2(0.48, -0.52));
        if (st.x + st.y < 0.09 ||
            (abs(p.x - 0.48) < 0.02 && abs(p.y + 0.52) < 0.11) ||
            (abs(p.y + 0.52) < 0.02 && abs(p.x - 0.48) < 0.11)) return float2(1.0, 0.94);
    }
    if (kind == 6) { // bars
        float cx = -1.0;
        if (abs(p.x + 0.57) < 0.13) cx = -0.57;
        else if (abs(p.x + 0.19) < 0.13) cx = -0.19;
        else if (abs(p.x - 0.19) < 0.13) cx = 0.19;
        else if (abs(p.x - 0.57) < 0.13) cx = 0.57;
        float cy = -0.10 + 0.03 * sin(t * 0.7 + cx * 4.0);
        if (cx > -0.9 && abs(p.y - cy) < 0.19) {
            float tone = saturate(0.58 + (cx - p.x) * 0.8 + (cy - p.y) * 0.5 +
                             0.12 * sin(t * 0.8 + cx * 5.0));
            return float2(1.0, tone);
        }
    }
    if (kind == 8) { // duo
        float2 c1 = p - float2(-0.30, -0.20);
        float2 c2 = p - float2(0.30, -0.22);
        bool h1 = length(c1) < 0.23;
        bool h2 = length(c2) < 0.22;
        bool b1 = pow(p.x + 0.30, 2.0) / 0.1296 + pow(p.y - 0.60, 2.0) / 0.2704 < 1.0 && p.y > 0.03;
        bool b2 = pow(p.x - 0.30, 2.0) / 0.1156 + pow(p.y - 0.60, 2.0) / 0.2704 < 1.0 && p.y > 0.03;
        if (h1 || h2 || b1 || b2) {
            float tone = saturate(0.52 - p.y * 0.24 + (h1 ? 0.24 : (h2 ? 0.18 : 0.0)) -
                             abs(p.x - (h1 ? -0.30 : (h2 ? 0.30 : 0.0))) * 0.3);
            return float2(1.0, tone);
        }
    }
    if (kind == 9) { // castle
        float halfW = 0.0;
        float top = -1.0;
        float bot = 0.72;
        if (abs(p.x) < 0.20) { halfW = 0.20; top = -0.62; }
        else if (abs(p.x + 0.55) < 0.13) { halfW = 0.13; top = -0.22; }
        else if (abs(p.x - 0.55) < 0.13) { halfW = 0.13; top = -0.28; }
        else if (abs(p.x) < 0.73 && p.y > 0.50) { halfW = 0.73; top = 0.50; }
        if (halfW > 0.0 && p.y > top && p.y < bot) {
            bool topBand = p.y < top + 0.15;
            bool batt = frac((p.x + 10.0) * 7.2) < 0.52;
            bool inRoof = false;
            if (abs(p.x) < 0.29 && p.y < -0.55 && p.y > -0.90) {
                float ww = (-0.55 - p.y) * 0.83;
                if (abs(p.x) < ww) inRoof = true;
            }
            if (inRoof || !topBand || batt) {
                float tone = saturate(0.40 + 0.26 * (1.0 - (p.y + 1.0) * 0.5) +
                                 0.10 * sin(p.x * 31.0 + seed) * sin(p.y * 23.0) +
                                 0.15 * sin(p.x * 7.0 + p.y * 5.0));
                if (p.y < top + 0.03) tone = saturate(tone + 0.15);
                return float2(1.0, tone);
            }
        }
    }
    if (kind == 10) { // rain
        float coord = p.x * 6.8 + p.y * 2.1 + 0.35 * sin(p.y * 4.1 + t * 0.45 + seed);
        float cell = floor(coord);
        float f = frac(coord);
        float h = hash21(float2(cell + seed * 11.0, floor(p.y * 4.0 + cell * 0.37)));
        if (f < 0.165 && h > 0.47 && p.y > -0.92 + h * 0.62) {
            return float2(1.0, saturate(0.56 + 0.36 * h + 0.1 * sin(p.y * 8.0 + t)));
        }
        if (p.y > 0.58) {
            float w = 0.07 * sin(p.x * 6.0 + t * 0.9 + seed);
            if (abs(p.y - (0.70 + w)) < 0.035) return float2(1.0, 0.68);
        }
    }
    if (kind == 11) { // neon
        float d1 = abs(p.x * 0.82 + p.y * 0.57 - 0.07 * sin(t * 0.42 + seed));
        float d2 = abs(p.x * 0.76 - p.y * 0.65 + 0.07 * sin(t * 0.34 + seed * 1.7));
        float glow = exp(-d1 * d1 * 30.0) + exp(-d2 * d2 * 34.0);
        if (glow > 0.20) return float2(1.0, saturate(glow * 0.86 + 0.10 * sin(p.x * 7.0 + t) + 0.06));
    }
    if (kind == 12) { // grid
        float sunR = length(p - float2(0.0, -0.16));
        if (sunR < 0.42) {
            bool cut = (p.y > -0.02) && (frac((p.y + 2.0) * 11.0 - t * 0.35) < 0.42);
            if (!cut) {
                float tone = saturate(0.94 - sunR * 0.50 + 0.08 * sin(p.y * 24.0 + t));
                return float2(1.0, tone);
            }
        }
        if (p.y > 0.12) {
            float inv = 1.0 / (p.y + 0.16);
            float f1 = frac(p.x * inv * 1.35 + t * 0.03);
            float f2 = frac(inv * 2.4 - t * 0.10);
            if (abs(f1 - 0.5) < 0.055 || abs(f2 - 0.5) < 0.075) {
                return float2(1.0, saturate(0.45 + 0.35 * (1.0 - p.y * 0.5) + 0.10 * sin(p.x * 9.0 + t)));
            }
        }
    }
    if (kind == 13) { // orbit
        float2 c = p - float2(0.0, 0.03);
        float rr = length(c);
        float re = length(float2(p.x / 0.86, (p.y + 0.12) / 0.24));
        if (rr < 0.40) {
            float2 hp = c + float2(0.12, 0.15);
            float tone = saturate(0.68 - p.x * 0.30 - p.y * 0.40 + 0.35 * exp(-dot(hp, hp) * 16.0));
            return float2(1.0, tone);
        }
        if (abs(re - 1.0) < 0.10 && (p.y < -0.04 || p.y > 0.15)) {
            return float2(1.0, saturate(0.72 - abs(re - 1.0) * 3.2 + 0.08 * sin(p.x * 8.0 + t * 0.4)));
        }
    }
    if (kind == 14) { // sun
        float2 c = p - float2(0.0, 0.26);
        float rr = length(c);
        float aa = atan2(c.y, c.x);
        float rayMax = 0.56 + 0.34 * pow(abs(cos(aa * 6.0 + t * 0.12 + seed)), 11.0);
        bool body = rr < 0.53;
        bool ray = (rr >= 0.53 && rr < rayMax && p.y < 0.23);
        if (body && p.y > 0.26 && frac((p.y - 0.26) * 15.0 + t * 0.35) < 0.35) body = false;
        if (body || ray) return float2(1.0, saturate(0.92 - rr * 0.36 + 0.10 * sin(p.x * 8.0 + p.y * 6.0 + t)));
    }
    if (kind == 15) { // cloud
        float w = sin(p.x * 3.0 + p.y * 4.3 + 1.2 * sin(p.y * 5.0 - t * 0.25 + seed)) +
                  0.5 * sin(p.x * 6.0 - p.y * 2.4 + t * 0.18);
        if (w > 0.42) return float2(1.0, saturate(0.38 + 0.58 * w));
    }
    if (kind == 16) { // bolt
        float sway = 0.03 * sin(t * 1.3 + seed);
        float2 a1 = float2(-0.24 + sway, -0.86);
        float2 a2 = float2(0.10 + sway, -0.12);
        float2 a3 = float2(-0.12 + sway, -0.02);
        float2 a4 = float2(0.27 + sway, 0.86);
        float d = min(min(sdSeg(p, a1, a2), sdSeg(p, a2, a3)), sdSeg(p, a3, a4));
        if (d < 0.15) return float2(1.0, saturate(0.96 - d * 4.7 + (d < 0.06 ? 0.12 : 0.0)));
    }
    if (kind == 17) { // rose
        if (r < 0.83) {
            float w = 0.5 + 0.5 * sin(r * 12.0 - a * 2.0 + t * 0.38 + seed);
            if (w > 0.20) return float2(1.0, saturate(0.24 + w * 0.64 - r * 0.18));
        }
    }
    if (kind == 18) { // wave
        float best = 0.0;
        for (int k = 0; k < 3; k++) {
            float fk = float(k);
            float cy = -0.44 + fk * 0.39 + 0.21 * sin(p.x * 3.2 + t * 0.72 + fk * 1.55 + seed);
            float d = abs(p.y - cy);
            float ww = 0.060 - fk * 0.006;
            if (d < ww) best = max(best, saturate(0.92 - d * 5.5 - fk * 0.10 + 0.09 * sin(p.x * 9.0 + t)));
        }
        if (best > 0.0) return float2(1.0, best);
    }
    if (kind == 19) { // orb
        if (r < 0.92) {
            float z = sqrt(saturate(1.0 - r * r));
            float3 nn = float3(p.x, p.y, z);
            float lum = saturate(dot(nn, normalize(float3(-0.55, -0.65, 0.58))));
            return float2(1.0, saturate(lum * 0.86 + 0.08 + 0.10 * sin(p.x * 5.0 + t * 0.5 + seed)));
        }
    }
    return float2(0.0, 0.0);
}

float4 main(In i) : SV_TARGET {
    float2 R = uRect.zw;
    float2 px = i.local;
    float size = min(R.x, R.y);
    int kind = int(uP1.z + 0.5);
    float t = uP0.x;
    float reveal = uP0.y;
    float alpha = uP0.z;
    float radius = uP1.w;
    float seed = uP2.x;

    if (kind == 19) {
        float cellH = clamp(size / 14.0, 3.0, 6.0) * 1.35;
        float cellW = cellH * 0.6875;
        float2 cg = px / float2(cellW, cellH);
        float2 ci = floor(cg);
        float2 cf = frac(cg);
        float2 p = ((ci + 0.5) * float2(cellW, cellH) / size) * 2.0 - 1.0;
        float2 f = artField(19, p, t, seed);
        if (f.x < 0.5) return float4(0.0, 0.0, 0.0, 0.0);
        int idx = clamp(1 + int(floor(f.y * 8.4 + 0.4)), 1, 9);
        float ga = atlasGlyph(rampCode(idx) - 32, cf) * alpha;
        return float4(palColor(f.y) * ga, ga);
    }

    if (reveal < 0.999 && px.y > R.y * reveal) discard;
    float2 d = abs(px - R * 0.5) - (R * 0.5 - radius);
    float dist = length(max(d, 0.0)) + min(max(d.x, d.y), 0.0) - radius;
    if (dist > 0.75) return float4(0.0, 0.0, 0.0, 0.0);
    float aa = saturate(0.75 - dist);

    float cellH = clamp(size / 30.0, 3.5, 9.8);
    float cellW = cellH * 0.6875;
    float2 cg = px / float2(cellW, cellH);
    float2 ci = floor(cg);
    float2 cf = frac(cg);
    float2 p = ((ci + 0.5) * float2(cellW, cellH) / size) * 2.0 - 1.0;

    float2 f = artField(kind, p, t, seed);
    float2 f1 = artField(kind, p - float2(0.090, 0.112), t, seed);
    float2 f2 = artField(kind, p - float2(0.180, 0.224), t, seed);
    int code = 32;
    float ga = 0.0;
    float3 col = float3(0.0, 0.0, 0.0);
    if (f.x > 0.5) {
        int idx = clamp(1 + int(floor(f.y * 9.2 + 0.25)), 1, 9);
        code = rampCode(idx);
        col = palColor(f.y) * (0.94 + 0.08 * sin(p.x * 13.0 + p.y * 17.0 + t * 1.2));
        ga = 1.0;
    } else if (f1.x > 0.5) {
        code = 43;
        col = palColor(f1.y) * float3(0.32, 0.24, 0.30);
        ga = 0.96;
    } else if (f2.x > 0.5) {
        code = 58;
        col = palColor(f2.y) * float3(0.18, 0.16, 0.22);
        ga = 0.90;
    } else {
        float h = hash21(ci + seed * 31.0 + float2(1.7, 3.1));
        if (h > 0.28) {
            code = (h > 0.86) ? 58 : ((h > 0.62) ? 46 : ((h > 0.90) ? 43 : 59));
            col = lerp(uPal3.rgb * 1.25 + 0.025, uPal1.rgb * 0.32, 0.22) + 0.035;
            ga = 0.58 + h * 0.25;
        } else {
            return float4(0.0, 0.0, 0.0, 0.0);
        }
    }
    float g = atlasGlyph(code - 32, cf);
    float a = ga * g * alpha * aa;
    return float4(col * a, a);
}
)HLSL";

static const char* kImagePS = R"HLSL(
Texture2D<float4> coverTex : register(t2);
struct In {
    float4 pos : SV_POSITION;
    float2 local : TEXCOORD0;
};
float4 main(In i) : SV_TARGET {
    float2 R = uRect.zw;
    float alpha = uP0.x;
    float reveal = uP0.y;
    float radius = uP0.z;
    if (reveal < 0.999 && i.local.y > R.y * reveal) discard;
    float2 d = abs(i.local - R * 0.5) - (R * 0.5 - radius);
    float dist = length(max(d, 0.0)) + min(max(d.x, d.y), 0.0) - radius;
    if (dist > 0.75) return float4(0.0, 0.0, 0.0, 0.0);
    float aa = saturate(0.75 - dist);
    float2 uv = i.local / R;
    float4 c = coverTex.Sample(sampLin, uv);
    if (uP1.x > 0.5) {
        float a = c.a * alpha * aa;
        return float4(uPal0.rgb * a, a);
    }
    // A touch of vignette keeps the artwork from fighting the surrounding UI.
    float vig = 0.96 + 0.04 * saturate(1.0 - length(uv - 0.5) * 1.15);
    float a = c.a * alpha * aa;
    return float4(c.rgb * vig * a, a);
}
)HLSL";

static const char* kFillPS = R"HLSL(
struct In {
    float4 pos : SV_POSITION;
    float2 local : TEXCOORD0;
};
float4 main(In i) : SV_TARGET {
    float2 R = uRect.zw;
    float alpha = uP0.z;
    float fraction = saturate(uP0.y);
    float radius = uP1.w;
    float2 d = abs(i.local - R * 0.5) - (R * 0.5 - radius);
    float dist = length(max(d, 0.0)) + min(max(d.x, d.y), 0.0) - radius;
    if (dist > 0.75) return float4(0.0, 0.0, 0.0, 0.0);
    float aa = saturate(0.75 - dist);
    // Intersect the rounded capsule with a vertical reveal, so tiny progress
    // values stay inside the rounded outline instead of poking past its cap.
    float cut = R.x * fraction;
    float covered = saturate(cut - i.local.x + 0.75);
    float a = aa * covered * alpha;
    float3 col = lerp(uPal0.rgb, uPal1.rgb, saturate(i.local.y / max(R.y, 1.0)));
    return float4(col * a, a);
}
)HLSL";

// Downsample to a quarter-resolution buffer with a 4x4 tent filter. uP0.xy is
// one source texel in UV space; sampling with linear filtering keeps the
// kernel dense, so thin text and images do not leave periodic echoes.
static const char* kBackdropDownPS = R"HLSL(
cbuffer ArtCB : register(b0) {
    float4 uRect;
    float4 uP0;
    float4 uP1;
    float4 uP2;
    float4 uPal0;
    float4 uPal1;
    float4 uPal2;
    float4 uPal3;
    float4 uView;
};
Texture2D<float4> srcTex : register(t0);
SamplerState sampLin : register(s0);
struct In {
    float4 pos : SV_POSITION;
    float2 local : TEXCOORD0;
};
float4 main(In i) : SV_TARGET {
    float2 uv = i.local / uRect.zw;
    float2 t = uP0.xy;
    float4 c = srcTex.Sample(sampLin, uv) * 0.25;
    c += (srcTex.Sample(sampLin, uv + float2(t.x, 0.0)) +
          srcTex.Sample(sampLin, uv - float2(t.x, 0.0)) +
          srcTex.Sample(sampLin, uv + float2(0.0, t.y)) +
          srcTex.Sample(sampLin, uv - float2(0.0, t.y))) * 0.125;
    c += (srcTex.Sample(sampLin, uv + float2(t.x, t.y)) +
          srcTex.Sample(sampLin, uv + float2(-t.x, t.y)) +
          srcTex.Sample(sampLin, uv + float2(t.x, -t.y)) +
          srcTex.Sample(sampLin, uv + float2(-t.x, -t.y))) * 0.0625;
    return c;
}
)HLSL";

// Backdrop blur: dense separable Gaussian over the quarter-resolution buffer.
// uP0.xy is the tap step along one axis, so the kernel is a true Gaussian
// rather than a few widely-spaced samples that ghost high-contrast edges.
static const char* kBackdropBlurPS = R"HLSL(
cbuffer ArtCB : register(b0) {
    float4 uRect;
    float4 uP0;
    float4 uP1;
    float4 uP2;
    float4 uPal0;
    float4 uPal1;
    float4 uPal2;
    float4 uPal3;
    float4 uView;
};
Texture2D<float4> srcTex : register(t0);
SamplerState sampLin : register(s0);
struct In {
    float4 pos : SV_POSITION;
    float2 local : TEXCOORD0;
};
float4 main(In i) : SV_TARGET {
    float2 uv = i.local / uRect.zw;
    float2 step = uP0.xy / uRect.zw;
    float4 c = 0.0;
    float total = 0.0;
    [unroll]
    for (int k = -11; k <= 11; ++k) {
        float x = k / 3.5;
        float w = exp(-0.5 * x * x);
        c += srcTex.Sample(sampLin, uv + step * k) * w;
        total += w;
    }
    return float4(c.rgb / total, 1.0);
}
)HLSL";

// First half of the 2x upsampling chain (quarter -> half). Linear filtering
// already removes the coarse steps, and the final composite performs the
// second 2x upsample to the window.
static const char* kBackdropUpPS = R"HLSL(
cbuffer ArtCB : register(b0) {
    float4 uRect;
    float4 uP0;
    float4 uP1;
    float4 uP2;
    float4 uPal0;
    float4 uPal1;
    float4 uPal2;
    float4 uPal3;
    float4 uView;
};
Texture2D<float4> srcTex : register(t0);
SamplerState sampLin : register(s0);
struct In {
    float4 pos : SV_POSITION;
    float2 local : TEXCOORD0;
};
float4 main(In i) : SV_TARGET {
    float2 uv = i.local / uRect.zw;
    return float4(srcTex.Sample(sampLin, uv).rgb, 1.0);
}
)HLSL";

// Composite the blurred snapshot through a rounded mask, with the slight
// saturation lift Yandex Music applies to its frosted backdrop.
static const char* kBackdropTintPS = R"HLSL(
cbuffer ArtCB : register(b0) {
    float4 uRect;
    float4 uP0;
    float4 uP1;
    float4 uP2;
    float4 uPal0;
    float4 uPal1;
    float4 uPal2;
    float4 uPal3;
    float4 uView;
};
Texture2D<float4> srcTex : register(t0);
SamplerState sampLin : register(s0);
struct In {
    float4 pos : SV_POSITION;
    float2 local : TEXCOORD0;
};
float4 main(In i) : SV_TARGET {
    float2 R = uRect.zw;
    float alpha = uP0.x;
    float radius = uP0.y;
    float2 d = abs(i.local - R * 0.5) - (R * 0.5 - radius);
    float dist = length(max(d, 0.0)) + min(max(d.x, d.y), 0.0) - radius;
    if (dist > 0.75) return float4(0.0, 0.0, 0.0, 0.0);
    float aa = saturate(0.75 - dist);
    float2 uv = (uRect.xy + i.local) / uView.xy;
    float4 c = srcTex.Sample(sampLin, uv);
    float l = dot(c.rgb, float3(0.2126, 0.7152, 0.0722));
    c.rgb = lerp(float3(l, l, l), c.rgb, 1.65);
    float a = aa * alpha;
    return float4(c.rgb * a, a);
}
)HLSL";
