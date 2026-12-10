#pragma once
#include <algorithm>
#include <cctype>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace calc {

// Parsing and help text for interactive ":" commands, kept header-only and
// FTXUI-free (like cli.hpp/session.hpp) so it can be unit-tested without a
// terminal. main.cpp interprets the canonical command; this header owns
// tokenizing, alias resolution, typo suggestions, and help strings.

inline std::string to_lower_copy(const std::string& text) {
    std::string out = text;
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

// Canonical names, in help order.
inline const std::vector<std::string>& canonical_commands() {
    static const std::vector<std::string> commands = {
        "help", "vars", "del", "clear", "clearhistory",
        "history", "state", "ans", "copy", "quit"};
    return commands;
}

// Every accepted spelling (canonical names plus aliases).
inline const std::vector<std::string>& command_aliases() {
    static const std::vector<std::string> aliases = {
        "help", "h", "?",
        "vars", "var", "variables",
        "del", "delete", "remove", "rm",
        "clear", "reset",
        "clearhistory",
        "history",
        "state", "session",
        "ans",
        "copy",
        "quit", "q", "exit"};
    return aliases;
}

// Map any accepted spelling (case-insensitive) to its canonical command.
inline std::optional<std::string> canonical_command(const std::string& raw_name) {
    const std::string name = to_lower_copy(raw_name);
    if (name == "help" || name == "h" || name == "?") return "help";
    if (name == "vars" || name == "var" || name == "variables") return "vars";
    if (name == "del" || name == "delete" || name == "remove" || name == "rm") return "del";
    if (name == "clear" || name == "reset") return "clear";
    if (name == "clearhistory") return "clearhistory";
    if (name == "history") return "history";
    if (name == "state" || name == "session") return "state";
    if (name == "ans") return "ans";
    if (name == "copy") return "copy";
    if (name == "quit" || name == "q" || name == "exit") return "quit";
    return std::nullopt;
}

struct ParsedCommand {
    std::string name;                          // as typed, lowercased
    std::optional<std::string> canonical;      // nullopt when unknown
    std::vector<std::string> args;             // case preserved

    bool known() const { return canonical.has_value(); }
};

// Parse a line starting with ':' (the colon is optional here). The command
// name is lowercased; arguments keep their case (variable names matter).
inline ParsedCommand parse_command(const std::string& line) {
    const std::string rest =
        (!line.empty() && line.front() == ':') ? line.substr(1) : line;
    std::istringstream in(rest);
    std::string raw;
    if (!(in >> raw)) {
        return ParsedCommand{"", std::nullopt, {}};
    }
    ParsedCommand parsed;
    parsed.name = to_lower_copy(raw);
    parsed.canonical = canonical_command(parsed.name);
    std::string arg;
    while (in >> arg) {
        parsed.args.push_back(arg);
    }
    return parsed;
}

namespace detail {

inline int edit_distance(const std::string& a, const std::string& b) {
    std::vector<std::vector<int>> dp(a.size() + 1,
                                     std::vector<int>(b.size() + 1, 0));
    for (std::size_t i = 0; i <= a.size(); ++i) dp[i][0] = static_cast<int>(i);
    for (std::size_t j = 0; j <= b.size(); ++j) dp[0][j] = static_cast<int>(j);
    for (std::size_t i = 1; i <= a.size(); ++i) {
        for (std::size_t j = 1; j <= b.size(); ++j) {
            const int cost = a[i - 1] == b[j - 1] ? 0 : 1;
            int best = dp[i - 1][j] + 1;                    // delete
            best = std::min(best, dp[i][j - 1] + 1);        // insert
            best = std::min(best, dp[i - 1][j - 1] + cost); // substitute
            dp[i][j] = best;
        }
    }
    return dp[a.size()][b.size()];
}

} // namespace detail

// Best "did you mean" candidate for a mistyped command name (canonical
// form), or nullopt when nothing is close (edit distance > 2). Known
// spellings need no suggestion.
inline std::optional<std::string> suggest_command(const std::string& raw_name) {
    const std::string name = to_lower_copy(raw_name);
    if (name.empty() || canonical_command(name).has_value()) {
        return std::nullopt;
    }
    std::optional<std::string> best;
    int best_distance = 3;  // accept distance <= 2 only
    for (const std::string& alias : command_aliases()) {
        const int distance = detail::edit_distance(name, alias);
        if (distance < best_distance) {
            best_distance = distance;
            best = canonical_command(alias);
        }
    }
    return best;
}

// Full command list shown by ":help". Lines are kept short enough for
// narrow terminals and are rendered one element per line by the TUI.
inline std::string command_help() {
    return "Commands (try :help <command> for details):\n"
           "  :help [command]    Show help\n"
           "  :vars              List variables\n"
           "  :del <name>...     Delete variable(s)\n"
           "  :clear [vars|history|all]\n"
           "                     Clear vars/history/both (bare :clear = vars)\n"
           "  :clearhistory      Clear input history\n"
           "  :history           Show history count\n"
           "  :state             Show saved-state file and counts\n"
           "  :ans               Show last result\n"
           "  :copy              Copy last result to the clipboard\n"
           "  :quit              Exit (Esc also exits)\n"
           "\n"
           "Keys: Enter evaluate | Up/Down history | Left/Right edit\n"
           "      Home/End or Ctrl+A/E | Ctrl+U/K/W kill, Ctrl+Y paste\n"
           "Tip: x = 5 defines x; ans is the last result.";
}

// Per-command help for ":help <command>" (aliases accepted). nullopt when
// the topic is not a known command.
inline std::optional<std::string> command_help_for(const std::string& topic) {
    const auto canonical = canonical_command(topic);
    if (!canonical.has_value()) {
        return std::nullopt;
    }
    if (*canonical == "help") {
        return std::string(":help [command]\n"
                           "  Show this help, or details for one command.\n"
                           "  Aliases: :h, :?");
    }
    if (*canonical == "vars") {
        return std::string(":vars\n"
                           "  List all variables and values (also shown in\n"
                           "  the Variables panel). Aliases: :var, :variables");
    }
    if (*canonical == "del") {
        return std::string(":del <name>...\n"
                           "  Delete one or more variables, e.g. :del x y.\n"
                           "  Built-ins (pi, e, ans) cannot be deleted.\n"
                           "  Aliases: :delete, :remove, :rm");
    }
    if (*canonical == "clear") {
        return std::string(":clear [vars|history|all]\n"
                           "  :clear / :clear vars  remove all variables\n"
                           "  :clear history        remove saved input history\n"
                           "  :clear all            remove both\n"
                           "  Constants (pi, e) are always kept. Alias: :reset");
    }
    if (*canonical == "clearhistory") {
        return std::string(":clearhistory\n"
                           "  Remove all recalled history, in this session\n"
                           "  and from the saved state file. Also available\n"
                           "  as :clear history and :history clear.");
    }
    if (*canonical == "history") {
        return std::string(":history\n"
                           "  Show how many entries history recall holds.\n"
                           "  :history clear clears it (see :clearhistory).");
    }
    if (*canonical == "state") {
        return std::string(":state\n"
                           "  Show the session state file (variables, ans,\n"
                           "  and history persist there) and entry counts.\n"
                           "  Alias: :session");
    }
    if (*canonical == "ans") {
        return std::string(":ans\n"
                           "  Show the last successful result. Typing any\n"
                           "  expression updates it, e.g. ans * 2.");
    }
    if (*canonical == "copy") {
        return std::string(":copy\n"
                           "  Copy the last result (ans) to the clipboard,\n"
                           "  via termux-clipboard-set/pbcopy/wl-copy/xclip\n"
                           "  if available, else the terminal (OSC 52).");
    }
    if (*canonical == "quit") {
        return std::string(":quit\n"
                           "  Exit the calculator (state is saved first).\n"
                           "  Aliases: :q, :exit. Esc also exits.");
    }
    return std::nullopt;
}

} // namespace calc
