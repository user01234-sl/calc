#pragma once
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

namespace calc {

// Persisted calculator state: user variables, `ans`, and input history.
//
// File format (version 1), one record per line:
//   calc-tui-state 1
//   ans <value>
//   var <name> <value>
//   hist <expression>\t<result>      (both fields backslash-escaped)
// Numbers are written with 17 significant digits so doubles round-trip
// exactly. Unknown or malformed lines after the header are skipped, so a
// damaged file degrades to partial state instead of failing outright; a
// missing file or unrecognized header yields no state at all.
struct SessionState {
    std::map<std::string, double> variables;
    double ans = 0.0;
    bool has_ans = false;

    struct HistoryEntry {
        std::string expr;
        std::string result;  // empty for ":" commands
    };
    std::vector<HistoryEntry> history;
};

inline constexpr std::size_t kMaxHistoryEntries = 1000;

// Where the state file lives:
//   $CALC_TUI_STATE          explicit override ("off" disables persistence)
//   $XDG_STATE_HOME/calc-tui/state
//   $HOME/.local/state/calc-tui/state
// Returns "" when persistence is disabled or no home directory is known.
inline std::string session_state_path() {
    if (const char* override_path = std::getenv("CALC_TUI_STATE")) {
        if (std::string(override_path) == "off") {
            return "";
        }
        if (override_path[0] != '\0') {
            return override_path;
        }
    }
    if (const char* xdg = std::getenv("XDG_STATE_HOME")) {
        // The XDG spec requires absolute paths; ignore relative ones.
        if (xdg[0] == '/') {
            return std::string(xdg) + "/calc-tui/state";
        }
    }
    if (const char* home = std::getenv("HOME")) {
        if (home[0] != '\0') {
            return std::string(home) + "/.local/state/calc-tui/state";
        }
    }
    return "";
}

namespace detail {

inline std::string format_number(double value) {
    std::ostringstream os;
    os << std::setprecision(17) << value;
    return os.str();
}

inline bool parse_number(const std::string& token, double& out) {
    try {
        std::size_t pos = 0;
        const double value = std::stod(token, &pos);
        if (pos != token.size()) {
            return false;
        }
        out = value;
        return true;
    } catch (...) {
        return false;
    }
}

// History fields may contain tabs/backslashes if pasted into the editor,
// so escape the characters that are structural in the file format.
inline std::string escape_field(const std::string& field) {
    std::string out;
    out.reserve(field.size());
    for (const char c : field) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '\t': out += "\\t"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            default: out.push_back(c); break;
        }
    }
    return out;
}

inline std::optional<std::string> unescape_field(const std::string& field) {
    std::string out;
    out.reserve(field.size());
    for (std::size_t i = 0; i < field.size(); ++i) {
        if (field[i] != '\\') {
            out.push_back(field[i]);
            continue;
        }
        if (i + 1 >= field.size()) {
            return std::nullopt;
        }
        switch (field[++i]) {
            case '\\': out.push_back('\\'); break;
            case 't': out.push_back('\t'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            default: return std::nullopt;
        }
    }
    return out;
}

} // namespace detail

inline std::string serialize_session(const SessionState& state) {
    std::ostringstream os;
    os << "calc-tui-state 1\n";
    if (state.has_ans) {
        os << "ans " << detail::format_number(state.ans) << "\n";
    }
    for (const auto& [name, value] : state.variables) {
        os << "var " << name << ' ' << detail::format_number(value) << "\n";
    }

    // Drop consecutive duplicates (like shells do), then keep only the
    // most recent kMaxHistoryEntries entries.
    std::vector<SessionState::HistoryEntry> kept;
    for (const auto& entry : state.history) {
        if (!kept.empty() && kept.back().expr == entry.expr) {
            continue;
        }
        kept.push_back(entry);
    }
    const std::size_t start =
        kept.size() > kMaxHistoryEntries ? kept.size() - kMaxHistoryEntries : 0;
    for (std::size_t i = start; i < kept.size(); ++i) {
        os << "hist " << detail::escape_field(kept[i].expr) << '\t'
           << detail::escape_field(kept[i].result) << "\n";
    }
    return os.str();
}

inline std::optional<SessionState> parse_session(const std::string& text) {
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || line != "calc-tui-state 1") {
        return std::nullopt;  // missing file content or unknown version
    }

    SessionState state;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();  // tolerate CRLF files
        }

        if (line.rfind("ans ", 0) == 0) {
            std::istringstream ls(line);
            std::string tag;
            std::string token;
            std::string extra;
            double value = 0.0;
            if ((ls >> tag >> token) && !(ls >> extra) &&
                detail::parse_number(token, value)) {
                state.ans = value;
                state.has_ans = true;
            }
        } else if (line.rfind("var ", 0) == 0) {
            std::istringstream ls(line);
            std::string tag;
            std::string name;
            std::string token;
            std::string extra;
            double value = 0.0;
            if ((ls >> tag >> name >> token) && !(ls >> extra) &&
                detail::parse_number(token, value)) {
                state.variables[name] = value;
            }
        } else if (line.rfind("hist ", 0) == 0) {
            const std::string rest = line.substr(5);
            const std::size_t tab = rest.find('\t');
            const std::string expr_field =
                tab == std::string::npos ? rest : rest.substr(0, tab);
            const std::string result_field =
                tab == std::string::npos ? "" : rest.substr(tab + 1);
            auto expr = detail::unescape_field(expr_field);
            auto result = detail::unescape_field(result_field);
            if (expr && result) {
                state.history.push_back({*expr, *result});
            }
        }
        // Unknown/malformed lines are skipped (best-effort recovery).
    }

    if (state.history.size() > kMaxHistoryEntries) {
        state.history.erase(
            state.history.begin(),
            state.history.begin() +
                static_cast<std::ptrdiff_t>(state.history.size() -
                                            kMaxHistoryEntries));
    }
    return state;
}

// Write the state atomically (temp file in the same directory, then
// rename) so an interrupted save cannot corrupt the previous state.
// Returns false on any I/O failure; persistence is best-effort.
inline bool save_session(const std::string& path, const SessionState& state) {
    if (path.empty()) {
        return false;
    }
    const std::filesystem::path file(path);
    std::error_code ec;
    if (file.has_parent_path()) {
        std::filesystem::create_directories(file.parent_path(), ec);
        if (ec) {
            return false;
        }
    }

    std::filesystem::path tmp = file;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::trunc);
        if (!out) {
            return false;
        }
        out << serialize_session(state);
        out.flush();
        if (!out) {
            std::filesystem::remove(tmp, ec);
            return false;
        }
    }
    std::filesystem::rename(tmp, file, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return false;
    }
    return true;
}

// Load state from `path`; std::nullopt if the file is missing, unreadable,
// or is not a recognized state file.
inline std::optional<SessionState> load_session(const std::string& path) {
    if (path.empty()) {
        return std::nullopt;
    }
    std::ifstream in(path);
    if (!in) {
        return std::nullopt;
    }
    std::ostringstream contents;
    contents << in.rdbuf();
    if (in.bad()) {
        return std::nullopt;
    }
    return parse_session(contents.str());
}

} // namespace calc
