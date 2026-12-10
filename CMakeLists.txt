cmake_minimum_required(VERSION 3.16)
project(calc VERSION 0.3.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Version reported by `calc-tui --version`. Defaults to PROJECT_VERSION;
# release CI overrides it with -DCALC_VERSION_OVERRIDE=<tag>. FORCE matters:
# a plain CACHE default sticks at whatever version the build directory was
# first configured with, so --version would never change on rebuilds.
set(CALC_VERSION "${PROJECT_VERSION}" CACHE STRING "Version string reported by --version" FORCE)
if(DEFINED CALC_VERSION_OVERRIDE)
    set(CALC_VERSION "${CALC_VERSION_OVERRIDE}")
endif()

add_compile_options(-Wall -Wextra -Wpedantic)

# --- Build ftxui from source (it has compiled libraries, not header-only) ---
set(FTXUI_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(FTXUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(FTXUI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(FTXUI_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(deps/ftxui)

# --- Core engine (no TUI dependencies): shared by app and tests ---
add_library(calc_core STATIC src/calc.cpp)
target_include_directories(calc_core PUBLIC include)
target_include_directories(calc_core PRIVATE deps/exprtk)

# --- Interactive TUI app ---
# Named "calc-tui", not "calc", so it never shadows the Termux `calc` package.
add_executable(calc-tui main.cpp)
target_compile_definitions(calc-tui PRIVATE CALC_VERSION="${CALC_VERSION}")
target_link_libraries(calc-tui PRIVATE
    calc_core
    ftxui::screen
    ftxui::dom
    ftxui::component
)
find_package(Threads REQUIRED)
target_link_libraries(calc-tui PRIVATE Threads::Threads)

# --- Unit tests (doctest) ---
option(CALC_BUILD_TESTS "Build the unit tests" ON)
if(CALC_BUILD_TESTS)
    enable_testing()
    add_executable(calc_tests tests/test_calc.cpp tests/test_line_editor.cpp tests/test_cli.cpp tests/test_session.cpp tests/test_commands.cpp tests/test_clipboard.cpp)
    target_include_directories(calc_tests PRIVATE deps/doctest)
    target_link_libraries(calc_tests PRIVATE calc_core)
    add_test(NAME calc_tests COMMAND calc_tests)
endif()
