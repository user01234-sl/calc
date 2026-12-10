#pragma once
#include <cctype>
#include <string>
#include <vector>

namespace calc {

// Parsed command line. `error` is non-empty when the arguments are invalid.
struct CliOptions {
    enum class Mode { Interactive, Evaluate };

    Mode mode = Mode::Interactive;
    std::string expression;  // set when mode == Evaluate
    bool show_help = false;
    bool show_version = false;
    std::string error;
};

namespace detail {

// "-3" and "-.5" are expressions, not options.
inline bool looks_like_negative_number(const std::string& arg) {
    return arg.size() > 1 && arg[0] == '-' &&
           (std::isdigit(static_cast<unsigned char>(arg[1])) || arg[1] == '.');
}

} // namespace detail

// Parse arguments (argv[0] excluded).
//
//   calc-tui                  interactive
//   calc-tui "1 + 2"          batch (positional args are joined with spaces)
//   calc-tui -e "pi * 2"      batch
//   calc-tui -- -3 + 1        batch, expression starting with '-'
inline CliOptions parse_cli(const std::vector<std::string>& args) {
    CliOptions opts;
    bool positional_only = false;
    bool eval_flag_used = false;

    auto fail = [&](const std::string& message) {
        opts.error = message;
    };

    auto add_expression_part = [&](const std::string& part) {
        if (opts.mode == CliOptions::Mode::Interactive) {
            opts.mode = CliOptions::Mode::Evaluate;
            opts.expression = part;
        } else {
            opts.expression += " ";
            opts.expression += part;
        }
    };

    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& arg = args[i];

        if (!positional_only && arg == "--") {
            positional_only = true;
            continue;
        }

        if (!positional_only && (arg == "-h" || arg == "--help")) {
            opts.show_help = true;
            return opts;
        }

        if (!positional_only && (arg == "-v" || arg == "--version")) {
            opts.show_version = true;
            return opts;
        }

        if (!positional_only && (arg == "-e" || arg == "--eval")) {
            if (i + 1 >= args.size()) {
                fail("option '" + arg + "' requires an expression");
                return opts;
            }
            if (opts.mode == CliOptions::Mode::Evaluate) {
                fail("more than one expression given");
                return opts;
            }
            eval_flag_used = true;
            opts.mode = CliOptions::Mode::Evaluate;
            opts.expression = args[++i];
            continue;
        }

        if (!positional_only && arg.size() > 1 && arg[0] == '-' &&
            !detail::looks_like_negative_number(arg)) {
            fail("unknown option '" + arg + "'");
            return opts;
        }

        if (eval_flag_used) {
            fail("unexpected argument '" + arg + "' after --eval");
            return opts;
        }

        add_expression_part(arg);
    }

    if (opts.mode == CliOptions::Mode::Evaluate && opts.expression.empty()) {
        fail("empty expression");
    }

    return opts;
}

inline std::string usage(const std::string& program) {
    return "Usage: " + program + " [options] [expression]\n"
           "\n"
           "A terminal (TUI) calculator. With no expression, starts the TUI.\n"
           "\n"
           "Options:\n"
           "  -e, --eval EXPR   Evaluate EXPR, print the result, and exit\n"
           "  -h, --help        Show this help and exit\n"
           "  -v, --version     Show version information and exit\n"
           "      --            Treat the remaining arguments as the expression\n"
           "\n"
           "Examples:\n"
           "  " + program + "                  # interactive\n"
           "  " + program + " \"pi * 2\"         # batch\n"
           "  " + program + " 1 + 2            # arguments are joined\n"
           "  " + program + " -- -3 + 1        # expression starting with '-'\n";
}

} // namespace calc
