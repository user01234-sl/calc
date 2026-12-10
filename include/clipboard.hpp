#pragma once
#include <cstdio>
#include <ostream>
#include <string>
#include <vector>

namespace calc {

// Clipboard support for ":copy", kept header-only (like the other headers)
// so the pure parts -- base64 and the OSC 52 sequence -- are unit-testable
// without a terminal or any external tool installed.
//
// Strategy: prefer an external clipboard tool (text is fed to it on stdin
// via a pipe, so no shell quoting of the payload is ever needed), and fall
// back to the terminal OSC 52 escape, which supporting terminals (and
// tmux with set-clipboard on) forward to the system clipboard.

inline std::string base64_encode(const std::string& input) {
    static const char* const kTable =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((input.size() + 2) / 3) * 4);
    for (std::size_t i = 0; i < input.size(); i += 3) {
        const std::size_t remaining = input.size() - i;
        const unsigned char b0 =
            static_cast<unsigned char>(input[i]);
        const unsigned char b1 =
            remaining > 1 ? static_cast<unsigned char>(input[i + 1]) : 0;
        const unsigned char b2 =
            remaining > 2 ? static_cast<unsigned char>(input[i + 2]) : 0;
        out.push_back(kTable[b0 >> 2]);
        out.push_back(kTable[((b0 & 0x03) << 4) | (b1 >> 4)]);
        out.push_back(remaining > 1 ? kTable[((b1 & 0x0F) << 2) | (b2 >> 6)]
                                     : '=');
        out.push_back(remaining > 2 ? kTable[b2 & 0x3F] : '=');
    }
    return out;
}

// The xterm OSC 52 sequence that asks the terminal to copy `text`.
inline std::string osc52_sequence(const std::string& text) {
    return std::string("\033]52;c;") + base64_encode(text) + '\a';
}

enum class CopyResult {
    ExternalTool,   // an external clipboard tool accepted the text
    TerminalOsc52,  // only the terminal escape was emitted (best effort)
};

// Try each external tool in turn (fixed command strings only; `text` goes
// through the pipe). If none is installed/working, write the OSC 52
// sequence to `osc_fallback` (std::cout in the TUI).
inline CopyResult copy_to_clipboard(const std::string& text,
                                    std::ostream& osc_fallback) {
    static const std::vector<std::string> kCommands = {
        "termux-clipboard-set",              // Termux (needs Termux:API app)
        "pbcopy",                            // macOS
        "wl-copy",                           // Wayland
        "xclip -selection clipboard",        // X11
        "xsel --clipboard --input",          // X11
    };
    for (const std::string& command : kCommands) {
        std::FILE* pipe = ::popen((command + " 2>/dev/null").c_str(), "w");
        if (pipe == nullptr) {
            continue;
        }
        const bool wrote = std::fputs(text.c_str(), pipe) >= 0;
        const int status = ::pclose(pipe);
        if (wrote && status == 0) {
            return CopyResult::ExternalTool;
        }
    }
    osc_fallback << osc52_sequence(text) << std::flush;
    return CopyResult::TerminalOsc52;
}

} // namespace calc
