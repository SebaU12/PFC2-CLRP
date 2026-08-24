#pragma once

#include <iomanip>
#include <sstream>
#include <string>

namespace experiments {

inline std::string json_escape(const std::string &s) {
  std::string out;
  out.reserve(s.size() + 8);
  for (char c : s) {
    if (c == '"') {
      out += "\\\"";
    } else if (c == '\\') {
      out += "\\\\";
    } else if (c == '\n') {
      out += "\\n";
    } else {
      out += c;
    }
  }
  return out;
}

inline std::string json_str(const std::string &s) {
  return std::string("\"") + json_escape(s) + "\"";
}

inline std::string json_dbl(double value) {
  std::ostringstream ss;
  ss << std::fixed << std::setprecision(6) << value;
  return ss.str();
}

} // namespace experiments
