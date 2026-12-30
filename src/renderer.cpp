#include "renderer.hpp"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#define GL_GLEXT_PROTOTYPES
#include <SDL3/SDL_opengl.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace vn {

namespace {

const char* kFullVS = R"GLSL(
#version 330 core
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec2 aUv;
out vec2 vUv;
void main() {
    vUv = aUv;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)GLSL";

const char* kBgFS = R"GLSL(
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

const char* kRectVS = R"GLSL(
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

const char* kSpriteFS = R"GLSL(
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
const char* kPanelFS = R"GLSL(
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

const char* kTextVS = R"GLSL(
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
const char* kTextFS = R"GLSL(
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

std::pair<float, float> aspect_fill_scale(const Texture2D* tex, int vw, int vh) {
    if (!tex || tex->width <= 0 || tex->height <= 0 || vw <= 0 || vh <= 0) {
        return {1.0f, 1.0f};
    }
    float view_ar = static_cast<float>(vw) / static_cast<float>(vh);
    float tex_ar = static_cast<float>(tex->width) / static_cast<float>(tex->height);
    if (view_ar > tex_ar) {
        return {0.96f, (tex_ar / view_ar) * 0.96f};
    }
    return {(view_ar / tex_ar) * 0.96f, 0.96f};
}

} // namespace

Renderer::~Renderer() {
    for (auto& [k, t] : textures_) {
        (void)k;
        if (t.id) glDeleteTextures(1, &t.id);
    }
    if (prog_bg_) glDeleteProgram(prog_bg_);
    if (prog_sprite_) glDeleteProgram(prog_sprite_);
    if (prog_panel_) glDeleteProgram(prog_panel_);
    if (prog_text_) glDeleteProgram(prog_text_);
    if (quad_vbo_) glDeleteBuffers(1, &quad_vbo_);
    if (quad_vao_) glDeleteVertexArrays(1, &quad_vao_);
    if (text_vbo_) glDeleteBuffers(1, &text_vbo_);
    if (text_vao_) glDeleteVertexArrays(1, &text_vao_);
}

unsigned int Renderer::compile_program(const char* vs, const char* fs, std::string& err_out) {
    auto compile = [&](GLenum type, const char* src) -> unsigned int {
        unsigned int s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        int ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[1024];
            glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            err_out = std::string("Shader compile error: ") + log;
            glDeleteShader(s);
            return 0;
        }
        return s;
    };
    unsigned int v = compile(GL_VERTEX_SHADER, vs);
    if (!v) return 0;
    unsigned int f = compile(GL_FRAGMENT_SHADER, fs);
    if (!f) { glDeleteShader(v); return 0; }
    unsigned int p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    int ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        err_out = std::string("Shader link error: ") + log;
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

bool Renderer::init(std::string& err_out) {
    prog_bg_ = compile_program(kFullVS, kBgFS, err_out);
    if (!prog_bg_) return false;
    prog_sprite_ = compile_program(kRectVS, kSpriteFS, err_out);
    if (!prog_sprite_) return false;
    prog_panel_ = compile_program(kRectVS, kPanelFS, err_out);
    if (!prog_panel_) return false;
    prog_text_ = compile_program(kTextVS, kTextFS, err_out);
    if (!prog_text_) return false;

    const float unit_quad[] = {
        0.0f, 0.0f, 0.0f, 0.0f,
        1.0f, 0.0f, 1.0f, 0.0f,
        1.0f, 1.0f, 1.0f, 1.0f,
        0.0f, 0.0f, 0.0f, 0.0f,
        1.0f, 1.0f, 1.0f, 1.0f,
        0.0f, 1.0f, 0.0f, 1.0f,
    };
    glGenVertexArrays(1, &quad_vao_);
    glGenBuffers(1, &quad_vbo_);
    glBindVertexArray(quad_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, quad_vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(unit_quad), unit_quad, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(2 * sizeof(float)));
    glEnableVertexAttribArray(1);

    glGenVertexArrays(1, &text_vao_);
    glGenBuffers(1, &text_vbo_);
    glBindVertexArray(text_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, text_vbo_);
    glBufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_DYNAMIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), reinterpret_cast<void*>(2 * sizeof(float)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 5 * sizeof(float), reinterpret_cast<void*>(4 * sizeof(float)));
    glEnableVertexAttribArray(2);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    return true;
}

void Renderer::set_viewport(int w, int h) {
    vw_ = std::max(1, w);
    vh_ = std::max(1, h);
    glViewport(0, 0, vw_, vh_);
}

const Texture2D* Renderer::load_texture(const std::string& path) {
    auto it = textures_.find(path);
    if (it != textures_.end()) {
        return it->second.id ? &it->second : nullptr;
    }
    int w = 0, h = 0, ch = 0;
    stbi_set_flip_vertically_on_load(0);
    unsigned char* data = stbi_load(path.c_str(), &w, &h, &ch, 4);
    Texture2D tex;
    if (data && w > 0 && h > 0) {
        tex.width = w;
        tex.height = h;
        glGenTextures(1, &tex.id);
        glBindTexture(GL_TEXTURE_2D, tex.id);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glGenerateMipmap(GL_TEXTURE_2D);
        stbi_image_free(data);
    }
    auto [ins, ok] = textures_.emplace(path, tex);
    (void)ok;
    return ins->second.id ? &ins->second : nullptr;
}

void Renderer::clear(Color c) {
    glClearColor(c.r, c.g, c.b, c.a);
    glClear(GL_COLOR_BUFFER_BIT);
}

void Renderer::draw_background(const Texture2D* cur,
                               const Texture2D* prev,
                               float mix_t,
                               float time_sec,
                               float parallax_x,
                               float parallax_y,
                               float shake_x,
                               float shake_y,
                               int scene_mode) {
    if (!cur) {
        clear({0.07f, 0.10f, 0.14f, 1.0f});
        return;
    }
    const Texture2D* b = prev ? prev : cur;
    auto sa = aspect_fill_scale(cur, vw_, vh_);
    auto sb = aspect_fill_scale(b, vw_, vh_);

    const float fs_quad[] = {
        -1.0f,  1.0f, 0.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 0.0f,
         1.0f, -1.0f, 1.0f, 1.0f,
        -1.0f,  1.0f, 0.0f, 0.0f,
         1.0f, -1.0f, 1.0f, 1.0f,
        -1.0f, -1.0f, 0.0f, 1.0f,
    };
    glBindBuffer(GL_ARRAY_BUFFER, quad_vbo_);
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(fs_quad), fs_quad);

    glUseProgram(prog_bg_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, cur->id);
    glUniform1i(glGetUniformLocation(prog_bg_, "uTexA"), 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, b->id);
    glUniform1i(glGetUniformLocation(prog_bg_, "uTexB"), 1);
    glUniform1f(glGetUniformLocation(prog_bg_, "uMix"), mix_t);
    glUniform1f(glGetUniformLocation(prog_bg_, "uTime"), time_sec);
    glUniform2f(glGetUniformLocation(prog_bg_, "uRes"), static_cast<float>(vw_), static_cast<float>(vh_));
    glUniform2f(glGetUniformLocation(prog_bg_, "uAspectScaleA"), sa.first, sa.second);
    glUniform2f(glGetUniformLocation(prog_bg_, "uAspectScaleB"), sb.first, sb.second);
    glUniform2f(glGetUniformLocation(prog_bg_, "uOffset"),
                parallax_x * 0.012f + shake_x * 0.008f,
                parallax_y * 0.010f + shake_y * 0.008f);
    glUniform1i(glGetUniformLocation(prog_bg_, "uMode"), scene_mode);

    glBindVertexArray(quad_vao_);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    const float unit_quad[] = {
        0.0f, 0.0f, 0.0f, 0.0f,
        1.0f, 0.0f, 1.0f, 0.0f,
        1.0f, 1.0f, 1.0f, 1.0f,
        0.0f, 0.0f, 0.0f, 0.0f,
        1.0f, 1.0f, 1.0f, 1.0f,
        0.0f, 1.0f, 0.0f, 1.0f,
    };
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(unit_quad), unit_quad);
}

void Renderer::draw_sprite(const Texture2D* tex,
                           float x, float y, float w, float h,
                           float alpha, float brightness,
                           float tint_r, float tint_g, float tint_b) {
    if (!tex || !tex->id || alpha <= 0.005f) return;
    glUseProgram(prog_sprite_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex->id);
    glUniform1i(glGetUniformLocation(prog_sprite_, "uTex"), 0);
    glUniform2f(glGetUniformLocation(prog_sprite_, "uRes"), static_cast<float>(vw_), static_cast<float>(vh_));
    glUniform4f(glGetUniformLocation(prog_sprite_, "uRect"), x, y, w, h);
    glUniform1f(glGetUniformLocation(prog_sprite_, "uAlpha"), alpha);
    glUniform1f(glGetUniformLocation(prog_sprite_, "uBrightness"), brightness);
    glUniform3f(glGetUniformLocation(prog_sprite_, "uTint"), tint_r, tint_g, tint_b);
    glBindVertexArray(quad_vao_);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

void Renderer::draw_panel(float x, float y, float w, float h, const PanelStyle& st) {
    float pad = (st.glow.a > 0.001f && st.glow_size > 0.1f) ? (st.glow_size * 1.4f + 2.0f) : 2.0f;
    glUseProgram(prog_panel_);
    glUniform2f(glGetUniformLocation(prog_panel_, "uRes"), static_cast<float>(vw_), static_cast<float>(vh_));
    glUniform4f(glGetUniformLocation(prog_panel_, "uRect"), x - pad, y - pad, w + pad * 2.0f, h + pad * 2.0f);
    glUniform2f(glGetUniformLocation(prog_panel_, "uPad"), pad, pad);
    glUniform2f(glGetUniformLocation(prog_panel_, "uSize"), w, h);
    glUniform1f(glGetUniformLocation(prog_panel_, "uRadius"), st.radius);
    glUniform4f(glGetUniformLocation(prog_panel_, "uFillTop"), st.fill_top.r, st.fill_top.g, st.fill_top.b, st.fill_top.a);
    glUniform4f(glGetUniformLocation(prog_panel_, "uFillBot"), st.fill_bot.r, st.fill_bot.g, st.fill_bot.b, st.fill_bot.a);
    glUniform4f(glGetUniformLocation(prog_panel_, "uBorder"), st.border.r, st.border.g, st.border.b, st.border.a);
    glUniform4f(glGetUniformLocation(prog_panel_, "uHighlight"), st.highlight.r, st.highlight.g, st.highlight.b, st.highlight.a);
    glUniform4f(glGetUniformLocation(prog_panel_, "uGlow"), st.glow.r, st.glow.g, st.glow.b, st.glow.a);
    glUniform1f(glGetUniformLocation(prog_panel_, "uBorderW"), st.border_w);
    glUniform1f(glGetUniformLocation(prog_panel_, "uGlowSize"), st.glow_size);
    glUniform1f(glGetUniformLocation(prog_panel_, "uShimmerPos"), st.shimmer_pos);
    glUniform1f(glGetUniformLocation(prog_panel_, "uShimmerAlpha"), st.shimmer_alpha);
    glUniform1i(glGetUniformLocation(prog_panel_, "uHorizGrad"), 0);
    glBindVertexArray(quad_vao_);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

void Renderer::draw_rect(float x, float y, float w, float h, Color fill, float radius) {
    PanelStyle st;
    st.fill_top = fill;
    st.fill_bot = fill;
    st.border = {0, 0, 0, 0};
    st.highlight = {0, 0, 0, 0};
    st.radius = radius;
    st.border_w = 0.0f;
    draw_panel(x, y, w, h, st);
}

void Renderer::draw_rect_grad_h(float x, float y, float w, float h, Color left, Color right, float radius) {
    glUseProgram(prog_panel_);
    float pad = 1.5f;
    glUniform2f(glGetUniformLocation(prog_panel_, "uRes"), static_cast<float>(vw_), static_cast<float>(vh_));
    glUniform4f(glGetUniformLocation(prog_panel_, "uRect"), x - pad, y - pad, w + pad * 2.0f, h + pad * 2.0f);
    glUniform2f(glGetUniformLocation(prog_panel_, "uPad"), pad, pad);
    glUniform2f(glGetUniformLocation(prog_panel_, "uSize"), w, h);
    glUniform1f(glGetUniformLocation(prog_panel_, "uRadius"), radius);
    glUniform4f(glGetUniformLocation(prog_panel_, "uFillTop"), left.r, left.g, left.b, left.a);
    glUniform4f(glGetUniformLocation(prog_panel_, "uFillBot"), right.r, right.g, right.b, right.a);
    glUniform4f(glGetUniformLocation(prog_panel_, "uBorder"), 0, 0, 0, 0);
    glUniform4f(glGetUniformLocation(prog_panel_, "uHighlight"), 0, 0, 0, 0);
    glUniform4f(glGetUniformLocation(prog_panel_, "uGlow"), 0, 0, 0, 0);
    glUniform1f(glGetUniformLocation(prog_panel_, "uBorderW"), 0.0f);
    glUniform1f(glGetUniformLocation(prog_panel_, "uGlowSize"), 0.0f);
    glUniform1f(glGetUniformLocation(prog_panel_, "uShimmerPos"), -1.0f);
    glUniform1f(glGetUniformLocation(prog_panel_, "uShimmerAlpha"), 0.0f);
    glUniform1i(glGetUniformLocation(prog_panel_, "uHorizGrad"), 1);
    glBindVertexArray(quad_vao_);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

void Renderer::draw_rect_border(float x, float y, float w, float h, Color fill, Color border, float radius, float border_w) {
    PanelStyle st;
    st.fill_top = fill;
    st.fill_bot = {fill.r * 0.85f, fill.g * 0.85f, fill.b * 0.85f, fill.a};
    st.border = border;
    st.radius = radius;
    st.border_w = border_w;
    draw_panel(x, y, w, h, st);
}

void Renderer::draw_text_quads(unsigned int atlas_tex, const std::vector<TextQuad>& quads, Color color) {
    if (quads.empty() || atlas_tex == 0) return;
    std::vector<float> verts;
    verts.reserve(quads.size() * 30);
    for (const auto& q : quads) {
        verts.insert(verts.end(), {
            q.x0, q.y0, q.u0, q.v0, q.alpha,
            q.x1, q.y0, q.u1, q.v0, q.alpha,
            q.x1, q.y1, q.u1, q.v1, q.alpha,
            q.x0, q.y0, q.u0, q.v0, q.alpha,
            q.x1, q.y1, q.u1, q.v1, q.alpha,
            q.x0, q.y1, q.u0, q.v1, q.alpha,
        });
    }
    glUseProgram(prog_text_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, atlas_tex);
    glUniform1i(glGetUniformLocation(prog_text_, "uAtlas"), 0);
    glUniform2f(glGetUniformLocation(prog_text_, "uRes"), static_cast<float>(vw_), static_cast<float>(vh_));
    glUniform4f(glGetUniformLocation(prog_text_, "uColor"), color.r, color.g, color.b, color.a);

    glBindVertexArray(text_vao_);
    glBindBuffer(GL_ARRAY_BUFFER, text_vbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(float)), verts.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<int>(quads.size() * 6));
}

} // namespace vn
