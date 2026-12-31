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

void GameApp::render() {
    buttons_.clear();
    float sx = (shake_timer_ > 0.0f) ? std::sin(time_sec_ * 55.0f) * shake_timer_ * 3.0f : 0.0f;
    float sy = (shake_timer_ > 0.0f) ? std::cos(time_sec_ * 49.0f) * shake_timer_ * 2.5f : 0.0f;

    std::string bg_name = (mode_ == AppMode::Title) ? "title" : state_.current_bg;
    const Texture2D* cur = renderer_.load_texture((fs::path(base_dir_) / "assets/bg" / (bg_name + ".png")).string());
    const Texture2D* prev = renderer_.load_texture((fs::path(base_dir_) / "assets/bg" / (prev_bg_ + ".png")).string());
    renderer_.draw_background(cur, prev, bg_mix_, time_sec_, parallax_x_, parallax_y_, sx, sy, scene_mode_index());

    if (mode_ == AppMode::Title) render_title();
    else if (mode_ == AppMode::Playing) render_playing();
    else render_ending();

    if (overlay_ == Overlay::Backlog) render_backlog();
    else if (overlay_ == Overlay::Save) render_save_load(true);
    else if (overlay_ == Overlay::Load) render_save_load(false);
    else if (overlay_ == Overlay::Settings) render_settings();
    else if (overlay_ == Overlay::Endings) render_endings_gallery();
    else if (overlay_ == Overlay::Pause) render_pause();

    render_ripples();

    if (flash_alpha_ > 0.01f) {
        renderer_.draw_rect(0, 0, static_cast<float>(renderer_.width()), static_cast<float>(renderer_.height()),
                            {0.96f, 0.94f, 0.88f, flash_alpha_});
    }

    if (toast_timer_ > 0.0f && !toast_text_.empty()) {
        float s = ui_scale();
        float vw = static_cast<float>(renderer_.width());
        float a = std::min(1.0f, toast_timer_ * 1.4f);
        int px = static_cast<int>(std::round(15.0f * s));
        float tw = text_.measure_width(toast_text_, FontStyle::SansMedium, px) + 38.0f * s;
        float th = 36.0f * s;
        float tx = vw * 0.5f - tw * 0.5f;
        float ty = (68.0f - (1.0f - std::min(1.0f, toast_timer_ * 3.0f)) * 8.0f) * s;
        PanelStyle tst;
        tst.fill_top = {0.06f, 0.09f, 0.14f, 0.92f * a};
        tst.fill_bot = {0.03f, 0.05f, 0.09f, 0.95f * a};
        tst.border = {0.95f, 0.72f, 0.36f, 0.78f * a};
        tst.glow = {0.95f, 0.72f, 0.36f, 0.25f * a};
        tst.glow_size = 10.0f * s;
        tst.radius = 2.0f * s;
        tst.border_w = 1.1f * s;
        renderer_.draw_panel(tx, ty, tw, th, tst);
        emit_text_centered(toast_text_, vw * 0.5f, ty + th * 0.5f + px * 0.34f, FontStyle::SansMedium, px,
                           {0.97f, 0.95f, 0.90f, a}, true);
    }
}

void GameApp::render_title() {
    float s = ui_scale();
    float vh = static_cast<float>(renderer_.height());
    float x = std::max(64.0f * s, static_cast<float>(renderer_.width()) * 0.068f);
    float ty = vh * 0.24f;

    emit_text("霧ヶ岬灯台怪異記録", x + 2.0f * s, ty - 28.0f * s, FontStyle::SansMedium,
              static_cast<int>(std::round(15.0f * s)), kAmber, true, 2.2f * s);
    emit_text("偽灯", x, ty + 52.0f * s, FontStyle::SerifBold,
              static_cast<int>(std::round(78.0f * s)), kTextMain, true, 8.0f * s);
    emit_text("GITOU  •  FALSE LANTERN", x + 3.0f * s, ty + 88.0f * s, FontStyle::SansMedium,
              static_cast<int>(std::round(16.5f * s)), kTextMuted, true, 3.8f * s);

    // Tapered brass rule under title
    renderer_.draw_rect_grad_h(x + 2.0f * s, ty + 102.0f * s, 260.0f * s, 2.0f * s,
                               {0.96f, 0.72f, 0.36f, 0.92f}, {0.96f, 0.72f, 0.36f, 0.0f}, 1.0f);

    float by = ty + 132.0f * s;
    float bw = 310.0f * s;
    float bh = 46.0f * s;
    draw_title_item(x, by, bw, bh, "NEW GAME  /  新規開始", "new_game", "t_new", true); by += 52.0f * s;
    if (storage_.has_any_save()) {
        draw_title_item(x, by, bw, bh, "CONTINUE  /  続きから", "continue", "t_cont"); by += 52.0f * s;
    }
    draw_title_item(x, by, bw, bh, "LOAD  /  読込", "open_load", "t_load"); by += 52.0f * s;
    draw_title_item(x, by, bw, bh, "ENDINGS  (" + std::to_string(persistent_.unlocked_endings.size()) + "/3)", "open_endings", "t_end"); by += 52.0f * s;
    draw_title_item(x, by, bw, bh, "SETTINGS  /  設定", "open_settings", "t_set"); by += 52.0f * s;
    draw_title_item(x, by, bw, bh, "QUIT", "quit", "t_quit");

    emit_text("Japanese Voice  •  English Subtitles [U]", x + 2.0f * s, vh - 34.0f * s,
              FontStyle::SansMedium, static_cast<int>(std::round(13.5f * s)),
              {0.72f, 0.77f, 0.82f, 0.72f}, true, 0.6f * s);
}

void GameApp::render_playing() {
    float s = ui_scale();
    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());

    for (const auto& c : state_.chars) {
        std::string p = (fs::path(base_dir_) / "assets/chars" / (c.id + "_" + c.expr + ".png")).string();
        const Texture2D* tex = renderer_.load_texture(p);
        if (!tex) continue;
        bool is_speaking = (active_speaker_ == c.id);
        float speak_scale = is_speaking ? 1.018f : 0.992f;
        float target_h = vh * 0.86f * speak_scale;
        float aspect = static_cast<float>(tex->width) / static_cast<float>(std::max(1, tex->height));
        float target_w = target_h * aspect;
        float cx = vw * 0.5f;
        if (c.slot == "left") cx = vw * 0.25f;
        else if (c.slot == "right") cx = vw * 0.75f;
        float px = cx - target_w * 0.5f - parallax_x_ * 8.0f * s;
        float bob = std::sin(time_sec_ * 1.25f + (cx * 0.01f)) * 2.8f * s;
        float py = vh - target_h + 24.0f * s + bob;
        float bright = is_speaking ? 1.05f : 0.72f;
        float tint_r = (state_.current_bg == "cellar") ? 1.03f : 1.0f;
        float tint_g = (state_.current_bg == "catwalk") ? 0.96f : 0.98f;
        float tint_b = (state_.current_bg == "catwalk") ? 1.08f : 0.97f;
        renderer_.draw_sprite(tex, px, py, target_w, target_h, c.alpha, bright, tint_r, tint_g, tint_b);
    }

    render_hud();

    if (overlay_ == Overlay::None) {
        const auto& cur = script_.node(static_cast<std::size_t>(state_.node_index));
        if (cur.kind == NodeKind::Choice) render_choices();
        else render_dialogue_box();
    }
}

void GameApp::render_hud() {
    float s = ui_scale();
    float vw = static_cast<float>(renderer_.width());
    int px = static_cast<int>(std::round(13.0f * s));
    float bar_h = 34.0f * s;
    float top_y = 16.0f * s;

    // Top-left frosted scene pill
    std::string scene_label = persistent_.show_en_subs
                                  ? (script_.display_scene_jp(state_.current_scene) + "  •  " + script_.display_scene_en(state_.current_scene))
                                  : script_.display_scene_jp(state_.current_scene);
    float sw = text_.measure_width(scene_label, FontStyle::SansMedium, px, 0.4f * s) + 36.0f * s;
    PanelStyle sps;
    sps.fill_top = {0.06f, 0.09f, 0.14f, 0.76f};
    sps.fill_bot = {0.03f, 0.06f, 0.10f, 0.84f};
    sps.border = {0.55f, 0.65f, 0.72f, 0.28f};
    sps.radius = 2.0f * s;
    sps.border_w = 1.0f * s;
    renderer_.draw_panel(20.0f * s, top_y, sw, bar_h, sps);
    renderer_.draw_rect(34.0f * s, top_y + bar_h * 0.5f - 2.5f * s, 5.0f * s, 5.0f * s, kAmber, 0.0f);
    emit_text(scene_label, 46.0f * s, top_y + bar_h * 0.5f + px * 0.34f, FontStyle::SansMedium, px, kTextMuted, true, 0.4f * s);

    // Top-right UNIFIED frosted glass dock strip
    std::string lang_label = (persistent_.show_jp_text && persistent_.show_en_subs)
                                 ? "JP+EN"
                                 : (persistent_.show_jp_text ? "JP" : (persistent_.show_en_subs ? "EN" : "OFF"));
    bool lang_active = persistent_.show_jp_text || persistent_.show_en_subs;
    struct Seg { const char* id; std::string label; const char* act; float w; bool active; Color dot; };
    std::vector<Seg> segs = {
        {"hud_en", lang_label, "cycle_lang", 82.0f * s, lang_active, kAmber},
        {"hud_auto", "AUTO", "toggle_auto", 68.0f * s, auto_mode_, kTeal},
        {"hud_skip", "SKIP", "toggle_skip", 64.0f * s, skip_mode_, kAmber},
        {"hud_log", "LOG", "open_backlog", 58.0f * s, overlay_ == Overlay::Backlog, kAmber},
        {"hud_save", "SAVE", "open_save", 64.0f * s, overlay_ == Overlay::Save, kAmber},
        {"hud_mute", persistent_.muted ? "MUTE" : "SFX", "toggle_mute", 64.0f * s, persistent_.muted, kCoral},
        {"hud_menu", "MENU", "open_pause", 68.0f * s, overlay_ == Overlay::Pause, kAmber},
    };
    float total_w = 8.0f * s;
    for (const auto& g : segs) total_w += g.w;
    float dock_x = vw - 20.0f * s - total_w;

    PanelStyle dock;
    dock.fill_top = {0.06f, 0.10f, 0.15f, 0.78f};
    dock.fill_bot = {0.03f, 0.06f, 0.10f, 0.88f};
    dock.border = {0.54f, 0.65f, 0.74f, 0.28f};
    dock.highlight = {1.0f, 0.96f, 0.88f, 0.16f};
    dock.glow = {0.0f, 0.0f, 0.0f, 0.28f};
    dock.glow_size = 8.0f * s;
    dock.radius = 2.0f * s;
    dock.border_w = 1.0f * s;
    renderer_.draw_panel(dock_x, top_y, total_w, bar_h, dock);

    float cx = dock_x + 4.0f * s;
    for (std::size_t i = 0; i < segs.size(); ++i) {
        const auto& g = segs[i];
        ButtonAnim& a = get_anim(g.id);
        float h_t = ease_out_cubic(a.hover);
        a.active += ((g.active ? 1.0f : 0.0f) - a.active) * std::min(1.0f, last_dt_ * 12.0f);

        float seg_y = top_y + 3.0f * s;
        float seg_h = bar_h - 6.0f * s;
        float press_off = a.press * 1.2f * s;

        if (h_t > 0.01f || a.active > 0.01f || a.flash > 0.01f) {
            PanelStyle sst;
            sst.fill_top = lerp_col({0.96f, 0.72f, 0.36f, 0.0f},
                                    g.active ? Color{g.dot.r, g.dot.g, g.dot.b, 0.24f} : Color{0.96f, 0.72f, 0.36f, 0.20f},
                                    std::max(h_t, a.active * 0.85f));
            sst.fill_bot = sst.fill_top;
            sst.border = {g.dot.r, g.dot.g, g.dot.b, std::max(h_t * 0.75f, a.active * 0.85f)};
            sst.highlight = {1.0f, 0.96f, 0.88f, h_t * 0.18f};
            sst.glow = {g.dot.r, g.dot.g, g.dot.b, h_t * 0.35f + a.flash * 0.35f};
            sst.glow_size = 7.0f * s;
            sst.radius = 2.0f * s;
            sst.border_w = 1.0f * s;
            sst.shimmer_pos = a.shimmer;
            sst.shimmer_alpha = h_t * 0.24f;
            renderer_.draw_panel(cx + 1.0f * s, seg_y + press_off, g.w - 2.0f * s, seg_h, sst);
        }

        // Subtle vertical divider between unhovered segments
        if (i > 0) {
            renderer_.draw_rect(cx, top_y + 9.0f * s, 1.0f, bar_h - 18.0f * s, kHairline);
        }

        float dot_pulse = (g.id[4] == 'a' && g.active) ? (0.55f + 0.45f * std::sin(time_sec_ * 5.0f)) : 1.0f;
        float tw = text_.measure_width(g.label, FontStyle::SansMedium, px, 0.5f * s);
        float label_x = cx + (g.w - tw) * 0.5f + (g.active ? 3.5f * s : 0.0f);
        if (g.active) {
            renderer_.draw_rect(label_x - 9.0f * s, top_y + bar_h * 0.5f - 2.2f * s + press_off,
                                4.4f * s, 4.4f * s, {g.dot.r, g.dot.g, g.dot.b, dot_pulse}, 0.0f);
        }
        Color tcol = lerp_col(g.active ? kTextMain : kTextMuted, {1.0f, 0.98f, 0.93f, 1.0f}, std::max(h_t, a.active * 0.6f));
        emit_text(g.label, label_x, top_y + bar_h * 0.5f + px * 0.34f + press_off, FontStyle::SansMedium, px, tcol, true, 0.5f * s);
        buttons_.push_back({cx, top_y, g.w, bar_h, g.act, g.id});
        cx += g.w;
    }
}

void GameApp::render_dialogue_box() {
    float s = ui_scale();
    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());
    float slide = (1.0f - ease_out_cubic(dialogue_anim_)) * 8.0f * s;

    float box_w = std::min(vw - 96.0f * s, 1120.0f * s);
    float box_h = ((persistent_.show_en_subs && persistent_.show_jp_text) ? 208.0f : 172.0f) * s;
    float bx = vw * 0.5f - box_w * 0.5f;
    float by = vh - box_h - 28.0f * s;

    // Speaker plate with warm accent bar
    const CharacterDef* ch = script_.find_character(active_speaker_);
    std::string sp_label;
    if (ch) {
        sp_label = (persistent_.show_en_subs && persistent_.show_romaji)
                       ? (ch->jp_name + "   " + ch->romaji)
                       : ch->jp_name;
    }
    if (!sp_label.empty()) {
        int sp_px = static_cast<int>(std::round(17.0f * s));
        float sp_w = std::max(185.0f * s, text_.measure_width(sp_label, FontStyle::SansMedium, sp_px, 0.5f * s) + 48.0f * s);
        float sp_h = 40.0f * s;
        PanelStyle sps;
        sps.fill_top = {0.09f, 0.13f, 0.18f, 0.94f};
        sps.fill_bot = {0.05f, 0.08f, 0.12f, 0.96f};
        sps.border = {0.95f, 0.72f, 0.36f, 0.72f};
        sps.highlight = {1.0f, 0.95f, 0.85f, 0.20f};
        sps.glow = {0.95f, 0.72f, 0.36f, 0.18f};
        sps.glow_size = 9.0f * s;
        sps.radius = 2.0f * s;
        sps.border_w = 1.1f * s;
        renderer_.draw_panel(bx + 20.0f * s, by - 32.0f * s, sp_w, sp_h, sps);
        renderer_.draw_rect(bx + 29.0f * s, by - 22.0f * s, 3.0f * s, 20.0f * s, kAmber, 0.0f);
        emit_text(sp_label, bx + 42.0f * s, by - 6.0f * s, FontStyle::SansMedium, sp_px, kAmber, true, 0.5f * s);
    }

    // Main frosted midnight dialogue panel
    PanelStyle bps;
    bps.fill_top = {0.05f, 0.08f, 0.13f, 0.86f};
    bps.fill_bot = {0.03f, 0.05f, 0.09f, 0.94f};
    bps.border = {0.50f, 0.60f, 0.68f, 0.34f};
    bps.highlight = {1.0f, 0.95f, 0.88f, 0.14f};
    bps.glow = {0.0f, 0.0f, 0.0f, 0.40f};
    bps.glow_size = 16.0f * s;
    bps.radius = 2.0f * s;
    bps.border_w = 1.1f * s;
    renderer_.draw_panel(bx, by, box_w, box_h, bps);

    // Subtle brass hairline top accent
    renderer_.draw_rect_grad_h(bx + 24.0f * s, by + 1.0f, box_w * 0.45f, 1.5f * s,
                               {0.96f, 0.72f, 0.36f, 0.55f}, {0.96f, 0.72f, 0.36f, 0.0f}, 0.5f);

    float tx = bx + 40.0f * s;
    float ty = by + 50.0f * s + slide * 0.4f;
    bool show_en = persistent_.show_en_subs;
    bool show_jp = persistent_.show_jp_text;

    if (show_jp && show_en) {
        int jp_px = static_cast<int>(std::round(17.5f * s));
        int en_px = static_cast<int>(std::round(23.0f * s));
        text_.build_quads(wrapped_jp_, FontStyle::Serif, jp_px, tx, ty - 6.0f * s, jp_px * 1.40f, reveal_jp_, quad_scratch_);
        renderer_.draw_text_quads(text_.atlas_texture(), quad_scratch_, {0.95f, 0.76f, 0.44f, 0.96f});
        float en_y = ty + static_cast<float>(std::max<std::size_t>(1, wrapped_jp_.size())) * jp_px * 1.38f + 12.0f * s;
        text_.build_quads(wrapped_en_, FontStyle::Serif, en_px, tx, en_y, en_px * 1.45f, reveal_en_, quad_scratch_);
        renderer_.draw_text_quads(text_.atlas_texture(), quad_scratch_, kTextMain);
    } else if (show_en) {
        int en_px = static_cast<int>(std::round(23.0f * s));
        text_.build_quads(wrapped_en_, FontStyle::Serif, en_px, tx, ty + 4.0f * s, en_px * 1.48f, reveal_en_, quad_scratch_);
        renderer_.draw_text_quads(text_.atlas_texture(), quad_scratch_, kTextMain);
    } else if (show_jp) {
        int jp_px = static_cast<int>(std::round(24.0f * s));
        text_.build_quads(wrapped_jp_, FontStyle::Serif, jp_px, tx, ty + 4.0f * s, jp_px * 1.52f, reveal_jp_, quad_scratch_);
        renderer_.draw_text_quads(text_.atlas_texture(), quad_scratch_, kTextMain);
    } else {
        emit_text("VOICE ONLY  —  Press [U] for subtitles", tx, ty + 18.0f * s, FontStyle::SansMedium,
                  static_cast<int>(std::round(15.0f * s)), kTextMuted, true);
    }

    // Animated voice equalizer bars + REPLAY button
    bool speaking = audio_ok_ && audio_.is_voice_playing();
    if (speaking) {
        float ex = bx + box_w - 154.0f * s;
        float ey = by + box_h - 24.0f * s;
        for (int b = 0; b < 4; ++b) {
            float h_bar = (5.0f + 9.0f * std::abs(std::sin(time_sec_ * (7.5f + b * 2.1f) + b))) * s;
            renderer_.draw_rect(ex + b * 5.0f * s, ey - h_bar * 0.5f, 3.0f * s, h_bar, kAmber, 1.5f * s);
        }
    }
    draw_glass_button(bx + box_w - 126.0f * s, by + box_h - 40.0f * s, 84.0f * s, 27.0f * s,
                      "REPLAY", "replay_voice", "dlg_replay", FontStyle::SansMedium,
                      static_cast<int>(std::round(12.0f * s)), false, speaking);

    // Breathing diamond advance marker
    if (line_revealed_) {
        float pulse = 0.45f + 0.55f * std::sin(time_sec_ * 4.8f);
        float ax = bx + box_w - 28.0f * s;
        float ay = by + box_h - 30.0f * s + std::sin(time_sec_ * 4.8f) * 3.0f * s;
        renderer_.draw_rect(ax, ay, 8.0f * s, 8.0f * s, {0.95f, 0.72f, 0.36f, pulse}, 2.0f * s);
    }
}

} // namespace vn
