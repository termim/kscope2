# Tests registered with CTest. Run with: ctest --test-dir <build-dir> --output-on-failure
#
# Both tests are shell scripts that keep their own logs ([check] / [probe] prefixes).

# LANGUAGE: tests compare English strings; an installed kscope.mo must not translate
# them (tst_i18n sets its languages itself).
set(_test_env "QT_FORCE_STDERR_LOGGING=1" "VERBOSE=0" "LANGUAGE=en_US")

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

# Project files (src/project*.cpp): projtool writes/reads cscope.proj through the
# port's code in the case/dump format shared with tests/port/kde3/kde3projtool.cpp.
add_executable(projtool port/projtool.cpp port/projcase.cpp)
target_include_directories(projtool PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(projtool PRIVATE kscope_ported Qt6::Core)

# Project files (src/project*.cpp): KDE 3 fixtures read and written byte-identically,
# error messages, options, cscope.files, temporary projects, sample end to end.
add_executable(tst_project port/tst_project.cpp port/projcase.cpp)
set_target_properties(tst_project PROPERTIES AUTOMOC ON)
target_include_directories(tst_project PRIVATE ${PROJECT_SOURCE_DIR}/src
                                               ${PROJECT_SOURCE_DIR}/tests/port)
target_compile_definitions(tst_project PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(tst_project PRIVATE kscope_ported Qt6::Test)
add_test(NAME project COMMAND tst_project)
set_tests_properties(project PROPERTIES LABELS port ENVIRONMENT "${_test_env}")

# DirScanner (src/dirscanner.cpp): worker-thread scan with progress/done signals.
add_executable(tst_dirscanner port/tst_dirscanner.cpp)
set_target_properties(tst_dirscanner PROPERTIES AUTOMOC ON)
target_include_directories(tst_dirscanner PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_dirscanner PRIVATE kscope_ported Qt6::Test)
add_test(NAME dirscanner COMMAND tst_dirscanner)
set_tests_properties(dirscanner PROPERTIES LABELS port ENVIRONMENT "${_test_env}")

# Designer forms (src/*.ui): Qt 6 format without Qt 3 / KDE classes, unique widget
# names, accepted by uic without messages, generated with tr2i18n (ki18n_wrap_ui).
add_test(NAME forms-format
         COMMAND ${PROJECT_SOURCE_DIR}/tests/port/check-forms.sh
                 ${PROJECT_SOURCE_DIR}/src $<TARGET_FILE:Qt6::uic>
                 ${PROJECT_BINARY_DIR}/src)
set_tests_properties(forms-format PROPERTIES LABELS port ENVIRONMENT "${_test_env}")

# Replacement widgets (src/urlrequester.cpp, src/historycombo.cpp): KDE 3 path
# expansion and history rules.
add_executable(tst_formwidgets port/tst_formwidgets.cpp)
set_target_properties(tst_formwidgets PROPERTIES AUTOMOC ON)
target_include_directories(tst_formwidgets PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_formwidgets PRIVATE kscope_ported Qt6::Test)
add_test(NAME formwidgets COMMAND tst_formwidgets)
set_tests_properties(formwidgets PROPERTIES
    LABELS port
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

# Forms set up through their Ui:: classes and the dialogs compiled in kscope_ported
# (new project, search results, scan progress, cscope messages, welcome).
add_executable(tst_forms port/tst_forms.cpp)
set_target_properties(tst_forms PROPERTIES AUTOMOC ON)
target_include_directories(tst_forms PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_forms PRIVATE kscope_ported Qt6::Test)
add_test(NAME forms COMMAND tst_forms)
set_tests_properties(forms PROPERTIES
    LABELS port
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

add_executable(tst_queryviews port/tst_queryviews.cpp)
set_target_properties(tst_queryviews PROPERTIES AUTOMOC ON)
target_include_directories(tst_queryviews PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_queryviews PRIVATE kscope_ported Qt6::Test)
target_compile_definitions(tst_queryviews PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME queryviews COMMAND tst_queryviews)
set_tests_properties(queryviews PROPERTIES
    LABELS port
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

add_executable(tst_querywidget port/tst_querywidget.cpp)
set_target_properties(tst_querywidget PROPERTIES AUTOMOC ON)
target_include_directories(tst_querywidget PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_querywidget PRIVATE kscope_ported Qt6::Test)
target_compile_definitions(tst_querywidget PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME querywidget COMMAND tst_querywidget)
set_tests_properties(querywidget PROPERTIES
    LABELS port
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

add_executable(tst_mainwindow port/tst_mainwindow.cpp)
set_target_properties(tst_mainwindow PROPERTIES AUTOMOC ON)
target_include_directories(tst_mainwindow PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_mainwindow PRIVATE
    kscope_ported Qt6::Test KF6::TextEditor KF6::XmlGui)
target_compile_definitions(tst_mainwindow PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME mainwindow COMMAND tst_mainwindow)
set_tests_properties(mainwindow PROPERTIES
    LABELS port
    TIMEOUT 120
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

# The main window on the sample project with the real cscope, ctags and dot
# (docs/baseline/checklist.md items; skipped without cscope or ctags).
add_executable(tst_parity port/tst_parity.cpp)
set_target_properties(tst_parity PROPERTIES AUTOMOC ON)
target_include_directories(tst_parity PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_parity PRIVATE
    kscope_ported Qt6::Test KF6::TextEditor KF6::XmlGui)
target_compile_definitions(tst_parity PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME parity COMMAND tst_parity)
set_tests_properties(parity PROPERTIES
    LABELS port
    TIMEOUT 300
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

# Translations: i18n(), forms (tr2i18n) and XMLGUI menus use the kscope catalogue.
add_executable(tst_i18n port/tst_i18n.cpp)
set_target_properties(tst_i18n PROPERTIES AUTOMOC ON)
target_include_directories(tst_i18n PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_i18n PRIVATE
    kscope_ported Qt6::Test KF6::TextEditor KF6::XmlGui KF6::I18n)
target_compile_definitions(tst_i18n PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
    KSCOPE_LOCALE_DIR="${PROJECT_BINARY_DIR}/locale")
add_dependencies(tst_i18n pofiles)
add_test(NAME i18n COMMAND tst_i18n)
set_tests_properties(i18n PROPERTIES LABELS port TIMEOUT 120
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

add_executable(tst_lists port/tst_lists.cpp)
set_target_properties(tst_lists PROPERTIES AUTOMOC ON)
target_include_directories(tst_lists PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_lists PRIVATE kscope_ported Qt6::Test)
target_compile_definitions(tst_lists PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME lists COMMAND tst_lists)
set_tests_properties(lists PROPERTIES
    LABELS port
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

add_executable(tst_callgraph port/tst_callgraph.cpp)
set_target_properties(tst_callgraph PROPERTIES AUTOMOC ON)
target_include_directories(tst_callgraph PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_callgraph PRIVATE kscope_ported Qt6::Test)
target_compile_definitions(tst_callgraph PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME callgraph COMMAND tst_callgraph)
set_tests_properties(callgraph PROPERTIES
    LABELS port
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

add_executable(tst_calltree port/tst_calltree.cpp)
set_target_properties(tst_calltree PROPERTIES AUTOMOC ON)
target_include_directories(tst_calltree PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_calltree PRIVATE kscope_ported Qt6::Test)
target_compile_definitions(tst_calltree PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME calltree COMMAND tst_calltree)
set_tests_properties(calltree PROPERTIES
    LABELS port
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

# Editor integration: a real KTextEditor 6 document on the offscreen platform
add_executable(tst_editor port/tst_editor.cpp)
set_target_properties(tst_editor PROPERTIES AUTOMOC ON)
target_include_directories(tst_editor PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_editor PRIVATE kscope_ported Qt6::Test KF6::TextEditor)
target_compile_definitions(tst_editor PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME editor COMMAND tst_editor)
set_tests_properties(editor PROPERTIES
    LABELS port
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

add_executable(tst_editortabs port/tst_editortabs.cpp)
set_target_properties(tst_editortabs PROPERTIES AUTOMOC ON)
target_include_directories(tst_editortabs PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_editortabs PRIVATE kscope_ported Qt6::Test KF6::TextEditor)
target_compile_definitions(tst_editortabs PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME editortabs COMMAND tst_editortabs)
set_tests_properties(editortabs PROPERTIES
    LABELS port
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

# Configuration file (src/kscopeconfig.cpp): cfgtool writes/reads kscoperc through the
# port's code in the case/dump format shared with tests/port/kde3/kde3cfgtool.cpp.
add_executable(cfgtool port/cfgtool.cpp port/cfgcase.cpp)
target_include_directories(cfgtool PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(cfgtool PRIVATE kscope_ported Qt6::Gui)

# KScopeConfig and the KDE 3 value helpers, against the KDE 3 kscoperc fixtures
add_executable(tst_kscopeconfig port/tst_kscopeconfig.cpp port/cfgcase.cpp)
set_target_properties(tst_kscopeconfig PROPERTIES AUTOMOC ON)
target_include_directories(tst_kscopeconfig PRIVATE ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/tests/port)
target_link_libraries(tst_kscopeconfig PRIVATE kscope_ported Qt6::Test)
target_compile_definitions(tst_kscopeconfig PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME kscopeconfig COMMAND tst_kscopeconfig)
set_tests_properties(kscopeconfig PROPERTIES
    LABELS port
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

# The preferences dialogue and its pages, on the offscreen platform
add_executable(tst_preferences port/tst_preferences.cpp)
set_target_properties(tst_preferences PROPERTIES AUTOMOC ON)
target_include_directories(tst_preferences PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_preferences PRIVATE kscope_ported Qt6::Test)
target_compile_definitions(tst_preferences PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME preferences COMMAND tst_preferences)
set_tests_properties(preferences PROPERTIES
    LABELS port
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

# KDE 3 KConfig (KScope 1.6.2, in the tools/reference image) reads the files the port
# writes exactly as it reads its own. Exit 2 = Docker or the image is missing.
add_test(NAME project-kde3
         COMMAND ${PROJECT_SOURCE_DIR}/tests/port/kde3/check-project-roundtrip.sh
                 $<TARGET_FILE:projtool>)
set_tests_properties(project-kde3 PROPERTIES
    LABELS reference
    SKIP_RETURN_CODE 2
    TIMEOUT 600
    ENVIRONMENT "${_test_env}")

# The same for kscoperc: KDE 3 reads the port's configuration files like its own.
add_test(NAME kscoperc-kde3
         COMMAND ${PROJECT_SOURCE_DIR}/tests/port/kde3/check-kscoperc-roundtrip.sh
                 $<TARGET_FILE:cfgtool>)
set_tests_properties(kscoperc-kde3 PROPERTIES
    LABELS reference
    SKIP_RETURN_CODE 2
    TIMEOUT 600
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

# No Qt 3 core-API uses may remain in src/ (patterns: tests/port/qt3-core-apis.txt).
add_test(NAME qt3-core-apis
         COMMAND ${PROJECT_SOURCE_DIR}/tests/port/check-qt3-core.sh --summary)
set_tests_properties(qt3-core-apis PROPERTIES LABELS port ENVIRONMENT "${_test_env}")

# --- Packaging checks: catalogues, desktop entry, metainfo, handbook ---------------
find_package(Python3 REQUIRED COMPONENTS Interpreter)
# Translation template is current and the catalogues compile (tools/i18n/messages.sh).
add_test(NAME i18n-catalog COMMAND ${PROJECT_SOURCE_DIR}/tools/i18n/messages.sh check)
# Desktop entry and AppStream metainfo validate.
add_test(NAME desktop-file COMMAND ${PROJECT_SOURCE_DIR}/tests/port/check-packaging.sh desktop)
add_test(NAME appstream COMMAND ${PROJECT_SOURCE_DIR}/tests/port/check-packaging.sh appstream)
# Handbook pages: links, anchors, images, no DocBook leftovers.
add_test(NAME handbook-links
         COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tests/port/check-handbook.py
                 ${PROJECT_SOURCE_DIR}/doc/en)
# Parity results: one valid row per checklist item (docs/port/parity-results.md).
add_test(NAME parity-results
         COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tests/port/check-parity.py
                 ${PROJECT_SOURCE_DIR})
set_tests_properties(i18n-catalog desktop-file appstream handbook-links parity-results
    PROPERTIES
    LABELS packaging SKIP_RETURN_CODE 2 TIMEOUT 120 ENVIRONMENT "${_test_env}")
# Install rules: exact list of installed files (packaging contract).
add_test(NAME install-layout
         COMMAND ${PROJECT_SOURCE_DIR}/tests/port/check-install.sh
                 ${PROJECT_BINARY_DIR} $<IF:$<BOOL:${KSCOPE_BUILD_APP}>,ON,OFF>)
set_tests_properties(install-layout PROPERTIES LABELS packaging TIMEOUT 300
    ENVIRONMENT "${_test_env}")
