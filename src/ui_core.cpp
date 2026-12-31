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

namespace ui_detail {

int count_wrapped_cps(const std::vector<WrappedLine>& lines) {
    int total = 0;
    for (const auto& l : lines) total += static_cast<int>(l.codepoints.size());
    return total;
}

} // namespace ui_detail

GameApp::GameApp(const std::string& base_dir) : base_dir_(base_dir) {}

GameApp::~GameApp() {
    if (update_thread_.joinable()) {
        update_thread_.join();
    }
}

float GameApp::ui_scale() const {
    return std::clamp(static_cast<float>(renderer_.height()) / 720.0f, 0.85f, 2.25f);
}

ButtonAnim& GameApp::get_anim(const std::string& id) {
    return anims_[id];
}

void GameApp::spawn_ripple(float x, float y, float max_r, Color col) {
    ripples_.push_back({x, y, 0.0f, 0.44f, max_r, col});
    if (ripples_.size() > 12) ripples_.erase(ripples_.begin());
}

void GameApp::trigger_ripple_at(float x, float y) {
    spawn_ripple(x, y, 120.0f * ui_scale(), {0.96f, 0.74f, 0.38f, 0.65f});
}

bool GameApp::init(bool headless_audio, std::string& err_out) {
    std::string script_path = (fs::path(base_dir_) / "data/story.vn").string();
    if (!script_.load_from_file(script_path, err_out)) {
        return false;
    }

    storage_.load_persistent(persistent_);

    if (!renderer_.init(err_out)) {
        return false;
    }

    auto pick_font = [&](const std::vector<std::string>& candidates) -> std::string {
        for (const auto& c : candidates) {
            if (fs::exists(c)) return c;
        }
        return candidates.back();
    };
    const std::string bundled = (fs::path(base_dir_) / "assets/fonts").string();
    const std::string serif = pick_font({
        (fs::path(bundled) / "NotoSerifCJKjp-Regular.otf").string(),
        "/usr/share/fonts/noto-cjk/NotoSerifCJK-Regular.ttc",
        "C:/Windows/Fonts/YuMincho.ttc",
        "C:/Windows/Fonts/msgothic.ttc",
    });
    const std::string serif_bold = pick_font({
        (fs::path(bundled) / "NotoSerifCJKjp-SemiBold.otf").string(),
        "/usr/share/fonts/noto-cjk/NotoSerifCJK-SemiBold.ttc",
        serif,
    });
    const std::string sans_med = pick_font({
        (fs::path(bundled) / "NotoSansCJKjp-Medium.otf").string(),
        "/usr/share/fonts/noto-cjk/NotoSansCJK-Medium.ttc",
        "C:/Windows/Fonts/YuGothM.ttc",
        "C:/Windows/Fonts/meiryo.ttc",
        serif,
    });
    if (!text_.init(serif, serif_bold, sans_med, err_out)) {
        return false;
    }

    if (!headless_audio) {
        std::string aerr;
        if (audio_.init(aerr)) {
            audio_ok_ = true;
            sync_audio_volumes();
            audio_.set_ambient("title");
        } else {
            SDL_Log("Audio disabled: %s", aerr.c_str());
        }
    }

    renderer_.load_texture((fs::path(base_dir_) / "assets/bg/title.png").string());
    return true;
}

void GameApp::on_resize(int w, int h) {
    renderer_.set_viewport(w, h);
    refresh_wrapped_text();
}

void GameApp::on_mouse_move(float x, float y) {
    if (std::abs(x - mouse_x_) > 1.0f || std::abs(y - mouse_y_) > 1.0f) {
        kb_active_ = false;
    }
    mouse_x_ = x;
    mouse_y_ = y;
}

void GameApp::set_overlay(Overlay ov) {
    if (ov != overlay_) {
        overlay_ = ov;
        kb_focus_id_.clear();
        if (ov != Overlay::None) overlay_anim_ = 0.0f;
    }
}

void GameApp::sync_audio_volumes() {
    if (audio_ok_) {
        audio_.set_volumes(persistent_.voice_vol, persistent_.ambient_vol, persistent_.sfx_vol, persistent_.muted);
    }
}

void GameApp::apply_fullscreen() {
    if (window_) {
        SDL_SetWindowFullscreen(window_, persistent_.fullscreen);
    }
}

void GameApp::set_en_subs(bool on) {
    persistent_.show_en_subs = on;
    if (!persistent_.show_en_subs && !persistent_.show_jp_text) {
        persistent_.show_jp_text = true;
    }
    storage_.save_persistent(persistent_);
    refresh_wrapped_text();
}

void GameApp::start_new_game() {
    state_.reset_for_new_game();
    prev_bg_ = "title";
    bg_mix_ = 0.0f;
    mode_ = AppMode::Playing;
    overlay_ = Overlay::None;
    overlay_anim_ = 0.0f;
    auto_mode_ = false;
    skip_mode_ = false;
    backlog_scroll_ = 0.0f;
    step_until_interactive();
}

void GameApp::jump_to_node_id(const std::string& id) {
    int idx = script_.find_index(id);
    if (idx < 0) return;
    state_.node_index = idx;
    step_until_interactive();
}

void GameApp::reveal_all_text() {
    reveal_en_ = static_cast<float>(total_en_cps_);
    reveal_jp_ = static_cast<float>(total_jp_cps_);
    line_revealed_ = true;
}

void GameApp::advance_line() {
    if (mode_ != AppMode::Playing || overlay_ != Overlay::None) return;
    const auto& cur = script_.node(static_cast<std::size_t>(state_.node_index));
    if (cur.kind == NodeKind::Choice) return;
    if (!line_revealed_) {
        reveal_all_text();
        return;
    }
    if (!active_line_id_.empty()) {
        persistent_.seen_lines.insert(active_line_id_);
        storage_.save_persistent(persistent_);
    }
    ++state_.node_index;
    step_until_interactive();
}

void GameApp::play_voice_file(const std::string& rel_path) {
    if (!audio_ok_ || rel_path.empty()) return;
    std::string full = (fs::path(base_dir_) / rel_path).string();
    if (fs::exists(full)) {
        audio_.play_voice(full);
    }
}

void GameApp::step_until_interactive() {
    audio_.stop_voice();
    int safety = 0;
    while (state_.node_index >= 0 && state_.node_index < static_cast<int>(script_.nodes().size()) && safety++ < 256) {
        const auto& n = script_.node(static_cast<std::size_t>(state_.node_index));
        if (n.kind == NodeKind::Scene) {
            state_.current_scene = n.arg1;
            ++state_.node_index;
        } else if (n.kind == NodeKind::Bg) {
            if (n.arg1 != state_.current_bg) {
                prev_bg_ = state_.current_bg;
                state_.current_bg = n.arg1;
                bg_mix_ = 0.0f;
            }
            ++state_.node_index;
        } else if (n.kind == NodeKind::Ambient) {
            state_.current_ambient = n.arg1;
            if (audio_ok_) audio_.set_ambient(n.arg1);
            ++state_.node_index;
        } else if (n.kind == NodeKind::Sfx) {
            if (audio_ok_) audio_.play_sfx(n.arg1);
            ++state_.node_index;
        } else if (n.kind == NodeKind::CharShow) {
            state_.set_char(n.arg1, n.arg2.empty() ? "center" : n.arg2, n.arg3.empty() ? "neutral" : n.arg3);
            ++state_.node_index;
        } else if (n.kind == NodeKind::CharHide) {
            state_.hide_char(n.arg1.empty() ? "all" : n.arg1);
            ++state_.node_index;
        } else if (n.kind == NodeKind::Shake) {
            shake_timer_ = 0.35f;
            ++state_.node_index;
        } else if (n.kind == NodeKind::Flash) {
            flash_alpha_ = 0.85f;
            ++state_.node_index;
        } else if (n.kind == NodeKind::Filter) {
            state_.current_filter = n.arg1;
            if (!n.arg2.empty()) {
                std::size_t start = 0;
                while (start <= n.arg2.size()) {
                    std::size_t semi = n.arg2.find(';', start);
                    std::string stmt = (semi == std::string::npos) ? n.arg2.substr(start) : n.arg2.substr(start, semi - start);
                    while (!stmt.empty() && stmt.front() == ' ') stmt.erase(stmt.begin());
                    bool is_add = false;
                    if (stmt.rfind("set ", 0) == 0) stmt = stmt.substr(4);
                    else if (stmt.rfind("add ", 0) == 0) { is_add = true; stmt = stmt.substr(4); }
                    std::size_t eq = stmt.find('=');
                    if (eq != std::string::npos) {
                        std::string k = stmt.substr(0, eq);
                        std::string v = stmt.substr(eq + 1);
                        while (!k.empty() && k.back() == ' ') k.pop_back();
                        while (!v.empty() && v.front() == ' ') v.erase(v.begin());
                        while (!v.empty() && v.back() == ' ') v.pop_back();
                        if (is_add) {
                            int cur = 0;
                            auto it = state_.vars.find(k);
                            if (it != state_.vars.end() && std::holds_alternative<int>(it->second)) cur = std::get<int>(it->second);
                            state_.vars[k] = cur + std::stoi(v);
                        } else if (v == "true" || v == "false") {
                            state_.vars[k] = (v == "true");
                        } else {
                            state_.vars[k] = std::stoi(v);
                        }
                    }
                    if (semi == std::string::npos) break;
                    start = semi + 1;
                }
            }
            ++state_.node_index;
        } else if (n.kind == NodeKind::Goto) {
            int t = script_.find_index(n.arg1);
            if (t >= 0) state_.node_index = t;
            else ++state_.node_index;
        } else if (n.kind == NodeKind::JumpIf) {
            if (Script::eval_condition(n.condition, state_.vars)) {
                int t = script_.find_index(n.arg1);
                if (t >= 0) state_.node_index = t;
                else ++state_.node_index;
            } else {
                ++state_.node_index;
            }
        } else if (n.kind == NodeKind::Ending) {
            ending_id_ = n.arg1;
            ending_jp_ = n.jp_text;
            ending_en_ = n.en_text;
            persistent_.unlocked_endings.insert(ending_id_);
            storage_.save_persistent(persistent_);
            mode_ = AppMode::Ending;
            auto_mode_ = false;
            skip_mode_ = false;
            return;
        } else {
            enter_current_node();
            return;
        }
    }
}

void GameApp::enter_current_node() {
    const auto& n = script_.node(static_cast<std::size_t>(state_.node_index));
    if (n.kind == NodeKind::Choice) {
        skip_mode_ = false;
        auto_mode_ = false;
        line_revealed_ = true;
        choice_anim_ = 0.0f;
        kb_focus_id_.clear();
        return;
    }
    active_speaker_ = n.speaker;
    active_line_id_ = n.id;
    active_voice_rel_ = n.voice_file;
    dialogue_anim_ = 0.0f;
    refresh_wrapped_text();
    reveal_en_ = (persistent_.text_cps <= 0.1f) ? static_cast<float>(total_en_cps_) : 0.0f;
    reveal_jp_ = (persistent_.text_cps <= 0.1f) ? static_cast<float>(total_jp_cps_) : 0.0f;
    line_revealed_ = (persistent_.text_cps <= 0.1f);
    auto_wait_ = 0.0f;

    state_.push_backlog({n.id, n.speaker, n.jp_text, n.en_text, n.voice_file});

    if (skip_mode_) {
        if (persistent_.seen_lines.count(n.id) == 0) {
            skip_mode_ = false;
            toast_text_ = "Stopped at unread line";
            toast_timer_ = 1.6f;
        } else {
            reveal_all_text();
        }
    }
    if (!skip_mode_) {
        play_voice_file(active_voice_rel_);
    }
}

void GameApp::refresh_wrapped_text() {
    if (mode_ != AppMode::Playing || state_.node_index < 0 ||
        state_.node_index >= static_cast<int>(script_.nodes().size())) {
        return;
    }
    const auto& n = script_.node(static_cast<std::size_t>(state_.node_index));
    if (n.kind != NodeKind::Say && n.kind != NodeKind::Narrate) return;

    float s = ui_scale();
    float vw = static_cast<float>(renderer_.width());
    float box_w = std::min(vw - 96.0f * s, 1120.0f * s);
    float max_tw = box_w - 84.0f * s;
    int en_px = static_cast<int>(std::round(23.0f * s));
    int jp_px = persistent_.show_en_subs
                    ? static_cast<int>(std::round(17.5f * s))
                    : static_cast<int>(std::round(24.0f * s));

    wrapped_en_ = text_.wrap_text(n.en_text, FontStyle::Serif, en_px, max_tw);
    wrapped_jp_ = text_.wrap_text(n.jp_text, FontStyle::Serif, jp_px, max_tw);
    total_en_cps_ = count_wrapped_cps(wrapped_en_);
    total_jp_cps_ = count_wrapped_cps(wrapped_jp_);
}

std::vector<ChoiceOption> GameApp::visible_choices() const {
    std::vector<ChoiceOption> out;
    if (state_.node_index < 0 || state_.node_index >= static_cast<int>(script_.nodes().size())) return out;
    const auto& n = script_.node(static_cast<std::size_t>(state_.node_index));
    if (n.kind != NodeKind::Choice) return out;
    for (const auto& opt : n.choices) {
        if (Script::eval_condition(opt.condition, state_.vars)) out.push_back(opt);
    }
    return out;
}

void GameApp::choose_option(int visible_idx) {
    auto opts = visible_choices();
    if (visible_idx < 0 || visible_idx >= static_cast<int>(opts.size())) return;
    const auto& opt = opts[static_cast<std::size_t>(visible_idx)];
    if (audio_ok_) audio_.play_sfx("select");
    Script::apply_effects(opt.effects, state_.vars);
    int t = script_.find_index(opt.target);
    if (t >= 0) {
        state_.node_index = t;
        step_until_interactive();
    }
}


} // namespace vn
