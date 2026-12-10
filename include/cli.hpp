#pragma once
#include <cctype>
#include <string>
#include <vector>

namespace calc {

// Parsed command line. `error` is non-empty when the arguments are invalid.
struct CliOptions {
    // Interactive: no expression (the TUI; main() falls back to Stdin when
    // stdin is piped rather than a terminal).
    // Evaluate: one expression from argv. Stdin: line-by-line from stdin.
    enum class Mode { Interactive, Evaluate, Stdin };

    Mode mode = Mode::Interactive;
    std::string expression;  // set when mode == Evaluate
    int precision = 10;      // significant digits for printed results (1-17)
    bool no_state = false;   // --no-state: skip persisted session entirely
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

// A valid precision is a plain decimal integer in [1, 17] (17 significant
// digits round-trip a double exactly; more would be noise).
inline bool parse_precision(const std::string& token, int& out) {
    if (token.empty() || token.size() > 2) {
        return false;
    }
    for (const char c : token) {
        if (!std::isdigit(static_cast<unsigned char>(c))) {
            return false;
        }
    }
    const int value = std::stoi(token);
    if (value < 1 || value > 17) {
        return false;
    }
    out = value;
    return true;
}

} // namespace detail

// Parse arguments (argv[0] excluded).
//
//   calc-tui                  interactive (or stdin when piped, see main)
//   calc-tui "1 + 2"          batch (positional args are joined with spaces)
//   calc-tui -e "pi * 2"      batch (--eval=EXPR also works)
//   calc-tui -                batch, expressions read from stdin
//   calc-tui -- -3 + 1        batch, expression starting with '-'
//   Options may be combined: -p 15 --no-state "pi * 2"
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

        if (!positional_only && (arg == "-" || arg == "--stdin")) {
            if (opts.mode == CliOptions::Mode::Evaluate || eval_flag_used) {
                fail("option '" + arg + "' cannot be combined with an expression");
                return opts;
            }
            opts.mode = CliOptions::Mode::Stdin;
            continue;
        }

        if (!positional_only && arg == "--no-state") {
            opts.no_state = true;
            continue;
        }

        if (!positional_only &&
            (arg == "-p" || arg == "--precision" ||
             arg.rfind("--precision=", 0) == 0 ||
             (arg.size() > 2 && arg.rfind("-p", 0) == 0))) {
            std::string token;
            if (arg == "-p" || arg == "--precision") {
                if (i + 1 >= args.size()) {
                    fail("option '" + arg + "' requires a number (1-17)");
                    return opts;
                }
                token = args[++i];
            } else if (arg.rfind("--precision=", 0) == 0) {
                token = arg.substr(std::string("--precision=").size());
            } else {  // -p15
                token = arg.substr(2);
            }
            int value = 0;
            if (!detail::parse_precision(token, value)) {
                fail("invalid precision '" + token + "' (expected 1-17)");
                return opts;
            }
            opts.precision = value;
            continue;
        }

        if (!positional_only && arg.rfind("--eval=", 0) == 0) {
            if (opts.mode == CliOptions::Mode::Stdin) {
                fail("option '--eval' cannot be combined with --stdin");
                return opts;
            }
            if (opts.mode == CliOptions::Mode::Evaluate) {
                fail("more than one expression given");
                return opts;
            }
            const std::string expr = arg.substr(std::string("--eval=").size());
            if (expr.empty()) {
                fail("option '--eval' requires an expression");
                return opts;
            }
            eval_flag_used = true;
            opts.mode = CliOptions::Mode::Evaluate;
            opts.expression = expr;
            continue;
        }

        if (!positional_only && (arg == "-e" || arg == "--eval")) {
            if (i + 1 >= args.size()) {
                fail("option '" + arg + "' requires an expression");
                return opts;
            }
            if (opts.mode == CliOptions::Mode::Stdin) {
                fail("option '" + arg + "' cannot be combined with --stdin");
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
            fail("unknown option '" + arg + "' (try --help)");
            return opts;
        }

        if (eval_flag_used) {
            fail("unexpected argument '" + arg + "' after --eval");
            return opts;
        }

        if (opts.mode == CliOptions::Mode::Stdin) {
            fail("unexpected argument '" + arg + "' with --stdin");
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
           "       " + program + " [options] -           (read from stdin)\n"
           "\n"
           "A terminal (TUI) calculator with persistent variables, ans,\n"
           "and history. In the TUI, type :help for commands.\n"
           "\n"
           "Modes:\n"
           "  (none)            Interactive TUI. When stdin is piped\n"
           "                    (not a terminal), reads expressions\n"
           "                    from stdin instead, like --stdin.\n"
           "  EXPR              Evaluate EXPR, print the result, exit.\n"
           "                    Multiple arguments are joined with spaces.\n"
           "  - , --stdin       Read expressions from stdin, one per line\n"
           "                    (blank lines and #-comments are skipped;\n"
           "                    variables persist across lines).\n"
           "\n"
           "Options:\n"
           "  -e, --eval EXPR   Evaluate EXPR and exit (--eval=EXPR works,\n"
           "                    but cannot be combined with other input)\n"
           "  -p, --precision N Significant digits to print (1-17,\n"
           "                    default 10; -p15 and --precision=N work)\n"
           "      --no-state    Do not load or save persisted variables/\n"
           "                    ans/history for this run\n"
           "  -h, --help        Show this help and exit\n"
           "  -v, --version     Show version information and exit\n"
           "      --            Treat the remaining arguments as the expression\n"
           "\n"
           "Environment:\n"
           "  CALC_TUI_STATE    State file path, or \"off\" to disable\n"
           "                    persistence (default: $XDG_STATE_HOME or\n"
           "                    ~/.local/state, /calc-tui/state)\n"
           "\n"
           "Exit codes: 0 success, 1 expression failed, 2 invalid usage.\n"
           "Results go to stdout; errors go to stderr.\n"
           "\n"
           "Examples:\n"
           "  " + program + "                  # interactive\n"
           "  " + program + " \"pi * 2\"         # 6.283185307\n"
           "  " + program + " -p 3 \"pi * 2\"    # 6.28\n"
           "  " + program + " --eval=\"1 + 2\"   # 3\n"
           "  " + program + " -- -3 + 1        # expression starting with '-'\n"
           "  " + program + " --no-state \"x*2\" # ignore saved variables\n"
           "  printf 'x = 5\\nx * 2\\n' | " + program + " --stdin   # 5, then 10\n";
}

} // namespace calc
