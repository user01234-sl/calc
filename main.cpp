#include "calc.hpp"
#include "cli.hpp"
#include "line_editor.hpp"
#include "session.hpp"

#include "ftxui/component/component.hpp"
#include "ftxui/component/screen_interactive.hpp"
#include "ftxui/dom/elements.hpp"
#include "ftxui/screen/screen.hpp"

#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#ifndef CALC_VERSION
#define CALC_VERSION "0.0.0"
#endif

using namespace ftxui;

namespace {

std::string format_double(double v) {
    std::ostringstream os;
    os.precision(10);
    os << v;
    return os.str();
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

// Batch mode: print the result and exit (0 ok, 1 evaluation error).
// Saved variables/`ans` are loaded so `calc-tui "x * 2"` sees state from
// earlier interactive sessions, but batch runs never modify the file.
int run_batch(const std::string& expression) {
    calc::Engine engine;
    if (auto saved = calc::load_session(calc::session_state_path())) {
        apply_session(engine, *saved);
    }
    const auto result = engine.evaluate(expression);
    if (!result) {
        std::cerr << "calc-tui: " << engine.last_error() << "\n";
        return 1;
    }
    std::cout << format_double(*result) << "\n";
    return 0;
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
    if (options.mode == calc::CliOptions::Mode::Evaluate) {
        return run_batch(options.expression);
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
    const std::string state_path = calc::session_state_path();
    if (auto saved = calc::load_session(state_path)) {
        apply_session(engine, *saved);
        for (const auto& entry : saved->history) {
            history.push_back({entry.expr, entry.result});
        }
        history_pos = history.size();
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
        content.push_back(text(status) | color(status_color));

        // Variables panel.
        if (!engine.variables().empty()) {
            content.push_back(separator());
            content.push_back(text("Variables") | bold | color(Color::Blue));
            for (const auto& [name, value] : engine.variables()) {
                content.push_back(
                    text("  " + name + " = " + format_double(value)) |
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
    auto handle_command = [&](const std::string& line) {
        std::istringstream is(line.substr(1));
        std::string cmd;
        std::string arg;
        is >> cmd;
        is >> arg;

        has_result = true;
        last_was_error = false;

        if (cmd == "help" || cmd == "h" || cmd == "?") {
            status = " :help   :vars   :del <name>   :clear   :quit";
        } else if (cmd == "vars") {
            if (engine.variables().empty()) {
                status = "No variables defined.";
            } else {
                std::string s = "Vars: ";
                for (const auto& [name, value] : engine.variables()) {
                    s += name + "=" + format_double(value) + "  ";
                }
                status = s;
            }
        } else if (cmd == "del") {
            if (arg.empty()) {
                status = "Usage: :del <name>";
                last_was_error = true;
            } else if (engine.remove_variable(arg)) {
                status = "Deleted variable '" + arg + "'.";
            } else {
                status = "No such variable: " + arg;
                last_was_error = true;
            }
        } else if (cmd == "clear") {
            engine.clear();
            status = "Cleared all variables.";
        } else if (cmd == "quit" || cmd == "q" || cmd == "exit") {
            persist();
            screen.ExitLoopClosure()();
            return;
        } else {
            status = "Unknown command ':" + cmd + "'  (try :help)";
            last_was_error = true;
        }

        push_history(line, "");  // commands are recalled too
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

        if (e == Event::Return) {
            if (!input.empty()) {
                const std::string line = input.text();
                if (line[0] == ':') {
                    handle_command(line);
                } else {
                    std::string result_str = "error";
                    if (auto result = engine.evaluate(line)) {
                        result_str = format_double(*result);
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
