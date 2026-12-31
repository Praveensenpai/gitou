#include "ui.hpp"
#include "ui_internal.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <sstream>
#include <tuple>

namespace fs = std::filesystem;

namespace vn {

using namespace ui_detail;

void GameApp::update(float dt) {
    dt = std::clamp(dt, 0.0f, 0.05f);
    last_dt_ = dt;
    time_sec_ += dt;

    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());
    if (mouse_x_ >= 0.0f && mouse_y_ >= 0.0f) {
        float tx = (mouse_x_ / std::max(1.0f, vw)) * 2.0f - 1.0f;
        float ty = (mouse_y_ / std::max(1.0f, vh)) * 2.0f - 1.0f;
        parallax_x_ += (tx - parallax_x_) * std::min(1.0f, dt * 3.4f);
        parallax_y_ += (ty - parallax_y_) * std::min(1.0f, dt * 3.4f);
    }

    if (bg_mix_ < 1.0f) bg_mix_ = std::min(1.0f, bg_mix_ + dt * 1.9f);
    if (shake_timer_ > 0.0f) shake_timer_ = std::max(0.0f, shake_timer_ - dt);
    if (flash_alpha_ > 0.0f) flash_alpha_ = std::max(0.0f, flash_alpha_ - dt * 1.8f);
    if (toast_timer_ > 0.0f) toast_timer_ = std::max(0.0f, toast_timer_ - dt);
    if (overlay_ != Overlay::None && overlay_anim_ < 1.0f) {
        overlay_anim_ = std::min(1.0f, overlay_anim_ + dt * 4.8f);
    }
    choice_anim_ = std::min(1.0f, choice_anim_ + dt * 2.6f);
    dialogue_anim_ = std::min(1.0f, dialogue_anim_ + dt * 3.8f);

    // Update hover hit from mouse or keyboard focus
    hovered_id_.clear();
    if (kb_active_ && !kb_focus_id_.empty()) {
        bool valid = false;
        for (const auto& b : buttons_) {
            if (b.anim_id == kb_focus_id_) { valid = true; break; }
        }
        if (valid) hovered_id_ = kb_focus_id_;
        else kb_focus_id_.clear();
    } else {
        for (auto it = buttons_.rbegin(); it != buttons_.rend(); ++it) {
            if (is_hit(it->x, it->y, it->w, it->h)) {
                hovered_id_ = it->anim_id;
                break;
            }
        }
    }
    if (!hovered_id_.empty() && hovered_id_ != prev_hovered_id_) {
        if (audio_ok_) audio_.play_sfx("tick");
        get_anim(hovered_id_).shimmer = -0.25f;
    }
    prev_hovered_id_ = hovered_id_;

    // Update all spring/damped button animations
    for (auto& [id, a] : anims_) {
        bool hov = (id == hovered_id_);
        bool prs = (id == pressed_id_ && mouse_down_);
        float h_rate = hov ? 14.0f : 9.0f;
        a.hover += ((hov ? 1.0f : 0.0f) - a.hover) * std::min(1.0f, dt * h_rate);
        a.press += ((prs ? 1.0f : 0.0f) - a.press) * std::min(1.0f, dt * 24.0f);
        a.flash = std::max(0.0f, a.flash - dt * 3.2f);
        if (hov) {
            a.shimmer += dt * 1.45f;
            if (a.shimmer > 1.85f) a.shimmer = -0.3f;
        } else {
            a.shimmer = -0.35f;
        }
    }

    // Update click ripples
    for (auto it = ripples_.begin(); it != ripples_.end();) {
        it->age += dt;
        if (it->age >= it->max_age) it = ripples_.erase(it);
        else ++it;
    }

    for (auto it = state_.chars.begin(); it != state_.chars.end();) {
        float diff = it->target_alpha - it->alpha;
        it->alpha += diff * std::min(1.0f, dt * 5.2f);
        if (it->target_alpha <= 0.01f && it->alpha < 0.02f) it = state_.chars.erase(it);
        else ++it;
    }

    if (mode_ != AppMode::Playing || overlay_ != Overlay::None) return;

    const auto& cur = script_.node(static_cast<std::size_t>(state_.node_index));
    if (cur.kind == NodeKind::Choice) return;

    if (!line_revealed_) {
        float cps = persistent_.text_cps <= 0.1f ? 5000.0f : persistent_.text_cps;
        reveal_en_ = std::min(static_cast<float>(total_en_cps_), reveal_en_ + cps * dt);
        reveal_jp_ = std::min(static_cast<float>(total_jp_cps_), reveal_jp_ + cps * 0.72f * dt);
        bool en_done = !persistent_.show_en_subs || (reveal_en_ >= static_cast<float>(total_en_cps_));
        bool jp_done = !persistent_.show_jp_text || (reveal_jp_ >= static_cast<float>(total_jp_cps_));
        if (en_done && jp_done) line_revealed_ = true;
    } else {
        if (skip_mode_) {
            skip_timer_ += dt;
            if (skip_timer_ >= 0.08f) {
                skip_timer_ = 0.0f;
                advance_line();
            }
        } else if (auto_mode_) {
            bool waiting_voice = audio_ok_ && audio_.is_voice_playing();
            if (!waiting_voice) {
                auto_wait_ += dt;
                float needed = std::clamp(1.2f + static_cast<float>(total_en_cps_) * 0.022f, 1.4f, 4.2f);
                if (auto_wait_ >= needed) {
                    auto_wait_ = 0.0f;
                    advance_line();
                }
            }
        }
    }
}

int GameApp::scene_mode_index() const {
    if (mode_ == AppMode::Title) return 0;
    if (state_.current_bg == "title") return 0;
    if (state_.current_bg == "lantern_room") return 1;
    if (state_.current_bg == "watch_room") return 2;
    if (state_.current_bg == "cellar") return 3;
    if (state_.current_bg == "catwalk") return 4;
    return 1;
}

bool GameApp::is_hit(float x, float y, float w, float h) const {
    return mouse_x_ >= x && mouse_x_ <= x + w && mouse_y_ >= y && mouse_y_ <= y + h;
}

void GameApp::emit_text(const std::string& text, float x, float y, FontStyle style, int px, Color col,
                        bool shadow, float tracking) {
    if (shadow && col.a > 0.05f) {
        text_.build_single_line_quads(text, style, px, x, y + std::max(1.0f, 1.2f * ui_scale()), quad_scratch_, tracking);
        renderer_.draw_text_quads(text_.atlas_texture(), quad_scratch_, {0.0f, 0.0f, 0.0f, col.a * 0.52f});
    }
    text_.build_single_line_quads(text, style, px, x, y, quad_scratch_, tracking);
    renderer_.draw_text_quads(text_.atlas_texture(), quad_scratch_, col);
}

void GameApp::emit_text_centered(const std::string& text, float cx, float y, FontStyle style, int px, Color col,
                                 bool shadow, float tracking) {
    float w = text_.measure_width(text, style, px, tracking);
    emit_text(text, cx - w * 0.5f, y, style, px, col, shadow, tracking);
}

void GameApp::draw_title_item(float x, float y, float w, float h, const std::string& label,
                              const std::string& action, const std::string& id, bool primary) {
    float s = ui_scale();
    ButtonAnim& a = get_anim(id);
    float h_t = ease_out_cubic(a.hover);
    float p_t = a.press;
    float shift = (h_t * 10.0f - p_t * 3.0f) * s;

    // Smooth horizontal translucent wash on hover / primary idle breathe
    float breathe = primary ? (0.06f + 0.04f * std::sin(time_sec_ * 2.4f)) : 0.0f;
    float wash_a = std::max(breathe, h_t * 0.24f + a.flash * 0.20f);
    if (wash_a > 0.005f) {
        renderer_.draw_rect_grad_h(x, y, w, h,
                                   {0.95f, 0.72f, 0.36f, wash_a},
                                   {0.95f, 0.72f, 0.36f, 0.0f}, 4.0f * s);
    }

    // Animated left brass rule (grows from center vertically)
    float bar_h = h * lerp_f(primary ? 0.52f : 0.0f, 0.82f, h_t);
    if (bar_h > 1.0f) {
        renderer_.draw_rect(x, y + (h - bar_h) * 0.5f, (primary ? 3.5f : 2.5f) * s, bar_h,
                            {0.96f, 0.73f, 0.36f, lerp_f(primary ? 0.75f : 0.0f, 1.0f, h_t)}, 1.5f * s);
    }

    Color tcol = primary
                     ? lerp_col({0.95f, 0.90f, 0.80f, 0.96f}, {1.0f, 0.96f, 0.86f, 1.0f}, h_t)
                     : lerp_col({0.76f, 0.80f, 0.85f, 0.88f}, {0.98f, 0.95f, 0.88f, 1.0f}, h_t);
    int px = static_cast<int>(std::round((primary ? 20.0f : 17.5f) * s));
    float ty = y + h * 0.5f + static_cast<float>(px) * 0.34f + p_t * 1.0f * s;
    emit_text(label, x + 16.0f * s + shift, ty, FontStyle::SansMedium, px, tcol, true, 0.8f * s);

    buttons_.push_back({x, y, w, h, action, id});
}

void GameApp::draw_glass_button(float x, float y, float w, float h, const std::string& label,
                                const std::string& action, const std::string& id,
                                FontStyle style, int font_px, bool accent, bool active) {
    float s = ui_scale();
    ButtonAnim& a = get_anim(id);
    float act_target = active ? 1.0f : 0.0f;
    a.active += (act_target - a.active) * std::min(1.0f, last_dt_ * 12.0f);

    float h_t = ease_out_cubic(a.hover);
    float p_t = a.press;
    float lift_y = (-1.6f * h_t + 2.0f * p_t) * s;

    PanelStyle st;
    Color base_top = accent ? Color{0.24f, 0.19f, 0.12f, 0.82f} : Color{0.08f, 0.12f, 0.17f, 0.82f};
    Color base_bot = accent ? Color{0.15f, 0.11f, 0.07f, 0.90f} : Color{0.04f, 0.07f, 0.11f, 0.90f};
    Color hov_top = accent ? Color{0.38f, 0.28f, 0.16f, 0.92f} : Color{0.16f, 0.22f, 0.29f, 0.92f};
    Color hov_bot = accent ? Color{0.22f, 0.16f, 0.09f, 0.96f} : Color{0.08f, 0.12f, 0.18f, 0.96f};
    if (a.active > 0.01f) {
        base_top = lerp_col(base_top, {0.14f, 0.26f, 0.28f, 0.88f}, a.active);
        base_bot = lerp_col(base_bot, {0.07f, 0.14f, 0.16f, 0.94f}, a.active);
    }

    st.fill_top = lerp_col(base_top, hov_top, h_t);
    st.fill_bot = lerp_col(base_bot, hov_bot, h_t);
    if (a.flash > 0.01f) {
        st.fill_top = lerp_col(st.fill_top, {0.95f, 0.72f, 0.36f, 0.45f}, a.flash * 0.35f);
    }
    st.border = lerp_col(
        accent ? Color{0.92f, 0.68f, 0.34f, 0.65f} : Color{0.46f, 0.56f, 0.64f, 0.34f},
        Color{0.97f, 0.75f, 0.40f, 0.94f},
        std::max(h_t, a.active * 0.85f));
    st.highlight = {1.0f, 0.95f, 0.85f, lerp_f(0.12f, 0.26f, h_t)};
    float idle_glow = accent ? (0.14f + 0.08f * std::sin(time_sec_ * 2.6f)) : 0.0f;
    st.glow = {0.95f, 0.70f, 0.34f, std::max(idle_glow, h_t * 0.36f + a.flash * 0.35f)};
    st.glow_size = 11.0f * s;
    st.radius = 2.0f * s;
    st.border_w = lerp_f(1.0f, 1.35f, std::max(h_t, a.active)) * s;
    st.shimmer_pos = a.shimmer;
    st.shimmer_alpha = h_t * 0.20f;

    renderer_.draw_panel(x, y + lift_y, w, h, st);

    Color tcol = lerp_col((accent || active) ? kTextMain : kTextMuted, {1.0f, 0.98f, 0.93f, 1.0f}, std::max(h_t, a.active * 0.6f));
    float tw = text_.measure_width(label, style, font_px, 0.4f * s);
    float tx = x + (w - tw) * 0.5f;
    float ty = y + lift_y + h * 0.5f + static_cast<float>(font_px) * 0.34f;
    emit_text(label, tx, ty, style, font_px, tcol, true, 0.4f * s);

    buttons_.push_back({x, y, w, h, action, id});
}

void GameApp::draw_toggle_switch(float x, float y, float w, float h, bool on,
                                 const std::string& action, const std::string& id) {
    float s = ui_scale();
    ButtonAnim& a = get_anim(id);
    a.active += ((on ? 1.0f : 0.0f) - a.active) * std::min(1.0f, last_dt_ * 14.0f);
    float h_t = ease_out_cubic(a.hover);

    PanelStyle track;
    track.fill_top = lerp_col({0.09f, 0.12f, 0.16f, 0.95f}, {0.72f, 0.52f, 0.22f, 0.92f}, a.active);
    track.fill_bot = lerp_col({0.06f, 0.08f, 0.11f, 0.95f}, {0.54f, 0.38f, 0.16f, 0.95f}, a.active);
    track.border = lerp_col({0.42f, 0.52f, 0.60f, 0.45f}, {0.98f, 0.78f, 0.42f, 0.92f}, std::max(a.active, h_t));
    track.glow = {0.96f, 0.72f, 0.36f, a.active * 0.22f + h_t * 0.20f};
    track.glow_size = 9.0f * s;
    track.radius = 2.0f * s;
    track.border_w = 1.0f * s;
    renderer_.draw_panel(x, y, w, h, track);

    float pad = 4.0f * s;
    float knob = h - pad * 2.0f;
    float kx = x + pad + (w - pad * 2.0f - knob) * ease_out_cubic(a.active);
    PanelStyle kst;
    kst.fill_top = {0.98f, 0.96f, 0.92f, 1.0f};
    kst.fill_bot = {0.86f, 0.83f, 0.78f, 1.0f};
    kst.border = {0, 0, 0, 0};
    kst.highlight = {1, 1, 1, 0.45f};
    kst.radius = 1.0f * s;
    kst.border_w = 0.0f;
    renderer_.draw_panel(kx, y + pad, knob, knob, kst);

    buttons_.push_back({x, y, w, h, action, id});
}

void GameApp::render_ripples() {
    for (const auto& r : ripples_) {
        float t = ease_out_cubic(r.age / r.max_age);
        float rad = lerp_f(8.0f, r.max_r, t);
        float alpha = (1.0f - t) * (1.0f - t) * r.color.a;
        PanelStyle st;
        st.fill_top = {r.color.r, r.color.g, r.color.b, alpha * 0.14f};
        st.fill_bot = st.fill_top;
        st.border = {r.color.r, r.color.g, r.color.b, alpha};
        st.highlight = {0, 0, 0, 0};
        st.radius = rad;
        st.border_w = std::max(1.0f, (1.0f - t) * 2.6f * ui_scale());
        renderer_.draw_panel(r.x - rad, r.y - rad, rad * 2.0f, rad * 2.0f, st);
    }
}

void GameApp::on_wheel(float y) {
    if (overlay_ == Overlay::Backlog) {
        backlog_scroll_ = std::max(0.0f, backlog_scroll_ + y * 56.0f * ui_scale());
    } else if (mode_ == AppMode::Playing && overlay_ == Overlay::None && y > 0.2f) {
        set_overlay(Overlay::Backlog);
        backlog_scroll_ = 0.0f;
    }
}

void GameApp::on_mouse_down(float x, float y, int button) {
    mouse_x_ = x;
    mouse_y_ = y;
    if (button != SDL_BUTTON_LEFT) return;
    mouse_down_ = true;

    for (auto it = buttons_.rbegin(); it != buttons_.rend(); ++it) {
        if (x >= it->x && x <= it->x + it->w && y >= it->y && y <= it->y + it->h) {
            pressed_id_ = it->anim_id;
            get_anim(it->anim_id).flash = 1.0f;
            spawn_ripple(x, y, std::max(it->w, it->h) * 0.95f, {0.96f, 0.74f, 0.38f, 0.45f});
            return;
        }
    }

    if (mode_ == AppMode::Playing && overlay_ == Overlay::None) {
        spawn_ripple(x, y, 64.0f * ui_scale(), {0.92f, 0.72f, 0.40f, 0.28f});
        advance_line();
    }
}

void GameApp::on_mouse_up(float x, float y, int button) {
    mouse_x_ = x;
    mouse_y_ = y;
    if (button != SDL_BUTTON_LEFT) return;
    mouse_down_ = false;
    std::string pid = pressed_id_;
    pressed_id_.clear();

    if (pid.empty()) return;
    for (auto it = buttons_.rbegin(); it != buttons_.rend(); ++it) {
        if (it->anim_id == pid && x >= it->x && x <= it->x + it->w && y >= it->y && y <= it->y + it->h) {
            handle_action(it->action, x, y);
            return;
        }
    }
}

} // namespace vn
