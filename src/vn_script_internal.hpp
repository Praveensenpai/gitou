#pragma once

#include "vn_script.hpp"

#include <string>
#include <vector>

namespace vn::script_detail {

std::string trim(const std::string& s);
std::vector<std::string> split(const std::string& s, char delim);
std::string unquote(const std::string& raw);
std::vector<Effect> parse_effects(const std::string& block);
int get_int(const VarMap& vars, const std::string& name);
bool get_bool(const VarMap& vars, const std::string& name);
bool eval_atom(const std::string& raw, const VarMap& vars);
int count_words(const std::string& s);
int count_utf8_codepoints(const std::string& s);
std::string serialize_vars(const VarMap& vars);

} // namespace vn::script_detail
