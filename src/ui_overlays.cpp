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

void GameApp::render_backlog() {
    float s = ui_scale();
    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());
    float oa = ease_out_cubic(overlay_anim_);
    renderer_.draw_rect(0, 0, vw, vh, {0.02f, 0.03f, 0.06f, 0.76f * oa});

    float pw = std::min(vw - 120.0f * s, 960.0f * s);
    float ph = vh - 120.0f * s;
    float px = vw * 0.5f - pw * 0.5f;
    float py = 60.0f * s + (1.0f - oa) * 18.0f * s;

    PanelStyle pst;
    pst.fill_top = {0.06f, 0.09f, 0.14f, 0.94f * oa};
    pst.fill_bot = {0.03f, 0.05f, 0.09f, 0.97f * oa};
    pst.border = {0.52f, 0.62f, 0.70f, 0.38f * oa};
    pst.glow = {0.0f, 0.0f, 0.0f, 0.45f * oa};
    pst.glow_size = 22.0f * s;
    pst.radius = 2.0f * s;
    renderer_.draw_panel(px, py, pw, ph, pst);

    emit_text("BACKLOG  /  履歴", px + 34.0f * s, py + 44.0f * s, FontStyle::SansMedium,
              static_cast<int>(std::round(21.0f * s)), kAmber, true, 0.8f * s);
    draw_glass_button(px + pw - 118.0f * s, py + 18.0f * s, 88.0f * s, 34.0f * s, "CLOSE",
                      "close_overlay", "log_close", FontStyle::SansMedium, static_cast<int>(std::round(13.0f * s)));

    float y = py + ph - 28.0f * s + backlog_scroll_;
    float max_log_w = pw - 186.0f * s;
    int bpx = static_cast<int>(std::round(17.0f * s));
    for (int i = static_cast<int>(state_.backlog.size()) - 1; i >= 0; --i) {
        const auto& e = state_.backlog[static_cast<std::size_t>(i)];
        std::string body = persistent_.show_en_subs ? e.en_text : e.jp_text;
        auto lines = text_.wrap_text(body, FontStyle::Serif, bpx, max_log_w);
        float row_h = (44.0f + static_cast<float>(std::max<std::size_t>(1, lines.size())) * 24.0f) * s;
        float top_y = y - row_h;
        if (top_y < py + 68.0f * s) break;
        if (y <= py + ph - 10.0f * s) {
            const CharacterDef* ch = script_.find_character(e.speaker);
            std::string sp = ch ? (ch->jp_name + "  " + ch->romaji) : e.speaker;
            emit_text(sp, px + 36.0f * s, top_y + 20.0f * s, FontStyle::SansMedium,
                      static_cast<int>(std::round(13.5f * s)), kAmber, true, 0.3f * s);
            text_.build_quads(lines, FontStyle::Serif, bpx, px + 36.0f * s, top_y + 44.0f * s, 24.0f * s, -1.0f, quad_scratch_);
            renderer_.draw_text_quads(text_.atlas_texture(), quad_scratch_, {kTextMain.r, kTextMain.g, kTextMain.b, oa});
            if (!e.voice_file.empty()) {
                draw_glass_button(px + pw - 122.0f * s, top_y + 6.0f * s, 86.0f * s, 26.0f * s, "PLAY",
                                  "log_play:" + e.voice_file, "lp_" + std::to_string(i),
                                  FontStyle::SansMedium, static_cast<int>(std::round(12.0f * s)));
            }
            renderer_.draw_rect(px + 36.0f * s, y - 4.0f * s, pw - 72.0f * s, 1.0f, {1, 1, 1, 0.08f * oa});
        }
        y -= row_h + 6.0f * s;
    }
}

void GameApp::render_save_load(bool is_save) {
    float s = ui_scale();
    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());
    float oa = ease_out_cubic(overlay_anim_);
    renderer_.draw_rect(0, 0, vw, vh, {0.02f, 0.03f, 0.06f, 0.76f * oa});

    float pw = std::min(vw - 120.0f * s, 880.0f * s);
    float ph = 490.0f * s;
    float px = vw * 0.5f - pw * 0.5f;
    float py = vh * 0.5f - ph * 0.5f + (1.0f - oa) * 18.0f * s;

    PanelStyle pst;
    pst.fill_top = {0.06f, 0.09f, 0.14f, 0.94f * oa};
    pst.fill_bot = {0.03f, 0.05f, 0.09f, 0.97f * oa};
    pst.border = {0.52f, 0.62f, 0.70f, 0.38f * oa};
    pst.glow = {0.0f, 0.0f, 0.0f, 0.45f * oa};
    pst.glow_size = 22.0f * s;
    pst.radius = 2.0f * s;
    renderer_.draw_panel(px, py, pw, ph, pst);

    emit_text(is_save ? "SAVE  /  保存" : "LOAD  /  読込", px + 34.0f * s, py + 44.0f * s,
              FontStyle::SansMedium, static_cast<int>(std::round(21.0f * s)), kAmber, true, 0.8f * s);
    draw_glass_button(px + pw - 118.0f * s, py + 18.0f * s, 88.0f * s, 34.0f * s, "CLOSE",
                      "close_overlay", "sl_close", FontStyle::SansMedium, static_cast<int>(std::round(13.0f * s)));

    float sw = (pw - 88.0f * s) * 0.5f;
    float sh = 114.0f * s;
    for (int i = 0; i < 6; ++i) {
        int col = i % 2;
        int row = i / 2;
        float sx = px + 34.0f * s + static_cast<float>(col) * (sw + 20.0f * s);
        float sy = py + 76.0f * s + static_cast<float>(row) * (sh + 16.0f * s);
        std::string id = (is_save ? "sv_" : "ld_") + std::to_string(i);
        ButtonAnim& a = get_anim(id);
        float h_t = ease_out_cubic(a.hover);
        SaveMeta m = storage_.read_slot_meta(i, false);

        PanelStyle sst;
        sst.fill_top = lerp_col({0.07f, 0.11f, 0.16f, 0.86f}, {0.14f, 0.20f, 0.27f, 0.94f}, h_t);
        sst.fill_bot = lerp_col({0.04f, 0.06f, 0.10f, 0.92f}, {0.08f, 0.12f, 0.18f, 0.96f}, h_t);
        sst.border = lerp_col({0.46f, 0.56f, 0.64f, 0.32f}, {0.96f, 0.72f, 0.36f, 0.92f}, h_t);
        sst.glow = {0.96f, 0.72f, 0.36f, h_t * 0.28f + a.flash * 0.30f};
        sst.glow_size = 10.0f * s;
        sst.radius = 2.0f * s;
        sst.border_w = lerp_f(1.0f, 1.4f, h_t) * s;
        sst.shimmer_pos = a.shimmer;
        sst.shimmer_alpha = h_t * 0.18f;
        renderer_.draw_panel(sx, sy - h_t * 2.0f * s + a.press * 2.0f * s, sw, sh, sst);

        float oy = sy - h_t * 2.0f * s + a.press * 2.0f * s;
        emit_text("SLOT " + std::to_string(i + 1) + (m.exists ? ("  •  " + m.timestamp) : "  •  EMPTY"),
                  sx + 18.0f * s, oy + 28.0f * s, FontStyle::SansMedium,
                  static_cast<int>(std::round(13.5f * s)), m.exists ? kAmber : kTextMuted, true);
        if (m.exists) {
            emit_text(m.scene_jp + " / " + m.scene_en, sx + 18.0f * s, oy + 56.0f * s, FontStyle::SansMedium,
                      static_cast<int>(std::round(14.0f * s)), kTextMain, true);
            std::string prev = m.preview_en;
            if (prev.size() > 42) prev = prev.substr(0, 39) + "...";
            emit_text(prev, sx + 18.0f * s, oy + 86.0f * s, FontStyle::Serif,
                      static_cast<int>(std::round(14.0f * s)), kTextMuted, true);
        }
        buttons_.push_back({sx, sy, sw, sh, (is_save ? "save:" : "load:") + std::to_string(i), id});
    }
}

void GameApp::render_settings() {
    float s = ui_scale();
    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());
    float oa = ease_out_cubic(overlay_anim_);
    renderer_.draw_rect(0, 0, vw, vh, {0.02f, 0.03f, 0.06f, 0.78f * oa});

    float pw = 560.0f * s;
    float ph = 548.0f * s;
    float px = vw * 0.5f - pw * 0.5f;
    float py = vh * 0.5f - ph * 0.5f + (1.0f - oa) * 18.0f * s;

    PanelStyle pst;
    pst.fill_top = {0.06f, 0.09f, 0.14f, 0.94f * oa};
    pst.fill_bot = {0.03f, 0.05f, 0.09f, 0.97f * oa};
    pst.border = {0.52f, 0.62f, 0.70f, 0.38f * oa};
    pst.glow = {0.0f, 0.0f, 0.0f, 0.45f * oa};
    pst.glow_size = 22.0f * s;
    pst.radius = 2.0f * s;
    renderer_.draw_panel(px, py, pw, ph, pst);

    emit_text("SETTINGS  /  設定", px + 34.0f * s, py + 44.0f * s, FontStyle::SansMedium,
              static_cast<int>(std::round(21.0f * s)), kAmber, true, 0.8f * s);
    draw_glass_button(px + pw - 118.0f * s, py + 18.0f * s, 88.0f * s, 34.0f * s, "CLOSE",
                      "close_overlay", "st_close", FontStyle::SansMedium, static_cast<int>(std::round(13.0f * s)));

    float y = py + 88.0f * s;
    auto row_toggle = [&](const std::string& label, bool on, const std::string& act, const std::string& id) {
        emit_text(label, px + 38.0f * s, y + 21.0f * s, FontStyle::SansMedium,
                  static_cast<int>(std::round(15.5f * s)), kTextMain, true);
        draw_toggle_switch(px + pw - 96.0f * s, y + 2.0f * s, 58.0f * s, 28.0f * s, on, act, id);
        renderer_.draw_rect(px + 38.0f * s, y + 42.0f * s, pw - 76.0f * s, 1.0f, {1, 1, 1, 0.06f});
        y += 50.0f * s;
    };
    row_toggle("English Subtitles [U]", persistent_.show_en_subs, "toggle_en", "sw_en");
    row_toggle("Japanese Dialogue Text", persistent_.show_jp_text, "toggle_jp", "sw_jp");
    row_toggle("Romaji Character Names", persistent_.show_romaji, "toggle_romaji", "sw_rom");
    row_toggle("Fullscreen [F11]", persistent_.fullscreen, "toggle_fullscreen", "sw_fs");

    auto row_stepper = [&](const std::string& label, const std::string& val,
                           const std::string& down, const std::string& up, const std::string& id) {
        emit_text(label, px + 38.0f * s, y + 22.0f * s, FontStyle::SansMedium,
                  static_cast<int>(std::round(15.5f * s)), kTextMain, true);
        draw_glass_button(px + pw - 196.0f * s, y, 36.0f * s, 32.0f * s, "-", down, id + "_d",
                          FontStyle::SansMedium, static_cast<int>(std::round(18.0f * s)));
        emit_text_centered(val, px + pw - 118.0f * s, y + 22.0f * s, FontStyle::SansMedium,
                           static_cast<int>(std::round(14.5f * s)), kAmber, true);
        draw_glass_button(px + pw - 76.0f * s, y, 36.0f * s, 32.0f * s, "+", up, id + "_u",
                          FontStyle::SansMedium, static_cast<int>(std::round(18.0f * s)));
        y += 50.0f * s;
    };
    std::string spd = (persistent_.text_cps <= 0.1f) ? "INSTANT" : (std::to_string(static_cast<int>(persistent_.text_cps)) + " c/s");
    row_stepper("Text Speed", spd, "speed_down", "speed_up", "sp");
    row_stepper("Voice Volume", std::to_string(static_cast<int>(std::round(persistent_.voice_vol * 100.0f))) + "%", "voice_down", "voice_up", "vv");
    row_stepper("Ambience Volume", std::to_string(static_cast<int>(std::round(persistent_.ambient_vol * 100.0f))) + "%", "amb_down", "amb_up", "av");

    // Version & non-blocking GitHub Release update check row
    renderer_.draw_rect(px + 38.0f * s, y - 4.0f * s, pw - 76.0f * s, 1.0f, {1, 1, 1, 0.08f});
    y += 10.0f * s;
    std::string upd_status;
    bool upd_avail = false;
    {
        std::lock_guard<std::mutex> lock(update_mtx_);
        upd_status = update_status_.empty() ? ("Version  v" + std::string(GITOU_VERSION) + "-beta") : update_status_;
        upd_avail = update_available_;
    }
    emit_text(upd_status, px + 38.0f * s, y + 22.0f * s, FontStyle::SansMedium,
              static_cast<int>(std::round(14.5f * s)), upd_avail ? kAmber : kTextMuted, true);
    const std::string upd_btn = update_checking_.load() ? "WAIT..." : (upd_avail ? "OPEN RELEASE" : "CHECK UPDATE");
    draw_glass_button(px + pw - 182.0f * s, y, 144.0f * s, 34.0f * s, upd_btn,
                      "check_update", "st_upd", FontStyle::SansMedium,
                      static_cast<int>(std::round(12.5f * s)), upd_avail, update_checking_.load());
}

void GameApp::render_endings_gallery() {
    float s = ui_scale();
    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());
    float oa = ease_out_cubic(overlay_anim_);
    renderer_.draw_rect(0, 0, vw, vh, {0.02f, 0.03f, 0.06f, 0.78f * oa});

    float pw = 540.0f * s, ph = 330.0f * s;
    float px = vw * 0.5f - pw * 0.5f, py = vh * 0.5f - ph * 0.5f + (1.0f - oa) * 18.0f * s;
    PanelStyle pst;
    pst.fill_top = {0.06f, 0.09f, 0.14f, 0.94f * oa};
    pst.fill_bot = {0.03f, 0.05f, 0.09f, 0.97f * oa};
    pst.border = {0.52f, 0.62f, 0.70f, 0.38f * oa};
    pst.glow = {0.0f, 0.0f, 0.0f, 0.45f * oa};
    pst.glow_size = 22.0f * s;
    pst.radius = 2.0f * s;
    renderer_.draw_panel(px, py, pw, ph, pst);

    emit_text("ENDINGS  /  結末 (" + std::to_string(persistent_.unlocked_endings.size()) + "/3)",
              px + 34.0f * s, py + 44.0f * s, FontStyle::SansMedium,
              static_cast<int>(std::round(20.0f * s)), kAmber, true, 0.6f * s);
    draw_glass_button(px + pw - 118.0f * s, py + 18.0f * s, 88.0f * s, 34.0f * s, "CLOSE",
                      "close_overlay", "eg_close", FontStyle::SansMedium, static_cast<int>(std::round(13.0f * s)));

    struct EItem { const char* id; const char* jp; const char* en; };
    EItem items[] = {
        {"false_bearing", "偽りの方位", "False Bearing (Bad Ending)"},
        {"buried_log", "葬られた記録", "Buried Log (Compromise Ending)"},
        {"fourth_signal", "第四の信号", "The Fourth Signal (True Ending)"},
    };
    float y = py + 104.0f * s;
    for (const auto& it : items) {
        bool u = persistent_.unlocked_endings.count(it.id) > 0;
        PanelStyle cst;
        cst.fill_top = {0.08f, 0.11f, 0.16f, 0.88f};
        cst.fill_bot = {0.04f, 0.07f, 0.11f, 0.94f};
        cst.border = u ? Color{0.96f, 0.72f, 0.36f, 0.85f} : Color{0.42f, 0.52f, 0.60f, 0.30f};
        cst.radius = 2.0f * s;
        renderer_.draw_panel(px + 34.0f * s, y, pw - 68.0f * s, 54.0f * s, cst);
        emit_text(u ? (std::string(it.jp) + "  •  " + it.en) : "???  —  Locked",
                  px + 54.0f * s, y + 33.0f * s, FontStyle::Serif,
                  static_cast<int>(std::round(16.5f * s)), u ? kTextMain : kTextMuted, true);
        y += 68.0f * s;
    }
}

void GameApp::render_pause() {
    float s = ui_scale();
    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());
    float oa = ease_out_cubic(overlay_anim_);
    renderer_.draw_rect(0, 0, vw, vh, {0.02f, 0.03f, 0.06f, 0.72f * oa});

    float pw = 350.0f * s, ph = 376.0f * s;
    float px = vw * 0.5f - pw * 0.5f, py = vh * 0.5f - ph * 0.5f + (1.0f - oa) * 18.0f * s;
    PanelStyle pst;
    pst.fill_top = {0.06f, 0.09f, 0.14f, 0.94f * oa};
    pst.fill_bot = {0.03f, 0.05f, 0.09f, 0.97f * oa};
    pst.border = {0.95f, 0.72f, 0.36f, 0.68f * oa};
    pst.glow = {0.95f, 0.72f, 0.36f, 0.14f * oa};
    pst.glow_size = 20.0f * s;
    pst.radius = 2.0f * s;
    renderer_.draw_panel(px, py, pw, ph, pst);

    emit_text_centered("PAUSED", vw * 0.5f, py + 44.0f * s, FontStyle::SansMedium,
                       static_cast<int>(std::round(20.0f * s)), kAmber, true, 3.0f * s);
    float bx = px + 40.0f * s, bw = pw - 80.0f * s, y = py + 76.0f * s, bh = 44.0f * s;
    int fpx = static_cast<int>(std::round(14.5f * s));
    draw_glass_button(bx, y, bw, bh, "RESUME", "close_overlay", "pm_res", FontStyle::SansMedium, fpx, true); y += 56.0f * s;
    draw_glass_button(bx, y, bw, bh, "SAVE GAME", "open_save", "pm_save", FontStyle::SansMedium, fpx); y += 56.0f * s;
    draw_glass_button(bx, y, bw, bh, "LOAD GAME", "open_load", "pm_load", FontStyle::SansMedium, fpx); y += 56.0f * s;
    draw_glass_button(bx, y, bw, bh, "SETTINGS", "open_settings", "pm_set", FontStyle::SansMedium, fpx); y += 56.0f * s;
    draw_glass_button(bx, y, bw, bh, "TITLE SCREEN", "to_title", "pm_title", FontStyle::SansMedium, fpx);
}

void GameApp::render_ending() {
    float s = ui_scale();
    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());
    renderer_.draw_rect(0, 0, vw, vh, {0.03f, 0.04f, 0.07f, 0.62f});

    emit_text_centered("ENDING", vw * 0.5f, vh * 0.34f, FontStyle::SansMedium,
                       static_cast<int>(std::round(16.0f * s)), kAmber, true, 4.0f * s);
    emit_text_centered(ending_jp_, vw * 0.5f, vh * 0.44f, FontStyle::SerifBold,
                       static_cast<int>(std::round(54.0f * s)), kTextMain, true, 2.0f * s);
    emit_text_centered(ending_en_, vw * 0.5f, vh * 0.51f, FontStyle::SansMedium,
                       static_cast<int>(std::round(22.0f * s)), kTextMuted, true, 1.5f * s);
    emit_text_centered("Unlocked " + std::to_string(persistent_.unlocked_endings.size()) + " / 3 endings",
                       vw * 0.5f, vh * 0.57f, FontStyle::SansMedium,
                       static_cast<int>(std::round(15.0f * s)), kAmber, true);
    draw_glass_button(vw * 0.5f - 125.0f * s, vh * 0.64f, 250.0f * s, 48.0f * s, "RETURN TO TITLE",
                      "to_title", "end_title", FontStyle::SansMedium, static_cast<int>(std::round(15.0f * s)), true);
}

void GameApp::render_choices() {
    float s = ui_scale();
    auto opts = visible_choices();
    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());
    float cw = std::min(vw - 160.0f * s, 840.0f * s);
    float ch = 64.0f * s;
    float gap = 16.0f * s;
    float total_h = static_cast<float>(opts.size()) * ch + static_cast<float>(std::max<std::size_t>(0, opts.size() - 1)) * gap;
    float sy = vh * 0.48f - total_h * 0.5f;
    float cx = vw * 0.5f - cw * 0.5f;

    for (std::size_t i = 0; i < opts.size(); ++i) {
        const auto& opt = opts[i];
        std::string id = "ch_" + std::to_string(i);
        ButtonAnim& a = get_anim(id);
        float h_t = ease_out_cubic(a.hover);

        // Staggered elastic entrance
        float enter_raw = std::clamp((choice_anim_ - static_cast<float>(i) * 0.14f) / 0.65f, 0.0f, 1.0f);
        float enter_e = ease_out_back(enter_raw);
        float enter_x = (1.0f - enter_e) * -32.0f * s;
        float hover_x = (h_t * 6.0f - a.press * 2.0f) * s;
        float y = sy + static_cast<float>(i) * (ch + gap) + a.press * 2.0f * s;
        float x = cx + enter_x + hover_x;
        float alpha = std::clamp(enter_raw * 1.4f, 0.0f, 1.0f);

        PanelStyle st;
        st.fill_top = lerp_col({0.06f, 0.09f, 0.14f, 0.88f * alpha}, {0.16f, 0.21f, 0.27f, 0.94f * alpha}, h_t);
        st.fill_bot = lerp_col({0.04f, 0.06f, 0.10f, 0.94f * alpha}, {0.09f, 0.13f, 0.18f, 0.96f * alpha}, h_t);
        st.border = lerp_col({0.52f, 0.62f, 0.70f, 0.42f * alpha}, {0.97f, 0.75f, 0.38f, 0.95f * alpha}, h_t);
        st.highlight = {1.0f, 0.95f, 0.86f, lerp_f(0.14f, 0.28f, h_t) * alpha};
        st.glow = {0.96f, 0.72f, 0.36f, (h_t * 0.38f + a.flash * 0.35f) * alpha};
        st.glow_size = 14.0f * s;
        st.radius = 2.0f * s;
        st.border_w = lerp_f(1.1f, 1.5f, h_t) * s;
        st.shimmer_pos = a.shimmer;
        st.shimmer_alpha = h_t * 0.22f * alpha;
        renderer_.draw_panel(x, y, cw, ch, st);

        // Left vertical brass accent stripe
        float bar_h = ch * lerp_f(0.36f, 0.76f, h_t);
        renderer_.draw_rect(x + 14.0f * s, y + (ch - bar_h) * 0.5f, 3.0f * s, bar_h,
                            {0.96f, 0.73f, 0.36f, lerp_f(0.55f, 1.0f, h_t) * alpha}, 0.0f);

        std::string idx = "0" + std::to_string(i + 1);
        emit_text(idx, x + 28.0f * s, y + ch * 0.5f + 6.0f * s, FontStyle::SansMedium,
                  static_cast<int>(std::round(14.0f * s)),
                  {0.95f, 0.72f, 0.36f, lerp_f(0.75f, 1.0f, h_t) * alpha}, true);

        std::string label = persistent_.show_en_subs ? opt.en_text : opt.jp_text;
        int lpx = static_cast<int>(std::round(20.0f * s));
        Color tcol = lerp_col({0.88f, 0.89f, 0.90f, alpha}, {1.0f, 0.97f, 0.91f, alpha}, h_t);
        emit_text(label, x + 64.0f * s, y + ch * 0.5f + lpx * 0.34f, FontStyle::Serif, lpx, tcol, true);

        buttons_.push_back({cx, sy + static_cast<float>(i) * (ch + gap), cw, ch, "choice:" + std::to_string(i), id});
    }
}

} // namespace vn
