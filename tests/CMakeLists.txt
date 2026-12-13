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
