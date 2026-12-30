#pragma once

#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace vn {

using VarValue = std::variant<bool, int>;
using VarMap = std::unordered_map<std::string, VarValue>;

enum class NodeKind {
    Say,
    Narrate,
    Choice,
    Goto,
    JumpIf,
    Scene,
    Bg,
    Ambient,
    Sfx,
    CharShow,
    CharHide,
    Shake,
    Flash,
    Filter,
    Ending,
};

struct Effect {
    std::string var;
    bool is_add = false;
    VarValue value = false;
};

struct ChoiceOption {
    std::string jp_text;
    std::string en_text;
    std::string condition;
    std::vector<Effect> effects;
    std::string target;
};

struct ScriptNode {
    std::string id;
    NodeKind kind = NodeKind::Narrate;
    int source_line = 0;

    std::string speaker;
    std::string jp_text;
    std::string en_text;
    std::string voice_file;
    std::string voice_filter = "none";

    std::string arg1;
    std::string arg2;
    std::string arg3;
    std::string condition;
    std::vector<ChoiceOption> choices;
};

struct CharacterDef {
    std::string id;
    std::string jp_name;
    std::string romaji;
};

struct CheckReport {
    bool ok = true;
    int node_count = 0;
    int spoken_lines = 0;
    int jp_chars = 0;
    int en_words = 0;
    std::vector<std::string> errors;
    std::vector<std::string> warnings;
    std::vector<std::string> reachable_endings;
    std::vector<std::string> all_endings;
};

class Script {
public:
    bool load_from_file(const std::string& path, std::string& err_out);

    const std::vector<ScriptNode>& nodes() const { return nodes_; }
    const ScriptNode& node(std::size_t idx) const { return nodes_[idx]; }
    int find_index(const std::string& id) const;

    const CharacterDef* find_character(const std::string& id) const;
    std::string display_scene_jp(const std::string& scene_id) const;
    std::string display_scene_en(const std::string& scene_id) const;

    static bool eval_condition(const std::string& expr, const VarMap& vars);
    static void apply_effects(const std::vector<Effect>& effects, VarMap& vars);

    CheckReport validate_and_check(const std::string& base_dir, bool strict_voices) const;

private:
    std::vector<ScriptNode> nodes_;
    std::unordered_map<std::string, int> index_by_id_;
    std::vector<CharacterDef> characters_;
};

} // namespace vn
