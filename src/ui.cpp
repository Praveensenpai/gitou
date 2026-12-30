#include "ui.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace fs = std::filesystem;

namespace vn {

namespace {

constexpr Color kBgDark = {0.04f, 0.06f, 0.09f, 0.92f};
constexpr Color kPanel = {0.05f, 0.08f, 0.12f, 0.91f};
constexpr Color kPanelHover = {0.11f, 0.16f, 0.22f, 0.96f};
constexpr Color kBorder = {0.38f, 0.48f, 0.56f, 0.45f};
constexpr Color kBorderAmber = {0.90f, 0.66f, 0.32f, 0.88f};
constexpr Color kTextMain = {0.94f, 0.93f, 0.89f, 1.0f};
constexpr Color kTextDim = {0.70f, 0.75f, 0.80f, 0.90f};
constexpr Color kAmber = {0.93f, 0.70f, 0.36f, 1.0f};
constexpr Color kAmberSoft = {0.93f, 0.70f, 0.36f, 0.20f};
constexpr Color kTealSoft = {0.22f, 0.42f, 0.48f, 0.35f};

int count_wrapped_cps(const std::vector<WrappedLine>& lines) {
    int total = 0;
    for (const auto& l : lines) {
        total += static_cast<int>(l.codepoints.size());
    }
    return total;
}

} // namespace

GameApp::GameApp(const std::string& base_dir) : base_dir_(base_dir) {}

bool GameApp::init(bool headless_audio, std::string& err_out) {
    std::string script_path = (fs::path(base_dir_) / "data/story.vn").string();
    if (!script_.load_from_file(script_path, err_out)) {
        return false;
    }

    storage_.load_persistent(persistent_);

    if (!renderer_.init(err_out)) {
        return false;
    }

    const std::string serif = "/usr/share/fonts/noto-cjk/NotoSerifCJK-Regular.ttc";
    const std::string sans = "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc";
    if (!text_.init(serif, sans, err_out)) {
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

    // Preload title texture
    renderer_.load_texture((fs::path(base_dir_) / "assets/bg/title.png").string());
    return true;
}

void GameApp::on_resize(int w, int h) {
    renderer_.set_viewport(w, h);
    refresh_wrapped_text();
}

void GameApp::on_mouse_move(float x, float y) {
    mouse_x_ = x;
    mouse_y_ = y;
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
    // If EN is turned off while JP is off, reveal JP automatically so dialogue stays readable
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
                // Inline @set / @add statements encoded in arg2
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
        return;
    }
    active_speaker_ = n.speaker;
    active_line_id_ = n.id;
    active_voice_rel_ = n.voice_file;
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
    if (n.kind != NodeKind::Say && n.kind != NodeKind::Narrate) {
        return;
    }
    float vw = static_cast<float>(renderer_.width());
    float box_w = std::min(vw - 88.0f, 1140.0f);
    float max_tw = box_w - 72.0f;
    int en_px = std::clamp(renderer_.height() / 28, 20, 28);
    int jp_px = persistent_.show_en_subs ? std::clamp(renderer_.height() / 36, 16, 21) : std::clamp(renderer_.height() / 27, 21, 29);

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
        if (Script::eval_condition(opt.condition, state_.vars)) {
            out.push_back(opt);
        }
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

void GameApp::on_wheel(float y) {
    if (overlay_ == Overlay::Backlog) {
        backlog_scroll_ = std::max(0.0f, backlog_scroll_ + y * 48.0f);
    } else if (mode_ == AppMode::Playing && overlay_ == Overlay::None && y > 0.2f) {
        overlay_ = Overlay::Backlog;
        backlog_scroll_ = 0.0f;
    }
}

void GameApp::on_mouse_down(float x, float y, int button) {
    mouse_x_ = x;
    mouse_y_ = y;
    if (button != SDL_BUTTON_LEFT) return;

    for (auto it = buttons_.rbegin(); it != buttons_.rend(); ++it) {
        if (x >= it->x && x <= it->x + it->w && y >= it->y && y <= it->y + it->h) {
            handle_action(it->action);
            return;
        }
    }

    if (mode_ == AppMode::Playing && overlay_ == Overlay::None) {
        advance_line();
    }
}

void GameApp::on_key_down(int sdl_key, bool ctrl_held) {
    if (sdl_key == SDLK_F11) {
        persistent_.fullscreen = !persistent_.fullscreen;
        apply_fullscreen();
        storage_.save_persistent(persistent_);
        return;
    }
    if (sdl_key == SDLK_M) {
        persistent_.muted = !persistent_.muted;
        sync_audio_volumes();
        storage_.save_persistent(persistent_);
        toast_text_ = persistent_.muted ? "Audio muted" : "Audio unmuted";
        toast_timer_ = 1.2f;
        return;
    }
    if (sdl_key == SDLK_ESCAPE) {
        if (overlay_ != Overlay::None) {
            overlay_ = Overlay::None;
        } else if (mode_ == AppMode::Playing) {
            overlay_ = Overlay::Pause;
        } else if (mode_ == AppMode::Title) {
            quit_ = true;
        }
        return;
    }

    if (mode_ == AppMode::Title) {
        if (sdl_key == SDLK_RETURN || sdl_key == SDLK_SPACE) {
            if (overlay_ == Overlay::None) start_new_game();
        }
        return;
    }

    if (mode_ == AppMode::Ending) {
        if (sdl_key == SDLK_RETURN || sdl_key == SDLK_SPACE) {
            mode_ = AppMode::Title;
            overlay_ = Overlay::None;
            if (audio_ok_) audio_.set_ambient("title");
        }
        return;
    }

    // Playing hotkeys
    if (sdl_key == SDLK_U) {
        set_en_subs(!persistent_.show_en_subs);
        toast_text_ = persistent_.show_en_subs ? "English subtitles: ON" : "English subtitles: OFF";
        toast_timer_ = 1.4f;
        return;
    }
    if (sdl_key == SDLK_R && overlay_ == Overlay::None) {
        play_voice_file(active_voice_rel_);
        return;
    }
    if (sdl_key == SDLK_L) {
        overlay_ = (overlay_ == Overlay::Backlog) ? Overlay::None : Overlay::Backlog;
        backlog_scroll_ = 0.0f;
        return;
    }
    if (sdl_key == SDLK_S && !ctrl_held) {
        overlay_ = (overlay_ == Overlay::Save) ? Overlay::None : Overlay::Save;
        return;
    }
    if (sdl_key == SDLK_F5) {
        if (storage_.save_slot(0, state_, script_, true)) {
            toast_text_ = "Quick saved";
            toast_timer_ = 1.5f;
        }
        return;
    }
    if (sdl_key == SDLK_F9) {
        if (storage_.load_slot(0, state_, script_, true)) {
            overlay_ = Overlay::None;
            if (audio_ok_) audio_.set_ambient(state_.current_ambient);
            enter_current_node();
            toast_text_ = "Quick loaded";
            toast_timer_ = 1.5f;
        }
        return;
    }
    if (sdl_key == SDLK_A && overlay_ == Overlay::None) {
        auto_mode_ = !auto_mode_;
        if (auto_mode_) skip_mode_ = false;
        toast_text_ = auto_mode_ ? "Auto-advance: ON" : "Auto-advance: OFF";
        toast_timer_ = 1.3f;
        return;
    }
    if ((sdl_key == SDLK_LCTRL || sdl_key == SDLK_RCTRL) && overlay_ == Overlay::None) {
        skip_mode_ = !skip_mode_;
        if (skip_mode_) auto_mode_ = false;
        return;
    }

    if (overlay_ != Overlay::None) return;

    const auto& cur = script_.node(static_cast<std::size_t>(state_.node_index));
    if (cur.kind == NodeKind::Choice) {
        if (sdl_key >= static_cast<int>(SDLK_1) && sdl_key <= static_cast<int>(SDLK_4)) {
            choose_option(sdl_key - static_cast<int>(SDLK_1));
        }
        return;
    }

    if (sdl_key == SDLK_SPACE || sdl_key == SDLK_RETURN) {
        auto_mode_ = false;
        advance_line();
    }
}

void GameApp::handle_action(const std::string& action) {
    if (audio_ok_ && action != "noop") audio_.play_sfx("tick");

    if (action == "new_game") {
        start_new_game();
    } else if (action == "continue") {
        bool q = false;
        int idx = storage_.latest_slot_index(q);
        if (idx >= 0 && storage_.load_slot(idx, state_, script_, q)) {
            mode_ = AppMode::Playing;
            overlay_ = Overlay::None;
            if (audio_ok_) audio_.set_ambient(state_.current_ambient);
            enter_current_node();
        }
    } else if (action == "open_load") {
        overlay_ = Overlay::Load;
    } else if (action == "open_save") {
        overlay_ = Overlay::Save;
    } else if (action == "open_backlog") {
        overlay_ = Overlay::Backlog;
        backlog_scroll_ = 0.0f;
    } else if (action == "open_settings") {
        overlay_ = Overlay::Settings;
    } else if (action == "open_endings") {
        overlay_ = Overlay::Endings;
    } else if (action == "open_pause") {
        overlay_ = Overlay::Pause;
    } else if (action == "close_overlay") {
        overlay_ = Overlay::None;
    } else if (action == "to_title") {
        mode_ = AppMode::Title;
        overlay_ = Overlay::None;
        audio_.stop_voice();
        if (audio_ok_) audio_.set_ambient("title");
    } else if (action == "quit") {
        quit_ = true;
    } else if (action == "toggle_en") {
        set_en_subs(!persistent_.show_en_subs);
    } else if (action == "toggle_jp") {
        persistent_.show_jp_text = !persistent_.show_jp_text;
        storage_.save_persistent(persistent_);
        refresh_wrapped_text();
    } else if (action == "toggle_romaji") {
        persistent_.show_romaji = !persistent_.show_romaji;
        storage_.save_persistent(persistent_);
    } else if (action == "toggle_auto") {
        auto_mode_ = !auto_mode_;
        if (auto_mode_) skip_mode_ = false;
    } else if (action == "toggle_skip") {
        skip_mode_ = !skip_mode_;
        if (skip_mode_) auto_mode_ = false;
    } else if (action == "toggle_mute") {
        persistent_.muted = !persistent_.muted;
        sync_audio_volumes();
        storage_.save_persistent(persistent_);
    } else if (action == "toggle_fullscreen") {
        persistent_.fullscreen = !persistent_.fullscreen;
        apply_fullscreen();
        storage_.save_persistent(persistent_);
    } else if (action == "replay_voice") {
        play_voice_file(active_voice_rel_);
    } else if (action == "speed_down") {
        persistent_.text_cps = std::max(18.0f, persistent_.text_cps - 12.0f);
        storage_.save_persistent(persistent_);
    } else if (action == "speed_up") {
        persistent_.text_cps = (persistent_.text_cps >= 90.0f) ? 0.0f : persistent_.text_cps + 12.0f;
        storage_.save_persistent(persistent_);
    } else if (action == "voice_down") {
        persistent_.voice_vol = std::max(0.0f, persistent_.voice_vol - 0.1f);
        sync_audio_volumes();
        storage_.save_persistent(persistent_);
    } else if (action == "voice_up") {
        persistent_.voice_vol = std::min(1.0f, persistent_.voice_vol + 0.1f);
        sync_audio_volumes();
        storage_.save_persistent(persistent_);
    } else if (action == "amb_down") {
        persistent_.ambient_vol = std::max(0.0f, persistent_.ambient_vol - 0.1f);
        sync_audio_volumes();
        storage_.save_persistent(persistent_);
    } else if (action == "amb_up") {
        persistent_.ambient_vol = std::min(1.0f, persistent_.ambient_vol + 0.1f);
        sync_audio_volumes();
        storage_.save_persistent(persistent_);
    } else if (action.rfind("choice:", 0) == 0) {
        choose_option(std::stoi(action.substr(7)));
    } else if (action.rfind("save:", 0) == 0) {
        int slot = std::stoi(action.substr(5));
        if (storage_.save_slot(slot, state_, script_, false)) {
            toast_text_ = "Saved to slot " + std::to_string(slot + 1);
            toast_timer_ = 1.5f;
        }
    } else if (action.rfind("load:", 0) == 0) {
        int slot = std::stoi(action.substr(5));
        if (storage_.load_slot(slot, state_, script_, false)) {
            mode_ = AppMode::Playing;
            overlay_ = Overlay::None;
            if (audio_ok_) audio_.set_ambient(state_.current_ambient);
            enter_current_node();
        }
    } else if (action.rfind("log_play:", 0) == 0) {
        play_voice_file(action.substr(9));
    }
}

void GameApp::update(float dt) {
    dt = std::clamp(dt, 0.0f, 0.05f);
    time_sec_ += dt;

    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());
    float tx = (mouse_x_ / std::max(1.0f, vw)) * 2.0f - 1.0f;
    float ty = (mouse_y_ / std::max(1.0f, vh)) * 2.0f - 1.0f;
    parallax_x_ += (tx - parallax_x_) * std::min(1.0f, dt * 3.0f);
    parallax_y_ += (ty - parallax_y_) * std::min(1.0f, dt * 3.0f);

    if (bg_mix_ < 1.0f) bg_mix_ = std::min(1.0f, bg_mix_ + dt * 1.9f);
    if (shake_timer_ > 0.0f) shake_timer_ = std::max(0.0f, shake_timer_ - dt);
    if (flash_alpha_ > 0.0f) flash_alpha_ = std::max(0.0f, flash_alpha_ - dt * 1.8f);
    if (toast_timer_ > 0.0f) toast_timer_ = std::max(0.0f, toast_timer_ - dt);

    for (auto it = state_.chars.begin(); it != state_.chars.end();) {
        float diff = it->target_alpha - it->alpha;
        it->alpha += diff * std::min(1.0f, dt * 5.0f);
        if (it->target_alpha <= 0.01f && it->alpha < 0.02f) {
            it = state_.chars.erase(it);
        } else {
            ++it;
        }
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
        if (en_done && jp_done) {
            line_revealed_ = true;
        }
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

void GameApp::draw_text(const std::string& text, float x, float y, FontStyle style, int px, Color col) {
    text_.build_single_line_quads(text, style, px, x, y, quad_scratch_);
    renderer_.draw_text_quads(text_.atlas_texture(), quad_scratch_, col);
}

void GameApp::draw_text_centered(const std::string& text, float cx, float y, FontStyle style, int px, Color col) {
    float w = text_.measure_width(text, style, px);
    draw_text(text, cx - w * 0.5f, y, style, px, col);
}

void GameApp::draw_button(float x, float y, float w, float h, const std::string& label,
                          const std::string& action, FontStyle style, int font_px,
                          bool accent, bool active) {
    bool hov = is_hit(x, y, w, h);
    Color fill = active ? kTealSoft : (accent ? kAmberSoft : (hov ? kPanelHover : kPanel));
    if (hov && accent) fill = {0.93f, 0.70f, 0.36f, 0.34f};
    Color border = (hov || accent || active) ? kBorderAmber : kBorder;
    renderer_.draw_rect_border(x, y, w, h, fill, border, 8.0f, (hov || active) ? 1.8f : 1.2f);
    Color tcol = (accent || active || hov) ? kTextMain : kTextDim;
    float tw = text_.measure_width(label, style, font_px);
    float tx = x + (w - tw) * 0.5f;
    float ty = y + h * 0.5f + static_cast<float>(font_px) * 0.35f;
    draw_text(label, tx, ty, style, font_px, tcol);
    buttons_.push_back({x, y, w, h, action});
}

void GameApp::render() {
    buttons_.clear();
    float sx = (shake_timer_ > 0.0f) ? std::sin(time_sec_ * 55.0f) * shake_timer_ * 3.0f : 0.0f;
    float sy = (shake_timer_ > 0.0f) ? std::cos(time_sec_ * 49.0f) * shake_timer_ * 2.5f : 0.0f;

    std::string bg_name = (mode_ == AppMode::Title) ? "title" : state_.current_bg;
    const Texture2D* cur = renderer_.load_texture((fs::path(base_dir_) / "assets/bg" / (bg_name + ".png")).string());
    const Texture2D* prev = renderer_.load_texture((fs::path(base_dir_) / "assets/bg" / (prev_bg_ + ".png")).string());
    renderer_.draw_background(cur, prev, bg_mix_, time_sec_, parallax_x_, parallax_y_, sx, sy, scene_mode_index());

    if (mode_ == AppMode::Title) {
        render_title();
    } else if (mode_ == AppMode::Playing) {
        render_playing();
    } else {
        render_ending();
    }

    if (overlay_ == Overlay::Backlog) render_backlog();
    else if (overlay_ == Overlay::Save) render_save_load(true);
    else if (overlay_ == Overlay::Load) render_save_load(false);
    else if (overlay_ == Overlay::Settings) render_settings();
    else if (overlay_ == Overlay::Endings) render_endings_gallery();
    else if (overlay_ == Overlay::Pause) render_pause();

    if (flash_alpha_ > 0.01f) {
        renderer_.draw_rect(0, 0, static_cast<float>(renderer_.width()), static_cast<float>(renderer_.height()),
                            {0.96f, 0.94f, 0.88f, flash_alpha_});
    }

    if (toast_timer_ > 0.0f && !toast_text_.empty()) {
        float vw = static_cast<float>(renderer_.width());
        float a = std::min(1.0f, toast_timer_ * 1.4f);
        float tw = text_.measure_width(toast_text_, FontStyle::Sans, 16) + 32.0f;
        float tx = vw * 0.5f - tw * 0.5f;
        renderer_.draw_rect_border(tx, 64.0f, tw, 36.0f,
                                   {0.05f, 0.08f, 0.12f, 0.88f * a},
                                   {0.90f, 0.66f, 0.32f, 0.72f * a}, 8.0f, 1.2f);
        draw_text_centered(toast_text_, vw * 0.5f, 87.5f, FontStyle::Sans, 16, {0.95f, 0.94f, 0.90f, a});
    }
}

void GameApp::render_title() {
    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());

    float x = std::max(56.0f, vw * 0.065f);
    float ty = vh * 0.24f;
    draw_text("霧ヶ岬灯台怪異記録", x, ty - 24.0f, FontStyle::Sans, 16, kAmber);
    draw_text("第四の灯台", x, ty + 44.0f, FontStyle::Serif, std::clamp(renderer_.height() / 11, 48, 68), kTextMain);
    draw_text("THE FOURTH BEACON", x + 2.0f, ty + 84.0f, FontStyle::Sans, 20, kTextDim);
    renderer_.draw_rect(x, ty + 104.0f, 210.0f, 2.0f, kBorderAmber);

    float by = ty + 138.0f;
    float bw = 248.0f;
    float bh = 46.0f;
    draw_button(x, by, bw, bh, "NEW GAME  /  新規開始", "new_game", FontStyle::Sans, 16, true);
    by += 56.0f;
    if (storage_.has_any_save()) {
        draw_button(x, by, bw, bh, "CONTINUE  /  続きから", "continue", FontStyle::Sans, 16);
        by += 56.0f;
    }
    draw_button(x, by, bw, bh, "LOAD  /  読込", "open_load", FontStyle::Sans, 16);
    by += 56.0f;
    draw_button(x, by, bw, bh, "ENDINGS  (" + std::to_string(persistent_.unlocked_endings.size()) + "/3)", "open_endings", FontStyle::Sans, 16);
    by += 56.0f;
    draw_button(x, by, bw, bh, "SETTINGS  /  設定", "open_settings", FontStyle::Sans, 16);
    by += 56.0f;
    draw_button(x, by, bw, bh, "QUIT", "quit", FontStyle::Sans, 15);

    draw_text("Japanese Voice  •  Toggleable English Subtitles [U]", x, vh - 34.0f, FontStyle::Sans, 14, kTextDim);
}

void GameApp::render_playing() {
    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());

    // Draw characters
    for (const auto& c : state_.chars) {
        std::string p = (fs::path(base_dir_) / "assets/chars" / (c.id + "_" + c.expr + ".png")).string();
        const Texture2D* tex = renderer_.load_texture(p);
        if (!tex) continue;
        float target_h = vh * 0.86f;
        float aspect = static_cast<float>(tex->width) / static_cast<float>(std::max(1, tex->height));
        float target_w = target_h * aspect;
        float cx = vw * 0.5f;
        if (c.slot == "left") cx = vw * 0.25f;
        else if (c.slot == "right") cx = vw * 0.75f;
        float px = cx - target_w * 0.5f - parallax_x_ * 8.0f;
        float bob = std::sin(time_sec_ * 1.15f + (cx * 0.01f)) * 2.5f;
        float py = vh - target_h + 24.0f + bob;
        bool is_speaking = (active_speaker_ == c.id);
        float bright = is_speaking ? 1.04f : 0.74f;
        float tint_r = (state_.current_bg == "cellar") ? 1.03f : 1.0f;
        float tint_g = (state_.current_bg == "catwalk") ? 0.96f : 0.98f;
        float tint_b = (state_.current_bg == "catwalk") ? 1.08f : 0.97f;
        renderer_.draw_sprite(tex, px, py, target_w, target_h, c.alpha, bright, tint_r, tint_g, tint_b);
    }

    render_hud();

    if (overlay_ == Overlay::None) {
        const auto& cur = script_.node(static_cast<std::size_t>(state_.node_index));
        if (cur.kind == NodeKind::Choice) {
            render_choices();
        } else {
            render_dialogue_box();
        }
    }
}

void GameApp::render_hud() {
    float vw = static_cast<float>(renderer_.width());
    // Scene badge top-left
    std::string scene_label = persistent_.show_en_subs
                                  ? (script_.display_scene_jp(state_.current_scene) + "  •  " + script_.display_scene_en(state_.current_scene))
                                  : script_.display_scene_jp(state_.current_scene);
    float sw = text_.measure_width(scene_label, FontStyle::Sans, 14) + 28.0f;
    renderer_.draw_rect_border(20.0f, 16.0f, sw, 32.0f, kPanel, kBorder, 8.0f, 1.0f);
    draw_text(scene_label, 34.0f, 37.0f, FontStyle::Sans, 14, kTextDim);

    // Compact reader control pills top-right
    float rx = vw - 20.0f;
    struct Pill { const char* label; const char* act; float w; bool active; };
    Pill pills[] = {
        {"MENU", "open_pause", 62.0f, false},
        {persistent_.muted ? "MUTED" : "AUDIO", "toggle_mute", 64.0f, persistent_.muted},
        {"SAVE", "open_save", 58.0f, false},
        {"LOG", "open_backlog", 52.0f, false},
        {"SKIP", "toggle_skip", 56.0f, skip_mode_},
        {"AUTO", "toggle_auto", 58.0f, auto_mode_},
        {persistent_.show_en_subs ? "EN:ON" : "EN:OFF", "toggle_en", 72.0f, persistent_.show_en_subs},
    };
    for (const auto& p : pills) {
        rx -= p.w;
        draw_button(rx, 16.0f, p.w, 32.0f, p.label, p.act, FontStyle::Sans, 13, false, p.active);
        rx -= 8.0f;
    }
}

void GameApp::render_dialogue_box() {
    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());
    float box_w = std::min(vw - 88.0f, 1140.0f);
    float box_h = (persistent_.show_en_subs && persistent_.show_jp_text) ? 210.0f : 176.0f;
    float bx = vw * 0.5f - box_w * 0.5f;
    float by = vh - box_h - 28.0f;

    // Speaker plate
    const CharacterDef* ch = script_.find_character(active_speaker_);
    std::string sp_label;
    if (ch) {
        if (persistent_.show_en_subs && persistent_.show_romaji) {
            sp_label = ch->jp_name + "  " + ch->romaji;
        } else {
            sp_label = ch->jp_name;
        }
    }
    if (!sp_label.empty()) {
        float sp_w = std::max(180.0f, text_.measure_width(sp_label, FontStyle::Sans, 18) + 40.0f);
        renderer_.draw_rect_border(bx + 18.0f, by - 36.0f, sp_w, 42.0f,
                                   {0.06f, 0.09f, 0.14f, 0.94f}, kBorderAmber, 8.0f, 1.5f);
        draw_text(sp_label, bx + 38.0f, by - 9.0f, FontStyle::Sans, 18, kAmber);
    }

    // Main glass dialogue box
    renderer_.draw_rect_border(bx, by, box_w, box_h, kPanel, kBorder, 12.0f, 1.4f);

    float tx = bx + 36.0f;
    float ty = by + 48.0f;

    bool show_en = persistent_.show_en_subs;
    bool show_jp = persistent_.show_jp_text;

    if (show_jp && show_en) {
        int jp_px = std::clamp(renderer_.height() / 36, 16, 21);
        int en_px = std::clamp(renderer_.height() / 28, 20, 28);
        text_.build_quads(wrapped_jp_, FontStyle::Serif, jp_px, tx, ty - 6.0f,
                          static_cast<float>(jp_px) * 1.38f, static_cast<int>(reveal_jp_), quad_scratch_);
        renderer_.draw_text_quads(text_.atlas_texture(), quad_scratch_, kAmber);
        float en_y = ty + static_cast<float>(std::max<std::size_t>(1, wrapped_jp_.size())) * static_cast<float>(jp_px) * 1.35f + 12.0f;
        text_.build_quads(wrapped_en_, FontStyle::Serif, en_px, tx, en_y,
                          static_cast<float>(en_px) * 1.42f, static_cast<int>(reveal_en_), quad_scratch_);
        renderer_.draw_text_quads(text_.atlas_texture(), quad_scratch_, kTextMain);
    } else if (show_en) {
        int en_px = std::clamp(renderer_.height() / 28, 20, 28);
        text_.build_quads(wrapped_en_, FontStyle::Serif, en_px, tx, ty,
                          static_cast<float>(en_px) * 1.48f, static_cast<int>(reveal_en_), quad_scratch_);
        renderer_.draw_text_quads(text_.atlas_texture(), quad_scratch_, kTextMain);
    } else if (show_jp) {
        int jp_px = std::clamp(renderer_.height() / 27, 21, 29);
        text_.build_quads(wrapped_jp_, FontStyle::Serif, jp_px, tx, ty,
                          static_cast<float>(jp_px) * 1.50f, static_cast<int>(reveal_jp_), quad_scratch_);
        renderer_.draw_text_quads(text_.atlas_texture(), quad_scratch_, kTextMain);
    } else {
        draw_text("VOICE ONLY  —  Press [U] for subtitles", tx, ty + 16.0f, FontStyle::Sans, 16, kTextDim);
    }

    // Voice replay pill + speaking pulse bottom-right of dialogue box
    bool speaking = audio_ok_ && audio_.is_voice_playing();
    draw_button(bx + box_w - 118.0f, by + box_h - 38.0f, 82.0f, 26.0f,
                speaking ? "VOICE *" : "REPLAY", "replay_voice", FontStyle::Sans, 12, false, speaking);

    // Blinking advance indicator
    if (line_revealed_) {
        float pulse = 0.45f + 0.55f * std::sin(time_sec_ * 5.2f);
        float ax = bx + box_w - 26.0f;
        float ay = by + box_h - 25.0f + std::sin(time_sec_ * 5.2f) * 2.5f;
        renderer_.draw_rect(ax, ay, 8.0f, 8.0f, {0.93f, 0.70f, 0.36f, pulse}, 2.0f);
    }
}

void GameApp::render_choices() {
    auto opts = visible_choices();
    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());
    float cw = std::min(vw - 160.0f, 820.0f);
    float ch = 64.0f;
    float gap = 16.0f;
    float total_h = static_cast<float>(opts.size()) * ch + static_cast<float>(std::max<std::size_t>(0, opts.size() - 1)) * gap;
    float sy = vh * 0.50f - total_h * 0.5f;
    float cx = vw * 0.5f - cw * 0.5f;

    for (std::size_t i = 0; i < opts.size(); ++i) {
        const auto& opt = opts[i];
        std::string label = std::to_string(i + 1) + ".  ";
        if (persistent_.show_en_subs) {
            label += opt.en_text;
        } else {
            label += opt.jp_text;
        }
        draw_button(cx, sy + static_cast<float>(i) * (ch + gap), cw, ch, label,
                    "choice:" + std::to_string(i), FontStyle::Serif, 20, false, false);
    }
}

void GameApp::render_backlog() {
    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());
    renderer_.draw_rect(0, 0, vw, vh, {0.02f, 0.03f, 0.05f, 0.76f});

    float pw = std::min(vw - 120.0f, 960.0f);
    float ph = vh - 120.0f;
    float px = vw * 0.5f - pw * 0.5f;
    float py = 60.0f;
    renderer_.draw_rect_border(px, py, pw, ph, kBgDark, kBorder, 12.0f, 1.5f);
    draw_text("BACKLOG  /  履歴", px + 32.0f, py + 44.0f, FontStyle::Sans, 22, kAmber);
    draw_button(px + pw - 110.0f, py + 18.0f, 84.0f, 34.0f, "CLOSE", "close_overlay", FontStyle::Sans, 14);

    float y = py + ph - 32.0f + backlog_scroll_;
    float max_log_w = pw - 178.0f;
    for (int i = static_cast<int>(state_.backlog.size()) - 1; i >= 0; --i) {
        const auto& e = state_.backlog[static_cast<std::size_t>(i)];
        std::string body = persistent_.show_en_subs ? e.en_text : e.jp_text;
        auto lines = text_.wrap_text(body, FontStyle::Serif, 17, max_log_w);
        float row_h = 46.0f + static_cast<float>(std::max<std::size_t>(1, lines.size())) * 24.0f;
        float top_y = y - row_h;
        if (top_y < py + 68.0f) break;
        if (y <= py + ph - 12.0f) {
            const CharacterDef* ch = script_.find_character(e.speaker);
            std::string sp = ch ? (ch->jp_name + "  " + ch->romaji) : e.speaker;
            draw_text(sp, px + 34.0f, top_y + 20.0f, FontStyle::Sans, 14, kAmber);
            text_.build_quads(lines, FontStyle::Serif, 17, px + 34.0f, top_y + 44.0f, 24.0f, -1, quad_scratch_);
            renderer_.draw_text_quads(text_.atlas_texture(), quad_scratch_, kTextMain);
            if (!e.voice_file.empty()) {
                draw_button(px + pw - 116.0f, top_y + 6.0f, 82.0f, 26.0f, "PLAY",
                            "log_play:" + e.voice_file, FontStyle::Sans, 12);
            }
            renderer_.draw_rect(px + 34.0f, y - 4.0f, pw - 68.0f, 1.0f, {1, 1, 1, 0.08f});
        }
        y -= row_h + 6.0f;
    }
}

void GameApp::render_save_load(bool is_save) {
    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());
    renderer_.draw_rect(0, 0, vw, vh, {0.02f, 0.03f, 0.05f, 0.76f});

    float pw = std::min(vw - 120.0f, 880.0f);
    float ph = 480.0f;
    float px = vw * 0.5f - pw * 0.5f;
    float py = vh * 0.5f - ph * 0.5f;
    renderer_.draw_rect_border(px, py, pw, ph, kBgDark, kBorder, 12.0f, 1.5f);
    draw_text(is_save ? "SAVE  /  保存" : "LOAD  /  読込", px + 32.0f, py + 44.0f, FontStyle::Sans, 22, kAmber);
    draw_button(px + pw - 110.0f, py + 18.0f, 84.0f, 34.0f, "CLOSE", "close_overlay", FontStyle::Sans, 14);

    float sw = (pw - 84.0f) * 0.5f;
    float sh = 112.0f;
    for (int i = 0; i < 6; ++i) {
        int col = i % 2;
        int row = i / 2;
        float sx = px + 32.0f + static_cast<float>(col) * (sw + 20.0f);
        float sy = py + 76.0f + static_cast<float>(row) * (sh + 16.0f);
        SaveMeta m = storage_.read_slot_meta(i, false);
        std::string act = (is_save ? "save:" : "load:") + std::to_string(i);
        bool hov = is_hit(sx, sy, sw, sh);
        renderer_.draw_rect_border(sx, sy, sw, sh, hov ? kPanelHover : kPanel, hov ? kBorderAmber : kBorder, 8.0f, 1.3f);
        draw_text("SLOT " + std::to_string(i + 1) + (m.exists ? ("  •  " + m.timestamp) : "  •  EMPTY"),
                  sx + 16.0f, sy + 28.0f, FontStyle::Sans, 14, m.exists ? kAmber : kTextDim);
        if (m.exists) {
            draw_text(m.scene_jp + " / " + m.scene_en, sx + 16.0f, sy + 56.0f, FontStyle::Sans, 14, kTextMain);
            std::string prev = m.preview_en;
            if (prev.size() > 42) prev = prev.substr(0, 39) + "...";
            draw_text(prev, sx + 16.0f, sy + 84.0f, FontStyle::Serif, 14, kTextDim);
        }
        buttons_.push_back({sx, sy, sw, sh, act});
    }
}

void GameApp::render_settings() {
    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());
    renderer_.draw_rect(0, 0, vw, vh, {0.02f, 0.03f, 0.05f, 0.78f});

    float pw = 560.0f;
    float ph = 490.0f;
    float px = vw * 0.5f - pw * 0.5f;
    float py = vh * 0.5f - ph * 0.5f;
    renderer_.draw_rect_border(px, py, pw, ph, kBgDark, kBorder, 12.0f, 1.5f);
    draw_text("SETTINGS  /  設定", px + 32.0f, py + 44.0f, FontStyle::Sans, 22, kAmber);
    draw_button(px + pw - 110.0f, py + 18.0f, 84.0f, 34.0f, "CLOSE", "close_overlay", FontStyle::Sans, 14);

    float y = py + 90.0f;
    auto row_toggle = [&](const std::string& label, bool on, const std::string& act) {
        draw_text(label, px + 36.0f, y + 22.0f, FontStyle::Sans, 16, kTextMain);
        draw_button(px + pw - 140.0f, y, 104.0f, 34.0f, on ? "ON" : "OFF", act, FontStyle::Sans, 14, false, on);
        y += 50.0f;
    };
    row_toggle("English Subtitles [U]", persistent_.show_en_subs, "toggle_en");
    row_toggle("Japanese Dialogue Text", persistent_.show_jp_text, "toggle_jp");
    row_toggle("Romaji Character Names", persistent_.show_romaji, "toggle_romaji");
    row_toggle("Fullscreen [F11]", persistent_.fullscreen, "toggle_fullscreen");

    auto row_stepper = [&](const std::string& label, const std::string& val, const std::string& down, const std::string& up) {
        draw_text(label, px + 36.0f, y + 22.0f, FontStyle::Sans, 16, kTextMain);
        draw_button(px + pw - 190.0f, y, 38.0f, 34.0f, "-", down, FontStyle::Sans, 18);
        draw_text_centered(val, px + pw - 113.0f, y + 22.0f, FontStyle::Sans, 15, kAmber);
        draw_button(px + pw - 74.0f, y, 38.0f, 34.0f, "+", up, FontStyle::Sans, 18);
        y += 50.0f;
    };
    std::string spd = (persistent_.text_cps <= 0.1f) ? "INSTANT" : (std::to_string(static_cast<int>(persistent_.text_cps)) + " c/s");
    row_stepper("Text Speed", spd, "speed_down", "speed_up");
    row_stepper("Voice Volume", std::to_string(static_cast<int>(std::round(persistent_.voice_vol * 100.0f))) + "%", "voice_down", "voice_up");
    row_stepper("Ambience Volume", std::to_string(static_cast<int>(std::round(persistent_.ambient_vol * 100.0f))) + "%", "amb_down", "amb_up");
}

void GameApp::render_endings_gallery() {
    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());
    renderer_.draw_rect(0, 0, vw, vh, {0.02f, 0.03f, 0.05f, 0.78f});
    float pw = 520.0f, ph = 320.0f;
    float px = vw * 0.5f - pw * 0.5f, py = vh * 0.5f - ph * 0.5f;
    renderer_.draw_rect_border(px, py, pw, ph, kBgDark, kBorder, 12.0f, 1.5f);
    draw_text("ENDINGS  /  結末 (" + std::to_string(persistent_.unlocked_endings.size()) + "/3)", px + 32.0f, py + 44.0f, FontStyle::Sans, 22, kAmber);
    draw_button(px + pw - 110.0f, py + 18.0f, 84.0f, 34.0f, "CLOSE", "close_overlay", FontStyle::Sans, 14);

    struct EItem { const char* id; const char* jp; const char* en; };
    EItem items[] = {
        {"false_bearing", "偽りの方位", "False Bearing (Bad Ending)"},
        {"buried_log", "葬られた記録", "Buried Log (Compromise Ending)"},
        {"fourth_signal", "第四の信号", "The Fourth Signal (True Ending)"},
    };
    float y = py + 104.0f;
    for (const auto& it : items) {
        bool u = persistent_.unlocked_endings.count(it.id) > 0;
        renderer_.draw_rect_border(px + 32.0f, y, pw - 64.0f, 52.0f, kPanel, u ? kBorderAmber : kBorder, 8.0f, 1.2f);
        draw_text(u ? (std::string(it.jp) + "  •  " + it.en) : "???  —  Locked", px + 52.0f, y + 32.0f, FontStyle::Serif, 17, u ? kTextMain : kTextDim);
        y += 66.0f;
    }
}

void GameApp::render_pause() {
    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());
    renderer_.draw_rect(0, 0, vw, vh, {0.02f, 0.03f, 0.05f, 0.72f});
    float pw = 340.0f, ph = 370.0f;
    float px = vw * 0.5f - pw * 0.5f, py = vh * 0.5f - ph * 0.5f;
    renderer_.draw_rect_border(px, py, pw, ph, kBgDark, kBorderAmber, 12.0f, 1.5f);
    draw_text_centered("PAUSED", vw * 0.5f, py + 44.0f, FontStyle::Sans, 22, kAmber);

    float bx = px + 40.0f, bw = pw - 80.0f, y = py + 76.0f;
    draw_button(bx, y, bw, 42.0f, "RESUME", "close_overlay", FontStyle::Sans, 15, true); y += 54.0f;
    draw_button(bx, y, bw, 42.0f, "SAVE GAME", "open_save", FontStyle::Sans, 15); y += 54.0f;
    draw_button(bx, y, bw, 42.0f, "LOAD GAME", "open_load", FontStyle::Sans, 15); y += 54.0f;
    draw_button(bx, y, bw, 42.0f, "SETTINGS", "open_settings", FontStyle::Sans, 15); y += 54.0f;
    draw_button(bx, y, bw, 42.0f, "TITLE SCREEN", "to_title", FontStyle::Sans, 15);
}

void GameApp::render_ending() {
    float vw = static_cast<float>(renderer_.width());
    float vh = static_cast<float>(renderer_.height());
    renderer_.draw_rect(0, 0, vw, vh, {0.03f, 0.04f, 0.07f, 0.62f});

    draw_text_centered("ENDING", vw * 0.5f, vh * 0.34f, FontStyle::Sans, 16, kAmber);
    draw_text_centered(ending_jp_, vw * 0.5f, vh * 0.44f, FontStyle::Serif, 52, kTextMain);
    draw_text_centered(ending_en_, vw * 0.5f, vh * 0.51f, FontStyle::Sans, 22, kTextDim);
    draw_text_centered("Unlocked " + std::to_string(persistent_.unlocked_endings.size()) + " / 3 endings",
                       vw * 0.5f, vh * 0.57f, FontStyle::Sans, 15, kAmber);
    draw_button(vw * 0.5f - 120.0f, vh * 0.64f, 240.0f, 46.0f, "RETURN TO TITLE", "to_title", FontStyle::Sans, 15, true);
}

} // namespace vn
