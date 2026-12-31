# CODEBASE.md: gitou Semantic Digest

> **Notice**: AI-optimized semantic index. Do not write narrative prose. Keep token density high.

## 1. System Topology & Data Flow
```text
Entrypoint ──> CLI/Parser ──> Domain Logic ──> Infra/IO
```

## 2. Global Constraints & Architecture Patterns
- **Primary Language**: C++ (CMake)
- **Architectural Paradigm**: Role-based (domain/, infra/, api/cli/, tui/)
- **Hard Constraints**: <400 lines/file, <60 lines/fn, zero production unwrap(), 0 warnings.
- **Target Distribution**: Linux x86_64 standalone binary

## 3. Module & Interface Skeleton

### `src/audio.cpp` (Role: general, Lines: 283)
- **Responsibility**: Core general logic in src/audio.cpp
- **Imports**: #include "audio.hpp", #include <SDL3/SDL.h>, #include <algorithm>, #include <cmath>, #include <cstdint>, #include <cstring>
- **Public Functions & Signatures**:
  ```text
  void SDLCALL audio_callback(void* userdata, SDL_AudioStream* stream, int additional_amount, int total_amount)
  float next_noise(uint32_t& s)
  AudioEngine::~AudioEngine()
  bool AudioEngine::init(std::string& err_out)
  void AudioEngine::shutdown()
  void AudioEngine::set_volumes(float voice, float ambient, float sfx, bool muted)
  void AudioEngine::set_ambient(const std::string& preset)
  bool AudioEngine::play_voice(const std::string& wav_path)
  void AudioEngine::stop_voice()
  bool AudioEngine::is_voice_playing() const
  float AudioEngine::voice_duration_sec() const
  void AudioEngine::play_sfx(const std::string& kind)
  void AudioEngine::mix_samples(float* out, int frames)
  } else if (ambient_target_ == "cellar")
  } else if (ambient_target_ == "watch_room")
  } else if (ambient_target_ == "silence")
  } else if (ambient_target_ == "title")
  } else if (it->kind == "select")
  } else if (it->kind == "reveal")
  } else if (it->kind == "latch")
  } else if (it->kind == "radio")
  } else if (it->kind == "flash")
  ```

### `src/audio.hpp` (Role: general, Lines: 71)
- **Responsibility**: Core general logic in src/audio.hpp
- **Imports**: #include <mutex>, #include <string>, #include <vector>
- **Types & Enums**:
  ```text
  class AudioEngine
  struct SfxVoice
  ```

### `src/gl_loader.cpp` (Role: general, Lines: 88)
- **Responsibility**: Core general logic in src/gl_loader.cpp
- **Imports**: #include "gl_loader.hpp", #include <SDL3/SDL_video.h>
- **Public Functions & Signatures**:
  ```text
  bool load_one(Fn& out, const char* name, std::string& err_out)
  bool load_gl_functions(std::string& err_out)
  ```

### `src/gl_loader.hpp` (Role: general, Lines: 75)
- **Responsibility**: Core general logic in src/gl_loader.hpp
- **Imports**: #include <SDL3/SDL_opengl.h>, #include <string>

### `src/main.cpp` (Role: general, Lines: 249)
- **Responsibility**: Core general logic in src/main.cpp
- **Imports**: #include "gl_loader.hpp", #include "ui.hpp", #include "vn_script.hpp", #include <SDL3/SDL.h>, #include <SDL3/SDL_main.h>, #include <algorithm>, #include <filesystem>, #include <fstream>, #include <iostream>, #include <string>, #include <vector>
- **Public Functions & Signatures**:
  ```text
  std::string find_base_dir(const char* argv0)
  void save_framebuffer_ppm(const std::string& path, int w, int h)
  void pump_frames(vn::GameApp& app, SDL_Window* win, int count)
  void get_dpi_scale(SDL_Window* win, int& pw, int& ph, float& sx, float& sy)
  int main(int argc, char** argv)
  } else if (ev.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || ev.type == SDL_EVENT_WINDOW_RESIZED)
  } else if (ev.type == SDL_EVENT_MOUSE_MOTION)
  } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
  } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP)
  } else if (ev.type == SDL_EVENT_MOUSE_WHEEL)
  } else if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat)
  ```

### `src/renderer.cpp` (Role: general, Lines: 339)
- **Responsibility**: Core general logic in src/renderer.cpp
- **Imports**: #include "renderer.hpp", #include "stb_image.h", #include "gl_loader.hpp", #include "renderer_shaders.hpp", #include <algorithm>, #include <cmath>, #include <vector>
- **Public Functions & Signatures**:
  ```text
  std::pair<float, float> aspect_fill_scale(const Texture2D* tex, int vw, int vh)
  Renderer::~Renderer()
  unsigned int Renderer::compile_program(const char* vs, const char* fs, std::string& err_out)
  auto compile = [&](GLenum type, const char* src) -> unsigned int
  bool Renderer::init(std::string& err_out)
  void Renderer::set_viewport(int w, int h)
  const Texture2D* Renderer::load_texture(const std::string& path)
  void Renderer::clear(Color c)
  void Renderer::draw_panel(float x, float y, float w, float h, const PanelStyle& st)
  void Renderer::draw_rect(float x, float y, float w, float h, Color fill, float radius)
  void Renderer::draw_rect_grad_h(float x, float y, float w, float h, Color left, Color right, float radius)
  void Renderer::draw_rect_border(float x, float y, float w, float h, Color fill, Color border, float radius, float bor...
  void Renderer::draw_text_quads(unsigned int atlas_tex, const std::vector<TextQuad>& quads, Color color)
  verts.insert(verts.end(),
  ```

### `src/renderer.hpp` (Role: general, Lines: 91)
- **Responsibility**: Core general logic in src/renderer.hpp
- **Imports**: #include "text_renderer.hpp", #include <string>, #include <unordered_map>, #include <vector>
- **Types & Enums**:
  ```text
  struct Color
  struct PanelStyle
  struct Texture2D
  class Renderer
  ```

### `src/renderer_shaders.hpp` (Role: general, Lines: 274)
- **Responsibility**: Core general logic in src/renderer_shaders.hpp
- **Public Functions & Signatures**:
  ```text
  void main()
  float hash21(vec2 p)
  float rainLayer(vec2 uv, float t, float scale, float speed, float angle)
  void main()
  void main()
  void main()
  float roundedBoxSdf(vec2 p, vec2 b, float r)
  void main()
  void main()
  void main()
  ```

### `src/text_renderer.cpp` (Role: general, Lines: 317)
- **Responsibility**: Core general logic in src/text_renderer.cpp
- **Imports**: #include "text_renderer.hpp", #include <ft2build.h>, #include FT_FREETYPE_H, #include "gl_loader.hpp", #include <algorithm>, #include <cmath>, #include <cstring>
- **Public Functions & Signatures**:
  ```text
  bool is_cjk(uint32_t cp)
  bool is_no_line_start(uint32_t cp)
  TextRenderer::~TextRenderer()
  std::vector<uint32_t> TextRenderer::decode_utf8(const std::string& text)
  } else if ((c & 0xE0) == 0xC0 && i + 1 < text.size())
  } else if ((c & 0xF0) == 0xE0 && i + 2 < text.size())
  } else if ((c & 0xF8) == 0xF0 && i + 3 < text.size())
  uint64_t TextRenderer::make_key(uint32_t cp, FontStyle style, int pixel_size) const
  const GlyphInfo& TextRenderer::get_glyph(uint32_t cp, FontStyle style, int pixel_size)
  float TextRenderer::measure_width(const std::string& text, FontStyle style, int pixel_size, float tracking)
  std::vector<WrappedLine> TextRenderer::wrap_text(const std::string& text, FontStyle style, int pixel_size, float max_...
  auto flush_line = [&]()
  auto push_word = [&]()
  } else if (cp == ' ')
  ```

### `src/text_renderer.hpp` (Role: general, Lines: 95)
- **Responsibility**: Core general logic in src/text_renderer.hpp
- **Imports**: #include <cstdint>, #include <string>, #include <unordered_map>, #include <vector>
- **Types & Enums**:
  ```text
  struct GlyphInfo
  struct TextQuad
  struct WrappedLine
  enum class FontStyle
  class TextRenderer
  ```

### `src/ui.hpp` (Role: tui, Lines: 211)
- **Responsibility**: Core tui logic in src/ui.hpp
- **Imports**: #include "audio.hpp", #include "renderer.hpp", #include "text_renderer.hpp", #include "vn_script.hpp", #include "vn_state.hpp", #include <atomic>, #include <mutex>, #include <string>, #include <thread>, #include <unordered_map>, #include <vector>
- **Types & Enums**:
  ```text
  enum class AppMode
  enum class Overlay
  struct HitButton
  struct ButtonAnim
  struct Ripple
  class GameApp
  ```

### `src/ui_core.cpp` (Role: tui, Lines: 383)
- **Responsibility**: Core tui logic in src/ui_core.cpp
- **Imports**: #include "ui.hpp", #include "ui_internal.hpp", #include <SDL3/SDL.h>, #include <algorithm>, #include <cmath>, #include <cstdio>, #include <filesystem>, #include <sstream>, #include <tuple>
- **Public Functions & Signatures**:
  ```text
  int count_wrapped_cps(const std::vector<WrappedLine>& lines)
  GameApp::~GameApp()
  float GameApp::ui_scale() const
  ButtonAnim& GameApp::get_anim(const std::string& id)
  void GameApp::spawn_ripple(float x, float y, float max_r, Color col)
  void GameApp::trigger_ripple_at(float x, float y)
  bool GameApp::init(bool headless_audio, std::string& err_out)
  auto pick_font = [&](const std::vector<std::string>& candidates) -> std::string
  void GameApp::on_resize(int w, int h)
  void GameApp::on_mouse_move(float x, float y)
  void GameApp::set_overlay(Overlay ov)
  void GameApp::sync_audio_volumes()
  void GameApp::apply_fullscreen()
  void GameApp::set_en_subs(bool on)
  void GameApp::start_new_game()
  void GameApp::jump_to_node_id(const std::string& id)
  void GameApp::reveal_all_text()
  void GameApp::advance_line()
  void GameApp::play_voice_file(const std::string& rel_path)
  void GameApp::step_until_interactive()
  } else if (n.kind == NodeKind::Bg)
  } else if (n.kind == NodeKind::Ambient)
  } else if (n.kind == NodeKind::Sfx)
  } else if (n.kind == NodeKind::CharShow)
  } else if (n.kind == NodeKind::CharHide)
  } else if (n.kind == NodeKind::Shake)
  } else if (n.kind == NodeKind::Flash)
  } else if (n.kind == NodeKind::Filter)
  } else if (v == "true" || v == "false")
  } else if (n.kind == NodeKind::Goto)
  } else if (n.kind == NodeKind::JumpIf)
  } else if (n.kind == NodeKind::Ending)
  void GameApp::enter_current_node()
  void GameApp::refresh_wrapped_text()
  state_.node_index >= static_cast<int>(script_.nodes().size()))
  std::vector<ChoiceOption> GameApp::visible_choices() const
  void GameApp::choose_option(int visible_idx)
  ```

### `src/ui_input.cpp` (Role: tui, Lines: 357)
- **Responsibility**: Core tui logic in src/ui_input.cpp
- **Imports**: #include "ui.hpp", #include "ui_internal.hpp", #include <SDL3/SDL.h>, #include <algorithm>, #include <cmath>, #include <cstdio>, #include <filesystem>, #include <sstream>, #include <tuple>
- **Public Functions & Signatures**:
  ```text
  void GameApp::move_focus(int delta)
  void GameApp::activate_focused()
  bool GameApp::adjust_settings_row(int dir)
  void GameApp::on_key_down(int sdl_key, bool ctrl_held)
  } else if (mode_ == AppMode::Title && overlay_ == Overlay::None)
  void GameApp::handle_action(const std::string& action, float click_x, float click_y)
  } else if (persistent_.show_jp_text && !persistent_.show_en_subs)
  } else if (action == "toggle_romaji")
  } else if (action == "toggle_auto")
  } else if (action == "toggle_skip")
  } else if (action == "toggle_mute")
  } else if (action == "toggle_fullscreen")
  } else if (action == "speed_up")
  } else if (action == "voice_down")
  } else if (action == "voice_up")
  } else if (action == "amb_down")
  } else if (action == "amb_up")
  } else if (action == "check_update")
  } else if (action.rfind("choice:", 0) == 0)
  } else if (action.rfind("save:", 0) == 0)
  } else if (action.rfind("load:", 0) == 0)
  } else if (action.rfind("log_play:", 0) == 0)
  ```

### `src/ui_internal.hpp` (Role: tui, Lines: 56)
- **Responsibility**: Core tui logic in src/ui_internal.hpp
- **Imports**: #include "ui.hpp", #include <string>, #include <tuple>, #include <vector>
- **Public Functions & Signatures**:
  ```text
  inline Color lerp_col(Color a, Color b, float t)
  inline float ease_out_cubic(float t)
  inline float ease_out_back(float t)
  ```

### `src/ui_overlays.cpp` (Role: tui, Lines: 366)
- **Responsibility**: Core tui logic in src/ui_overlays.cpp
- **Imports**: #include "ui.hpp", #include "ui_internal.hpp", #include <SDL3/SDL.h>, #include <algorithm>, #include <cmath>, #include <cstdio>, #include <filesystem>, #include <sstream>, #include <tuple>
- **Public Functions & Signatures**:
  ```text
  void GameApp::render_backlog()
  void GameApp::render_save_load(bool is_save)
  void GameApp::render_settings()
  auto row_toggle = [&](const std::string& label, bool on, const std::string& act, const std::string& id)
  void GameApp::render_endings_gallery()
  void GameApp::render_pause()
  void GameApp::render_ending()
  void GameApp::render_choices()
  ```

### `src/ui_screens.cpp` (Role: tui, Lines: 341)
- **Responsibility**: Core tui logic in src/ui_screens.cpp
- **Imports**: #include "ui.hpp", #include "ui_internal.hpp", #include <SDL3/SDL.h>, #include <algorithm>, #include <cmath>, #include <cstdio>, #include <filesystem>, #include <sstream>, #include <tuple>
- **Public Functions & Signatures**:
  ```text
  void GameApp::render()
  void GameApp::render_title()
  void GameApp::render_playing()
  void GameApp::render_hud()
  void GameApp::render_dialogue_box()
  } else if (show_en)
  } else if (show_jp)
  ```

### `src/ui_update.cpp` (Role: tui, Lines: 90)
- **Responsibility**: Core tui logic in src/ui_update.cpp
- **Imports**: #include "ui.hpp", #include "ui_internal.hpp", #include <SDL3/SDL.h>, #include <algorithm>, #include <cmath>, #include <cstdio>, #include <filesystem>, #include <sstream>, #include <tuple>
- **Public Functions & Signatures**:
  ```text
  std::tuple<int, int, int> parse_semver(const std::string& raw)
  std::string extract_tag_name(const std::string& json)
  void GameApp::start_update_check()
  update_thread_ = std::thread([this]()
  } else if (parse_semver(tag) > parse_semver(GITOU_VERSION))
  ```

### `src/ui_widgets.cpp` (Role: tui, Lines: 339)
- **Responsibility**: Core tui logic in src/ui_widgets.cpp
- **Imports**: #include "ui.hpp", #include "ui_internal.hpp", #include <SDL3/SDL.h>, #include <algorithm>, #include <cmath>, #include <cstdio>, #include <filesystem>, #include <sstream>, #include <tuple>
- **Public Functions & Signatures**:
  ```text
  void GameApp::update(float dt)
  } else if (auto_mode_)
  int GameApp::scene_mode_index() const
  bool GameApp::is_hit(float x, float y, float w, float h) const
  void GameApp::render_ripples()
  void GameApp::on_wheel(float y)
  } else if (mode_ == AppMode::Playing && overlay_ == Overlay::None && y > 0.2f)
  void GameApp::on_mouse_down(float x, float y, int button)
  void GameApp::on_mouse_up(float x, float y, int button)
  ```

### `src/vn_script.cpp` (Role: general, Lines: 325)
- **Responsibility**: Core general logic in src/vn_script.cpp
- **Imports**: #include "vn_script.hpp", #include "vn_script_internal.hpp", #include <algorithm>, #include <cctype>, #include <fstream>, #include <sstream>
- **Public Functions & Signatures**:
  ```text
  ChoiceOption parse_choice_option(const std::string& raw, std::string& err_out, int line_no)
  bool Script::eval_condition(const std::string& expr, const VarMap& vars)
  void Script::apply_effects(const std::vector<Effect>& effects, VarMap& vars)
  bool Script::load_from_file(const std::string& path, std::string& err_out)
  auto push_node = [&](ScriptNode n) -> bool
  } else if (cmd == "bg")
  } else if (cmd == "ambient")
  } else if (cmd == "sfx")
  } else if (cmd == "char")
  } else if (cmd == "hide")
  } else if (cmd == "shake")
  } else if (cmd == "flash")
  } else if (cmd == "filter")
  } else if (cmd == "set" || cmd == "add")
  } else if (cmd == "ending")
  } else if (parts.size() >= 1)
  ```

### `src/vn_script.hpp` (Role: general, Lines: 104)
- **Responsibility**: Core general logic in src/vn_script.hpp
- **Imports**: #include <string>, #include <unordered_map>, #include <variant>, #include <vector>
- **Types & Enums**:
  ```text
  enum class NodeKind
  struct Effect
  struct ChoiceOption
  struct ScriptNode
  struct CharacterDef
  struct CheckReport
  class Script
  ```

### `src/vn_script_check.cpp` (Role: general, Lines: 367)
- **Responsibility**: Core general logic in src/vn_script_check.cpp
- **Imports**: #include "vn_script.hpp", #include "vn_script_internal.hpp", #include <algorithm>, #include <cctype>, #include <filesystem>, #include <queue>, #include <set>, #include <sstream>
- **Types & Enums**:
  ```text
  struct State
  ```
- **Public Functions & Signatures**:
  ```text
  std::string trim(const std::string& s)
  std::vector<std::string> split(const std::string& s, char delim)
  std::string unquote(const std::string& raw)
  std::vector<Effect> parse_effects(const std::string& block)
  } else if (stmt.rfind("add ", 0) == 0)
  } else if (val == "false")
  } catch (...)
  int get_int(const VarMap& vars, const std::string& name)
  bool get_bool(const VarMap& vars, const std::string& name)
  bool eval_atom(const std::string& raw, const VarMap& vars)
  auto check_op = [&](const std::string& op, auto fn) -> std::pair<bool, bool>
  } catch (...)
  } else if (auto p2 = check_op("<=", [](int a, int b)
  } else if (auto p3 = check_op("==", [](int a, int b)
  } else if (auto p4 = check_op("!=", [](int a, int b)
  } else if (auto p5 = check_op(">", [](int a, int b)
  } else if (auto p6 = check_op("<", [](int a, int b)
  int count_words(const std::string& s)
  int count_utf8_codepoints(const std::string& s)
  std::string serialize_vars(const VarMap& vars)
  int Script::find_index(const std::string& id) const
  const CharacterDef* Script::find_character(const std::string& id) const
  std::string Script::display_scene_jp(const std::string& scene_id) const
  std::string Script::display_scene_en(const std::string& scene_id) const
  CheckReport Script::validate_and_check(const std::string& base_dir, bool strict_voices) const
  } else if (n.kind == NodeKind::Goto || n.kind == NodeKind::JumpIf)
  } else if (n.kind == NodeKind::Choice)
  } else if (n.kind == NodeKind::Bg)
  } else if (n.kind == NodeKind::CharShow)
  } else if (n.kind == NodeKind::Ending)
  auto enqueue = [&](int idx, const VarMap& vars)
  ```

### `src/vn_script_internal.hpp` (Role: general, Lines: 21)
- **Responsibility**: Core general logic in src/vn_script_internal.hpp
- **Imports**: #include "vn_script.hpp", #include <string>, #include <vector>

### `src/vn_state.cpp` (Role: general, Lines: 382)
- **Responsibility**: Core general logic in src/vn_state.cpp
- **Imports**: #include "vn_state.hpp", #include <chrono>, #include <cstdlib>, #include <ctime>, #include <filesystem>, #include <fstream>, #include <iomanip>, #include <sstream>
- **Public Functions & Signatures**:
  ```text
  std::string now_timestamp()
  std::string escape_field(const std::string& s)
  std::string unescape_field(const std::string& s)
  std::vector<std::string> split_tabs(const std::string& s)
  bool atomic_write(const fs::path& path, const std::string& content)
  void GameState::reset_for_new_game()
  void GameState::push_backlog(const BacklogEntry& entry)
  void GameState::set_char(const std::string& id, const std::string& slot, const std::string& expr)
  void GameState::hide_char(const std::string& id)
  Storage::Storage()
  std::string Storage::slot_path(int slot_id, bool is_quick) const
  void Storage::load_persistent(PersistentData& data) const
  } else if (line.rfind("END\t", 0) == 0)
  } else if (line.rfind("CFG\t", 0) == 0)
  void Storage::save_persistent(const PersistentData& data) const
  bool Storage::save_slot(int slot_id, const GameState& state, const Script& script, bool is_quick) const
  bool Storage::load_slot(int slot_id, GameState& state, const Script& script, bool is_quick) const
  } else if (line.rfind("SCENE\t", 0) == 0)
  } else if (line.rfind("VAR_B\t", 0) == 0)
  } else if (line.rfind("VAR_I\t", 0) == 0)
  } else if (line.rfind("CHAR\t", 0) == 0)
  } else if (line.rfind("LOG\t", 0) == 0)
  SaveMeta Storage::read_slot_meta(int slot_id, bool is_quick) const
  bool Storage::has_any_save() const
  int Storage::latest_slot_index(bool& is_quick) const
  ```

### `src/vn_state.hpp` (Role: general, Lines: 89)
- **Responsibility**: Core general logic in src/vn_state.hpp
- **Imports**: #include "vn_script.hpp", #include <string>, #include <unordered_map>, #include <unordered_set>, #include <vector>
- **Types & Enums**:
  ```text
  struct BacklogEntry
  struct ActiveChar
  struct PersistentData
  struct SaveMeta
  struct GameState
  class Storage
  ```

## 4. Execution Lifecycle Trace
1. **Startup**: Entrypoint parses CLI flags & dispatches command.
2. **Execution**: Core domain logic processes inputs and evaluates rules.
3. **Persistence / I/O**: Domain logic calls infra for disk/terminal I/O.
4. **Exit**: Graceful termination with standard exit codes.

## 5. Build, Test & Lint Gates (Not Runtime Verification)
```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build
ctest --test-dir build --output-on-failure
clang-tidy -p build src/**/*.cpp
# Gates only; verify changed behavior by running the app/binary/UI.
```
