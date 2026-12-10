#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "calc.hpp"

#include <string>

namespace {

// Evaluate and require success, returning the value.
double ok(calc::Engine& e, const std::string& expr) {
    auto r = e.evaluate(expr);
    REQUIRE_MESSAGE(r.has_value(), "expected '" << expr << "' to succeed");
    return *r;
}

} // namespace

TEST_CASE("arithmetic and operator precedence") {
    calc::Engine e;
    CHECK(ok(e, "3 + 4 * 2") == doctest::Approx(11));
    CHECK(ok(e, "(1 + 2) * 3") == doctest::Approx(9));
    CHECK(ok(e, "10 / 4") == doctest::Approx(2.5));
    CHECK(ok(e, "-3 + 1") == doctest::Approx(-2));
    CHECK(ok(e, "pow(2, 10)") == doctest::Approx(1024));
    CHECK(ok(e, "sqrt(16)") == doctest::Approx(4));
}

TEST_CASE("assignment defines a variable and returns its value") {
    calc::Engine e;
    CHECK(ok(e, "x = 5") == doctest::Approx(5));
    CHECK(ok(e, "x * 2") == doctest::Approx(10));

    // Reassignment updates the stored value.
    CHECK(ok(e, "x = 8") == doctest::Approx(8));
    CHECK(ok(e, "x") == doctest::Approx(8));
}

TEST_CASE("compound assignment persists") {
    calc::Engine e;
    CHECK(ok(e, "a = 3") == doctest::Approx(3));
    CHECK(ok(e, "a += 2") == doctest::Approx(5));
    CHECK(ok(e, "a *= 4") == doctest::Approx(20));
    CHECK(ok(e, "a") == doctest::Approx(20));
}

TEST_CASE("constants pi and e") {
    calc::Engine e;
    CHECK(ok(e, "pi") == doctest::Approx(3.14159265358979));
    CHECK(ok(e, "e") == doctest::Approx(2.71828182845905));
}

TEST_CASE("scientific notation is not mistaken for a variable") {
    calc::Engine e;
    CHECK(ok(e, "1e3 + 1") == doctest::Approx(1001));
    CHECK(ok(e, "2.5e-1") == doctest::Approx(0.25));
    // 'e' as a standalone constant still works.
    CHECK(ok(e, "e * 1") == doctest::Approx(2.71828182845905));
    CHECK(e.variables().empty());
}

TEST_CASE("comparison operators are preserved (not turned into assignment)") {
    calc::Engine e;
    CHECK(ok(e, "x = 5") == doctest::Approx(5));
    CHECK(ok(e, "x == 5") == doctest::Approx(1));
    CHECK(ok(e, "x == 4") == doctest::Approx(0));
    CHECK(ok(e, "x != 4") == doctest::Approx(1));
    CHECK(ok(e, "x < 6") == doctest::Approx(1));
    // Comparison must not have mutated x.
    CHECK(ok(e, "x") == doctest::Approx(5));
}

TEST_CASE("multi-statement expressions return the last value") {
    calc::Engine e;
    CHECK(ok(e, "z = 3; z * z") == doctest::Approx(9));
    CHECK(ok(e, "z") == doctest::Approx(3));
}

TEST_CASE("variables() exposes stored state") {
    calc::Engine e;
    (void)e.evaluate("m = 7");
    (void)e.evaluate("n = m + 1");
    const auto& vars = e.variables();
    REQUIRE(vars.count("m") == 1);
    REQUIRE(vars.count("n") == 1);
    CHECK(vars.at("m") == doctest::Approx(7));
    CHECK(vars.at("n") == doctest::Approx(8));
}

TEST_CASE("invalid and empty expressions fail gracefully") {
    calc::Engine e;
    CHECK_FALSE(e.evaluate("").has_value());
    CHECK_FALSE(e.evaluate("2 +").has_value());
    CHECK_FALSE(e.evaluate("(1 + 2").has_value());
    CHECK_FALSE(e.evaluate("@#$").has_value());
}

TEST_CASE("ans holds the last successful result") {
    calc::Engine e;
    CHECK(ok(e, "2 + 3") == doctest::Approx(5));
    CHECK(ok(e, "ans * 2") == doctest::Approx(10));
    CHECK(ok(e, "ans + 1") == doctest::Approx(11));  // ans was updated to 10
    // A failed evaluation must not clobber ans.
    CHECK_FALSE(e.evaluate("2 +").has_value());
    CHECK(ok(e, "ans") == doctest::Approx(11));
    // ans is not exposed as a user variable in the map.
    CHECK(e.variables().count("ans") == 0);
}

TEST_CASE("remove_variable deletes one variable") {
    calc::Engine e;
    (void)e.evaluate("x = 5");
    (void)e.evaluate("y = 9");
    CHECK(e.remove_variable("x"));
    CHECK_FALSE(e.remove_variable("x"));  // already gone
    CHECK(e.variables().count("x") == 0);
    CHECK(e.variables().count("y") == 1);
    CHECK(ok(e, "y") == doctest::Approx(9));  // surviving variable still works
    CHECK_FALSE(e.evaluate("x").has_value());  // removed one no longer resolves
}

TEST_CASE("clear removes variables but keeps constants and ans") {
    calc::Engine e;
    (void)e.evaluate("x = 5");
    (void)e.evaluate("y = x + 1");
    REQUIRE(e.variables().size() == 2);

    e.clear();
    CHECK(e.variables().empty());
    CHECK_FALSE(e.evaluate("x").has_value());
    CHECK(ok(e, "pi") == doctest::Approx(3.14159265358979));
    CHECK(ok(e, "e") == doctest::Approx(2.71828182845905));
    CHECK(ok(e, "2 * 3") == doctest::Approx(6));
}

TEST_CASE("set_variable creates and updates variables (session restore)") {
    calc::Engine e;
    CHECK(e.set_variable("x", 5));
    CHECK(ok(e, "x * 2") == doctest::Approx(10));

    // Updating an existing variable takes effect immediately.
    CHECK(e.set_variable("x", 7));
    CHECK(ok(e, "x") == doctest::Approx(7));
    CHECK(e.variables().at("x") == doctest::Approx(7));

    // Invalid identifiers and reserved names are rejected...
    CHECK_FALSE(e.set_variable("", 1));
    CHECK_FALSE(e.set_variable("1x", 1));
    CHECK_FALSE(e.set_variable("x y", 1));
    CHECK_FALSE(e.set_variable("pi", 3));
    CHECK_FALSE(e.set_variable("e", 3));
    CHECK_FALSE(e.set_variable("ans", 3));
    // ...and none of them left anything behind.
    CHECK(e.variables().size() == 1);
    CHECK(ok(e, "pi") == doctest::Approx(3.14159265358979));
}

TEST_CASE("set_ans and ans() round-trip the last result") {
    calc::Engine e;
    CHECK(e.ans() == doctest::Approx(0));
    (void)e.evaluate("2 + 3");
    CHECK(e.ans() == doctest::Approx(5));

    e.set_ans(42);
    CHECK(e.ans() == doctest::Approx(42));
    CHECK(ok(e, "ans + 1") == doctest::Approx(43));
    CHECK(e.ans() == doctest::Approx(43));
}

TEST_CASE("last_error reports parse failures and is cleared by success") {
    calc::Engine e;
    CHECK(e.last_error().empty());

    CHECK_FALSE(e.evaluate("2 +").has_value());
    CHECK_FALSE(e.last_error().empty());
    // The internal exprtk error code (e.g. "ERR247") is stripped for display.
    CHECK(e.last_error().rfind("ERR", 0) != 0);

    CHECK(ok(e, "1 + 1") == doctest::Approx(2));
    CHECK(e.last_error().empty());

    CHECK_FALSE(e.evaluate("").has_value());
    CHECK_FALSE(e.last_error().empty());
}
