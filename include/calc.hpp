#pragma once
#include <map>
#include <memory>
#include <optional>
#include <string>

namespace calc {

// Stateful expression engine.
//
// Holds a persistent set of variables so that:
//     x = 5      (defines/updates x)
//     x * 2      (reuses x -> 10)
// work across separate evaluate() calls.
class Engine {
public:
    Engine();
    ~Engine();

    // Non-copyable (owns an exprtk symbol table via pimpl).
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // Evaluate one expression. Assignments inside it update stored variables.
    // After a successful evaluation, `ans` holds the result.
    // Returns the result, or std::nullopt on a parse/eval error.
    std::optional<double> evaluate(const std::string& expr);

    // Human-readable diagnostic for the most recent failed evaluate().
    // Empty after a successful evaluation or before the first call.
    const std::string& last_error() const;

    // Currently stored variables (name -> value), for display.
    const std::map<std::string, double>& variables() const;

    // The last successful result (the "ans" variable).
    double ans() const;

    // Set a user variable directly, creating it if needed. Returns false
    // if the name is not a valid identifier or is reserved (a built-in
    // constant, or "ans" -- use set_ans() for that). Loading persisted
    // session state uses this; normal evaluation uses assignment syntax.
    bool set_variable(const std::string& name, double value);

    // Restore the "ans" variable to a previously saved value.
    void set_ans(double value);

    // Remove a single user variable. Returns true if it existed.
    bool remove_variable(const std::string& name);

    // Remove all user variables (keeps constants like pi/e and `ans`).
    void clear();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace calc
