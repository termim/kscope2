# Tests registered with CTest. Run with: ctest --test-dir <build-dir> --output-on-failure

# LANGUAGE: tests compare English strings; an installed kscope2.mo must not translate
# them (tst_i18n sets its languages itself).
set(_test_env "QT_FORCE_STDERR_LOGGING=1" "VERBOSE=0" "LANGUAGE=en_US")

# Regenerates the cscope/ctags/dot/make fixtures and the output of the checks of the
# tools, and compares them with tests/tooldata/fixtures/. Exit 2 = a required tool is
# missing -> reported as skipped.
add_test(NAME tool-output
         COMMAND ${PROJECT_SOURCE_DIR}/tests/tooldata/check-fixtures.sh)
set_tests_properties(tool-output PROPERTIES
    LABELS tools
    SKIP_RETURN_CODE 2
    TIMEOUT 300
    ENVIRONMENT "${_test_env}")

# --- Tests of the program -------------------------------------------------------------------
find_package(Qt6 REQUIRED COMPONENTS Test)

# Encoder (src/frontends/encoder.cpp, compiled in kscope_core).
add_executable(tst_encoder tst_encoder.cpp)
set_target_properties(tst_encoder PROPERTIES AUTOMOC ON)
target_link_libraries(tst_encoder PRIVATE kscope_core Qt6::Test)
add_test(NAME encoder COMMAND tst_encoder)
set_tests_properties(encoder PROPERTIES LABELS unit ENVIRONMENT "${_test_env}")

# Names of saved query pages and call trees (src/frontends/sessionfile.cpp).
add_executable(tst_sessionfile tst_sessionfile.cpp)
set_target_properties(tst_sessionfile PROPERTIES AUTOMOC ON)
target_link_libraries(tst_sessionfile PRIVATE kscope_core Qt6::Test)
add_test(NAME sessionfile COMMAND tst_sessionfile)
set_tests_properties(sessionfile PROPERTIES LABELS unit ENVIRONMENT "${_test_env}")

# Tool back-ends (src/frontends/*tool.cpp and makefrontend.cpp, in kscope_core):
# parsers over recorded output, argument mapping, and end-to-end cscope/make runs on
# the sample.
add_executable(tst_frontends tst_frontends.cpp)
set_target_properties(tst_frontends PROPERTIES AUTOMOC ON)
target_include_directories(tst_frontends PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(tst_frontends PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(tst_frontends PRIVATE kscope_core Qt6::Test)
add_test(NAME frontends COMMAND tst_frontends)
set_tests_properties(frontends PROPERTIES LABELS unit ENVIRONMENT "${_test_env}")

# Checks of the tools (src/frontends/basetool.cpp and the checks of the *tool.cpp
# files): fake programs, candidates in PATH, time-outs, recorded real output.
add_executable(tst_tools tst_tools.cpp)
set_target_properties(tst_tools PROPERTIES AUTOMOC ON)
target_include_directories(tst_tools PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(tst_tools PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(tst_tools PRIVATE kscope_core Qt6::Test)
add_test(NAME tools COMMAND tst_tools)
set_tests_properties(tools PROPERTIES LABELS unit
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

# Class data (src/frontends/classindex.cpp, src/frontends/classquery.cpp): the queries on
# recorded output of Universal Ctags, builds with fake programs and the real ctags.
add_executable(tst_classquery tst_classquery.cpp)
set_target_properties(tst_classquery PROPERTIES AUTOMOC ON)
target_include_directories(tst_classquery PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(tst_classquery PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(tst_classquery PRIVATE kscope_core Qt6::Test)
add_test(NAME classquery COMMAND tst_classquery)
set_tests_properties(classquery PROPERTIES LABELS unit
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

# Project files (src/project/project*.cpp): KDE 3 fixtures read and written
# byte-identically, error messages, options, cscope.files, temporary projects, sample
# end to end.
add_executable(tst_project tst_project.cpp projcase.cpp)
set_target_properties(tst_project PROPERTIES AUTOMOC ON)
target_include_directories(tst_project PRIVATE ${PROJECT_SOURCE_DIR}/src
                                               ${PROJECT_SOURCE_DIR}/tests)
target_compile_definitions(tst_project PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(tst_project PRIVATE kscope_core Qt6::Test)
add_test(NAME project COMMAND tst_project)
set_tests_properties(project PROPERTIES LABELS unit ENVIRONMENT "${_test_env}")

# DirScanner (src/project/dirscanner.cpp): worker-thread scan with progress/done signals.
add_executable(tst_dirscanner tst_dirscanner.cpp)
set_target_properties(tst_dirscanner PROPERTIES AUTOMOC ON)
target_include_directories(tst_dirscanner PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_dirscanner PRIVATE kscope_core Qt6::Test)
add_test(NAME dirscanner COMMAND tst_dirscanner)
set_tests_properties(dirscanner PROPERTIES LABELS unit ENVIRONMENT "${_test_env}")

# Designer forms (src/*/*.ui): Qt 6 format without Qt 3 / KDE classes, unique widget
# names, accepted by uic without messages, generated with tr2i18n (ki18n_wrap_ui).
add_test(NAME forms-format
         COMMAND ${PROJECT_SOURCE_DIR}/tests/check-forms.sh
                 ${PROJECT_SOURCE_DIR}/src $<TARGET_FILE:Qt6::uic>
                 ${PROJECT_BINARY_DIR}/src)
set_tests_properties(forms-format PROPERTIES LABELS unit ENVIRONMENT "${_test_env}")

# Replacement widgets (src/app/urlrequester.cpp, src/app/historycombo.cpp): KDE 3 path
# expansion and history rules.
add_executable(tst_formwidgets tst_formwidgets.cpp)
set_target_properties(tst_formwidgets PROPERTIES AUTOMOC ON)
target_include_directories(tst_formwidgets PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_formwidgets PRIVATE kscope_core Qt6::Test)
add_test(NAME formwidgets COMMAND tst_formwidgets)
set_tests_properties(formwidgets PROPERTIES
    LABELS unit
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

# Forms set up through their Ui:: classes and the dialogs compiled in kscope_core
# (new project, search results, scan progress, cscope messages, welcome).
add_executable(tst_forms tst_forms.cpp)
set_target_properties(tst_forms PROPERTIES AUTOMOC ON)
target_include_directories(tst_forms PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_forms PRIVATE kscope_core Qt6::Test)
add_test(NAME forms COMMAND tst_forms)
set_tests_properties(forms PROPERTIES
    LABELS unit
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

add_executable(tst_queryviews tst_queryviews.cpp)
set_target_properties(tst_queryviews PROPERTIES AUTOMOC ON)
target_include_directories(tst_queryviews PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_queryviews PRIVATE kscope_core Qt6::Test)
target_compile_definitions(tst_queryviews PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME queryviews COMMAND tst_queryviews)
set_tests_properties(queryviews PROPERTIES
    LABELS unit
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

add_executable(tst_querywidget tst_querywidget.cpp)
set_target_properties(tst_querywidget PROPERTIES AUTOMOC ON)
target_include_directories(tst_querywidget PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_querywidget PRIVATE kscope_core Qt6::Test)
target_compile_definitions(tst_querywidget PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME querywidget COMMAND tst_querywidget)
set_tests_properties(querywidget PROPERTIES
    LABELS unit
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

add_executable(tst_mainwindow tst_mainwindow.cpp)
set_target_properties(tst_mainwindow PROPERTIES AUTOMOC ON)
target_include_directories(tst_mainwindow PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_mainwindow PRIVATE
    kscope_core Qt6::Test KF6::TextEditor KF6::XmlGui)
target_compile_definitions(tst_mainwindow PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME mainwindow COMMAND tst_mainwindow)
set_tests_properties(mainwindow PROPERTIES
    LABELS unit
    TIMEOUT 120
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

# The main window on the sample project with the real cscope, ctags and dot
# (skipped without cscope or ctags).
add_executable(tst_application tst_application.cpp)
set_target_properties(tst_application PROPERTIES AUTOMOC ON)
target_include_directories(tst_application PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_application PRIVATE
    kscope_core Qt6::Test KF6::TextEditor KF6::XmlGui)
target_compile_definitions(tst_application PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME application COMMAND tst_application)
set_tests_properties(application PROPERTIES
    LABELS unit
    TIMEOUT 300
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

# Translations: i18n(), forms (tr2i18n) and XMLGUI menus use the kscope2 catalogue.
add_executable(tst_i18n tst_i18n.cpp)
set_target_properties(tst_i18n PROPERTIES AUTOMOC ON)
target_include_directories(tst_i18n PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_i18n PRIVATE
    kscope_core Qt6::Test KF6::TextEditor KF6::XmlGui KF6::I18n)
target_compile_definitions(tst_i18n PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
    KSCOPE_LOCALE_DIR="${PROJECT_BINARY_DIR}/locale")
add_dependencies(tst_i18n pofiles)
add_test(NAME i18n COMMAND tst_i18n)
set_tests_properties(i18n PROPERTIES LABELS unit TIMEOUT 120
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

add_executable(tst_lists tst_lists.cpp)
set_target_properties(tst_lists PROPERTIES AUTOMOC ON)
target_include_directories(tst_lists PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_lists PRIVATE kscope_core Qt6::Test)
target_compile_definitions(tst_lists PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME lists COMMAND tst_lists)
set_tests_properties(lists PROPERTIES
    LABELS unit
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

add_executable(tst_callgraph tst_callgraph.cpp)
set_target_properties(tst_callgraph PROPERTIES AUTOMOC ON)
target_include_directories(tst_callgraph PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_callgraph PRIVATE kscope_core Qt6::Test)
target_compile_definitions(tst_callgraph PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME callgraph COMMAND tst_callgraph)
set_tests_properties(callgraph PROPERTIES
    LABELS unit
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

add_executable(tst_calltree tst_calltree.cpp)
set_target_properties(tst_calltree PROPERTIES AUTOMOC ON)
target_include_directories(tst_calltree PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_calltree PRIVATE kscope_core Qt6::Test)
target_compile_definitions(tst_calltree PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME calltree COMMAND tst_calltree)
set_tests_properties(calltree PROPERTIES
    LABELS unit
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

# The window with the hierarchy of a class, on recorded class data
add_executable(tst_classtree tst_classtree.cpp)
set_target_properties(tst_classtree PROPERTIES AUTOMOC ON)
target_include_directories(tst_classtree PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_classtree PRIVATE kscope_core Qt6::Test)
target_compile_definitions(tst_classtree PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME classtree COMMAND tst_classtree)
set_tests_properties(classtree PROPERTIES
    LABELS unit
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

# Editor integration: a real KTextEditor 6 document on the offscreen platform
add_executable(tst_editor tst_editor.cpp)
set_target_properties(tst_editor PROPERTIES AUTOMOC ON)
target_include_directories(tst_editor PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_editor PRIVATE kscope_core Qt6::Test KF6::TextEditor)
target_compile_definitions(tst_editor PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME editor COMMAND tst_editor)
set_tests_properties(editor PROPERTIES
    LABELS unit
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

add_executable(tst_editortabs tst_editortabs.cpp)
set_target_properties(tst_editortabs PROPERTIES AUTOMOC ON)
target_include_directories(tst_editortabs PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_editortabs PRIVATE kscope_core Qt6::Test KF6::TextEditor)
target_compile_definitions(tst_editortabs PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME editortabs COMMAND tst_editortabs)
set_tests_properties(editortabs PROPERTIES
    LABELS unit
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

# The editor theme as the look of the windows (src/editor/editortheme.cpp,
# src/app/apptheme.cpp), with the themes of the installed KTextEditor
add_executable(tst_theme tst_theme.cpp)
set_target_properties(tst_theme PROPERTIES AUTOMOC ON)
target_include_directories(tst_theme PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_theme PRIVATE kscope_core Qt6::Test KF6::TextEditor)
add_test(NAME theme COMMAND tst_theme)
set_tests_properties(theme PROPERTIES
    LABELS unit
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

# KScopeConfig, against the kscoperc fixtures of KDE 3
add_executable(tst_kscopeconfig tst_kscopeconfig.cpp cfgcase.cpp)
set_target_properties(tst_kscopeconfig PROPERTIES AUTOMOC ON)
target_include_directories(tst_kscopeconfig PRIVATE ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(tst_kscopeconfig PRIVATE kscope_core Qt6::Test)
target_compile_definitions(tst_kscopeconfig PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME kscopeconfig COMMAND tst_kscopeconfig)
set_tests_properties(kscopeconfig PROPERTIES
    LABELS unit
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

# The preferences dialogue and its pages, on the offscreen platform
add_executable(tst_preferences tst_preferences.cpp)
set_target_properties(tst_preferences PROPERTIES AUTOMOC ON)
target_include_directories(tst_preferences PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_preferences PRIVATE kscope_core Qt6::Test)
target_compile_definitions(tst_preferences PRIVATE
    KSCOPE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME preferences COMMAND tst_preferences)
set_tests_properties(preferences PROPERTIES
    LABELS unit
    ENVIRONMENT "${_test_env};QT_QPA_PLATFORM=offscreen")

# The program finds its handbook when it is started from the build directory.
add_test(NAME build-share
         COMMAND ${PROJECT_SOURCE_DIR}/tests/check-build-share.sh
                 ${PROJECT_BINARY_DIR}/src/share)
set_tests_properties(build-share PROPERTIES LABELS packaging ENVIRONMENT "${_test_env}")

# --- Packaging checks: catalogues, desktop entry, metainfo, handbook ---------------
find_package(Python3 REQUIRED COMPONENTS Interpreter)
# Translation template is current and the catalogues compile (tools/i18n/messages.sh).
add_test(NAME i18n-catalog COMMAND ${PROJECT_SOURCE_DIR}/tools/i18n/messages.sh check)
# Desktop entry and AppStream metainfo validate.
add_test(NAME desktop-file COMMAND ${PROJECT_SOURCE_DIR}/tests/check-packaging.sh desktop)
add_test(NAME appstream COMMAND ${PROJECT_SOURCE_DIR}/tests/check-packaging.sh appstream)
# Handbook pages: links, anchors, images.
add_test(NAME handbook-links
         COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tests/check-handbook.py
                 ${PROJECT_SOURCE_DIR}/doc/en)
# README.md: links and screenshots of the landing page.
add_test(NAME readme-links
         COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tests/check-readme.py
                 ${PROJECT_SOURCE_DIR})
# The name of the program in all texts that a user sees, and in the desktop files.
add_test(NAME names
         COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tests/check-names.py
                 ${PROJECT_SOURCE_DIR})
# Translation tools: new catalogues, statistics, desktop entry and metainfo.
add_test(NAME i18n-tools
         COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tests/check-i18n-tools.py
                 ${PROJECT_SOURCE_DIR})
# Release tool, and the version and date in all files that name them.
add_test(NAME release
         COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tests/check-release.py
                 ${PROJECT_SOURCE_DIR})
# release.py create and ci-run, in a temporary git repository with a fake gh. Exit 2 = no
# git, as in builds of the packages outside the CI -> reported as skipped.
add_test(NAME release-create
         COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tests/check-release-create.py
                 ${PROJECT_SOURCE_DIR})
set_tests_properties(i18n-catalog i18n-tools desktop-file appstream handbook-links
    readme-links names release release-create
    PROPERTIES
    LABELS packaging SKIP_RETURN_CODE 2 TIMEOUT 120 ENVIRONMENT "${_test_env}")
# Manual page: no messages of groff, and the options of the program if it is built.
add_test(NAME man-page
         COMMAND ${PROJECT_SOURCE_DIR}/tests/check-man.sh
                 ${PROJECT_SOURCE_DIR}/doc/man/kscope2.1
                 $<$<BOOL:${KSCOPE_BUILD_APP}>:$<TARGET_FILE:kscope2>>
         COMMAND_EXPAND_LISTS)
set_tests_properties(man-page PROPERTIES
    LABELS packaging SKIP_RETURN_CODE 2 TIMEOUT 120 ENVIRONMENT "${_test_env}")
# Install rules: exact list of installed files (packaging contract).
add_test(NAME install-layout
         COMMAND ${PROJECT_SOURCE_DIR}/tests/check-install.sh
                 ${PROJECT_BINARY_DIR} $<IF:$<BOOL:${KSCOPE_BUILD_APP}>,ON,OFF>)
set_tests_properties(install-layout PROPERTIES LABELS packaging TIMEOUT 300
    ENVIRONMENT "${_test_env}")
