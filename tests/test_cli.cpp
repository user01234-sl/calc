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

TEST_CASE("usage text mentions the program name and options") {
    const std::string text = calc::usage("calc-tui");
    CHECK(text.find("calc-tui") != std::string::npos);
    CHECK(text.find("--eval") != std::string::npos);
    CHECK(text.find("--help") != std::string::npos);
}
