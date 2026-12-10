#include "doctest.h"

#include "cli.hpp"

using calc::CliOptions;
using calc::parse_cli;

TEST_CASE("no arguments means interactive mode") {
    const auto o = parse_cli({});
    CHECK(o.mode == CliOptions::Mode::Interactive);
    CHECK(o.expression.empty());
    CHECK(o.error.empty());
    CHECK_FALSE(o.show_help);
    CHECK_FALSE(o.show_version);
}

TEST_CASE("positional arguments form one expression") {
    const auto o = parse_cli({"1", "+", "2"});
    CHECK(o.mode == CliOptions::Mode::Evaluate);
    CHECK(o.expression == "1 + 2");
    CHECK(o.error.empty());
}

TEST_CASE("--eval takes the next argument as the expression") {
    const auto o = parse_cli({"--eval", "pi * 2"});
    CHECK(o.mode == CliOptions::Mode::Evaluate);
    CHECK(o.expression == "pi * 2");
}

TEST_CASE("--eval without an expression is a usage error") {
    const auto o = parse_cli({"-e"});
    CHECK_FALSE(o.error.empty());
}

TEST_CASE("a flag expression cannot be combined with positional args") {
    const auto o = parse_cli({"-e", "1 + 1", "extra"});
    CHECK_FALSE(o.error.empty());
}

TEST_CASE("two expressions are rejected") {
    const auto from_positional_then_flag = parse_cli({"1 + 1", "-e", "2 + 2"});
    CHECK_FALSE(from_positional_then_flag.error.empty());

    const auto from_two_flags = parse_cli({"-e", "1 + 1", "-e", "2 + 2"});
    CHECK_FALSE(from_two_flags.error.empty());
}

TEST_CASE("unknown options are rejected but negative numbers are expressions") {
    const auto bad = parse_cli({"--bogus"});
    CHECK_FALSE(bad.error.empty());

    const auto negative = parse_cli({"-3", "+", "1"});
    CHECK(negative.error.empty());
    CHECK(negative.expression == "-3 + 1");

    const auto decimal = parse_cli({"-0.5", "*", "2"});
    CHECK(decimal.error.empty());
    CHECK(decimal.expression == "-0.5 * 2");
}

TEST_CASE("-- stops option parsing") {
    const auto o = parse_cli({"--", "-e", "1"});
    CHECK(o.error.empty());
    CHECK(o.mode == CliOptions::Mode::Evaluate);
    CHECK(o.expression == "-e 1");
}

TEST_CASE("help and version short-circuit parsing") {
    const auto help = parse_cli({"-h", "1 + 1"});
    CHECK(help.show_help);
    CHECK(help.mode == CliOptions::Mode::Interactive);

    const auto version = parse_cli({"--version"});
    CHECK(version.show_version);
}

TEST_CASE("an empty positional expression is a usage error") {
    const auto o = parse_cli({""});
    CHECK_FALSE(o.error.empty());
}

TEST_CASE("'-' and '--stdin' select stdin mode") {
    CHECK(parse_cli({"-"}).mode == CliOptions::Mode::Stdin);
    CHECK(parse_cli({"--stdin"}).mode == CliOptions::Mode::Stdin);

    // Stdin mode cannot be combined with an expression.
    CHECK_FALSE(parse_cli({"--stdin", "1 + 1"}).error.empty());
    CHECK_FALSE(parse_cli({"1 + 1", "--stdin"}).error.empty());
    CHECK_FALSE(parse_cli({"--stdin", "--eval=1"}).error.empty());
    CHECK_FALSE(parse_cli({"-e", "1", "-"}).error.empty());

    // ...but after "--", a lone "-" is just an expression again.
    const auto after_dashes = parse_cli({"--", "-"});
    CHECK(after_dashes.error.empty());
    CHECK(after_dashes.mode == CliOptions::Mode::Evaluate);
    CHECK(after_dashes.expression == "-");
}

TEST_CASE("--eval=EXPR form works and validates its value") {
    const auto ok = parse_cli({"--eval=pi * 2"});
    CHECK(ok.error.empty());
    CHECK(ok.mode == CliOptions::Mode::Evaluate);
    CHECK(ok.expression == "pi * 2");
    CHECK_FALSE(parse_cli({"--eval="}).error.empty());
}

TEST_CASE("precision options accept separate, joined, and = forms") {
    CHECK(parse_cli({"-p", "3", "pi"}).precision == 3);
    CHECK(parse_cli({"--precision", "15", "pi"}).precision == 15);
    CHECK(parse_cli({"--precision=17", "pi"}).precision == 17);
    CHECK(parse_cli({"-p5", "pi"}).precision == 5);
    // Untouched by default and usable without an expression (stdin/TUI).
    CHECK(parse_cli({"1 + 1"}).precision == 10);
    CHECK(parse_cli({"-p", "1", "--stdin"}).precision == 1);

    // Missing, out of range, or non-numeric values are usage errors.
    CHECK_FALSE(parse_cli({"-p"}).error.empty());
    CHECK_FALSE(parse_cli({"--precision"}).error.empty());
    CHECK_FALSE(parse_cli({"-p", "0", "1"}).error.empty());
    CHECK_FALSE(parse_cli({"-p", "18", "1"}).error.empty());
    CHECK_FALSE(parse_cli({"-p", "abc", "1"}).error.empty());
    CHECK_FALSE(parse_cli({"--precision=", "1"}).error.empty());
    CHECK_FALSE(parse_cli({"--precision=3.5", "1"}).error.empty());
}

TEST_CASE("--no-state is recorded wherever it appears") {
    const auto batch = parse_cli({"--no-state", "x * 2"});
    CHECK(batch.no_state);
    CHECK(batch.mode == CliOptions::Mode::Evaluate);
    const auto stdin = parse_cli({"--stdin", "--no-state"});
    CHECK(stdin.no_state);
    CHECK(stdin.mode == CliOptions::Mode::Stdin);
    CHECK(parse_cli({"--no-state", "--no-state"}).no_state);
    CHECK_FALSE(parse_cli({"1 + 1"}).no_state);
}

TEST_CASE("usage text mentions the program name and options") {
    const std::string text = calc::usage("calc-tui");
    CHECK(text.find("calc-tui") != std::string::npos);
    CHECK(text.find("--eval") != std::string::npos);
    CHECK(text.find("--help") != std::string::npos);
    CHECK(text.find("--stdin") != std::string::npos);
    CHECK(text.find("--precision") != std::string::npos);
    CHECK(text.find("--no-state") != std::string::npos);
    CHECK(text.find("CALC_TUI_STATE") != std::string::npos);
    CHECK(text.find("Exit codes") != std::string::npos);
}
