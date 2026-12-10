#!/usr/bin/env bash
#
# install.sh — build (and optionally install) the calc TUI calculator.
#
# Usage:
#   ./install.sh             Build only (binary at ./build/calc-tui)
#   ./install.sh --install   Build and install to ~/.local/bin/calc-tui
#   ./install.sh --test      Build and run the unit tests
#   ./install.sh --clean     Remove the build directory first
#   JOBS=1 ./install.sh      Build single-threaded (default: max 2 jobs)
#
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

CMAKE_BUILD_TYPE="${CMAKE_BUILD_TYPE:-Release}"
INSTALL_DIR="${INSTALL_DIR:-${HOME}/.local/bin}"
DOCTEST_VERSION="v2.4.11"

info()  { printf '\033[1;34m==>\033[0m %s\n' "$*"; }
warn()  { printf '\033[1;33m!!\033[0m %s\n' "$*"; }
die()   { printf '\033[1;31mError:\033[0m %s\n' "$*" >&2; exit 1; }

have() { command -v "$1" >/dev/null 2>&1; }

# --- Parse flags --------------------------------------------------------
DO_INSTALL=0
DO_TEST=0
DO_CLEAN=0
for arg in "$@"; do
    case "$arg" in
        --install|-i) DO_INSTALL=1 ;;
        --test|-t)    DO_TEST=1 ;;
        --clean|-c)   DO_CLEAN=1 ;;
        --help|-h)
            sed -n '3,9p' "$0" | sed 's/^# \{0,1\}//'
            exit 0
            ;;
        *) die "unknown option: $arg (try --help)" ;;
    esac
done

# --- Dependencies -------------------------------------------------------
info "Checking build dependencies"
missing=()

have git || missing+=(git)
have cmake || missing+=(cmake)

if ! have clang++ && ! have g++ && ! have c++; then
    missing+=(clang)
fi

if [ ${#missing[@]} -gt 0 ]; then
    if have pkg; then
        info "Installing: ${missing[*]}"
        pkg install -y "${missing[@]}"
    elif have apt; then
        info "Installing: ${missing[*]}"
        sudo apt-get update && sudo apt-get install -y "${missing[@]}"
    else
        die "missing required tools: ${missing[*]} (please install them manually)"
    fi
fi

# --- Sources & vendored header -----------------------------------------
if [ -d .git ]; then
    info "Fetching git submodules"
    git submodule update --init --recursive
fi

if [ ! -f deps/doctest/doctest.h ]; then
    info "Downloading doctest header ($DOCTEST_VERSION)"
    mkdir -p deps/doctest
    if have curl; then
        curl -fsSL "https://raw.githubusercontent.com/doctest/doctest/${DOCTEST_VERSION}/doctest/doctest.h" \
            -o deps/doctest/doctest.h
    elif have wget; then
        wget -qO deps/doctest/doctest.h \
            "https://raw.githubusercontent.com/doctest/doctest/${DOCTEST_VERSION}/doctest/doctest.h"
    else
        die "need curl or wget to download doctest"
    fi
fi

# --- Configure & build --------------------------------------------------
if [ "$DO_CLEAN" -eq 1 ]; then
    info "Cleaning build directory"
    rm -rf build
fi

# Build parallelism: default to at most 2 jobs. An unbounded build (all
# cores at once, e.g. compiling FTXUI from scratch) can freeze low-power
# machines such as phones. Override with JOBS=N (e.g. JOBS=1 ./install.sh).
JOBS="${JOBS:-}"
if [ -z "$JOBS" ]; then
    JOBS="$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)"
    case "$JOBS" in
        ''|*[!0-9]*) JOBS=2 ;;
    esac
    if [ "$JOBS" -gt 2 ]; then
        JOBS=2
    fi
fi
case "$JOBS" in
    ''|*[!0-9]*|0) die "JOBS must be a positive integer (got: '$JOBS')" ;;
esac

info "Configuring (CMAKE_BUILD_TYPE=$CMAKE_BUILD_TYPE)"
cmake -B build -DCMAKE_BUILD_TYPE="$CMAKE_BUILD_TYPE"

info "Building with $JOBS job(s)"
cmake --build build -j"$JOBS"

# --- Optional test ------------------------------------------------------
if [ "$DO_TEST" -eq 1 ]; then
    info "Running tests"
    ctest --test-dir build --output-on-failure
fi

# --- Optional install ---------------------------------------------------
if [ "$DO_INSTALL" -eq 1 ]; then
    info "Installing to $INSTALL_DIR/calc-tui"
    mkdir -p "$INSTALL_DIR"
    # Copy next to the target, then rename it into place. Overwriting a binary
    # that is currently running fails with "Text file busy"; rename() does not.
    tmp="$INSTALL_DIR/.calc-tui.tmp.$$"
    trap 'rm -f "$tmp"' EXIT
    cp build/calc-tui "$tmp"
    chmod +x "$tmp"
    mv -f "$tmp" "$INSTALL_DIR/calc-tui"
    trap - EXIT
    info "Installed: $INSTALL_DIR/calc-tui"
    case ":$PATH:" in
        *":$INSTALL_DIR:"*) ;;
        *) warn "$INSTALL_DIR is not on your PATH; add it to run 'calc-tui' directly." ;;
    esac
else
    info "Build complete: $SCRIPT_DIR/build/calc-tui"
    info "Run it with: ./build/calc-tui"
fi
