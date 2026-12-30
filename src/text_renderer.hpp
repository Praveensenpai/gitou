#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

struct FT_LibraryRec_;
struct FT_FaceRec_;

namespace vn {

struct GlyphInfo {
    uint32_t codepoint = 0;
    int atlas_x = 0;
    int atlas_y = 0;
    int width = 0;
    int height = 0;
    int bearing_x = 0;
    int bearing_y = 0;
    int advance_x = 0;
};

struct TextQuad {
    float x0, y0, x1, y1;
    float u0, v0, u1, v1;
    float alpha = 1.0f;
};

struct WrappedLine {
    std::vector<uint32_t> codepoints;
    float width = 0.0f;
};

enum class FontStyle {
    Serif,
    SerifBold,
    SansMedium,
};

class TextRenderer {
public:
    TextRenderer() = default;
    ~TextRenderer();

    TextRenderer(const TextRenderer&) = delete;
    TextRenderer& operator=(const TextRenderer&) = delete;

    bool init(const std::string& serif_path,
              const std::string& serif_bold_path,
              const std::string& sans_medium_path,
              std::string& err_out);

    static std::vector<uint32_t> decode_utf8(const std::string& text);

    float measure_width(const std::string& text, FontStyle style, int pixel_size, float tracking = 0.0f);
    std::vector<WrappedLine> wrap_text(const std::string& text, FontStyle style, int pixel_size, float max_width);
    void build_quads(const std::vector<WrappedLine>& lines,
                     FontStyle style,
                     int pixel_size,
                     float start_x,
                     float start_y,
                     float line_height,
                     float visible_cps_float,
                     std::vector<TextQuad>& out_quads);

    void build_single_line_quads(const std::string& text,
                                 FontStyle style,
                                 int pixel_size,
                                 float x,
                                 float y,
                                 std::vector<TextQuad>& out_quads,
                                 float tracking = 0.0f);

    unsigned int atlas_texture() const { return atlas_tex_; }
    int atlas_size() const { return kAtlasSize; }

private:
    static constexpr int kAtlasSize = 2048;

    const GlyphInfo& get_glyph(uint32_t cp, FontStyle style, int pixel_size);
    uint64_t make_key(uint32_t cp, FontStyle style, int pixel_size) const;

    FT_LibraryRec_* ft_lib_ = nullptr;
    FT_FaceRec_* face_serif_ = nullptr;
    FT_FaceRec_* face_serif_bold_ = nullptr;
    FT_FaceRec_* face_sans_med_ = nullptr;
    unsigned int atlas_tex_ = 0;
    int pen_x_ = 2;
    int pen_y_ = 2;
    int row_h_ = 0;
    std::unordered_map<uint64_t, GlyphInfo> cache_;
};

} // namespace vn
