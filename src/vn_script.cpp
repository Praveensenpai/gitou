#include "vn_script.hpp"
#include "vn_script_internal.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

namespace vn {

using namespace script_detail;

namespace {

ChoiceOption parse_choice_option(const std::string& raw, std::string& err_out, int line_no) {
    ChoiceOption opt;
    std::string s = trim(raw);
    if (s.rfind("->", 0) == 0) {
        s = trim(s.substr(2));
    }
    std::size_t arrow = s.rfind("=>");
    if (arrow == std::string::npos) {
        err_out = "Line " + std::to_string(line_no) + ": choice missing '=> target'";
        return opt;
    }
    opt.target = trim(s.substr(arrow + 2));
    std::string left = trim(s.substr(0, arrow));

    while (true) {
        std::size_t lb = left.rfind('[');
        std::size_t rb = left.rfind(']');
        if (lb == std::string::npos || rb == std::string::npos || rb < lb) {
            break;
        }
        std::string bracket = trim(left.substr(lb + 1, rb - lb - 1));
        left = trim(left.substr(0, lb));
        if (bracket.rfind("if ", 0) == 0) {
            opt.condition = trim(bracket.substr(3));
        } else {
            auto effs = parse_effects(bracket);
            opt.effects.insert(opt.effects.end(), effs.begin(), effs.end());
        }
    }

    auto parts = split(left, '|');
    if (parts.size() >= 2) {
        opt.jp_text = unquote(parts[0]);
        opt.en_text = unquote(parts[1]);
    } else {
        opt.en_text = unquote(left);
        opt.jp_text = opt.en_text;
    }
    return opt;
}

} // namespace

bool Script::eval_condition(const std::string& expr, const VarMap& vars) {
    std::string cleaned = trim(expr);
    if (cleaned.empty()) {
        return true;
    }
    std::size_t start = 0;
    while (start <= cleaned.size()) {
        std::size_t or_pos = cleaned.find("||", start);
        std::string or_branch = (or_pos == std::string::npos)
                                    ? cleaned.substr(start)
                                    : cleaned.substr(start, or_pos - start);
        bool branch_ok = true;
        std::size_t a_start = 0;
        while (a_start <= or_branch.size()) {
            std::size_t and_pos = or_branch.find("&&", a_start);
            std::string atom = (and_pos == std::string::npos)
                                   ? or_branch.substr(a_start)
                                   : or_branch.substr(a_start, and_pos - a_start);
            if (!eval_atom(atom, vars)) {
                branch_ok = false;
                break;
            }
            if (and_pos == std::string::npos) {
                break;
            }
            a_start = and_pos + 2;
        }
        if (branch_ok) {
            return true;
        }
        if (or_pos == std::string::npos) {
            break;
        }
        start = or_pos + 2;
    }
    return false;
}

void Script::apply_effects(const std::vector<Effect>& effects, VarMap& vars) {
    for (const auto& eff : effects) {
        if (eff.is_add) {
            int delta = std::holds_alternative<int>(eff.value)
                            ? std::get<int>(eff.value)
                            : (std::get<bool>(eff.value) ? 1 : 0);
            vars[eff.var] = get_int(vars, eff.var) + delta;
        } else {
            vars[eff.var] = eff.value;
        }
    }
}

bool Script::load_from_file(const std::string& path, std::string& err_out) {
    std::ifstream in(path);
    if (!in.is_open()) {
        err_out = "Cannot open script file: " + path;
        return false;
    }

    nodes_.clear();
    index_by_id_.clear();
    characters_ = {
        {"ren", "黒崎 蓮", "Ren Kurosaki"},
        {"mio", "白石 澪", "Mio Shiraishi"},
        {"kenichi", "藤森 健一", "Kenichi Fujimori"},
        {"saki", "蒼井 紗季", "Saki Aoi"},
        {"tape", "録音テープ 03:12", "Tape Reel 03:12"},
    };

    std::string pending_id;
    std::string active_filter = "none";
    int auto_id = 0;
    int line_no = 0;
    std::string line;
    bool in_choice = false;

    auto push_node = [&](ScriptNode n) -> bool {
        if (n.id.empty()) {
            n.id = pending_id.empty() ? ("_auto_" + std::to_string(++auto_id)) : pending_id;
        }
        pending_id.clear();
        if (index_by_id_.count(n.id) != 0) {
            err_out = "Duplicate node ID '" + n.id + "' at line " + std::to_string(n.source_line);
            return false;
        }
        index_by_id_[n.id] = static_cast<int>(nodes_.size());
        nodes_.push_back(std::move(n));
        return true;
    };

    while (std::getline(in, line)) {
        ++line_no;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        std::string t = trim(line);
        if (t.empty() || t.rfind("//", 0) == 0) {
            continue;
        }

        if (in_choice && t.rfind("->", 0) == 0) {
            std::string perr;
            ChoiceOption opt = parse_choice_option(t, perr, line_no);
            if (!perr.empty()) {
                err_out = perr;
                return false;
            }
            nodes_.back().choices.push_back(std::move(opt));
            continue;
        }
        in_choice = false;

        if (t.rfind("# ", 0) == 0) {
            pending_id = trim(t.substr(2));
            continue;
        }
        if (t.rfind("choice", 0) == 0) {
            ScriptNode n;
            n.kind = NodeKind::Choice;
            n.source_line = line_no;
            if (!push_node(std::move(n))) {
                return false;
            }
            in_choice = true;
            continue;
        }
        if (t.rfind("say ", 0) == 0) {
            auto parts = split(t.substr(4), '|');
            if (parts.size() < 3) {
                err_out = "Line " + std::to_string(line_no) + ": say needs speaker | jp | en";
                return false;
            }
            ScriptNode n;
            n.kind = NodeKind::Say;
            n.source_line = line_no;
            n.speaker = parts[0];
            n.jp_text = parts[1];
            n.en_text = parts[2];
            n.voice_filter = active_filter;
            std::string id_used = pending_id;
            if (!id_used.empty()) {
                n.voice_file = "assets/voice/" + id_used + ".wav";
            }
            if (!push_node(std::move(n))) {
                return false;
            }
            continue;
        }
        if (t.rfind("narrate ", 0) == 0 || t.rfind("narrate|", 0) == 0) {
            std::string rest = (t.size() > 7) ? t.substr(7) : "";
            auto parts = split(rest, '|');
            if (parts.size() < 2) {
                err_out = "Line " + std::to_string(line_no) + ": narrate needs | jp | en";
                return false;
            }
            ScriptNode n;
            n.kind = NodeKind::Narrate;
            n.source_line = line_no;
            n.speaker = "ren";
            n.jp_text = (parts.size() >= 3) ? parts[1] : parts[0];
            n.en_text = (parts.size() >= 3) ? parts[2] : parts[1];
            n.voice_filter = active_filter;
            if (!pending_id.empty()) {
                n.voice_file = "assets/voice/" + pending_id + ".wav";
            }
            if (!push_node(std::move(n))) {
                return false;
            }
            continue;
        }
        if (t.rfind("goto ", 0) == 0) {
            ScriptNode n;
            n.kind = NodeKind::Goto;
            n.source_line = line_no;
            n.arg1 = trim(t.substr(5));
            if (!push_node(std::move(n))) {
                return false;
            }
            continue;
        }
        if (t.rfind("jump_if ", 0) == 0) {
            std::string rest = trim(t.substr(8));
            std::size_t arrow = rest.rfind("=>");
            if (arrow == std::string::npos) {
                err_out = "Line " + std::to_string(line_no) + ": jump_if missing '=> target'";
                return false;
            }
            ScriptNode n;
            n.kind = NodeKind::JumpIf;
            n.source_line = line_no;
            n.condition = trim(rest.substr(0, arrow));
            n.arg1 = trim(rest.substr(arrow + 2));
            if (!push_node(std::move(n))) {
                return false;
            }
            continue;
        }
        if (t[0] == '@') {
            std::istringstream iss(t.substr(1));
            std::string cmd;
            iss >> cmd;
            ScriptNode n;
            n.source_line = line_no;
            if (cmd == "scene") {
                n.kind = NodeKind::Scene;
                iss >> n.arg1;
            } else if (cmd == "bg") {
                n.kind = NodeKind::Bg;
                iss >> n.arg1;
            } else if (cmd == "ambient") {
                n.kind = NodeKind::Ambient;
                iss >> n.arg1;
            } else if (cmd == "sfx") {
                n.kind = NodeKind::Sfx;
                iss >> n.arg1;
            } else if (cmd == "char") {
                n.kind = NodeKind::CharShow;
                iss >> n.arg1 >> n.arg2 >> n.arg3;
            } else if (cmd == "hide") {
                n.kind = NodeKind::CharHide;
                iss >> n.arg1;
            } else if (cmd == "shake") {
                n.kind = NodeKind::Shake;
            } else if (cmd == "flash") {
                n.kind = NodeKind::Flash;
            } else if (cmd == "filter") {
                n.kind = NodeKind::Filter;
                iss >> n.arg1;
                active_filter = n.arg1.empty() ? "none" : n.arg1;
            } else if (cmd == "set" || cmd == "add") {
                std::string eff_str = t.substr(1);
                n.kind = NodeKind::Filter;
                n.arg1 = active_filter;
                n.arg2 = eff_str;
            } else if (cmd == "ending") {
                auto parts = split(t.substr(7), '|');
                n.kind = NodeKind::Ending;
                if (parts.size() >= 3) {
                    n.arg1 = parts[0];
                    n.jp_text = parts[1];
                    n.en_text = parts[2];
                } else if (parts.size() >= 1) {
                    n.arg1 = parts[0];
                    n.jp_text = parts[0];
                    n.en_text = parts[0];
                }
            } else {
                err_out = "Line " + std::to_string(line_no) + ": unknown directive @" + cmd;
                return false;
            }
            if (!push_node(std::move(n))) {
                return false;
            }
            continue;
        }

        err_out = "Line " + std::to_string(line_no) + ": unrecognized syntax: " + t;
        return false;
    }

    if (nodes_.empty()) {
        err_out = "Script is empty.";
        return false;
    }
    return true;
}


} // namespace vn
