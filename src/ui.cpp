#include "ui.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <sstream>
#include <tuple>

#ifndef GITOU_VERSION
#define GITOU_VERSION "0.1.4"
#endif

#ifdef _WIN32
#define gitou_popen _popen
#define gitou_pclose _pclose
#else
#define gitou_popen popen
#define gitou_pclose pclose
#endif

namespace fs = std::filesystem;

namespace vn {

namespace {

constexpr Color kTextMain = {0.96f, 0.94f, 0.90f, 1.0f};
constexpr Color kTextMuted = {0.72f, 0.77f, 0.82f, 0.92f};
constexpr Color kAmber = {0.95f, 0.72f, 0.36f, 1.0f};
constexpr Color kTeal = {0.42f, 0.82f, 0.78f, 1.0f};
constexpr Color kCoral = {0.92f, 0.45f, 0.45f, 1.0f};
constexpr Color kHairline = {0.58f, 0.68f, 0.76f, 0.22f};

float lerp_f(float a, float b, float t) { return a + (b - a) * t; }

Color lerp_col(Color a, Color b, float t) {
    return {
        lerp_f(a.r, b.r, t),
        lerp_f(a.g, b.g, t),
        lerp_f(a.b, b.b, t),
        lerp_f(a.a, b.a, t),
    };
}

float ease_out_cubic(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    float inv = 1.0f - t;
    return 1.0f - inv * inv * inv;
}

float ease_out_back(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    const float c1 = 1.45f;
    const float c3 = c1 + 1.0f;
    float p = t - 1.0f;
    return 1.0f + c3 * p * p * p + c1 * p * p;
}

int count_wrapped_cps(const std::vector<WrappedLine>& lines) {
    int total = 0;
    for (const auto& l : lines) {
        total += static_cast<int>(l.codepoints.size());
    }
    return total;
}

std::tuple<int, int, int> parse_semver(const std::string& raw) {
    std::string s = raw;
    if (!s.empty() && (s[0] == 'v' || s[0] == 'V')) s = s.substr(1);
    int a = 0, b = 0, c = 0;
    char dot1 = 0, dot2 = 0;
    std::istringstream iss(s);
    iss >> a;
    if (iss >> dot1 && dot1 == '.') iss >> b;
    if (iss >> dot2 && dot2 == '.') iss >> c;
    return {a, b, c};
}

std::string extract_tag_name(const std::string& json) {
    std::size_t pos = json.find("\"tag_name\"");
    if (pos == std::string::npos) return {};
    pos = json.find(':', pos);
    if (pos == std::string::npos) return {};
    pos = json.find('"', pos + 1);
    if (pos == std::string::npos) return {};
    std::size_t end = json.find('"', pos + 1);
    if (end == std::string::npos) return {};
    return json.substr(pos + 1, end - pos - 1);
}

} // namespace

GameApp::GameApp(const std::string& base_dir) : base_dir_(base_dir) {}

GameApp::~GameApp() {
    if (update_thread_.joinable()) {
        update_thread_.join();
    }
}

void GameApp::start_update_check() {
    if (update_checking_.load()) return;
    if (update_thread_.joinable()) update_thread_.join();
    {
        std::lock_guard<std::mutex> lock(update_mtx_);
        update_available_ = false;
        update_status_ = "Checking...";
    }
    update_checking_.store(true);
    update_thread_ = std::thread([this]() {
        const char* cmd =
#ifdef _WIN32
            "curl.exe -fsSL --max-time 8 -H \"User-Agent: gitou\" https://api.github.com/repos/Praveensenpai/gitou/releases/latest 2>NUL";
#else
            "curl -fsSL --max-time 8 -H \"User-Agent: gitou\" https://api.github.com/repos/Praveensenpai/gitou/releases/latest 2>/dev/null";
#endif
        std::string out;
        FILE* pipe = gitou_popen(cmd, "r");
        if (pipe) {
            char buf[512];
            while (std::fgets(buf, sizeof(buf), pipe) != nullptr) {
                out += buf;
                if (out.size() > 65536) break;
            }
            gitou_pclose(pipe);
        }
        std::string tag = extract_tag_name(out);
        std::lock_guard<std::mutex> lock(update_mtx_);
        if (tag.empty()) {
            update_available_ = false;
            update_status_ = "Check failed (offline?)";
        } else if (parse_semver(tag) > parse_semver(GITOU_VERSION)) {
            update_available_ = true;
            update_status_ = "New: " + tag;
            update_url_ = "https://github.com/Praveensenpai/gitou/releases/tag/" + tag;
        } else {
            update_available_ = false;
            update_status_ = "Up to date (v" + std::string(GITOU_VERSION) + ")";
        }
        update_checking_.store(false);
    });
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

void GameApp::move_focus(int delta) {
    if (buttons_.empty()) return;
    // Exclude top-right HUD dock from modal/choice cycling when in choice mode
    std::vector<std::size_t> nav;
    nav.reserve(buttons_.size());
    bool skip_hud = (mode_ == AppMode::Playing && overlay_ == Overlay::None);
    for (std::size_t i = 0; i < buttons_.size(); ++i) {
        if (skip_hud && buttons_[i].anim_id.rfind("hud_", 0) == 0) continue;
        if (skip_hud && buttons_[i].anim_id == "dlg_replay") continue;
        nav.push_back(i);
    }
    if (nav.empty()) return;
    int cur_pos = -1;
    for (std::size_t k = 0; k < nav.size(); ++k) {
        if (buttons_[nav[k]].anim_id == kb_focus_id_) {
            cur_pos = static_cast<int>(k);
            break;
        }
    }
    int n = static_cast<int>(nav.size());
    int next_pos = (cur_pos < 0) ? (delta >= 0 ? 0 : n - 1) : ((cur_pos + delta) % n + n) % n;
    kb_active_ = true;
    kb_focus_id_ = buttons_[nav[static_cast<std::size_t>(next_pos)]].anim_id;
    get_anim(kb_focus_id_).shimmer = -0.25f;
}

void GameApp::activate_focused() {
    if (kb_focus_id_.empty()) return;
    for (const auto& b : buttons_) {
        if (b.anim_id == kb_focus_id_) {
            float cx = b.x + b.w * 0.5f;
            float cy = b.y + b.h * 0.5f;
            get_anim(b.anim_id).flash = 1.0f;
            spawn_ripple(cx, cy, std::max(b.w, b.h) * 0.9f, {0.96f, 0.74f, 0.38f, 0.50f});
            handle_action(b.action, cx, cy);
            return;
        }
    }
}

bool GameApp::adjust_settings_row(int dir) {
    if (overlay_ != Overlay::Settings) return false;
    std::string id = kb_focus_id_;
    if (id == "sw_en") { handle_action("toggle_en", 0, 0); return true; }
    if (id == "sw_jp") { handle_action("toggle_jp", 0, 0); return true; }
    if (id == "sw_rom") { handle_action("toggle_romaji", 0, 0); return true; }
    if (id == "sw_fs") { handle_action("toggle_fullscreen", 0, 0); return true; }
    if (id == "sp_d" || id == "sp_u") { handle_action(dir < 0 ? "speed_down" : "speed_up", 0, 0); return true; }
    if (id == "vv_d" || id == "vv_u") { handle_action(dir < 0 ? "voice_down" : "voice_up", 0, 0); return true; }
    if (id == "av_d" || id == "av_u") { handle_action(dir < 0 ? "amb_down" : "amb_up", 0, 0); return true; }
    return false;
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
        if (overlay_ != Overlay::None) set_overlay(Overlay::None);
        else if (mode_ == AppMode::Playing) set_overlay(Overlay::Pause);
        else if (mode_ == AppMode::Title) quit_ = true;
        return;
    }

    // Backlog scrolling with Up / Down / PageUp / PageDown
    if (overlay_ == Overlay::Backlog) {
        if (sdl_key == SDLK_UP || sdl_key == SDLK_W) {
            backlog_scroll_ = std::max(0.0f, backlog_scroll_ + 64.0f * ui_scale());
            return;
        }
        if (sdl_key == SDLK_DOWN || sdl_key == SDLK_S) {
            backlog_scroll_ = std::max(0.0f, backlog_scroll_ - 64.0f * ui_scale());
            return;
        }
        if (sdl_key == SDLK_PAGEUP) {
            backlog_scroll_ = std::max(0.0f, backlog_scroll_ + 260.0f * ui_scale());
            return;
        }
        if (sdl_key == SDLK_PAGEDOWN) {
            backlog_scroll_ = std::max(0.0f, backlog_scroll_ - 260.0f * ui_scale());
            return;
        }
        if (sdl_key == SDLK_RETURN || sdl_key == SDLK_SPACE) {
            set_overlay(Overlay::None);
            return;
        }
        return;
    }

    // Title screen & any active modal overlay share arrow/tab/enter navigation
    if (mode_ == AppMode::Title || overlay_ != Overlay::None) {
        if (sdl_key == SDLK_UP || sdl_key == SDLK_W) { move_focus(-1); return; }
        if (sdl_key == SDLK_DOWN || sdl_key == SDLK_S || sdl_key == SDLK_TAB) { move_focus(1); return; }
        if (sdl_key == SDLK_LEFT) {
            if (!adjust_settings_row(-1)) move_focus(-1);
            return;
        }
        if (sdl_key == SDLK_RIGHT) {
            if (!adjust_settings_row(1)) move_focus(1);
            return;
        }
        if (sdl_key == SDLK_RETURN || sdl_key == SDLK_SPACE) {
            if (kb_active_ && !kb_focus_id_.empty()) {
                activate_focused();
            } else if (mode_ == AppMode::Title && overlay_ == Overlay::None) {
                start_new_game();
            }
            return;
        }
        return;
    }

    if (mode_ == AppMode::Ending) {
        if (sdl_key == SDLK_RETURN || sdl_key == SDLK_SPACE) {
            mode_ = AppMode::Title;
            overlay_ = Overlay::None;
            kb_focus_id_.clear();
            if (audio_ok_) audio_.set_ambient("title");
        }
        return;
    }

    if (sdl_key == SDLK_U) {
        handle_action("cycle_lang", 0, 0);
        return;
    }
    if (sdl_key == SDLK_R) {
        play_voice_file(active_voice_rel_);
        return;
    }
    if (sdl_key == SDLK_L) {
        set_overlay(Overlay::Backlog);
        backlog_scroll_ = 0.0f;
        return;
    }
    if (sdl_key == SDLK_S && !ctrl_held) {
        const auto& cur_check = script_.node(static_cast<std::size_t>(state_.node_index));
        if (cur_check.kind == NodeKind::Choice) {
            move_focus(1);
        } else {
            set_overlay(Overlay::Save);
        }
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
            set_overlay(Overlay::None);
            if (audio_ok_) audio_.set_ambient(state_.current_ambient);
            enter_current_node();
            toast_text_ = "Quick loaded";
            toast_timer_ = 1.5f;
        }
        return;
    }
    if (sdl_key == SDLK_A) {
        auto_mode_ = !auto_mode_;
        if (auto_mode_) skip_mode_ = false;
        toast_text_ = auto_mode_ ? "Auto-advance: ON" : "Auto-advance: OFF";
        toast_timer_ = 1.3f;
        return;
    }
    if (sdl_key == SDLK_LCTRL || sdl_key == SDLK_RCTRL) {
        skip_mode_ = !skip_mode_;
        if (skip_mode_) auto_mode_ = false;
        return;
    }

    const auto& cur = script_.node(static_cast<std::size_t>(state_.node_index));
    if (cur.kind == NodeKind::Choice) {
        if (sdl_key == SDLK_UP || sdl_key == SDLK_W) { move_focus(-1); return; }
        if (sdl_key == SDLK_DOWN || sdl_key == SDLK_TAB) { move_focus(1); return; }
        if (sdl_key == SDLK_RETURN || sdl_key == SDLK_SPACE) {
            if (kb_active_ && !kb_focus_id_.empty()) activate_focused();
            else choose_option(0);
            return;
        }
        if (sdl_key >= static_cast<int>(SDLK_1) && sdl_key <= static_cast<int>(SDLK_4)) {
            choose_option(sdl_key - static_cast<int>(SDLK_1));
        }
        return;
    }
    if (sdl_key == SDLK_UP) {
        set_overlay(Overlay::Backlog);
        backlog_scroll_ = 0.0f;
        return;
    }
    if (sdl_key == SDLK_SPACE || sdl_key == SDLK_RETURN || sdl_key == SDLK_DOWN) {
        auto_mode_ = false;
        advance_line();
    }
}

void GameApp::handle_action(const std::string& action, float click_x, float click_y) {
    (void)click_x;
    (void)click_y;
    if (audio_ok_ && action != "noop") audio_.play_sfx("select");

    if (action == "new_game") start_new_game();
    else if (action == "continue") {
        bool q = false;
        int idx = storage_.latest_slot_index(q);
        if (idx >= 0 && storage_.load_slot(idx, state_, script_, q)) {
            mode_ = AppMode::Playing;
            overlay_ = Overlay::None;
            if (audio_ok_) audio_.set_ambient(state_.current_ambient);
            enter_current_node();
        }
    } else if (action == "open_load") set_overlay(Overlay::Load);
    else if (action == "open_save") set_overlay(Overlay::Save);
    else if (action == "open_backlog") { set_overlay(Overlay::Backlog); backlog_scroll_ = 0.0f; }
    else if (action == "open_settings") set_overlay(Overlay::Settings);
    else if (action == "open_endings") set_overlay(Overlay::Endings);
    else if (action == "open_pause") set_overlay(Overlay::Pause);
    else if (action == "close_overlay") set_overlay(Overlay::None);
    else if (action == "to_title") {
        mode_ = AppMode::Title;
        overlay_ = Overlay::None;
        audio_.stop_voice();
        if (audio_ok_) audio_.set_ambient("title");
    } else if (action == "quit") quit_ = true;
    else if (action == "toggle_en") set_en_subs(!persistent_.show_en_subs);
    else if (action == "cycle_lang") {
        if (persistent_.show_jp_text && persistent_.show_en_subs) {
            persistent_.show_jp_text = true;
            persistent_.show_en_subs = false;
            toast_text_ = "Subtitles: Japanese only";
        } else if (persistent_.show_jp_text && !persistent_.show_en_subs) {
            persistent_.show_jp_text = false;
            persistent_.show_en_subs = true;
            toast_text_ = "Subtitles: English only";
        } else {
            persistent_.show_jp_text = true;
            persistent_.show_en_subs = true;
            toast_text_ = "Subtitles: JP + EN";
        }
        toast_timer_ = 1.3f;
        storage_.save_persistent(persistent_);
        refresh_wrapped_text();
    }
    else if (action == "toggle_jp") {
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
    } else if (action == "replay_voice") play_voice_file(active_voice_rel_);
    else if (action == "speed_down") {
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
    } else if (action == "check_update") {
        bool open_dl = false;
        std::string url;
        {
            std::lock_guard<std::mutex> lock(update_mtx_);
            if (update_available_) {
                open_dl = true;
                url = update_url_;
            }
        }
        if (open_dl) {
            SDL_OpenURL(url.c_str());
        } else {
            start_update_check();
        }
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

} // namespace vn
