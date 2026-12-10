#include "doctest.h"

#include "session.hpp"

#include <filesystem>
#include <fstream>
#include <string>

namespace {

calc::SessionState sample_state() {
    calc::SessionState s;
    s.variables = {{"r", 7.0}, {"third", 1.0 / 3.0}};
    s.ans = 153.93804;
    s.has_ans = true;
    s.history = {{"r = 7", "7"},
                 {"pi * r^2", "153.93804"},
                 {":vars", ""},  // commands carry an empty result
                 {"1 +\t2", "3"}};  // pasted tab must survive the round-trip
    return s;
}

std::filesystem::path temp_state_path(const char* name) {
    return std::filesystem::temp_directory_path() / name;
}

} // namespace

TEST_CASE("session serialize/parse round-trips variables, ans, and history") {
    const calc::SessionState original = sample_state();
    const auto parsed = calc::parse_session(calc::serialize_session(original));
    REQUIRE(parsed.has_value());

    REQUIRE(parsed->variables.size() == 2);
    CHECK(parsed->variables.at("r") == doctest::Approx(7));
    // 17-digit storage: the value survives bit-for-bit, not just to
    // display precision.
    CHECK(parsed->variables.at("third") == 1.0 / 3.0);
    CHECK(parsed->has_ans);
    CHECK(parsed->ans == doctest::Approx(153.93804));

    REQUIRE(parsed->history.size() == 4);
    CHECK(parsed->history[0].expr == "r = 7");
    CHECK(parsed->history[0].result == "7");
    CHECK(parsed->history[1].expr == "pi * r^2");
    CHECK(parsed->history[2].expr == ":vars");
    CHECK(parsed->history[2].result.empty());
    CHECK(parsed->history[3].expr == "1 +\t2");
}

TEST_CASE("parse_session rejects missing or foreign content") {
    CHECK_FALSE(calc::parse_session("").has_value());
    CHECK_FALSE(calc::parse_session("not a state file\nvar x 1\n").has_value());
    // A newer format version must not be silently misread.
    CHECK_FALSE(calc::parse_session("calc-tui-state 99\nvar x 1\n").has_value());
}

TEST_CASE("parse_session skips malformed lines but keeps valid ones") {
    const auto parsed = calc::parse_session(
        "calc-tui-state 1\n"
        "garbage line\n"
        "var x 5\n"
        "var broken notanumber\n"
        "var y 2 extra tokens\n"
        "ans nope\n"
        "hist good\t42\n"
        "hist bad\\qescape\t42\n");
    REQUIRE(parsed.has_value());
    REQUIRE(parsed->variables.size() == 1);
    CHECK(parsed->variables.at("x") == doctest::Approx(5));
    CHECK_FALSE(parsed->has_ans);
    REQUIRE(parsed->history.size() == 1);
    CHECK(parsed->history[0].expr == "good");
    CHECK(parsed->history[0].result == "42");
}

TEST_CASE("serialize drops consecutive duplicate history entries") {
    calc::SessionState s;
    s.history = {{"1+1", "2"}, {"1+1", "2"}, {"2+2", "4"}, {"1+1", "2"}};
    const auto parsed = calc::parse_session(calc::serialize_session(s));
    REQUIRE(parsed.has_value());
    REQUIRE(parsed->history.size() == 3);  // only the consecutive dup is gone
    CHECK(parsed->history[2].expr == "1+1");
}

TEST_CASE("history is capped at kMaxHistoryEntries, keeping the newest") {
    calc::SessionState s;
    for (int i = 0; i < 1005; ++i) {
        s.history.push_back({"expr" + std::to_string(i), ""});
    }
    const auto parsed = calc::parse_session(calc::serialize_session(s));
    REQUIRE(parsed.has_value());
    CHECK(parsed->history.size() == calc::kMaxHistoryEntries);
    CHECK(parsed->history.front().expr == "expr5");
    CHECK(parsed->history.back().expr == "expr1004");
}

TEST_CASE("save_session/load_session round-trip through a real file") {
    const auto path = temp_state_path("calc-tui-test-session/state");
    std::error_code ec;
    std::filesystem::remove_all(path.parent_path(), ec);

    // Missing file (and its directory) loads as no state.
    CHECK_FALSE(calc::load_session(path.string()).has_value());

    REQUIRE(calc::save_session(path.string(), sample_state()));

    // The atomic temp file must not be left behind.
    CHECK_FALSE(std::filesystem::exists(path.string() + ".tmp"));

    const auto loaded = calc::load_session(path.string());
    REQUIRE(loaded.has_value());
    CHECK(loaded->variables.at("third") == 1.0 / 3.0);
    REQUIRE(loaded->history.size() == 4);
    CHECK(loaded->history[3].expr == "1 +\t2");

    // Overwriting an existing state file works (the rename path).
    calc::SessionState cleared;
    cleared.has_ans = true;
    REQUIRE(calc::save_session(path.string(), cleared));
    const auto after_clear = calc::load_session(path.string());
    REQUIRE(after_clear.has_value());
    CHECK(after_clear->variables.empty());

    std::filesystem::remove_all(path.parent_path(), ec);
}

TEST_CASE("load_session returns no state for a corrupt file") {
    const auto path = temp_state_path("calc-tui-test-corrupt");
    {
        std::ofstream out(path);
        out << "this is not a session file\n";
    }
    CHECK_FALSE(calc::load_session(path.string()).has_value());
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

TEST_CASE("empty path disables persistence") {
    CHECK_FALSE(calc::save_session("", sample_state()));
    CHECK_FALSE(calc::load_session("").has_value());
}
