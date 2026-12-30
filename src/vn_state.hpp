#pragma once

#include "vn_script.hpp"

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace vn {

struct BacklogEntry {
    std::string line_id;
    std::string speaker;
    std::string jp_text;
    std::string en_text;
    std::string voice_file;
};

struct ActiveChar {
    std::string id;
    std::string slot; // "left", "center", "right"
    std::string expr; // "neutral", "tense"
    float alpha = 0.0f;
    float target_alpha = 1.0f;
};

struct PersistentData {
    std::unordered_set<std::string> seen_lines;
    std::unordered_set<std::string> unlocked_endings;
    bool show_en_subs = true;
    bool show_jp_text = false;
    bool show_romaji = true;
    float text_cps = 42.0f; // chars/sec (0 = instant)
    float voice_vol = 0.90f;
    float ambient_vol = 0.45f;
    float sfx_vol = 0.65f;
    bool muted = false;
    bool fullscreen = false;
};

struct SaveMeta {
    bool exists = false;
    std::string timestamp;
    std::string scene_jp;
    std::string scene_en;
    std::string preview_jp;
    std::string preview_en;
};

struct GameState {
    int node_index = 0;
    std::string current_scene = "lantern_room";
    std::string current_bg = "lantern_room";
    std::string current_ambient = "storm_interior";
    std::string current_filter = "none";
    VarMap vars;
    std::vector<ActiveChar> chars;
    std::vector<BacklogEntry> backlog;

    static constexpr std::size_t kMaxBacklog = 200;

    void reset_for_new_game();
    void push_backlog(const BacklogEntry& entry);
    void set_char(const std::string& id, const std::string& slot, const std::string& expr);
    void hide_char(const std::string& id);
};

class Storage {
public:
    Storage();

    std::string data_dir() const { return data_dir_; }

    void load_persistent(PersistentData& data) const;
    void save_persistent(const PersistentData& data) const;

    bool save_slot(int slot_id, const GameState& state, const Script& script, bool is_quick = false) const;
    bool load_slot(int slot_id, GameState& state, const Script& script, bool is_quick = false) const;
    SaveMeta read_slot_meta(int slot_id, bool is_quick = false) const;
    bool has_any_save() const;
    int latest_slot_index(bool& is_quick) const;

private:
    std::string data_dir_;
    std::string slot_path(int slot_id, bool is_quick) const;
};

} // namespace vn
