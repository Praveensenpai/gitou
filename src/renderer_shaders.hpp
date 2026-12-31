#pragma once

namespace vn::shaders {

inline const char* kFullVS = R"GLSL(
#version 330 core
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec2 aUv;
out vec2 vUv;
void main() {
    vUv = aUv;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)GLSL";

inline const char* kBgFS = R"GLSL(
#version 330 core
in vec2 vUv;
out vec4 FragColor;

uniform sampler2D uTexA;
uniform sampler2D uTexB;
uniform float uMix;
uniform float uTime;
uniform vec2 uRes;
uniform vec2 uAspectScaleA;
uniform vec2 uAspectScaleB;
uniform vec2 uOffset;
uniform int uMode;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float rainLayer(vec2 uv, float t, float scale, float speed, float angle) {
    mat2 rot = mat2(cos(angle), -sin(angle), sin(angle), cos(angle));
    vec2 p = rot * (uv * vec2(uRes.x / uRes.y, 1.0)) * scale;
    p.y += t * speed;
    vec2 id = floor(p);
    vec2 f = fract(p) - 0.5;
    float n = hash21(id);
    float dropX = (n - 0.5) * 0.55;
    float d = abs(f.x - dropX);
    float streak = smoothstep(0.042, 0.0, d) * smoothstep(0.45, -0.22, f.y) * step(0.62, n);
    return streak;
}

void main() {
    vec2 centered = vUv - 0.5;
    vec2 uvA = centered * uAspectScaleA + 0.5 + uOffset;
    vec2 uvB = centered * uAspectScaleB + 0.5 + uOffset;
    uvA = clamp(uvA, 0.002, 0.998);
    uvB = clamp(uvB, 0.002, 0.998);

    vec3 colA = texture(uTexA, uvA).rgb;
    vec3 colB = texture(uTexB, uvB).rgb;
    vec3 col = mix(colB, colA, clamp(uMix, 0.0, 1.0));

    // Scene-specific breathing tungsten flicker
    if (uMode == 1 || uMode == 3) {
        float w = sin(uTime * 11.3) * sin(uTime * 4.7) * sin(uTime * 23.1);
        float flicker = 0.96 + 0.035 * sin(uTime * 1.9) - 0.055 * smoothstep(0.68, 0.96, w);
        col *= flicker;
    }

    // Sweeping warm lantern beam aligned with lamp dome
    if (uMode == 0 || uMode == 1 || uMode == 4) {
        vec2 origin = (uMode == 0) ? vec2(0.755, 0.165) : (uMode == 1 ? vec2(0.37, 0.40) : vec2(0.08, 0.45));
        float baseAng = (uMode == 0) ? 2.86 : (uMode == 1 ? 0.18 : 0.08);
        float sweep = baseAng + sin(uTime * 0.28) * (uMode == 0 ? 0.08 : 0.45);
        vec2 d = vUv - origin;
        float ang = atan(d.y, d.x) - sweep;
        ang = atan(sin(ang), cos(ang));
        float beam = exp(-ang * ang * 26.0) * smoothstep(0.95, 0.04, length(d));
        float beamStrength = (uMode == 0) ? 0.12 : (uMode == 4 ? 0.08 : 0.06);
        col += vec3(0.96, 0.69, 0.30) * beam * beamStrength;
    }

    // Smooth left-side scrim on title screen so typography pops cleanly
    if (uMode == 0) {
        float scrim = 1.0 - smoothstep(0.16, 0.62, vUv.x);
        col *= mix(1.0, 0.36, scrim);
    }

    // Layered diagonal rain streaks
    float rainStrength = (uMode == 0 || uMode == 4) ? 0.25 : (uMode == 1 ? 0.12 : (uMode == 2 ? 0.06 : 0.03));
    float r1 = rainLayer(vUv, uTime, 18.0, 15.0, -0.22);
    float r2 = rainLayer(vUv + 0.37, uTime * 1.3, 30.0, 21.0, -0.22);
    col += vec3(0.64, 0.76, 0.85) * (r1 * 0.65 + r2 * 0.45) * rainStrength;

    // Gentle floating dust motes / mist
    float mote = 0.0;
    for (int i = 0; i < 20; ++i) {
        float fi = float(i);
        vec2 mp = vec2(
            fract(hash21(vec2(fi, 1.3)) + uTime * (0.008 + 0.006 * fract(fi * 0.37))),
            fract(hash21(vec2(fi, 7.1)) + sin(uTime * 0.42 + fi) * 0.022 + uTime * 0.004)
        );
        float dist = length((vUv - mp) * vec2(uRes.x / uRes.y, 1.0));
        mote += smoothstep(0.011, 0.0, dist) * 0.11;
    }
    vec3 moteCol = (uMode == 3 || uMode == 2) ? vec3(0.95, 0.72, 0.38) : vec3(0.68, 0.80, 0.88);
    col += moteCol * mote;

    // Subtle atmospheric vignette
    float vig = 1.0 - smoothstep(0.46, 0.98, length((vUv - 0.5) * vec2(1.12, 1.04)));
    col *= mix(0.58, 1.0, vig);

    // Subtle film grain
    float grain = (hash21(vUv * uRes + fract(uTime * 17.0) * 100.0) - 0.5) * 0.020;
    col += grain;

    FragColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
)GLSL";

inline const char* kRectVS = R"GLSL(
#version 330 core
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec2 aUv;
uniform vec2 uRes;
uniform vec4 uRect; // x, y, w, h in top-left pixel coords
out vec2 vLocal;
out vec2 vUv;
void main() {
    vUv = aUv;
    vLocal = aPos * uRect.zw;
    vec2 px = uRect.xy + vLocal;
    vec2 ndc = vec2((px.x / uRes.x) * 2.0 - 1.0, 1.0 - (px.y / uRes.y) * 2.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
}
)GLSL";

inline const char* kSpriteFS = R"GLSL(
#version 330 core
in vec2 vUv;
out vec4 FragColor;
uniform sampler2D uTex;
uniform float uAlpha;
uniform float uBrightness;
uniform vec3 uTint;
void main() {
    vec4 c = texture(uTex, vUv);
    if (c.a < 0.01) discard;
    vec3 rgb = c.rgb * uBrightness * uTint;
    float bot = smoothstep(0.0, 0.16, vUv.y);
    rgb *= mix(0.76, 1.0, bot);
    FragColor = vec4(rgb, c.a * uAlpha);
}
)GLSL";

// Upgraded SDF panel shader: analytic fwidth AA, vertical/horizontal gradient,
// top inner specular hairline, soft outer bloom glow, and diagonal hover shimmer.
inline const char* kPanelFS = R"GLSL(
#version 330 core
in vec2 vLocal;
out vec4 FragColor;

uniform vec2 uPad;      // glow padding around inner rect
uniform vec2 uSize;     // inner rect size
uniform float uRadius;
uniform vec4 uFillTop;
uniform vec4 uFillBot;
uniform vec4 uBorder;
uniform vec4 uHighlight;
uniform vec4 uGlow;
uniform float uBorderW;
uniform float uGlowSize;
uniform float uShimmerPos;
uniform float uShimmerAlpha;
uniform int uHorizGrad;

float roundedBoxSdf(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + vec2(r);
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

void main() {
    vec2 p = vLocal - uPad;
    vec2 halfSize = uSize * 0.5;
    float r = min(uRadius, min(halfSize.x, halfSize.y));
    float d = roundedBoxSdf(p - halfSize, halfSize, r);
    float aa = max(fwidth(d), 0.6);

    // Outer ambient glow
    vec4 outCol = vec4(0.0);
    if (uGlowSize > 0.1 && uGlow.a > 0.001) {
        float gMask = exp(-max(d, 0.0) * (2.6 / uGlowSize)) * smoothstep(-2.0, 0.5, d);
        outCol = vec4(uGlow.rgb, uGlow.a * gMask);
    }

    // Body fill with smooth gradient
    float bodyMask = 1.0 - smoothstep(-aa * 0.5, aa * 0.5, d);
    if (bodyMask > 0.001) {
        float gt = (uHorizGrad != 0) ? clamp(p.x / max(uSize.x, 1.0), 0.0, 1.0)
                                     : clamp(p.y / max(uSize.y, 1.0), 0.0, 1.0);
        vec4 fill = mix(uFillTop, uFillBot, gt);

        // Diagonal shimmer sweep on hover
        if (uShimmerAlpha > 0.001 && uShimmerPos >= 0.0) {
            float diag = (p.x / max(uSize.x, 1.0)) * 0.85 + (p.y / max(uSize.y, 1.0)) * 0.15;
            float sh = exp(-pow((diag - uShimmerPos) * 5.8, 2.0));
            fill.rgb = mix(fill.rgb, vec3(1.0, 0.89, 0.68), sh * uShimmerAlpha);
        }

        // Delicate top inner hairline sheen (glass edge highlight)
        if (uHighlight.a > 0.001) {
            float innerTop = smoothstep(2.6, 0.4, p.y) * smoothstep(-aa, -1.6, d);
            fill.rgb = mix(fill.rgb, uHighlight.rgb, innerTop * uHighlight.a);
        }

        // Crisp border stroke
        if (uBorderW > 0.01 && uBorder.a > 0.001) {
            float innerMask = 1.0 - smoothstep(-aa * 0.5, aa * 0.5, d + uBorderW);
            float ring = clamp(bodyMask - innerMask, 0.0, 1.0);
            vec4 bPremul = vec4(uBorder.rgb * uBorder.a, uBorder.a) * ring;
            vec4 fPremul = vec4(fill.rgb * fill.a, fill.a) * innerMask;
            vec4 comp = bPremul + fPremul;
            float outA = comp.a;
            if (outA > 0.001) {
                vec4 body = vec4(comp.rgb / outA, outA);
                // Composite body over glow
                float a = body.a + outCol.a * (1.0 - body.a);
                vec3 rgb = (body.rgb * body.a + outCol.rgb * outCol.a * (1.0 - body.a)) / max(a, 0.0001);
                outCol = vec4(rgb, a);
            }
        } else {
            vec4 body = vec4(fill.rgb, fill.a * bodyMask);
            float a = body.a + outCol.a * (1.0 - body.a);
            vec3 rgb = (body.rgb * body.a + outCol.rgb * outCol.a * (1.0 - body.a)) / max(a, 0.0001);
            outCol = vec4(rgb, a);
        }
    }

    if (outCol.a < 0.002) discard;
    FragColor = outCol;
}
)GLSL";

inline const char* kTextVS = R"GLSL(
#version 330 core
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec2 aUv;
layout (location = 2) in float aAlpha;
uniform vec2 uRes;
out vec2 vUv;
out float vAlpha;
void main() {
    vUv = aUv;
    vAlpha = aAlpha;
    vec2 ndc = vec2((aPos.x / uRes.x) * 2.0 - 1.0, 1.0 - (aPos.y / uRes.y) * 2.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
}
)GLSL";

// Subtle gamma lift so white/warm glyphs read crisply on dark glass surfaces
inline const char* kTextFS = R"GLSL(
#version 330 core
in vec2 vUv;
in float vAlpha;
out vec4 FragColor;
uniform sampler2D uAtlas;
uniform vec4 uColor;
void main() {
    float raw = texture(uAtlas, vUv).r;
    float a = pow(clamp(raw, 0.0, 1.0), 0.78);
    if (a * vAlpha < 0.01) discard;
    FragColor = vec4(uColor.rgb, uColor.a * a * vAlpha);
}
)GLSL";

} // namespace vn::shaders
