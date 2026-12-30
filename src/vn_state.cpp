#include "vn_state.hpp"

#include <chrono>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace fs = std::filesystem;

namespace vn {

namespace {

std::string now_timestamp() {
    auto now = std::chrono::system_clock::now();
    std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm tm_buf{};
#ifdef _WIN32
    localtime_s(&tm_buf, &tt);
#else
    localtime_r(&tt, &tm_buf);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tm_buf, "%Y-%m-%d %H:%M");
    return oss.str();
}

std::string escape_field(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\t') out += "\\t";
        else out += c;
    }
    return out;
}

std::string unescape_field(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            char n = s[i + 1];
            if (n == '\\') { out += '\\'; ++i; continue; }
            if (n == 'n') { out += '\n'; ++i; continue; }
            if (n == 't') { out += '\t'; ++i; continue; }
        }
        out += s[i];
    }
    return out;
}

std::vector<std::string> split_tabs(const std::string& s) {
    std::vector<std::string> out;
    std::size_t pos = 0;
    while (pos <= s.size()) {
        std::size_t next = s.find('\t', pos);
        if (next == std::string::npos) {
            out.push_back(s.substr(pos));
            break;
        }
        out.push_back(s.substr(pos, next - pos));
        pos = next + 1;
    }
    return out;
}

bool atomic_write(const fs::path& path, const std::string& content) {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    fs::path tmp = path;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            return false;
        }
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
        out.flush();
        if (!out.good()) {
            return false;
        }
    }
    fs::rename(tmp, path, ec);
    return !ec;
}

} // namespace

void GameState::reset_for_new_game() {
    node_index = 0;
    current_scene = "lantern_room";
    current_bg = "lantern_room";
    current_ambient = "storm_interior";
    current_filter = "none";
    vars.clear();
    chars.clear();
    backlog.clear();
}

void GameState::push_backlog(const BacklogEntry& entry) {
    if (!backlog.empty() && backlog.back().line_id == entry.line_id && !entry.line_id.empty()) {
        return;
    }
    backlog.push_back(entry);
    if (backlog.size() > kMaxBacklog) {
        backlog.erase(backlog.begin());
    }
}

void GameState::set_char(const std::string& id, const std::string& slot, const std::string& expr) {
    for (auto& c : chars) {
        if (c.id == id) {
            c.slot = slot;
            c.expr = expr;
            c.target_alpha = 1.0f;
            return;
        }
    }
    ActiveChar ac;
    ac.id = id;
    ac.slot = slot;
    ac.expr = expr;
    ac.alpha = 0.0f;
    ac.target_alpha = 1.0f;
    chars.push_back(ac);
}

void GameState::hide_char(const std::string& id) {
    if (id == "all") {
        for (auto& c : chars) {
            c.target_alpha = 0.0f;
        }
        return;
    }
    for (auto& c : chars) {
        if (c.id == id) {
            c.target_alpha = 0.0f;
        }
    }
}

Storage::Storage() {
#ifdef _WIN32
    const char* appdata = std::getenv("APPDATA");
    if (appdata && appdata[0] != '\0') {
        data_dir_ = (fs::path(appdata) / "gitou").string();
    } else {
        data_dir_ = "./saves";
    }
#else
    const char* xdg = std::getenv("XDG_DATA_HOME");
    if (xdg && xdg[0] != '\0') {
        data_dir_ = (fs::path(xdg) / "gitou").string();
    } else {
        const char* home = std::getenv("HOME");
        if (home && home[0] != '\0') {
            data_dir_ = (fs::path(home) / ".local/share/gitou").string();
        } else {
            data_dir_ = "./saves";
        }
    }
#endif
}

std::string Storage::slot_path(int slot_id, bool is_quick) const {
    if (is_quick) {
        return (fs::path(data_dir_) / "quick.save").string();
    }
    return (fs::path(data_dir_) / ("slot_" + std::to_string(slot_id) + ".save")).string();
}

void Storage::load_persistent(PersistentData& data) const {
    fs::path p = fs::path(data_dir_) / "persistent.dat";
    std::ifstream in(p);
    if (!in.is_open()) {
        return;
    }
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("SEEN\t", 0) == 0) {
            data.seen_lines.insert(line.substr(5));
        } else if (line.rfind("END\t", 0) == 0) {
            data.unlocked_endings.insert(line.substr(4));
        } else if (line.rfind("CFG\t", 0) == 0) {
            auto parts = split_tabs(line.substr(4));
            if (parts.size() < 2) continue;
            const auto& k = parts[0];
            const auto& v = parts[1];
            if (k == "show_en_subs") data.show_en_subs = (v == "1");
            else if (k == "show_jp_text") data.show_jp_text = (v == "1");
            else if (k == "show_romaji") data.show_romaji = (v == "1");
            else if (k == "muted") data.muted = (v == "1");
            else if (k == "fullscreen") data.fullscreen = (v == "1");
            else if (k == "text_cps") data.text_cps = std::stof(v);
            else if (k == "voice_vol") data.voice_vol = std::stof(v);
            else if (k == "ambient_vol") data.ambient_vol = std::stof(v);
            else if (k == "sfx_vol") data.sfx_vol = std::stof(v);
        }
    }
}

void Storage::save_persistent(const PersistentData& data) const {
    std::ostringstream oss;
    oss << "VERSION\t1\n";
    oss << "CFG\tshow_en_subs\t" << (data.show_en_subs ? "1" : "0") << "\n";
    oss << "CFG\tshow_jp_text\t" << (data.show_jp_text ? "1" : "0") << "\n";
    oss << "CFG\tshow_romaji\t" << (data.show_romaji ? "1" : "0") << "\n";
    oss << "CFG\tmuted\t" << (data.muted ? "1" : "0") << "\n";
    oss << "CFG\tfullscreen\t" << (data.fullscreen ? "1" : "0") << "\n";
    oss << "CFG\ttext_cps\t" << data.text_cps << "\n";
    oss << "CFG\tvoice_vol\t" << data.voice_vol << "\n";
    oss << "CFG\tambient_vol\t" << data.ambient_vol << "\n";
    oss << "CFG\tsfx_vol\t" << data.sfx_vol << "\n";
    for (const auto& id : data.seen_lines) {
        oss << "SEEN\t" << id << "\n";
    }
    for (const auto& eid : data.unlocked_endings) {
        oss << "END\t" << eid << "\n";
    }
    atomic_write(fs::path(data_dir_) / "persistent.dat", oss.str());
}

bool Storage::save_slot(int slot_id, const GameState& state, const Script& script, bool is_quick) const {
    if (state.node_index < 0 || state.node_index >= static_cast<int>(script.nodes().size())) {
        return false;
    }
    const auto& cur = script.node(static_cast<std::size_t>(state.node_index));
    std::ostringstream oss;
    oss << "VERSION\t1\n";
    oss << "META\t" << now_timestamp()
        << "\t" << escape_field(script.display_scene_jp(state.current_scene))
        << "\t" << escape_field(script.display_scene_en(state.current_scene))
        << "\t" << escape_field(cur.jp_text.empty() ? script.display_scene_jp(state.current_scene) : cur.jp_text)
        << "\t" << escape_field(cur.en_text.empty() ? script.display_scene_en(state.current_scene) : cur.en_text)
        << "\n";
    oss << "LINE\t" << cur.id << "\n";
    oss << "SCENE\t" << state.current_scene << "\t" << state.current_bg
        << "\t" << state.current_ambient << "\t" << state.current_filter << "\n";
    for (const auto& [k, v] : state.vars) {
        if (std::holds_alternative<bool>(v)) {
            oss << "VAR_B\t" << k << "\t" << (std::get<bool>(v) ? "1" : "0") << "\n";
        } else {
            oss << "VAR_I\t" << k << "\t" << std::get<int>(v) << "\n";
        }
    }
    for (const auto& c : state.chars) {
        if (c.target_alpha > 0.01f) {
            oss << "CHAR\t" << c.id << "\t" << c.slot << "\t" << c.expr << "\n";
        }
    }
    for (const auto& b : state.backlog) {
        oss << "LOG\t" << escape_field(b.line_id)
            << "\t" << escape_field(b.speaker)
            << "\t" << escape_field(b.jp_text)
            << "\t" << escape_field(b.en_text)
            << "\t" << escape_field(b.voice_file) << "\n";
    }
    return atomic_write(slot_path(slot_id, is_quick), oss.str());
}

bool Storage::load_slot(int slot_id, GameState& state, const Script& script, bool is_quick) const {
    std::ifstream in(slot_path(slot_id, is_quick));
    if (!in.is_open()) {
        return false;
    }
    GameState loaded;
    std::string line_id;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("LINE\t", 0) == 0) {
            line_id = line.substr(5);
        } else if (line.rfind("SCENE\t", 0) == 0) {
            auto p = split_tabs(line.substr(6));
            if (p.size() >= 4) {
                loaded.current_scene = p[0];
                loaded.current_bg = p[1];
                loaded.current_ambient = p[2];
                loaded.current_filter = p[3];
            }
        } else if (line.rfind("VAR_B\t", 0) == 0) {
            auto p = split_tabs(line.substr(6));
            if (p.size() >= 2) loaded.vars[p[0]] = (p[1] == "1");
        } else if (line.rfind("VAR_I\t", 0) == 0) {
            auto p = split_tabs(line.substr(6));
            if (p.size() >= 2) loaded.vars[p[0]] = std::stoi(p[1]);
        } else if (line.rfind("CHAR\t", 0) == 0) {
            auto p = split_tabs(line.substr(5));
            if (p.size() >= 3) {
                ActiveChar ac;
                ac.id = p[0];
                ac.slot = p[1];
                ac.expr = p[2];
                ac.alpha = 1.0f;
                ac.target_alpha = 1.0f;
                loaded.chars.push_back(ac);
            }
        } else if (line.rfind("LOG\t", 0) == 0) {
            auto p = split_tabs(line.substr(4));
            if (p.size() >= 5) {
                BacklogEntry be;
                be.line_id = unescape_field(p[0]);
                be.speaker = unescape_field(p[1]);
                be.jp_text = unescape_field(p[2]);
                be.en_text = unescape_field(p[3]);
                be.voice_file = unescape_field(p[4]);
                loaded.backlog.push_back(std::move(be));
            }
        }
    }
    int idx = script.find_index(line_id);
    if (idx < 0) {
        return false;
    }
    loaded.node_index = idx;
    state = std::move(loaded);
    return true;
}

SaveMeta Storage::read_slot_meta(int slot_id, bool is_quick) const {
    SaveMeta meta;
    std::ifstream in(slot_path(slot_id, is_quick));
    if (!in.is_open()) {
        return meta;
    }
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("META\t", 0) == 0) {
            auto p = split_tabs(line.substr(5));
            if (p.size() >= 5) {
                meta.exists = true;
                meta.timestamp = p[0];
                meta.scene_jp = unescape_field(p[1]);
                meta.scene_en = unescape_field(p[2]);
                meta.preview_jp = unescape_field(p[3]);
                meta.preview_en = unescape_field(p[4]);
            }
            break;
        }
    }
    return meta;
}

bool Storage::has_any_save() const {
    if (read_slot_meta(0, true).exists) return true;
    for (int i = 0; i < 6; ++i) {
        if (read_slot_meta(i, false).exists) return true;
    }
    return false;
}

int Storage::latest_slot_index(bool& is_quick) const {
    std::string best_ts;
    int best_slot = -1;
    bool best_quick = false;
    SaveMeta qm = read_slot_meta(0, true);
    if (qm.exists) {
        best_ts = qm.timestamp;
        best_slot = 0;
        best_quick = true;
    }
    for (int i = 0; i < 6; ++i) {
        SaveMeta m = read_slot_meta(i, false);
        if (m.exists && (best_slot < 0 || m.timestamp > best_ts)) {
            best_ts = m.timestamp;
            best_slot = i;
            best_quick = false;
        }
    }
    is_quick = best_quick;
    return best_slot;
}

} // namespace vn
