# Tests registered with CTest. Run with: ctest --test-dir <build-dir> --output-on-failure
#
# Both tests are shell scripts that keep their own logs ([check] / [probe] prefixes).

set(_test_env "QT_FORCE_STDERR_LOGGING=1" "VERBOSE=0")

# Regenerates the cscope/ctags/dot/make/kscope_config fixtures and compares them with
# tests/baseline/fixtures/. Exit 2 = a required tool is missing -> reported as skipped.
add_test(NAME baseline-fixtures
         COMMAND ${PROJECT_SOURCE_DIR}/tests/baseline/check-fixtures.sh)
set_tests_properties(baseline-fixtures PROPERTIES
    LABELS baseline
    SKIP_RETURN_CODE 2
    TIMEOUT 300
    ENVIRONMENT "${_test_env}")

# Builds tools/stack-probe separately and runs its self-test (editor, bookmarks,
# KConfig reading of a 1.6.2 cscope.proj).
add_test(NAME stack-probe
         COMMAND ${PROJECT_SOURCE_DIR}/tools/stack-probe/run-probe.sh)
set_tests_properties(stack-probe PROPERTIES
    LABELS probe
    TIMEOUT 300
    ENVIRONMENT "${_test_env}")

# --- Port tests -------------------------------------------------------------------
find_package(Qt6 REQUIRED COMPONENTS Test)

# Encoder (src/encoder.cpp, compiled in kscope_ported).
add_executable(tst_encoder port/tst_encoder.cpp)
set_target_properties(tst_encoder PROPERTIES AUTOMOC ON)
target_link_libraries(tst_encoder PRIVATE kscope_ported Qt6::Test)
add_test(NAME encoder COMMAND tst_encoder)
set_tests_properties(encoder PROPERTIES LABELS port ENVIRONMENT "${_test_env}")

# Tool back-ends (src/*frontend.cpp, compiled in kscope_ported): parsers over both
# fixture sets, argument mapping, and end-to-end cscope/make runs on the sample.
add_executable(tst_frontends port/tst_frontends.cpp)
set_target_properties(tst_frontends PROPERTIES AUTOMOC ON)
target_include_directories(tst_frontends PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(tst_frontends PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(tst_frontends PRIVATE kscope_ported Qt6::Test)
add_test(NAME frontends COMMAND tst_frontends)
set_tests_properties(frontends PROPERTIES LABELS port ENVIRONMENT "${_test_env}")

# No Qt 3 core-API uses may remain in src/ (patterns: tests/port/qt3-core-apis.txt).
add_test(NAME qt3-core-apis
         COMMAND ${PROJECT_SOURCE_DIR}/tests/port/check-qt3-core.sh --summary)
set_tests_properties(qt3-core-apis PROPERTIES LABELS port ENVIRONMENT "${_test_env}")
