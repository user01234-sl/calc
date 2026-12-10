#include "doctest.h"

#include "line_editor.hpp"

using calc::LineEditor;

TEST_CASE("insert appends and advances the cursor") {
    LineEditor e;
    e.insert("1");
    e.insert("+");
    e.insert("2");
    CHECK(e.text() == "1+2");
    CHECK(e.cursor() == 3);
}

TEST_CASE("insert respects the cursor position") {
    LineEditor e;
    e.set("12");
    e.left();
    e.insert("0");
    CHECK(e.text() == "102");
    CHECK(e.cursor() == 2);
}

TEST_CASE("backspace and delete respect the cursor") {
    LineEditor e;
    e.set("abc");
    e.home();
    e.right();  // cursor between a and b

    CHECK(e.backspace());  // removes 'a'
    CHECK(e.text() == "bc");
    CHECK(e.cursor() == 0);

    CHECK(e.del());  // removes 'b'
    CHECK(e.text() == "c");
    CHECK(e.cursor() == 0);

    CHECK_FALSE(e.backspace());
    CHECK(e.del());
    CHECK(e.empty());

    // delete at end is a no-op
    e.set("x");
    CHECK_FALSE(e.del());
}

TEST_CASE("cursor movement is clamped to the text") {
    LineEditor e;
    e.set("ab");
    CHECK(e.cursor() == 2);

    e.right();
    CHECK(e.cursor() == 2);

    e.home();
    CHECK(e.cursor() == 0);
    e.left();
    CHECK(e.cursor() == 0);

    e.end();
    CHECK(e.cursor() == 2);
}

TEST_CASE("kill_to_start removes text before the cursor") {
    LineEditor e;
    e.set("1 + 2");
    e.home();
    e.right();
    e.right();  // after "1 "
    CHECK(e.kill_to_start());
    CHECK(e.text() == "+ 2");
    CHECK(e.cursor() == 0);
    CHECK_FALSE(e.kill_to_start());
}

TEST_CASE("kill_to_end removes text after the cursor") {
    LineEditor e;
    e.set("1 + 2");
    e.home();
    e.right();
    CHECK(e.kill_to_end());
    CHECK(e.text() == "1");
    CHECK(e.cursor() == 1);
    CHECK_FALSE(e.kill_to_end());
}

TEST_CASE("delete_word removes the previous word") {
    LineEditor e;
    e.set("12 + 34 * 5");
    CHECK(e.delete_word());
    CHECK(e.text() == "12 + 34 * ");
    CHECK(e.delete_word());  // consumes trailing spaces, then "*"
    CHECK(e.text() == "12 + 34 ");

    e.set("   ");
    CHECK(e.delete_word());
    CHECK(e.text().empty());
    CHECK_FALSE(e.delete_word());
}

TEST_CASE("kills save text that Ctrl+Y yank restores") {
    LineEditor e;
    CHECK_FALSE(e.yank());  // nothing killed yet

    // Ctrl+K saves the tail; yank puts it back at the cursor.
    e.set("abc + def");
    e.home();
    e.right();
    e.right();  // cursor after "ab"
    REQUIRE(e.kill_to_start());  // kills "ab"
    e.end();
    REQUIRE(e.yank());
    CHECK(e.text() == "c + defab");
    CHECK(e.cursor() == e.text().size());

    // Ctrl+W saves the word; a failed kill does not replace the buffer.
    e.set("12 + 34");
    REQUIRE(e.delete_word());  // kills "34"
    CHECK_FALSE(e.kill_to_end());  // at end: no-op, buffer kept
    REQUIRE(e.yank());
    CHECK(e.text() == "12 + 34");

    // The buffer survives clear() (paste onto a fresh line), and plain
    // backspace does not overwrite it.
    e.clear();
    REQUIRE(e.yank());
    CHECK(e.text() == "34");
    CHECK(e.backspace());  // deletes "4", buffer still holds "34"
    e.clear();
    REQUIRE(e.yank());
    CHECK(e.text() == "34");
}

TEST_CASE("set places the cursor at the end and clear resets") {
    LineEditor e;
    e.set("x = 7");
    CHECK(e.cursor() == 5);
    e.home();
    e.clear();
    CHECK(e.empty());
    CHECK(e.cursor() == 0);
}
