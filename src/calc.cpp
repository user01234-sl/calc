#include "calc.hpp"

#include "exprtk.hpp"

#include <cctype>

namespace calc {

// Everything exprtk-related lives here so the huge header stays out of calc.hpp.
struct Engine::Impl {
    std::map<std::string, double> vars;  // stable storage (map refs survive inserts)
    double ans = 0.0;                    // last successful result (variable "ans")
    exprtk::symbol_table<double> symbols;

    Impl() {
        symbols.add_constants();                       // pi, epsilon, inf
        symbols.add_constant("e", 2.718281828459045);  // handy for a calculator
        symbols.add_variable("ans", ans);              // last result
    }
};

Engine::Engine() : impl_(std::make_unique<Impl>()) {}
Engine::~Engine() = default;

const std::map<std::string, double>& Engine::variables() const {
    return impl_->vars;
}

void Engine::clear() {
    // Recreate the symbol table from scratch so no dangling references remain.
    impl_ = std::make_unique<Impl>();
}

bool Engine::remove_variable(const std::string& name) {
    if (impl_->vars.count(name) == 0) {
        return false;
    }
    // Copy the remaining variables, then rebuild the symbol table from scratch.
    std::map<std::string, double> remaining = impl_->vars;
    remaining.erase(name);

    const double kept_ans = impl_->ans;
    impl_ = std::make_unique<Impl>();
    impl_->vars = std::move(remaining);
    impl_->ans = kept_ans;  // Impl's ctor registered "ans" -> impl_->ans
    for (auto& [key, value] : impl_->vars) {
        impl_->symbols.add_variable(key, value);
    }
    return true;
}

namespace {

bool is_ident_start(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) || c == '_';
}

bool is_ident_char(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

// exprtk uses ':=' for assignment and '=' for equality. Users expect
// "x = 5" to assign, so rewrite a bare '=' into ':=' when the left-hand
// side is a variable. Comparisons (==, <=, >=, !=) and compound assignments
// (+=, -=, *=, /=, ...) are left untouched.
std::string normalize_assignment(const std::string& expr) {
    std::string out;
    out.reserve(expr.size() + 8);
    for (std::size_t i = 0; i < expr.size(); ++i) {
        const char c = expr[i];
        if (c != '=') {
            out.push_back(c);
            continue;
        }

        const char prev = (i > 0) ? expr[i - 1] : '\0';
        const char next = (i + 1 < expr.size()) ? expr[i + 1] : '\0';

        // Part of '==', '<=', '>=', '!=', '+=', '-=', ... -> keep as-is.
        const bool is_operator =
            next == '=' || prev == '=' || prev == '<' || prev == '>' ||
            prev == '!' || prev == '+' || prev == '-' || prev == '*' ||
            prev == '/' || prev == '%' || prev == '^' || prev == '&' ||
            prev == '|';
        if (is_operator) {
            out.push_back('=');
            continue;
        }

        // Is the previous non-space token an identifier (a valid target)?
        std::size_t k = i;
        while (k > 0 && std::isspace(static_cast<unsigned char>(expr[k - 1]))) {
            --k;
        }
        std::size_t s = k;
        while (s > 0 && is_ident_char(expr[s - 1])) {
            --s;
        }
        const bool prev_is_var =
            s < k && is_ident_start(expr[s]);

        out += prev_is_var ? ":=" : "=";
    }
    return out;
}

// Scan `expr` for identifiers and register any we don't already know, so they
// can be used (and assigned to). Rules:
//   * identifiers followed by '(' are function calls (sin, sqrt, ...) -> skip
//   * identifiers that are already known (constants / existing vars) -> skip
//   * 'e' inside a number like 1e5 is skipped (preceded by a digit or '.')
void register_unknown_variables(const std::string& expr,
                                std::map<std::string, double>& vars,
                                exprtk::symbol_table<double>& symbols) {
    for (std::size_t i = 0; i < expr.size();) {
        if (!is_ident_start(expr[i])) {
            ++i;
            continue;
        }

        const std::size_t start = i;
        while (i < expr.size() && is_ident_char(expr[i])) {
            ++i;
        }
        const std::string name = expr.substr(start, i - start);

        // Skip the 'e' of scientific notation (e.g. 1e5, 2.5e-3).
        const char prev = (start == 0) ? '\0' : expr[start - 1];
        if (std::isdigit(static_cast<unsigned char>(prev)) || prev == '.') {
            continue;
        }

        // Skip function calls: identifier directly (after spaces) followed by '('.
        std::size_t j = i;
        while (j < expr.size() && std::isspace(static_cast<unsigned char>(expr[j]))) {
            ++j;
        }
        if (j < expr.size() && expr[j] == '(') {
            continue;
        }

        // Only auto-create *assignment targets* (name followed by ':=' or a
        // compound assignment like '+='). This way, using an undefined variable
        // is a real error instead of silently becoming 0.
        bool is_target = false;
        if (j + 1 < expr.size()) {
            const char c0 = expr[j];
            const char c1 = expr[j + 1];
            const bool compound = c0 == '+' || c0 == '-' || c0 == '*' ||
                                  c0 == '/' || c0 == '%' || c0 == '^' ||
                                  c0 == '&' || c0 == '|';
            is_target = (c0 == ':' && c1 == '=') || (compound && c1 == '=');
        }
        if (!is_target) {
            continue;
        }

        // Already a constant (pi/e/...) or an existing variable -> leave it.
        if (symbols.symbol_exists(name)) {
            continue;
        }

        // Create the variable backed by a stable std::map entry.
        auto [it, inserted] = vars.emplace(name, 0.0);
        if (!symbols.add_variable(it->first, it->second) && inserted) {
            vars.erase(it);  // invalid name: don't leave a phantom variable
        }
    }
}

} // namespace

std::optional<double> Engine::evaluate(const std::string& expr) {
    if (expr.empty()) {
        return std::nullopt;
    }

    const std::string src = normalize_assignment(expr);
    register_unknown_variables(src, impl_->vars, impl_->symbols);

    exprtk::expression<double> expression;
    expression.register_symbol_table(impl_->symbols);

    exprtk::parser<double> parser;
    if (!parser.compile(src, expression)) {
        return std::nullopt;
    }
    const double result = expression.value();
    impl_->ans = result;  // remember for the "ans" variable
    return result;
}

} // namespace calc
