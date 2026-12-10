# calc

A terminal (TUI) calculator written in C++17, using
[FTXUI](https://github.com/ArthurSonzogni/FTXUI) for the interface and
[exprtk](https://github.com/ArashPartow/exprtk) for expression evaluation.

It supports full arithmetic with precedence, persistent variables, constants,
a recallable command history, and a few `:` commands — all live in the terminal.

## Preview

```text
┌───────────────────────────────────────┐
│               C++ TUI Calculator             │
├───────────────────────────────────────┤
│ = 153.93804                                  │
├───────────────────────────────────────┤
│ Variables                                    │
│   r = 7                                      │
├───────────────────────────────────────┤
│ History                                      │
│   r = 7  =  7                                │
│   pi * r^2  =  153.93804                     │
├───────────────────────────────────────┤
│  > _                                         │
├───────────────────────────────────────┤
│ Enter: evaluate   Up/Down: history   :help   │
└───────────────────────────────────────┘
```

## Features

- **Arithmetic** with operator precedence: `+ - * / %`, `^`, plus functions
  like `pow`, `sqrt`, `sin`, `cos`, `log`, …
- **Variables** that persist between expressions: `x = 5`, then `x * 2` → `10`
- **Persisted session**: variables, `ans`, and history survive restarts (see below)
- **Constants**: `pi`, `e` (and exprtk's `epsilon`, `inf`)
- **`ans`**: the previous result (`ans * 2`)
- **History**: browse past inputs with `↑` / `↓`
- **Inline editing**: move with `←` / `→`, `Home` / `End`, `Delete`; kill text with `Ctrl+U` / `Ctrl+K` / `Ctrl+W` and paste it back with `Ctrl+Y`
- **Specific errors**: parse failures report the problem and column instead of a generic message
- **Commands**: `:help [command]`, `:vars`, `:del <name>…`, `:clear [vars|history|all]`,
  `:clearhistory`, `:history`, `:state`, `:ans`, `:copy`, `:quit` (aliases, case-insensitive,
  typo suggestions)
- **Batch mode**: `calc-tui "pi * 2"` prints a result and exits, for scripts; pipe
  expressions on stdin, choose precision with `-p`, and skip saved state with `--no-state`
- **Live variables panel** and colored results/errors
- **Unit tests** with [doctest](https://github.com/doctest/doctest)

## Requirements

- A C++17 compiler (clang or g++ works)
- CMake 3.16+
- git (for the submodules)

Everything is fetched/built automatically by the install script.

## Platform support

| Platform | How to get it |
|----------|---------------|
| Termux / Android aarch64 (arm64-v8a) | `calc-tui-<version>-android-aarch64.tar.gz` from [Releases](https://github.com/user01234-sl/calc/releases), or build from source (`./install.sh`) |
| Linux x86_64 (glibc ≥ 2.39) | `calc-tui-<version>-linux-x86_64.tar.gz` from [Releases](https://github.com/user01234-sl/calc/releases) |
| Linux aarch64 (glibc ≥ 2.39) | `calc-tui-<version>-linux-aarch64.tar.gz` from [Releases](https://github.com/user01234-sl/calc/releases) |
| Anything else (32-bit ARM, macOS, Windows, …) | build from source |

The Android binary links Android's Bionic libc (`/system/bin/linker64`), so it
runs in Termux / on Android arm64 devices only — not on x86_64 devices or
emulators, 32-bit ARM, or regular Linux distributions. The Linux binaries use
glibc (`/lib/ld-linux-aarch64.so.1` / `/lib64/ld-linux-x86-64.so.2`) and do not
run inside Termux — the builds are not interchangeable.

Release binaries are built in CI whenever a `v*` tag is pushed: Linux builds
run natively on `ubuntu-24.04` / `ubuntu-24.04-arm` runners (hence the glibc
2.39 floor), and the Android build is cross-compiled with the Android NDK
(arm64-v8a, API 24+) and therefore isn't test-run in CI.

On any other platform, build from source:

```bash
./install.sh
```

## Install & build

### Quick start (Termux / Linux)

```bash
git clone --recurse-submodules https://github.com/user01234-sl/calc.git
cd calc
./install.sh            # build -> ./build/calc-tui
./install.sh --install  # also install to ~/.local/bin/calc-tui
./install.sh --test     # build and run the tests
```

The binary is called **`calc-tui`**, not `calc`, so it can't shadow the
[`calc` package](https://packages.termux.dev/) that Termux ships (an unrelated
arbitrary-precision calculator). This also means `pkg install calc` stays safe
to use.

`install.sh` checks for `git`, `cmake`, and a compiler, installing them with
`pkg install -y` (Termux) or `apt` if they're missing, then builds everything.
Parallelism defaults to at most 2 jobs so a from-scratch build doesn't freeze
phones; override with `JOBS=1 ./install.sh` (or a higher number on a desktop).

### Manual build

```bash
# Termux prerequisites
pkg install clang cmake git

# If you cloned without --recurse-submodules:
git submodule update --init --recursive

# Build (keep parallelism modest on phones/low-power machines)
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2

# Run
./build/calc-tui
```

> The `deps/doctest/doctest.h` header is vendored in the repo, so tests build
> without any extra download step.

## Usage

Run `calc-tui` with no arguments to start the interactive UI. Type an
expression and press **Enter**.

| Input            | Result                          |
|------------------|---------------------------------|
| `3 + 4 * 2`      | `11`                            |
| `(1 + 2) * 3`    | `9`                             |
| `x = 5`          | `5` (defines variable `x`)      |
| `x * 2`          | `10`                            |
| `pi * r^2`       | circle area (with `r` defined)  |
| `ans + 1`        | last result plus one            |
| `1e3 + 1`        | `1001` (scientific notation)    |

### Batch mode

Pass an expression (or use `-e` / `--eval=`) to evaluate once and exit — handy in scripts:

```bash
calc-tui "pi * 2"            # 6.283185307
calc-tui 1 + 2               # 3 (arguments are joined)
calc-tui -e "x = 5; x * 2"   # 10
calc-tui -p 3 "pi * 2"       # 6.28 (precision: 1-17 significant digits)
calc-tui --no-state "x * 2"  # ignore saved variables/ans for this run
```

Or feed expressions on stdin, one per line — variables persist across lines,
blank lines and `#` comments are skipped, and a failing line is reported
(with its line number) without stopping the rest:

```bash
printf 'x = 5\nx * 2\n' | calc-tui --stdin   # 5, then 10
printf 'x = 5\nx * 2\n' | calc-tui           # piped stdin works without --stdin too
calc-tui - < expressions.txt                 # "-" also means stdin
```

Batch and stdin modes *read* the saved session (unless `--no-state` or
`CALC_TUI_STATE=off`) but never modify the state file.

Results go to stdout, errors to stderr:

```bash
calc-tui "2 +" ; echo "exit=$?"
# calc-tui: Premature end of expression[1]
# exit=1
```

| Exit code | Meaning                       |
|-----------|-------------------------------|
| `0`       | Success                       |
| `1`       | Expression failed to evaluate (in stdin mode: any line failed) |
| `2`       | Invalid command-line usage    |

`calc-tui --help` lists all modes and options; use `--` before expressions
that start with `-`, e.g. `calc-tui -- -3 + 1`.

### Keyboard

| Key         | Action                    |
|-------------|---------------------------|
| `Enter`     | Evaluate / run command    |
| `↑` / `↓`   | Browse history            |
| `←` / `→`   | Move the cursor           |
| `Home`/`End` | Jump to start/end (`Ctrl+A` / `Ctrl+E`) |
| `Backspace` | Delete before the cursor  |
| `Delete`    | Delete under the cursor   |
| `Ctrl+U` / `Ctrl+K` | Delete to start / end of line |
| `Ctrl+W`    | Delete the previous word  |
| `Ctrl+Y`    | Paste text killed by `Ctrl+U`/`Ctrl+K`/`Ctrl+W` |
| `Esc`       | Quit                      |

### Commands

Commands are case-insensitive, have aliases, and mistypes get a
"Did you mean …?" suggestion. `:help <command>` explains any command in detail.

| Command        | Effect                                          |
|----------------|-------------------------------------------------|
| `:help`        | List commands (also `:h`, `:?`; `:help del` for details) |
| `:vars`        | Print all variables and their values            |
| `:del <name>…` | Delete one or more variables (built-ins are refused) |
| `:clear`       | Remove all variables (keeps `pi`, `e`, `ans`)   |
| `:clear history` / `:clear all` | Also remove saved input history |
| `:clearhistory` | Remove input history only (alias: `:history clear`) |
| `:history`     | Show how many history entries recall holds      |
| `:state`       | Show the state file path and variable/history/`ans` counts |
| `:ans`         | Show the last result                            |
| `:copy`        | Copy the last result to the clipboard (via `termux-clipboard-set`/`pbcopy`/`wl-copy`/`xclip` if present, else terminal OSC 52) |
| `:quit`        | Exit (also `:q`, `:exit`; `Esc` also exits)     |

## Session persistence

Interactive mode saves your variables, `ans`, and input history after every
line, and restores them on the next launch — so `↑` recall and variables like
`r` are still there tomorrow. The state file lives at the first of:

1. `$CALC_TUI_STATE` (set it to `off` to disable persistence entirely)
2. `$XDG_STATE_HOME/calc-tui/state`
3. `~/.local/state/calc-tui/state`

Writes are atomic (temp file + rename) and best-effort: a failed write never
disturbs the UI, and a missing/corrupt file simply starts fresh. `:clear`
removes the saved variables too, `:clearhistory` (or `:clear history` /
`:clear all`) drops saved history, and `:state` shows where everything lives.
Batch and stdin modes *read* saved variables/`ans` — so `calc-tui "x * 2"`
sees `x` from your interactive sessions — but never modify the file; pass
`--no-state` to skip the saved session for a single run.

## Testing

```bash
ctest --test-dir build --output-on-failure
# or run the binary directly:
./build/calc_tests
```

The suite (`tests/test_calc.cpp`) covers arithmetic and precedence, assignment
and compound assignment, constants, scientific notation, comparison operators,
multi-statement input, `ans`, `remove_variable`, `clear`, error handling, and
error diagnostics. `tests/test_line_editor.cpp` covers cursor movement, deletion,
and word/line kills plus the yank buffer, `tests/test_cli.cpp` covers argument parsing and
batch-mode edge cases (stdin mode, precision forms/validation, `--eval=`,
`--no-state`), and `tests/test_session.cpp` covers session
serialize/parse round-trips (exact double precision, escaped tabs,
malformed-line recovery), history capping/deduplication, and atomic
save/load. `tests/test_commands.cpp` covers command parsing, aliases,
typo suggestions, and help text, and `tests/test_clipboard.cpp` covers
base64/OSC 52 encoding.

## Project layout

```
calc/
├── CMakeLists.txt        # ftxui + calc_core lib + calc-tui app + calc_tests
├── install.sh            # dependency check, build, optional install/test
├── main.cpp              # FTXUI terminal interface
├── include/calc.hpp      # Engine interface (pimpl)
├── include/cli.hpp       # Argument parsing (unit-tested)
├── include/line_editor.hpp  # Cursor-aware input buffer (unit-tested)
├── include/session.hpp      # Persisted variables/ans/history (unit-tested)
├── include/commands.hpp     # ":" commands, aliases, help text (unit-tested)
├── include/clipboard.hpp    # Clipboard copy: external tools, OSC 52 fallback (unit-tested)
├── src/calc.cpp          # exprtk engine + assignment normalizer
├── tests/test_*.cpp      # doctest unit tests (engine, editor, CLI, session, commands, clipboard)
├── .github/workflows/release.yml  # Linux aarch64 release build
└── deps/
    ├── ftxui/            # TUI library (git submodule, compiled)
    ├── exprtk/           # math expression parser (git submodule, header-only)
    └── doctest/          # test framework (vendored single header)
```

## Notes on design

- **Assignment vs. equality:** exprtk uses `:=` for assignment and `=` for
  equality. The engine rewrites a bare `=` into `:=` when the left side is a
  variable, so `x = 5` assigns while `x == 5` still compares.
- **Variable storage:** variables are backed by a `std::map`, whose entries have
  stable addresses, so exprtk's references stay valid as more variables are
  added.
- **Undefined variables are errors:** only assignment targets are created
  automatically, so a typo surfaces as an error instead of silently becoming `0`.

## License

Released under the [MIT License](LICENSE).
