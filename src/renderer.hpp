#pragma once

#include "text_renderer.hpp"

#include <string>
#include <unordered_map>
#include <vector>

namespace vn {

struct Color {
    float r, g, b, a;
};

struct Texture2D {
    unsigned int id = 0;
    int width = 0;
    int height = 0;
};

class Renderer {
public:
    Renderer() = default;
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool init(std::string& err_out);
    void set_viewport(int w, int h);
    int width() const { return vw_; }
    int height() const { return vh_; }

    const Texture2D* load_texture(const std::string& path);
    void clear(Color c);

    void draw_background(const Texture2D* cur,
                         const Texture2D* prev,
                         float mix_t,
                         float time_sec,
                         float parallax_x,
                         float parallax_y,
                         float shake_x,
                         float shake_y,
                         int scene_mode); // 0=title, 1=lantern, 2=watch, 3=cellar, 4=catwalk

    void draw_sprite(const Texture2D* tex,
                     float x, float y, float w, float h,
                     float alpha, float brightness,
                     float tint_r, float tint_g, float tint_b);

    void draw_rect(float x, float y, float w, float h, Color fill, float radius = 0.0f);
    void draw_rect_border(float x, float y, float w, float h, Color fill, Color border, float radius, float border_w = 1.5f);

    void draw_text_quads(unsigned int atlas_tex, const std::vector<TextQuad>& quads, Color color);

private:
    unsigned int compile_program(const char* vs, const char* fs, std::string& err_out);

    int vw_ = 1280;
    int vh_ = 720;

    unsigned int quad_vao_ = 0;
    unsigned int quad_vbo_ = 0;
    unsigned int text_vao_ = 0;
    unsigned int text_vbo_ = 0;

    unsigned int prog_bg_ = 0;
    unsigned int prog_sprite_ = 0;
    unsigned int prog_rect_ = 0;
    unsigned int prog_text_ = 0;

    std::unordered_map<std::string, Texture2D> textures_;
};

} // namespace vn
