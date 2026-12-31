#pragma once

#include "ui.hpp"

#include <string>
#include <tuple>
#include <vector>

#ifndef GITOU_VERSION
#define GITOU_VERSION "0.1.5"
#endif

#ifdef _WIN32
#define gitou_popen _popen
#define gitou_pclose _pclose
#else
#define gitou_popen popen
#define gitou_pclose pclose
#endif

namespace vn::ui_detail {

inline constexpr Color kTextMain = {0.96f, 0.94f, 0.90f, 1.0f};
inline constexpr Color kTextMuted = {0.72f, 0.77f, 0.82f, 0.92f};
inline constexpr Color kAmber = {0.95f, 0.72f, 0.36f, 1.0f};
inline constexpr Color kTeal = {0.42f, 0.82f, 0.78f, 1.0f};
inline constexpr Color kCoral = {0.92f, 0.45f, 0.45f, 1.0f};
inline constexpr Color kHairline = {0.58f, 0.68f, 0.76f, 0.22f};

inline float lerp_f(float a, float b, float t) { return a + (b - a) * t; }

inline Color lerp_col(Color a, Color b, float t) {
    return {lerp_f(a.r, b.r, t), lerp_f(a.g, b.g, t), lerp_f(a.b, b.b, t), lerp_f(a.a, b.a, t)};
}

inline float ease_out_cubic(float t) {
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    float inv = 1.0f - t;
    return 1.0f - inv * inv * inv;
}

inline float ease_out_back(float t) {
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    const float c1 = 1.45f;
    const float c3 = c1 + 1.0f;
    float p = t - 1.0f;
    return 1.0f + c3 * p * p * p + c1 * p * p;
}

int count_wrapped_cps(const std::vector<WrappedLine>& lines);
std::tuple<int, int, int> parse_semver(const std::string& raw);
std::string extract_tag_name(const std::string& json);

} // namespace vn::ui_detail
