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


} // namespace vn
