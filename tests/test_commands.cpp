#include "doctest.h"

#include "commands.hpp"

#include <string>

TEST_CASE("parse_command lowercases the name but preserves argument case") {
    const auto p = calc::parse_command(":DEL Xy z");
    CHECK(p.known());
    CHECK(*p.canonical == "del");
    CHECK(p.name == "del");
    REQUIRE(p.args.size() == 2);
    CHECK(p.args[0] == "Xy");
    CHECK(p.args[1] == "z");

    const auto bare = calc::parse_command("HELP del");
    CHECK(bare.known());
    CHECK(*bare.canonical == "help");
    REQUIRE(bare.args.size() == 1);
    CHECK(bare.args[0] == "del");
}

TEST_CASE("command aliases resolve to canonical names") {
    CHECK(calc::canonical_command("h") == std::optional<std::string>("help"));
    CHECK(calc::canonical_command("?") == std::optional<std::string>("help"));
    CHECK(calc::canonical_command("VAR") == std::optional<std::string>("vars"));
    CHECK(calc::canonical_command("variables") ==
          std::optional<std::string>("vars"));
    CHECK(calc::canonical_command("delete") == std::optional<std::string>("del"));
    CHECK(calc::canonical_command("remove") == std::optional<std::string>("del"));
    CHECK(calc::canonical_command("rm") == std::optional<std::string>("del"));
    CHECK(calc::canonical_command("reset") ==
          std::optional<std::string>("clear"));
    CHECK(calc::canonical_command("session") ==
          std::optional<std::string>("state"));
    CHECK(calc::canonical_command("copy") ==
          std::optional<std::string>("copy"));
    CHECK(calc::canonical_command("q") == std::optional<std::string>("quit"));
    CHECK(calc::canonical_command("exit") ==
          std::optional<std::string>("quit"));
    CHECK_FALSE(calc::canonical_command("bogus").has_value());
}

TEST_CASE("empty command lines are unknown, not crashes") {
    const auto colon = calc::parse_command(":");
    CHECK_FALSE(colon.known());
    CHECK(colon.name.empty());
    CHECK_FALSE(calc::parse_command("").known());
    CHECK_FALSE(calc::suggest_command("").has_value());
}

TEST_CASE("suggest_command offers close canonical names only") {
    CHECK(calc::suggest_command("hlep") == std::optional<std::string>("help"));
    CHECK(calc::suggest_command("vr") == std::optional<std::string>("vars"));
    CHECK(calc::suggest_command("clea") ==
          std::optional<std::string>("clear"));
    CHECK(calc::suggest_command("quittt") ==
          std::optional<std::string>("quit"));
    CHECK_FALSE(calc::suggest_command("zzzz").has_value());
    // Already-known spellings never get a suggestion.
    CHECK_FALSE(calc::suggest_command("help").has_value());
    CHECK_FALSE(calc::suggest_command("var").has_value());
}

TEST_CASE("general help lists every command and the key bindings") {
    const std::string help = calc::command_help();
    for (const std::string& command : calc::canonical_commands()) {
        CHECK_MESSAGE(
            help.find(":" + command) != std::string::npos,
            ":help should mention :" << command);
    }
    CHECK(help.find("Ctrl+U/K/W") != std::string::npos);
    CHECK(help.find("ans") != std::string::npos);
}

TEST_CASE("per-command help accepts aliases and rejects unknown topics") {
    const auto del = calc::command_help_for("del");
    REQUIRE(del.has_value());
    CHECK(del->find("Delete") != std::string::npos);
    CHECK(calc::command_help_for("DELETE") == del);
    CHECK(calc::command_help_for("h") == calc::command_help_for("help"));

    const auto clear = calc::command_help_for("clear");
    REQUIRE(clear.has_value());
    CHECK(clear->find("history") != std::string::npos);
    CHECK(clear->find("all") != std::string::npos);

    const auto copy = calc::command_help_for("copy");
    REQUIRE(copy.has_value());
    CHECK(copy->find("clipboard") != std::string::npos);

    CHECK_FALSE(calc::command_help_for("bogus").has_value());
}
