#include "doctest.h"

#include "clipboard.hpp"

TEST_CASE("base64_encode matches the RFC 4648 vectors") {
    CHECK(calc::base64_encode("") == "");
    CHECK(calc::base64_encode("f") == "Zg==");
    CHECK(calc::base64_encode("fo") == "Zm8=");
    CHECK(calc::base64_encode("foo") == "Zm9v");
    CHECK(calc::base64_encode("foob") == "Zm9vYg==");
    CHECK(calc::base64_encode("fooba") == "Zm9vYmE=");
    CHECK(calc::base64_encode("foobar") == "Zm9vYmFy");
    // The shape of a calculator result.
    CHECK(calc::base64_encode("42") == "NDI=");
    CHECK(calc::base64_encode("153.93804") == "MTUzLjkzODA0");
}

TEST_CASE("osc52_sequence wraps the base64 payload") {
    CHECK(calc::osc52_sequence("42") == std::string("\033]52;c;NDI=\a"));
    CHECK(calc::osc52_sequence("") == std::string("\033]52;c;\a"));

    const std::string seq = calc::osc52_sequence("153.93804");
    CHECK(seq.rfind("\033]52;c;", 0) == 0);
    CHECK(seq.back() == '\a');
}
