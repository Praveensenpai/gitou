#pragma once

#include "audio.hpp"
#include "renderer.hpp"
#include "text_renderer.hpp"
#include "vn_script.hpp"
#include "vn_state.hpp"

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

struct SDL_Window;

namespace vn {

enum class AppMode {
    Title,
    Playing,
    Ending,
};

enum class Overlay {
    None,
    Backlog,
    Save,
    Load,
    Settings,
    Endings,
    Pause,
};

struct HitButton {
    float x, y, w, h;
    std::string action;
    std::string anim_id;
};

struct ButtonAnim {
    float hover = 0.0f;
    float press = 0.0f;
    float shimmer = -0.35f;
    float active = 0.0f;
    float flash = 0.0f;
};

struct Ripple {
    float x = 0.0f;
    float y = 0.0f;
    float age = 0.0f;
    float max_age = 0.42f;
    float max_r = 96.0f;
    Color color = {0.95f, 0.72f, 0.38f, 0.55f};
};

class GameApp {
public:
    GameApp(const std::string& base_dir);
    ~GameApp();

    bool init(bool headless_audio, std::string& err_out);
    void set_window(SDL_Window* win) { window_ = win; }

    void on_resize(int w, int h);
    void on_mouse_move(float x, float y);
    void on_mouse_down(float x, float y, int button);
    void on_mouse_up(float x, float y, int button);
    void on_wheel(float y);
    void on_key_down(int sdl_key, bool ctrl_held);

    void update(float dt);
    void render();

    bool should_quit() const { return quit_; }
    bool is_hovering_clickable() const { return !hovered_id_.empty(); }

    // Helpers used by smoke-test mode
    void start_new_game();
    void jump_to_node_id(const std::string& id);
    void set_overlay(Overlay ov);
    void set_en_subs(bool on);
    void reveal_all_text();
    void advance_line();
    void trigger_ripple_at(float x, float y);

private:
    float ui_scale() const;
    ButtonAnim& get_anim(const std::string& id);
    void spawn_ripple(float x, float y, float max_r, Color col);
    void emit_text(const std::string& text, float x, float y, FontStyle style, int px, Color col,
                   bool shadow = true, float tracking = 0.0f);
    void emit_text_centered(const std::string& text, float cx, float y, FontStyle style, int px, Color col,
                            bool shadow = true, float tracking = 0.0f);

    void enter_current_node();
    void step_until_interactive();
    void choose_option(int visible_idx);
    void play_voice_file(const std::string& rel_path);
    void sync_audio_volumes();
    void refresh_wrapped_text();
    void apply_fullscreen();
    void handle_action(const std::string& action, float click_x, float click_y);
    void start_update_check();
    void move_focus(int delta);
    void activate_focused();
    bool adjust_settings_row(int dir);

    void render_title();
    void render_playing();
    void render_ending();
    void render_hud();
    void render_dialogue_box();
    void render_choices();
    void render_backlog();
    void render_save_load(bool is_save);
    void render_settings();
    void render_endings_gallery();
    void render_pause();
    void render_ripples();

    void draw_title_item(float x, float y, float w, float h, const std::string& label,
                         const std::string& action, const std::string& id, bool primary = false);
    void draw_glass_button(float x, float y, float w, float h, const std::string& label,
                           const std::string& action, const std::string& id,
                           FontStyle style, int font_px, bool accent = false, bool active = false);
    void draw_toggle_switch(float x, float y, float w, float h, bool on,
                            const std::string& action, const std::string& id);

    int scene_mode_index() const;
    std::vector<ChoiceOption> visible_choices() const;
    bool is_hit(float x, float y, float w, float h) const;

    std::string base_dir_;
    SDL_Window* window_ = nullptr;

    Script script_;
    GameState state_;
    PersistentData persistent_;
    Storage storage_;
    Renderer renderer_;
    TextRenderer text_;
    AudioEngine audio_;

    AppMode mode_ = AppMode::Title;
    Overlay overlay_ = Overlay::None;
    bool quit_ = false;

    float time_sec_ = 0.0f;
    float mouse_x_ = -100.0f;
    float mouse_y_ = -100.0f;
    float parallax_x_ = 0.0f;
    float parallax_y_ = 0.0f;
    bool mouse_down_ = false;
    std::string hovered_id_;
    std::string prev_hovered_id_;
    std::string pressed_id_;
    std::string kb_focus_id_;
    bool kb_active_ = false;

    std::unordered_map<std::string, ButtonAnim> anims_;
    std::vector<Ripple> ripples_;

    float overlay_anim_ = 0.0f;
    float choice_anim_ = 0.0f;
    float dialogue_anim_ = 0.0f;
    float last_dt_ = 0.016f;

    std::string prev_bg_ = "title";
    float bg_mix_ = 1.0f;
    float shake_timer_ = 0.0f;
    float flash_alpha_ = 0.0f;
    float toast_timer_ = 0.0f;
    std::string toast_text_;

    bool auto_mode_ = false;
    bool skip_mode_ = false;
    float skip_timer_ = 0.0f;
    float auto_wait_ = 0.0f;
    float backlog_scroll_ = 0.0f;

    std::string active_speaker_;
    std::string active_line_id_;
    std::string active_voice_rel_;
    std::vector<WrappedLine> wrapped_en_;
    std::vector<WrappedLine> wrapped_jp_;
    int total_en_cps_ = 0;
    int total_jp_cps_ = 0;
    float reveal_en_ = 0.0f;
    float reveal_jp_ = 0.0f;
    bool line_revealed_ = false;

    std::string ending_id_;
    std::string ending_jp_;
    std::string ending_en_;

    std::vector<HitButton> buttons_;
    std::vector<TextQuad> quad_scratch_;
    bool audio_ok_ = false;

    std::mutex update_mtx_;
    std::thread update_thread_;
    std::atomic<bool> update_checking_{false};
    bool update_available_ = false;
    std::string update_status_;
    std::string update_url_ = "https://github.com/Praveensenpai/gitou/releases/latest";
};

} // namespace vn
