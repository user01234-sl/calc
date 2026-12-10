#pragma once
#include <cctype>
#include <string>

namespace calc {

// Minimal single-line buffer with a cursor, used by the TUI input.
//
// Indices are byte offsets. Expressions are ASCII in practice, so byte-wise
// cursor movement is enough (a multi-byte character is inserted/deleted as a
// whole by insert()/backspace()).
class LineEditor {
public:
    const std::string& text() const { return text_; }
    std::size_t cursor() const { return cursor_; }
    bool empty() const { return text_.empty(); }

    void clear() {
        text_.clear();
        cursor_ = 0;
    }

    // Replace the contents and put the cursor at the end.
    void set(const std::string& text) {
        text_ = text;
        cursor_ = text_.size();
    }

    // Insert a character (or a whole UTF-8 sequence) at the cursor.
    void insert(const std::string& s) {
        if (s.empty()) {
            return;
        }
        text_.insert(cursor_, s);
        cursor_ += s.size();
    }

    // Delete the character before the cursor. Returns false at the start.
    bool backspace() {
        if (cursor_ == 0) {
            return false;
        }
        text_.erase(cursor_ - 1, 1);
        --cursor_;
        return true;
    }

    // Delete the character under the cursor. Returns false at the end.
    bool del() {
        if (cursor_ >= text_.size()) {
            return false;
        }
        text_.erase(cursor_, 1);
        return true;
    }

    void left() {
        if (cursor_ > 0) {
            --cursor_;
        }
    }

    void right() {
        if (cursor_ < text_.size()) {
            ++cursor_;
        }
    }

    void home() { cursor_ = 0; }
    void end() { cursor_ = text_.size(); }

    // Ctrl-U: delete from the start of the line to the cursor.
    bool kill_to_start() {
        if (cursor_ == 0) {
            return false;
        }
        text_.erase(0, cursor_);
        cursor_ = 0;
        return true;
    }

    // Ctrl-K: delete from the cursor to the end of the line.
    bool kill_to_end() {
        if (cursor_ >= text_.size()) {
            return false;
        }
        text_.erase(cursor_);
        return true;
    }

    // Ctrl-W: delete the whitespace + word before the cursor.
    bool delete_word() {
        if (cursor_ == 0) {
            return false;
        }
        std::size_t start = cursor_;
        while (start > 0 &&
               std::isspace(static_cast<unsigned char>(text_[start - 1]))) {
            --start;
        }
        while (start > 0 &&
               !std::isspace(static_cast<unsigned char>(text_[start - 1]))) {
            --start;
        }
        text_.erase(start, cursor_ - start);
        cursor_ = start;
        return true;
    }

private:
    std::string text_;
    std::size_t cursor_ = 0;
};

} // namespace calc
