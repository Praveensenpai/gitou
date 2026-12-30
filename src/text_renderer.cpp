#include "text_renderer.hpp"

#include <ft2build.h>
#include FT_FREETYPE_H

#define GL_GLEXT_PROTOTYPES
#include <SDL3/SDL_opengl.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace vn {

namespace {

bool is_cjk(uint32_t cp) {
    return (cp >= 0x3000 && cp <= 0x30FF) ||
           (cp >= 0x3400 && cp <= 0x4DBF) ||
           (cp >= 0x4E00 && cp <= 0x9FFF) ||
           (cp >= 0xF900 && cp <= 0xFAFF) ||
           (cp >= 0xFF00 && cp <= 0xFFEF);
}

bool is_no_line_start(uint32_t cp) {
    return cp == U'。' || cp == U'、' || cp == U'」' || cp == U'』' ||
           cp == U'）' || cp == U'！' || cp == U'？' || cp == U'…' ||
           cp == U'・' || cp == U'ー' || cp == ',' || cp == '.' ||
           cp == '!' || cp == '?' || cp == ')' || cp == ':';
}

} // namespace

TextRenderer::~TextRenderer() {
    if (atlas_tex_ != 0) glDeleteTextures(1, &atlas_tex_);
    if (face_serif_) FT_Done_Face(face_serif_);
    if (face_serif_bold_) FT_Done_Face(face_serif_bold_);
    if (face_sans_med_) FT_Done_Face(face_sans_med_);
    if (ft_lib_) FT_Done_FreeType(ft_lib_);
}

bool TextRenderer::init(const std::string& serif_path,
                        const std::string& serif_bold_path,
                        const std::string& sans_medium_path,
                        std::string& err_out) {
    if (FT_Init_FreeType(&ft_lib_) != 0) {
        err_out = "FT_Init_FreeType failed";
        return false;
    }
    if (FT_New_Face(ft_lib_, serif_path.c_str(), 0, &face_serif_) != 0) {
        err_out = "Failed to load serif font: " + serif_path;
        return false;
    }
    if (FT_New_Face(ft_lib_, serif_bold_path.c_str(), 0, &face_serif_bold_) != 0) {
        err_out = "Failed to load serif bold font: " + serif_bold_path;
        return false;
    }
    if (FT_New_Face(ft_lib_, sans_medium_path.c_str(), 0, &face_sans_med_) != 0) {
        err_out = "Failed to load sans medium font: " + sans_medium_path;
        return false;
    }

    glGenTextures(1, &atlas_tex_);
    glBindTexture(GL_TEXTURE_2D, atlas_tex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    std::vector<unsigned char> empty(static_cast<std::size_t>(kAtlasSize) * kAtlasSize, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, kAtlasSize, kAtlasSize, 0, GL_RED, GL_UNSIGNED_BYTE, empty.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return true;
}

std::vector<uint32_t> TextRenderer::decode_utf8(const std::string& text) {
    std::vector<uint32_t> out;
    std::size_t i = 0;
    while (i < text.size()) {
        unsigned char c = static_cast<unsigned char>(text[i]);
        if (c < 0x80) {
            out.push_back(c);
            ++i;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < text.size()) {
            uint32_t cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(text[i + 1]) & 0x3F);
            out.push_back(cp);
            i += 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < text.size()) {
            uint32_t cp = ((c & 0x0F) << 12) |
                          ((static_cast<unsigned char>(text[i + 1]) & 0x3F) << 6) |
                          (static_cast<unsigned char>(text[i + 2]) & 0x3F);
            out.push_back(cp);
            i += 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < text.size()) {
            uint32_t cp = ((c & 0x07) << 18) |
                          ((static_cast<unsigned char>(text[i + 1]) & 0x3F) << 12) |
                          ((static_cast<unsigned char>(text[i + 2]) & 0x3F) << 6) |
                          (static_cast<unsigned char>(text[i + 3]) & 0x3F);
            out.push_back(cp);
            i += 4;
        } else {
            ++i;
        }
    }
    return out;
}

uint64_t TextRenderer::make_key(uint32_t cp, FontStyle style, int pixel_size) const {
    uint64_t st = (style == FontStyle::Serif) ? 0 : ((style == FontStyle::SerifBold) ? 1 : 2);
    return (static_cast<uint64_t>(cp) << 20) | (st << 12) | static_cast<uint64_t>(pixel_size & 0xFFF);
}

const GlyphInfo& TextRenderer::get_glyph(uint32_t cp, FontStyle style, int pixel_size) {
    uint64_t key = make_key(cp, style, pixel_size);
    auto it = cache_.find(key);
    if (it != cache_.end()) {
        return it->second;
    }

    FT_FaceRec_* face = face_serif_;
    if (style == FontStyle::SerifBold) face = face_serif_bold_;
    else if (style == FontStyle::SansMedium) face = face_sans_med_;

    FT_Set_Pixel_Sizes(face, 0, static_cast<FT_UInt>(pixel_size));

    GlyphInfo info;
    info.codepoint = cp;
    if (FT_Load_Char(face, cp, FT_LOAD_RENDER | FT_LOAD_TARGET_LIGHT | FT_LOAD_FORCE_AUTOHINT) == 0) {
        const FT_GlyphSlot g = face->glyph;
        const int w = static_cast<int>(g->bitmap.width);
        const int h = static_cast<int>(g->bitmap.rows);
        info.width = w;
        info.height = h;
        info.bearing_x = g->bitmap_left;
        info.bearing_y = g->bitmap_top;
        info.advance_x = static_cast<int>((g->advance.x + 32) >> 6);

        if (w > 0 && h > 0) {
            if (pen_x_ + w + 4 >= kAtlasSize) {
                pen_x_ = 2;
                pen_y_ += row_h_ + 4;
                row_h_ = 0;
            }
            if (pen_y_ + h + 4 < kAtlasSize) {
                info.atlas_x = pen_x_;
                info.atlas_y = pen_y_;
                glBindTexture(GL_TEXTURE_2D, atlas_tex_);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
                if (g->bitmap.pitch == w) {
                    glTexSubImage2D(GL_TEXTURE_2D, 0, pen_x_, pen_y_, w, h,
                                    GL_RED, GL_UNSIGNED_BYTE, g->bitmap.buffer);
                } else {
                    std::vector<unsigned char> tight(static_cast<std::size_t>(w) * h);
                    for (int row = 0; row < h; ++row) {
                        std::memcpy(&tight[static_cast<std::size_t>(row) * w],
                                    g->bitmap.buffer + row * g->bitmap.pitch,
                                    static_cast<std::size_t>(w));
                    }
                    glTexSubImage2D(GL_TEXTURE_2D, 0, pen_x_, pen_y_, w, h,
                                    GL_RED, GL_UNSIGNED_BYTE, tight.data());
                }
                pen_x_ += w + 4;
                row_h_ = std::max(row_h_, h);
            }
        }
    }
    auto [inserted, ok] = cache_.emplace(key, info);
    (void)ok;
    return inserted->second;
}

float TextRenderer::measure_width(const std::string& text, FontStyle style, int pixel_size, float tracking) {
    auto cps = decode_utf8(text);
    float w = 0.0f;
    for (std::size_t i = 0; i < cps.size(); ++i) {
        w += static_cast<float>(get_glyph(cps[i], style, pixel_size).advance_x);
        if (i + 1 < cps.size()) w += tracking;
    }
    return w;
}

std::vector<WrappedLine> TextRenderer::wrap_text(const std::string& text, FontStyle style, int pixel_size, float max_width) {
    std::vector<WrappedLine> lines;
    auto cps = decode_utf8(text);
    WrappedLine cur;
    std::vector<uint32_t> word;
    float word_w = 0.0f;

    auto flush_line = [&]() {
        while (!cur.codepoints.empty() && cur.codepoints.back() == ' ') {
            cur.width -= static_cast<float>(get_glyph(' ', style, pixel_size).advance_x);
            cur.codepoints.pop_back();
        }
        lines.push_back(cur);
        cur = WrappedLine{};
    };

    auto push_word = [&]() {
        if (word.empty()) return;
        if (!cur.codepoints.empty() && cur.width + word_w > max_width) {
            flush_line();
        }
        for (uint32_t wcp : word) {
            float adv = static_cast<float>(get_glyph(wcp, style, pixel_size).advance_x);
            cur.codepoints.push_back(wcp);
            cur.width += adv;
        }
        word.clear();
        word_w = 0.0f;
    };

    for (uint32_t cp : cps) {
        if (cp == '\n') {
            push_word();
            flush_line();
            continue;
        }
        float adv = static_cast<float>(get_glyph(cp, style, pixel_size).advance_x);
        if (is_cjk(cp)) {
            push_word();
            if (!cur.codepoints.empty() && cur.width + adv > max_width && !is_no_line_start(cp)) {
                flush_line();
            }
            cur.codepoints.push_back(cp);
            cur.width += adv;
        } else if (cp == ' ') {
            push_word();
            if (!cur.codepoints.empty()) {
                if (cur.width + adv > max_width) {
                    flush_line();
                } else {
                    cur.codepoints.push_back(cp);
                    cur.width += adv;
                }
            }
        } else {
            word.push_back(cp);
            word_w += adv;
        }
    }
    push_word();
    if (!cur.codepoints.empty() || lines.empty()) {
        flush_line();
    }
    return lines;
}

void TextRenderer::build_quads(const std::vector<WrappedLine>& lines,
                               FontStyle style,
                               int pixel_size,
                               float start_x,
                               float start_y,
                               float line_height,
                               float visible_cps_float,
                               std::vector<TextQuad>& out_quads) {
    out_quads.clear();
    int emitted = 0;
    const float inv = 1.0f / static_cast<float>(kAtlasSize);
    float y = std::round(start_y);

    for (const auto& line : lines) {
        float x = std::round(start_x);
        for (uint32_t cp : line.codepoints) {
            float alpha = 1.0f;
            if (visible_cps_float >= 0.0f) {
                float delta = visible_cps_float - static_cast<float>(emitted);
                if (delta <= 0.0f) return;
                // Smooth ink fade-in across the newest 3 glyphs
                alpha = std::clamp(delta / 2.6f, 0.0f, 1.0f);
            }
            const GlyphInfo& g = get_glyph(cp, style, pixel_size);
            if (g.width > 0 && g.height > 0) {
                float x0 = std::round(x + static_cast<float>(g.bearing_x));
                float y0 = std::round(y - static_cast<float>(g.bearing_y));
                float x1 = x0 + static_cast<float>(g.width);
                float y1 = y0 + static_cast<float>(g.height);
                float u0 = static_cast<float>(g.atlas_x) * inv;
                float v0 = static_cast<float>(g.atlas_y) * inv;
                float u1 = static_cast<float>(g.atlas_x + g.width) * inv;
                float v1 = static_cast<float>(g.atlas_y + g.height) * inv;
                out_quads.push_back({x0, y0, x1, y1, u0, v0, u1, v1, alpha});
            }
            x += static_cast<float>(g.advance_x);
            ++emitted;
        }
        y = std::round(y + line_height);
    }
}

void TextRenderer::build_single_line_quads(const std::string& text,
                                           FontStyle style,
                                           int pixel_size,
                                           float x,
                                           float y,
                                           std::vector<TextQuad>& out_quads,
                                           float tracking) {
    out_quads.clear();
    auto cps = decode_utf8(text);
    const float inv = 1.0f / static_cast<float>(kAtlasSize);
    float px = std::round(x);
    float py = std::round(y);
    for (std::size_t i = 0; i < cps.size(); ++i) {
        const GlyphInfo& g = get_glyph(cps[i], style, pixel_size);
        if (g.width > 0 && g.height > 0) {
            float x0 = std::round(px + static_cast<float>(g.bearing_x));
            float y0 = std::round(py - static_cast<float>(g.bearing_y));
            float x1 = x0 + static_cast<float>(g.width);
            float y1 = y0 + static_cast<float>(g.height);
            float u0 = static_cast<float>(g.atlas_x) * inv;
            float v0 = static_cast<float>(g.atlas_y) * inv;
            float u1 = static_cast<float>(g.atlas_x + g.width) * inv;
            float v1 = static_cast<float>(g.atlas_y + g.height) * inv;
            out_quads.push_back({x0, y0, x1, y1, u0, v0, u1, v1, 1.0f});
        }
        px += static_cast<float>(g.advance_x) + tracking;
    }
}

} // namespace vn
