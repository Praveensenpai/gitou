#include "renderer.hpp"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "gl_loader.hpp"
#include "renderer_shaders.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace vn {

using namespace shaders;

namespace {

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
