#include "calc.hpp"

#include "ftxui/component/component.hpp"
#include "ftxui/component/screen_interactive.hpp"
#include "ftxui/dom/elements.hpp"
#include "ftxui/screen/screen.hpp"

#include <sstream>
#include <string>
#include <vector>

using namespace ftxui;

namespace {

std::string format_double(double v) {
    std::ostringstream os;
    os.precision(10);
    os << v;
    return os.str();
}

struct HistoryEntry {
    std::string expr;
    std::string result;
};

} // namespace

int main() {
    auto screen = ScreenInteractive::TerminalOutput();

    calc::Engine engine;

    std::string input;
    std::string status = "Type an expression to begin.";
    bool has_result = false;
    bool last_was_error = false;

    // --- History ---------------------------------------------------------
    std::vector<HistoryEntry> history;
    std::size_t history_pos = 0;  // == history.size() means "editing a new line"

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

        // Input line.
        content.push_back(separator());
        content.push_back(hbox({
            text(" > ") | bold | color(Color::Cyan),
            text(input),
        }));

        // Footer help.
        content.push_back(separator());
        content.push_back(
            text(" Enter: evaluate    Up/Down: history    :help commands    Esc: quit ") |
            color(Color::GrayDark) | hcenter);

        return vbox(std::move(content)) | border | flex;
    });

    // Append to history (and reset navigation to the newest position).
    auto push_history = [&](const std::string& expr, const std::string& result) {
        history.push_back({expr, result});
        history_pos = history.size();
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
            screen.ExitLoopClosure()();
            return true;
        }

        // Recall older entries.
        if (e == Event::ArrowUp) {
            if (!history.empty() && history_pos > 0) {
                --history_pos;
                input = history[history_pos].expr;
            }
            return true;
        }

        // Move back toward the (empty) new line.
        if (e == Event::ArrowDown) {
            if (history_pos < history.size()) {
                ++history_pos;
                input = (history_pos == history.size()) ? "" : history[history_pos].expr;
            }
            return true;
        }

        if (e == Event::Return) {
            if (!input.empty()) {
                if (input[0] == ':') {
                    handle_command(input);
                } else {
                    std::string result_str = "error";
                    if (auto result = engine.evaluate(input)) {
                        result_str = format_double(*result);
                        status = "= " + result_str;
                        last_was_error = false;
                    } else {
                        status = "Error: invalid expression";
                        last_was_error = true;
                    }
                    has_result = true;
                    push_history(input, result_str);
                }
                input.clear();
            }
            return true;
        }

        if (e == Event::Backspace && !input.empty()) {
            input.pop_back();
            return true;
        }

        if (e.is_character()) {
            input += e.character();
            return true;
        }

        return false;
    });

    screen.Loop(component);
    return 0;
}
