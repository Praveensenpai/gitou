#include "ui.hpp"
#include "vn_script.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::string find_base_dir(const char* argv0) {
    fs::path p = fs::path(argv0).parent_path();
    if (!p.empty() && fs::exists(p / "data/story.vn")) {
        return p.string();
    }
    if (!p.empty() && fs::exists(p.parent_path() / "data/story.vn")) {
        return p.parent_path().string();
    }
    if (fs::exists("data/story.vn")) {
        return fs::current_path().string();
    }
    return fs::current_path().string();
}

void save_framebuffer_ppm(const std::string& path, int w, int h) {
    std::vector<unsigned char> pixels(static_cast<std::size_t>(w) * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << w << " " << h << "\n255\n";
    // Flip vertically from GL bottom-left to image top-left
    for (int y = h - 1; y >= 0; --y) {
        out.write(reinterpret_cast<const char*>(&pixels[static_cast<std::size_t>(y) * w * 3]), w * 3);
    }
}

void pump_frames(vn::GameApp& app, SDL_Window* win, int count) {
    for (int i = 0; i < count; ++i) {
        app.update(0.03f);
        app.render();
        SDL_GL_SwapWindow(win);
    }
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
    SDL_Window* win = SDL_CreateWindow("第四の灯台 — The Fourth Beacon", 1280, 720, flags);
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

    {
        vn::GameApp app(base_dir);
        app.set_window(win);
        std::string err;
        if (!app.init(!smoke_dir.empty(), err)) {
            std::cerr << "Init failed: " << err << "\n";
        } else {
            int dw = 1280, dh = 720;
            SDL_GetWindowSizeInPixels(win, &dw, &dh);
            app.on_resize(dw, dh);

            if (!smoke_dir.empty()) {
                fs::create_directories(smoke_dir);
                pump_frames(app, win, 18);
                save_framebuffer_ppm((fs::path(smoke_dir) / "01_title.ppm").string(), dw, dh);

                app.start_new_game();
                for (int i = 0; i < 6; ++i) {
                    app.reveal_all_text();
                    app.advance_line();
                }
                app.reveal_all_text();
                app.set_en_subs(true);
                pump_frames(app, win, 24);
                save_framebuffer_ppm((fs::path(smoke_dir) / "02_dialogue_en_on.ppm").string(), dw, dh);

                app.set_en_subs(false);
                app.reveal_all_text();
                pump_frames(app, win, 8);
                save_framebuffer_ppm((fs::path(smoke_dir) / "03_dialogue_en_off_jp.ppm").string(), dw, dh);

                app.set_en_subs(true);
                app.jump_to_node_id("c1_first_lead");
                pump_frames(app, win, 18);
                save_framebuffer_ppm((fs::path(smoke_dir) / "04_choice.ppm").string(), dw, dh);

                app.jump_to_node_id("watch_entry");
                app.reveal_all_text();
                app.advance_line();
                app.reveal_all_text();
                app.advance_line();
                app.reveal_all_text();
                app.advance_line();
                app.reveal_all_text();
                app.advance_line();
                app.reveal_all_text();
                pump_frames(app, win, 18);
                save_framebuffer_ppm((fs::path(smoke_dir) / "05_watch_room.ppm").string(), dw, dh);

                app.jump_to_node_id("confront_entry");
                app.reveal_all_text();
                app.advance_line();
                app.reveal_all_text();
                pump_frames(app, win, 22);
                save_framebuffer_ppm((fs::path(smoke_dir) / "06_confrontation_3chars.ppm").string(), dw, dh);

                app.set_overlay(vn::Overlay::Backlog);
                pump_frames(app, win, 5);
                save_framebuffer_ppm((fs::path(smoke_dir) / "07_backlog.ppm").string(), dw, dh);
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
                            SDL_GetWindowSizeInPixels(win, &dw, &dh);
                            app.on_resize(dw, dh);
                        } else if (ev.type == SDL_EVENT_MOUSE_MOTION) {
                            app.on_mouse_move(ev.motion.x, ev.motion.y);
                        } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                            app.on_mouse_down(ev.button.x, ev.button.y, ev.button.button);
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
                    app.render();
                    SDL_GL_SwapWindow(win);
                }
            }
        }
    }

    SDL_GL_DestroyContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
