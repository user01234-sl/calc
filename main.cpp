#include "calc.hpp"
#include "cli.hpp"
#include "clipboard.hpp"
#include "commands.hpp"
#include "line_editor.hpp"
#include "session.hpp"

#include "ftxui/component/component.hpp"
#include "ftxui/component/screen_interactive.hpp"
#include "ftxui/dom/elements.hpp"
#include "ftxui/screen/screen.hpp"

#include <cstdio>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include <unistd.h>

#ifndef CALC_VERSION
#define CALC_VERSION "0.0.0"
#endif

using namespace ftxui;

namespace {

// Default-float formatting with `precision` significant digits (the -p
// option, default 10). -0 is normalized to 0 so scripts see "0".
std::string format_double(double v, int precision = 10) {
    if (v == 0.0) {
        v = 0.0;
    }
    std::ostringstream os;
    os.precision(static_cast<std::streamsize>(precision));
    os << v;
    return os.str();
}

std::string count_phrase(std::size_t n, const char* singular, const char* plural) {
    return std::to_string(n) + " " + (n == 1 ? singular : plural);
}

// Names that exist without being user variables; :del explains these
// instead of claiming they are missing.
bool is_builtin_name(const std::string& name) {
    return name == "pi" || name == "e" || name == "epsilon" || name == "inf" ||
           name == "ans";
}

std::string trimmed(const std::string& text) {
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return "";
    }
    const std::size_t last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

std::string program_name(const char* argv0) {
    const std::string path = (argv0 != nullptr) ? argv0 : "calc-tui";
    const std::size_t slash = path.find_last_of('/');
    const std::string name =
        (slash == std::string::npos) ? path : path.substr(slash + 1);
    return name.empty() ? "calc-tui" : name;
}

// Restore variables and `ans` from persisted state. Invalid entries
// (e.g. a hand-edited file naming a constant) are silently skipped by
// Engine::set_variable.
void apply_session(calc::Engine& engine, const calc::SessionState& state) {
    for (const auto& [name, value] : state.variables) {
        engine.set_variable(name, value);
    }
    if (state.has_ans) {
        engine.set_ans(state.ans);
    }
}

void load_saved_state(calc::Engine& engine, const std::string& state_path) {
    if (auto saved = calc::load_session(state_path)) {
        apply_session(engine, *saved);
    }
}

// Batch mode: print the result and exit (0 ok, 1 evaluation error).
// Saved variables/`ans` are loaded so `calc-tui "x * 2"` sees state from
// earlier interactive sessions, but batch runs never modify the file.
int run_batch(const std::string& program, const std::string& expression,
              int precision, const std::string& state_path) {
    calc::Engine engine;
    load_saved_state(engine, state_path);
    const auto result = engine.evaluate(expression);
    if (!result) {
        std::cerr << program << ": " << engine.last_error() << "\n";
        return 1;
    }
    std::cout << format_double(*result, precision) << "\n";
    return 0;
}

// Stdin mode ("-", "--stdin", or piped input with no arguments): evaluate
// each non-blank, non-comment line in order, sharing one engine so
// assignments carry across lines. Results go to stdout, errors (with the
// physical line number) to stderr; processing continues after an error
// and the exit code is 1 if any line failed. Like batch mode, the saved
// state file is only read, never written.
int run_stdin(const std::string& program, int precision,
              const std::string& state_path) {
    calc::Engine engine;
    load_saved_state(engine, state_path);

    std::string line;
    std::size_t lineno = 0;
    bool any_error = false;
    while (std::getline(std::cin, line)) {
        ++lineno;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();  // tolerate CRLF input
        }
        const std::string expr = trimmed(line);
        if (expr.empty() || expr.front() == '#') {
            continue;  // blank line or comment
        }
        if (const auto result = engine.evaluate(expr)) {
            std::cout << format_double(*result, precision) << "\n";
        } else {
            std::cerr << program << ": line " << lineno << ": "
                      << engine.last_error() << "\n";
            any_error = true;
        }
    }
    return any_error ? 1 : 0;
}

struct HistoryEntry {
    std::string expr;
    std::string result;
};

} // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }

    const std::string program = program_name(argc > 0 ? argv[0] : nullptr);
    const calc::CliOptions options = calc::parse_cli(args);

    if (options.show_help) {
        std::cout << calc::usage(program);
        return 0;
    }
    if (options.show_version) {
        std::cout << program << " " << CALC_VERSION << "\n";
        return 0;
    }
    if (!options.error.empty()) {
        std::cerr << program << ": " << options.error << "\n\n"
                  << calc::usage(program);
        return 2;
    }
    // --no-state (or CALC_TUI_STATE=off) gives this run an empty path:
    // nothing is loaded, and interactive mode saves nothing either.
    const std::string run_state_path =
        options.no_state ? "" : calc::session_state_path();

    if (options.mode == calc::CliOptions::Mode::Evaluate) {
        return run_batch(program, options.expression, options.precision,
                         run_state_path);
    }
    if (options.mode == calc::CliOptions::Mode::Stdin) {
        return run_stdin(program, options.precision, run_state_path);
    }
    // No arguments but stdin is piped: behave like --stdin instead of
    // trying to draw a TUI into a pipe.
    if (::isatty(STDIN_FILENO) == 0) {
        return run_stdin(program, options.precision, run_state_path);
    }

    auto screen = ScreenInteractive::TerminalOutput();

    calc::Engine engine;

    calc::LineEditor input;
    std::string status = "Type an expression to begin.";
    bool has_result = false;
    bool last_was_error = false;

    // --- History ---------------------------------------------------------
    std::vector<HistoryEntry> history;
    std::size_t history_pos = 0;  // == history.size() means "editing a new line"

    // --- Persisted session ----------------------------------------------
    // Restore variables, `ans`, and history from the previous run, then
    // save after every evaluated/command line (best-effort: a failed
    // write never disturbs the UI).
    const std::string state_path = run_state_path;
    if (auto saved = calc::load_session(state_path)) {
        apply_session(engine, *saved);
        for (const auto& entry : saved->history) {
            history.push_back({entry.expr, entry.result});
        }
        history_pos = history.size();
        status = "Restored " +
                 count_phrase(engine.variables().size(), "variable",
                              "variables") +
                 " and " +
                 count_phrase(history.size(), "history entry",
                              "history entries") +
                 ".";
    }

    auto persist = [&] {
        if (state_path.empty()) {
            return;  // persistence disabled (CALC_TUI_STATE=off)
        }
        calc::SessionState state;
        state.variables = engine.variables();
        state.ans = engine.ans();
        state.has_ans = true;
        state.history.reserve(history.size());
        for (const auto& entry : history) {
            state.history.push_back({entry.expr, entry.result});
        }
        (void)calc::save_session(state_path, state);
    };

    auto renderer = Renderer([&] {
        // Status / result line.
        Color status_color = Color::GrayDark;
        if (has_result) {
            status_color = last_was_error ? Color::Red : Color::Green;
        }

        Elements content;
        content.push_back(text(" C++ TUI Calculator ") | bold | color(Color::Cyan) | hcenter);
        content.push_back(separator());
        // Status may be multi-line (:help, :vars, :state, ...); render one
        // element per line so FTXUI does not collapse the newlines.
        {
            std::istringstream lines(status);
            std::string one;
            bool any = false;
            while (std::getline(lines, one)) {
                content.push_back(text(one.empty() ? " " : one) |
                                  color(status_color));
                any = true;
            }
            if (!any) {
                content.push_back(text(" ") | color(status_color));
            }
        }

        // Variables panel.
        if (!engine.variables().empty()) {
            content.push_back(separator());
            content.push_back(text("Variables") | bold | color(Color::Blue));
            for (const auto& [name, value] : engine.variables()) {
                content.push_back(
                    text("  " + name + " = " +
                         format_double(value, options.precision)) |
                    color(Color::Yellow));
            }
        }

        // History panel (most recent 5).
        if (!history.empty()) {
            content.push_back(separator());
            content.push_back(text("History") | bold | color(Color::Blue));

            constexpr std::size_t kMaxShown = 5;
            const std::size_t start =
                history.size() > kMaxShown ? history.size() - kMaxShown : 0;
            for (std::size_t i = start; i < history.size(); ++i) {
                const std::string line = history[i].result.empty()
                    ? "  " + history[i].expr
                    : "  " + history[i].expr + "  =  " + history[i].result;
                content.push_back(text(line) | color(Color::GrayDark));
            }
        }

        // Input line, with a block cursor so mid-line editing is visible.
        content.push_back(separator());
        const std::string& line = input.text();
        const std::size_t pos = input.cursor();
        Elements input_parts;
        input_parts.push_back(text(" > ") | bold | color(Color::Cyan));
        if (pos > 0) {
            input_parts.push_back(text(line.substr(0, pos)));
        }
        if (pos < line.size()) {
            input_parts.push_back(text(std::string(1, line[pos])) | inverted);
            if (pos + 1 < line.size()) {
                input_parts.push_back(text(line.substr(pos + 1)));
            }
        } else {
            input_parts.push_back(text(" ") | inverted);
        }
        content.push_back(hbox(std::move(input_parts)));

        // Footer help.
        content.push_back(separator());
        content.push_back(
            text(" Enter: evaluate   Up/Down: history   Left/Right: edit   :help   Esc: quit ") |
            color(Color::GrayDark) | hcenter);

        return vbox(std::move(content)) | border | flex;
    });

    // Append to history (and reset navigation to the newest position).
    // Every state-changing action funnels through here (evaluations and
    // commands alike), so this is also where the session is saved --
    // which is what makes ":clear"/":del" take effect on disk too.
    auto push_history = [&](const std::string& expr, const std::string& result) {
        history.push_back({expr, result});
        history_pos = history.size();
        persist();
    };

    // Handle a ":command" line. Sets `status`; some commands exit.
    // Parsing/aliases/help live in commands.hpp; this lambda executes the
    // canonical command against the engine/history.
    auto handle_command = [&](const std::string& line) {
        const calc::ParsedCommand parsed = calc::parse_command(line);
        const std::string& cmd = parsed.name;
        const std::vector<std::string>& args = parsed.args;

        has_result = true;
        last_was_error = false;
        // Commands that erase history must not record themselves, or the
        // just-cleared history would immediately reappear in the file.
        bool record_history = true;

        auto usage_error = [&](const std::string& usage) {
            status = "Usage: " + usage;
            last_was_error = true;
        };
        auto clear_history_only = [&] {
            history.clear();
            history_pos = 0;
            record_history = false;
            status = "Cleared history.";
        };

        if (!parsed.known()) {
            status = "Unknown command ':" + cmd + "'.";
            if (const auto suggestion = calc::suggest_command(cmd)) {
                status += " Did you mean :" + *suggestion + "?";
            }
            status += " Try :help.";
            last_was_error = true;
        } else if (*parsed.canonical == "help") {
            if (args.size() > 1) {
                usage_error(":help [command]");
            } else if (args.empty()) {
                status = calc::command_help();
            } else if (const auto topic =
                           calc::command_help_for(args.front())) {
                status = *topic;
            } else {
                status = "No help for ':" + args.front() + "'.";
                if (const auto suggestion =
                        calc::suggest_command(args.front())) {
                    status += " Did you mean :" + *suggestion + "?";
                }
                last_was_error = true;
            }
        } else if (*parsed.canonical == "vars") {
            if (!args.empty()) {
                usage_error(":vars");
            } else if (engine.variables().empty()) {
                status = "No variables defined.";
            } else {
                std::string s = "Variables:";
                for (const auto& [name, value] : engine.variables()) {
                    s += "\n  " + name + " = " +
                         format_double(value, options.precision);
                }
                status = s;
            }
        } else if (*parsed.canonical == "del") {
            if (args.empty()) {
                usage_error(":del <name>...");
            } else {
                std::vector<std::string> deleted;
                std::vector<std::string> problems;
                for (const std::string& name : args) {
                    if (engine.remove_variable(name)) {
                        deleted.push_back(name);
                    } else if (is_builtin_name(name)) {
                        problems.push_back("'" + name +
                                           "' is built in and cannot be deleted");
                    } else {
                        problems.push_back("no such variable '" + name + "'");
                    }
                }
                status.clear();
                if (!deleted.empty()) {
                    status = "Deleted: ";
                    for (std::size_t i = 0; i < deleted.size(); ++i) {
                        status += (i == 0 ? "" : ", ") + deleted[i];
                    }
                    status += ".";
                }
                if (!problems.empty()) {
                    if (!status.empty()) {
                        status += "\n";
                    }
                    for (std::size_t i = 0; i < problems.size(); ++i) {
                        status += (i == 0 ? "" : "\n") + problems[i] + ".";
                    }
                    last_was_error = true;
                }
            }
        } else if (*parsed.canonical == "clear") {
            if (args.size() > 1) {
                usage_error(":clear [vars|history|all]");
            } else if (args.empty() ||
                       calc::to_lower_copy(args.front()) == "vars") {
                engine.clear();
                status = "Cleared all variables (history kept).";
            } else if (calc::to_lower_copy(args.front()) == "history") {
                clear_history_only();
            } else if (calc::to_lower_copy(args.front()) == "all") {
                engine.clear();
                clear_history_only();
                status = "Cleared all variables and history.";
            } else {
                usage_error(":clear [vars|history|all]");
            }
        } else if (*parsed.canonical == "clearhistory") {
            if (!args.empty()) {
                usage_error(":clearhistory");
            } else {
                clear_history_only();
            }
        } else if (*parsed.canonical == "history") {
            if (args.size() == 1 &&
                calc::to_lower_copy(args.front()) == "clear") {
                clear_history_only();
            } else if (!args.empty()) {
                usage_error(":history [clear]");
            } else if (history.empty()) {
                status = "History is empty.";
            } else {
                status = "History: " +
                         count_phrase(history.size(), "entry", "entries") +
                         " (Up/Down recalls; :clearhistory clears).";
            }
        } else if (*parsed.canonical == "state") {
            if (!args.empty()) {
                usage_error(":state");
            } else {
                status = "Session state:\n  file: " +
                         (state_path.empty() ? std::string("(off)")
                                             : state_path) +
                         "\n  variables: " +
                         std::to_string(engine.variables().size()) +
                         "   history: " + std::to_string(history.size()) +
                         "\n  ans: " +
                         format_double(engine.ans(), options.precision);
            }
        } else if (*parsed.canonical == "ans") {
            if (!args.empty()) {
                usage_error(":ans");
            } else {
                status = "= " + format_double(engine.ans(), options.precision);
            }
        } else if (*parsed.canonical == "copy") {
            if (!args.empty()) {
                usage_error(":copy");
            } else {
                const std::string text =
                    format_double(engine.ans(), options.precision);
                const calc::CopyResult method =
                    calc::copy_to_clipboard(text, std::cout);
                status = (method == calc::CopyResult::ExternalTool)
                             ? "Copied " + text + " to the clipboard."
                             : "Sent " + text +
                                   " to the terminal clipboard (OSC 52).";
            }
        } else if (*parsed.canonical == "quit") {
            if (!args.empty()) {
                usage_error(":quit");
            } else {
                persist();
                screen.ExitLoopClosure()();
                return;
            }
        }

        if (record_history) {
            push_history(line, "");  // commands are recalled too
        } else {
            // History was just cleared: save that fact (and the cleared
            // variables) instead of recording this command.
            history_pos = history.size();
            persist();
        }
    };

    auto component = CatchEvent(renderer, [&](Event e) {
        if (e == Event::Escape) {
            persist();
            screen.ExitLoopClosure()();
            return true;
        }

        // Recall older entries.
        if (e == Event::ArrowUp) {
            if (!history.empty() && history_pos > 0) {
                --history_pos;
                input.set(history[history_pos].expr);
            }
            return true;
        }

        // Move back toward the (empty) new line.
        if (e == Event::ArrowDown) {
            if (history_pos < history.size()) {
                ++history_pos;
                if (history_pos == history.size()) {
                    input.clear();
                } else {
                    input.set(history[history_pos].expr);
                }
            }
            return true;
        }

        // --- Line editing -----------------------------------------------
        if (e == Event::ArrowLeft) {
            input.left();
            return true;
        }

        if (e == Event::ArrowRight) {
            input.right();
            return true;
        }

        if (e == Event::Home || e == Event::CtrlA) {
            input.home();
            return true;
        }

        if (e == Event::End || e == Event::CtrlE) {
            input.end();
            return true;
        }

        if (e == Event::Delete) {
            input.del();
            return true;
        }

        if (e == Event::CtrlU) {
            input.kill_to_start();
            return true;
        }

        if (e == Event::CtrlK) {
            input.kill_to_end();
            return true;
        }

        if (e == Event::CtrlW) {
            input.delete_word();
            return true;
        }

        if (e == Event::CtrlY) {
            input.yank();
            return true;
        }

        if (e == Event::Return) {
            if (!input.empty()) {
                const std::string line = input.text();
                if (line[0] == ':') {
                    handle_command(line);
                } else {
                    std::string result_str = "error";
                    if (auto result = engine.evaluate(line)) {
                        result_str = format_double(*result, options.precision);
                        status = "= " + result_str;
                        last_was_error = false;
                    } else {
                        status = "Error: " + engine.last_error();
                        last_was_error = true;
                    }
                    has_result = true;
                    push_history(line, result_str);
                }
                input.clear();
            }
            return true;
        }

        if (e == Event::Backspace) {
            input.backspace();
            return true;
        }

        if (e.is_character()) {
            input.insert(e.character());
            return true;
        }

        return false;
    });

    screen.Loop(component);
    return 0;
}
