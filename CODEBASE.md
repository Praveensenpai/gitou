# CODEBASE.md: gitou Semantic Digest

> **Notice**: AI-optimized semantic index. Do not write narrative prose. Keep token density high.

## 1. System Topology & Data Flow
```text
data/story.vn ──> vn_script (parse + BFS check)
              ──> GameApp (ui.cpp) ──> vn_state (save/load, seen_lines, backlog)
                                   ──> Renderer (OpenGL 3.3 GLSL shaders via gl_loader)
                                   ──> TextRenderer (FreeType2 Noto CJK JP atlas)
                                   ──> AudioEngine (SDL3 audio stream + WAV voice + procedural SFX/ambience)
```

## 2. Global Constraints & Architecture Patterns
- **Primary Language**: C++20 (CMake), Python asset tooling (`uv`)
- **System Dependencies**: `SDL3` (`3.4.22`), `OpenGL 3.3 Core`, `FreeType2`, `Noto Serif/Sans CJK JP` (bundled under `assets/fonts/` in Windows release)
- **Vendored**: `third_party/stb_image.h`
- **Target Distribution**: Linux `x86_64` tarball (`gitou`, `libSDL3.so*`, `data/`, `assets/`) + Windows `x86_64` zip (`gitou.exe`, `SDL3.dll`, `data/`, `assets/` with bundled JP fonts)

## 3. Module & Interface Skeleton
- `src/main.cpp`: CLI entrypoint (`--check`, `--strict-voices`, `--smoke-test <dir>`), `SDL_main`, `load_gl_functions()`, HiDPI mouse scaling, SDL3 pointer cursor switching, scoped `GameApp` teardown before `SDL_Quit()`
- `src/gl_loader.{hpp,cpp}`: cross-platform OpenGL 3.3 runtime loader via `SDL_GL_GetProcAddress` (31 non-1.1 GL functions)
- `src/vn_script.{hpp,cpp}`: `Script`, `ScriptNode`, `ChoiceOption`, `CheckReport`, condition/effect evaluator, BFS ending reachability validator
- `src/vn_state.{hpp,cpp}`: `GameState`, `PersistentData`, `BacklogEntry`, `Storage` (`%APPDATA%\gitou\` on Windows, `~/.local/share/gitou/` on Linux, `localtime_s`/`localtime_r`, atomic writes)
- `src/text_renderer.{hpp,cpp}`: `TextRenderer`, `FontStyle::{Serif,SerifBold,SansMedium}`, light autohinting, pixel-snapped baselines, per-glyph ink fade-in
- `src/renderer.{hpp,cpp}`: `Renderer`, `PanelStyle`, GLSL shaders (`fwidth` AA, gradients, inner hairline sheen, outer bloom glow, hover shimmer sweep, gamma-lifted text, rain/beam/flicker/grain)
- `src/audio.{hpp,cpp}`: `AudioEngine`, `SDL_OpenAudioDeviceStream`, `SDL_LoadWAV` JP voice playback, procedural rain/surf/foghorn/cellar hum and SFX
- `src/ui.{hpp,cpp}`: `GameApp`, `ButtonAnim`, `Ripple`, bundled/Linux/Windows font fallback, unified glass HUD dock, editorial title menu (`偽灯 — Gitou`), staggered choice ribbons, animated toggle switches, voice equalizer bars
- `data/story.vn`: bilingual script (`147` nodes, `54` voiced lines, `3` endings: `false_bearing`, `buried_log`, `fourth_signal`)
- `tools/gen_voices.py`: `uv` + `edge-tts` + `ffmpeg` generator for `assets/voice/*.wav` (`24kHz` mono `pcm_s16le`)
- `tools/chroma_key.py`: `uv` + `pillow`/`numpy` chroma-green removal & despill for `assets/chars/*.png`

## 4. Build, Check & Live Verification
```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build
./build/gitou --check --strict-voices
./build/gitou --smoke-test /tmp/gitou-shots
./build/gitou
```
