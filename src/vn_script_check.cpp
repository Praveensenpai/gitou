#include "vn_script.hpp"
#include "vn_script_internal.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <queue>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace vn::script_detail {


std::string trim(const std::string& s) {
    std::size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    std::size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

std::vector<std::string> split(const std::string& s, char delim) {
    std::vector<std::string> out;
    std::size_t pos = 0;
    while (pos <= s.size()) {
        std::size_t next = s.find(delim, pos);
        if (next == std::string::npos) {
            out.push_back(trim(s.substr(pos)));
            break;
        }
        out.push_back(trim(s.substr(pos, next - pos)));
        pos = next + 1;
    }
    return out;
}

std::string unquote(const std::string& raw) {
    std::string s = trim(raw);
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') {
        s = s.substr(1, s.size() - 2);
    }
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size() && (s[i + 1] == '"' || s[i + 1] == '\\')) {
            out.push_back(s[i + 1]);
            ++i;
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

std::vector<Effect> parse_effects(const std::string& block) {
    std::vector<Effect> effects;
    for (const auto& stmt_raw : split(block, ';')) {
        std::string stmt = trim(stmt_raw);
        if (stmt.empty()) {
            continue;
        }
        Effect eff;
        if (stmt.rfind("set ", 0) == 0) {
            eff.is_add = false;
            stmt = trim(stmt.substr(4));
        } else if (stmt.rfind("add ", 0) == 0) {
            eff.is_add = true;
            stmt = trim(stmt.substr(4));
        } else {
            continue;
        }
        std::size_t eq = stmt.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        eff.var = trim(stmt.substr(0, eq));
        std::string val = trim(stmt.substr(eq + 1));
        if (val == "true") {
            eff.value = true;
        } else if (val == "false") {
            eff.value = false;
        } else {
            try {
                eff.value = std::stoi(val);
            } catch (...) {
                eff.value = 0;
            }
        }
        effects.push_back(eff);
    }
    return effects;
}

int get_int(const VarMap& vars, const std::string& name) {
    auto it = vars.find(name);
    if (it == vars.end()) {
        return 0;
    }
    if (std::holds_alternative<int>(it->second)) {
        return std::get<int>(it->second);
    }
    return std::get<bool>(it->second) ? 1 : 0;
}

bool get_bool(const VarMap& vars, const std::string& name) {
    auto it = vars.find(name);
    if (it == vars.end()) {
        return false;
    }
    if (std::holds_alternative<bool>(it->second)) {
        return std::get<bool>(it->second);
    }
    return std::get<int>(it->second) != 0;
}

bool eval_atom(const std::string& raw, const VarMap& vars) {
    std::string expr = trim(raw);
    if (expr.empty()) {
        return true;
    }
    bool negate = false;
    while (!expr.empty() && expr[0] == '!') {
        negate = !negate;
        expr = trim(expr.substr(1));
    }

    auto check_op = [&](const std::string& op, auto fn) -> std::pair<bool, bool> {
        std::size_t pos = expr.find(op);
        if (pos == std::string::npos) {
            return {false, false};
        }
        std::string lhs = trim(expr.substr(0, pos));
        std::string rhs = trim(expr.substr(pos + op.size()));
        if (rhs == "true" || rhs == "false") {
            bool lv = get_bool(vars, lhs);
            bool rv = (rhs == "true");
            return {true, fn(lv ? 1 : 0, rv ? 1 : 0)};
        }
        int lv = get_int(vars, lhs);
        int rv = 0;
        try {
            rv = std::stoi(rhs);
        } catch (...) {
            rv = 0;
        }
        return {true, fn(lv, rv)};
    };

    bool res = false;
    if (auto p = check_op(">=", [](int a, int b) { return a >= b; }); p.first) {
        res = p.second;
    } else if (auto p2 = check_op("<=", [](int a, int b) { return a <= b; }); p2.first) {
        res = p2.second;
    } else if (auto p3 = check_op("==", [](int a, int b) { return a == b; }); p3.first) {
        res = p3.second;
    } else if (auto p4 = check_op("!=", [](int a, int b) { return a != b; }); p4.first) {
        res = p4.second;
    } else if (auto p5 = check_op(">", [](int a, int b) { return a > b; }); p5.first) {
        res = p5.second;
    } else if (auto p6 = check_op("<", [](int a, int b) { return a < b; }); p6.first) {
        res = p6.second;
    } else {
        res = get_bool(vars, expr);
    }
    return negate ? !res : res;
}

int count_words(const std::string& s) {
    std::istringstream iss(s);
    std::string w;
    int c = 0;
    while (iss >> w) {
        ++c;
    }
    return c;
}

int count_utf8_codepoints(const std::string& s) {
    int c = 0;
    for (unsigned char ch : s) {
        if ((ch & 0xC0) != 0x80) {
            ++c;
        }
    }
    return c;
}

std::string serialize_vars(const VarMap& vars) {
    std::vector<std::string> keys;
    keys.reserve(vars.size());
    for (const auto& [k, v] : vars) {
        keys.push_back(k);
    }
    std::sort(keys.begin(), keys.end());
    std::string out;
    for (const auto& k : keys) {
        const auto& v = vars.at(k);
        out += k + "=";
        if (std::holds_alternative<bool>(v)) {
            out += std::get<bool>(v) ? "t" : "f";
        } else {
            out += std::to_string(std::get<int>(v));
        }
        out += ";";
    }
    return out;
}

} // namespace vn::script_detail

namespace vn {

using namespace script_detail;

int Script::find_index(const std::string& id) const {
    auto it = index_by_id_.find(id);
    return (it == index_by_id_.end()) ? -1 : it->second;
}

const CharacterDef* Script::find_character(const std::string& id) const {
    for (const auto& c : characters_) {
        if (c.id == id) {
            return &c;
        }
    }
    return nullptr;
}

std::string Script::display_scene_jp(const std::string& scene_id) const {
    if (scene_id == "lantern_room") return "霧ヶ岬灯台・灯室";
    if (scene_id == "watch_room") return "当直室";
    if (scene_id == "cellar") return "地下発電室";
    if (scene_id == "catwalk") return "外回廊";
    if (scene_id == "confrontation") return "04:00 尋問";
    return scene_id;
}

std::string Script::display_scene_en(const std::string& scene_id) const {
    if (scene_id == "lantern_room") return "Lantern Room";
    if (scene_id == "watch_room") return "Watch Room";
    if (scene_id == "cellar") return "Generator Cellar";
    if (scene_id == "catwalk") return "Exterior Catwalk";
    if (scene_id == "confrontation") return "04:00 AM Confrontation";
    return scene_id;
}

CheckReport Script::validate_and_check(const std::string& base_dir, bool strict_voices) const {
    CheckReport rep;
    rep.node_count = static_cast<int>(nodes_.size());

    std::set<std::string> ending_ids;
    std::set<std::string> missing_bgs;
    std::set<std::string> missing_chars;

    for (const auto& n : nodes_) {
        if (n.kind == NodeKind::Say || n.kind == NodeKind::Narrate) {
            ++rep.spoken_lines;
            rep.jp_chars += count_utf8_codepoints(n.jp_text);
            rep.en_words += count_words(n.en_text);
            if (!n.voice_file.empty()) {
                fs::path vp = fs::path(base_dir) / n.voice_file;
                if (!fs::exists(vp) || fs::file_size(vp) == 0) {
                    std::string msg = "Missing voice clip: " + n.voice_file + " (" + n.id + ")";
                    if (strict_voices) {
                        rep.errors.push_back(msg);
                    } else {
                        rep.warnings.push_back(msg);
                    }
                }
            }
        } else if (n.kind == NodeKind::Goto || n.kind == NodeKind::JumpIf) {
            if (find_index(n.arg1) < 0) {
                rep.errors.push_back("Missing jump target '" + n.arg1 + "' at " + n.id);
            }
        } else if (n.kind == NodeKind::Choice) {
            if (n.choices.empty()) {
                rep.errors.push_back("Empty choice at " + n.id);
            }
            for (const auto& opt : n.choices) {
                if (find_index(opt.target) < 0) {
                    rep.errors.push_back("Missing choice target '" + opt.target + "' at " + n.id);
                }
            }
        } else if (n.kind == NodeKind::Bg) {
            fs::path p = fs::path(base_dir) / "assets/bg" / (n.arg1 + ".png");
            if (!fs::exists(p) && missing_bgs.insert(n.arg1).second) {
                rep.warnings.push_back("Missing background asset: " + p.string());
            }
        } else if (n.kind == NodeKind::CharShow) {
            fs::path p = fs::path(base_dir) / "assets/chars" / (n.arg1 + "_" + n.arg3 + ".png");
            if (!fs::exists(p) && missing_chars.insert(n.arg1 + "_" + n.arg3).second) {
                rep.warnings.push_back("Missing portrait asset: " + p.string());
            }
        } else if (n.kind == NodeKind::Ending) {
            ending_ids.insert(n.arg1);
        }
    }

    rep.all_endings.assign(ending_ids.begin(), ending_ids.end());

    // BFS reachability check over (node_index, serialized_vars)
    struct State {
        int idx;
        VarMap vars;
    };
    std::queue<State> q;
    std::set<std::string> visited;
    std::set<std::string> reached;

    auto enqueue = [&](int idx, const VarMap& vars) {
        if (idx < 0 || idx >= static_cast<int>(nodes_.size())) {
            return;
        }
        std::string key = std::to_string(idx) + "|" + serialize_vars(vars);
        if (visited.insert(key).second && visited.size() < 40000) {
            q.push({idx, vars});
        }
    };

    enqueue(0, {});
    while (!q.empty()) {
        State st = std::move(q.front());
        q.pop();
        const auto& n = nodes_[st.idx];
        switch (n.kind) {
            case NodeKind::Ending:
                reached.insert(n.arg1);
                break;
            case NodeKind::Goto:
                enqueue(find_index(n.arg1), st.vars);
                break;
            case NodeKind::JumpIf:
                if (eval_condition(n.condition, st.vars)) {
                    enqueue(find_index(n.arg1), st.vars);
                } else {
                    enqueue(st.idx + 1, st.vars);
                }
                break;
            case NodeKind::Choice:
                for (const auto& opt : n.choices) {
                    if (eval_condition(opt.condition, st.vars)) {
                        VarMap next = st.vars;
                        apply_effects(opt.effects, next);
                        enqueue(find_index(opt.target), next);
                    }
                }
                break;
            case NodeKind::Filter:
                if (!n.arg2.empty()) {
                    apply_effects(parse_effects(n.arg2), st.vars);
                }
                enqueue(st.idx + 1, st.vars);
                break;
            default:
                enqueue(st.idx + 1, st.vars);
                break;
        }
    }

    rep.reachable_endings.assign(reached.begin(), reached.end());
    for (const auto& eid : rep.all_endings) {
        if (reached.count(eid) == 0) {
            rep.errors.push_back("Unreachable ending: " + eid);
        }
    }
    rep.ok = rep.errors.empty();
    return rep;
}

} // namespace vn

