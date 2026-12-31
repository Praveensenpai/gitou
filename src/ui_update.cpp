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

} // namespace ui_detail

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

} // namespace vn
