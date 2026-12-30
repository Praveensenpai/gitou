#include "gl_loader.hpp"
#include "ui.hpp"
#include "vn_script.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::string find_base_dir(const char* argv0) {
    // Prefer SDL_GetBasePath() (resolves real executable dir even when launched from PATH/symlink)
    if (const char* base = SDL_GetBasePath()) {
        fs::path bp = fs::path(base).lexically_normal();
        if (!bp.has_filename()) bp = bp.parent_path();
        if (fs::exists(bp / "data/story.vn")) return bp.string();
        if (fs::exists(bp.parent_path() / "data/story.vn")) return bp.parent_path().string();
    }
#ifndef _WIN32
    std::error_code ec;
    fs::path exe = fs::canonical("/proc/self/exe", ec);
    if (!ec) {
        fs::path ep = exe.parent_path();
        if (fs::exists(ep / "data/story.vn")) return ep.string();
        if (fs::exists(ep.parent_path() / "data/story.vn")) return ep.parent_path().string();
    }
#endif
    fs::path p = fs::path(argv0).parent_path();
    if (!p.empty() && fs::exists(p / "data/story.vn")) return p.string();
    if (!p.empty() && fs::exists(p.parent_path() / "data/story.vn")) return p.parent_path().string();
    if (fs::exists("data/story.vn")) return fs::current_path().string();
    return fs::current_path().string();
}

void save_framebuffer_ppm(const std::string& path, int w, int h) {
    std::vector<unsigned char> pixels(static_cast<std::size_t>(w) * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << w << " " << h << "\n255\n";
    for (int y = h - 1; y >= 0; --y) {
        out.write(reinterpret_cast<const char*>(&pixels[static_cast<std::size_t>(y) * w * 3]), w * 3);
    }
}

void pump_frames(vn::GameApp& app, SDL_Window* win, int count) {
    for (int i = 0; i < count; ++i) {
        app.update(0.025f);
        app.render();
        SDL_GL_SwapWindow(win);
    }
}

void get_dpi_scale(SDL_Window* win, int& pw, int& ph, float& sx, float& sy) {
    int lw = 1280, lh = 720;
    SDL_GetWindowSize(win, &lw, &lh);
    SDL_GetWindowSizeInPixels(win, &pw, &ph);
    sx = static_cast<float>(pw) / static_cast<float>(std::max(1, lw));
    sy = static_cast<float>(ph) / static_cast<float>(std::max(1, lh));
}

} // namespace

int main(int argc, char** argv) {
    std::string base_dir = find_base_dir(argc > 0 ? argv[0] : ".");
    bool do_check = false;
    bool strict_voices = false;
    std::string smoke_dir;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--check") do_check = true;
        else if (a == "--strict-voices") strict_voices = true;
        else if (a == "--smoke-test" && i + 1 < argc) smoke_dir = argv[++i];
    }

    if (do_check) {
        vn::Script s;
        std::string err;
        if (!s.load_from_file((fs::path(base_dir) / "data/story.vn").string(), err)) {
            std::cerr << "SCRIPT ERROR: " << err << "\n";
            return 1;
        }
        auto rep = s.validate_and_check(base_dir, strict_voices);
        std::cout << "Nodes: " << rep.node_count
                  << " | Spoken lines: " << rep.spoken_lines
                  << " | JP chars: " << rep.jp_chars
                  << " | EN words: " << rep.en_words << "\n";
        std::cout << "Endings (" << rep.reachable_endings.size() << "/" << rep.all_endings.size() << " reachable): ";
        for (std::size_t i = 0; i < rep.reachable_endings.size(); ++i) {
            if (i) std::cout << ", ";
            std::cout << rep.reachable_endings[i];
        }
        std::cout << "\n";
        for (const auto& w : rep.warnings) std::cout << "WARN: " << w << "\n";
        for (const auto& e : rep.errors) std::cerr << "ERROR: " << e << "\n";
        return rep.ok ? 0 : 1;
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
        return 1;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    SDL_WindowFlags flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    SDL_Window* win = SDL_CreateWindow("偽灯 — Gitou", 1280, 720, flags);
    if (!win) {
        std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        SDL_Quit();
        return 1;
    }

    SDL_GLContext ctx = SDL_GL_CreateContext(win);
    if (!ctx) {
        std::cerr << "SDL_GL_CreateContext failed: " << SDL_GetError() << "\n";
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }
    SDL_GL_SetSwapInterval(1);

    std::string gl_err;
    if (!vn::load_gl_functions(gl_err)) {
        std::cerr << "OpenGL loader failed: " << gl_err << "\n";
        SDL_GL_DestroyContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }

    SDL_Cursor* cursor_default = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);
    SDL_Cursor* cursor_pointer = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
    bool pointer_active = false;

    {
        vn::GameApp app(base_dir);
        app.set_window(win);
        std::string err;
        if (!app.init(!smoke_dir.empty(), err)) {
            std::cerr << "Init failed: " << err << "\n";
        } else {
            int dw = 1280, dh = 720;
            float sx = 1.0f, sy = 1.0f;
            get_dpi_scale(win, dw, dh, sx, sy);
            app.on_resize(dw, dh);

            if (!smoke_dir.empty()) {
                fs::create_directories(smoke_dir);
                // Title screen with hovered NEW GAME item
                pump_frames(app, win, 10);
                app.on_mouse_move(140.0f, 340.0f);
                pump_frames(app, win, 16);
                save_framebuffer_ppm((fs::path(smoke_dir) / "01_title_hover.ppm").string(), dw, dh);

                // Dialogue with HUD dock hover + click ripple
                app.start_new_game();
                for (int i = 0; i < 6; ++i) {
                    app.reveal_all_text();
                    app.advance_line();
                }
                app.reveal_all_text();
                app.set_en_subs(true);
                pump_frames(app, win, 18);
                // Hover AUTO segment in top-right dock
                app.on_mouse_move(dw - 365.0f, 33.0f);
                pump_frames(app, win, 12);
                app.trigger_ripple_at(dw - 365.0f, 33.0f);
                pump_frames(app, win, 4);
                save_framebuffer_ppm((fs::path(smoke_dir) / "02_dialogue_hud_hover.ppm").string(), dw, dh);

                // Choice ribbons with hover + staggered animation settled
                app.jump_to_node_id("c1_first_lead");
                pump_frames(app, win, 26);
                app.on_mouse_move(dw * 0.5f, dh * 0.48f);
                pump_frames(app, win, 14);
                save_framebuffer_ppm((fs::path(smoke_dir) / "03_choices_hover.ppm").string(), dw, dh);

                // Settings modal with animated pill toggles
                app.set_overlay(vn::Overlay::Settings);
                pump_frames(app, win, 20);
                save_framebuffer_ppm((fs::path(smoke_dir) / "04_settings.ppm").string(), dw, dh);
            } else {
                Uint64 last_ticks = SDL_GetTicks();
                bool running = true;
                while (running && !app.should_quit()) {
                    SDL_Event ev;
                    while (SDL_PollEvent(&ev)) {
                        if (ev.type == SDL_EVENT_QUIT) {
                            running = false;
                            break;
                        } else if (ev.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || ev.type == SDL_EVENT_WINDOW_RESIZED) {
                            get_dpi_scale(win, dw, dh, sx, sy);
                            app.on_resize(dw, dh);
                        } else if (ev.type == SDL_EVENT_MOUSE_MOTION) {
                            get_dpi_scale(win, dw, dh, sx, sy);
                            app.on_mouse_move(ev.motion.x * sx, ev.motion.y * sy);
                        } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                            get_dpi_scale(win, dw, dh, sx, sy);
                            app.on_mouse_down(ev.button.x * sx, ev.button.y * sy, ev.button.button);
                        } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP) {
                            get_dpi_scale(win, dw, dh, sx, sy);
                            app.on_mouse_up(ev.button.x * sx, ev.button.y * sy, ev.button.button);
                        } else if (ev.type == SDL_EVENT_MOUSE_WHEEL) {
                            app.on_wheel(ev.wheel.y);
                        } else if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
                            bool ctrl = (ev.key.mod & SDL_KMOD_CTRL) != 0;
                            app.on_key_down(static_cast<int>(ev.key.key), ctrl);
                        }
                    }
                    if (!running) break;
                    Uint64 now = SDL_GetTicks();
                    float dt = static_cast<float>(now - last_ticks) / 1000.0f;
                    last_ticks = now;

                    app.update(dt);

                    bool want_pointer = app.is_hovering_clickable();
                    if (want_pointer != pointer_active) {
                        pointer_active = want_pointer;
                        SDL_SetCursor(pointer_active ? cursor_pointer : cursor_default);
                    }

                    app.render();
                    SDL_GL_SwapWindow(win);
                }
            }
        }
    }

    if (cursor_default) SDL_DestroyCursor(cursor_default);
    if (cursor_pointer) SDL_DestroyCursor(cursor_pointer);
    SDL_GL_DestroyContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
