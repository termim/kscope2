# KScope application sources.
#
# Sources are grouped by the logical modules of .ai-factory/ARCHITECTURE.md. All files
# stay in this flat directory; the grouping only drives source_group() and the
# completeness check below.
#
# Port state (CMake build milestone): the default target runs flex, bison and moc but
# does not compile the application, because the sources still use Qt 3 / KDE 3 APIs and
# the Designer forms are in Qt 3 format. Set -DKSCOPE_BUILD_APP=ON (or build the
# "kscope" target explicitly) to compile it once the porting milestones are done.

# --- Module source lists --------------------------------------------------------
set(kscope_app_SRCS
    main.cpp kscope.cpp kscopeactions.cpp kscopepixmaps.cpp tabwidget.cpp
    searchlist.cpp progressdlg.cpp
    historycombo.cpp urlrequester.cpp welcomedlg.cpp)
set(kscope_config_SRCS
    kscopeconfig.cpp kde3config.cpp preferencesdlg.cpp prefcolor.cpp preffont.cpp
    preffrontend.cpp prefopt.cpp)
set(kscope_frontends_SRCS
    frontend.cpp cscopefrontend.cpp ctagsfrontend.cpp dotfrontend.cpp makefrontend.cpp
    configfrontend.cpp encoder.cpp)
set(kscope_project_SRCS
    projectbase.cpp project.cpp projectmanager.cpp dirscanner.cpp filelist.cpp
    fileview.cpp newprojectdlg.cpp openprojectdlg.cpp projectfilesdlg.cpp
    scanprogressdlg.cpp)
set(kscope_query_SRCS
    queryviewdriver.cpp queryview.cpp querypagebase.cpp querypage.cpp historypage.cpp
    historyview.cpp querywidget.cpp queryresultsmenu.cpp queryviewdlg.cpp
    searchresultsdlg.cpp symboldlg.cpp cscopemsgdlg.cpp cscopeprogress.cpp)
set(kscope_calltree_SRCS
    calltreemanager.cpp calltreedlg.cpp treewidget.cpp graphwidget.cpp graphnode.cpp
    graphedge.cpp graphprefdlg.cpp)
set(kscope_editor_SRCS
    editormanager.cpp editortabs.cpp editorpage.cpp ctagslist.cpp symbolcompletion.cpp
    bookmarksdlg.cpp)
set(kscope_make_SRCS
    makedlg.cpp)

set(KSCOPE_MODULES app config frontends project query calltree editor make)

set(kscope_SRCS)
foreach(_module IN LISTS KSCOPE_MODULES)
    list(LENGTH kscope_${_module}_SRCS _count)
    message(VERBOSE "kscope: module ${_module}: ${_count} sources")
    source_group("${_module}" FILES ${kscope_${_module}_SRCS})
    list(APPEND kscope_SRCS ${kscope_${_module}_SRCS})
endforeach()

# Every src/*.cpp must belong to exactly one module.
file(GLOB _all_cpp RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS
     ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
set(_listed ${kscope_SRCS})
list(REMOVE_DUPLICATES _listed)
list(LENGTH kscope_SRCS _n_listed)
list(LENGTH _listed _n_unique)
if(NOT _n_listed EQUAL _n_unique)
    message(FATAL_ERROR "kscope: a source file is listed in more than one module")
endif()
set(_missing ${_all_cpp})
list(REMOVE_ITEM _missing ${_listed})
set(_unknown ${_listed})
list(REMOVE_ITEM _unknown ${_all_cpp})
if(_missing OR _unknown)
    message(FATAL_ERROR "kscope: module lists out of date. "
                        "Not in any module: ${_missing}. Listed but missing: ${_unknown}")
endif()
message(STATUS "kscope: ${_n_unique} sources in ${CMAKE_CURRENT_SOURCE_DIR}")

# --- Ported sources (kscope_ported) ------------------------------------------------
# Sources that no longer use Qt 3 / KDE 3 APIs and compile against Qt 6. They are
# built by default as an OBJECT library so regressions are caught while the rest of
# the application is still being ported; each porting milestone adds its files here.
set(KSCOPE_PORTED_SRCS
    encoder.cpp
    # Tool backends port: QProcess front-ends, no configuration or UI dependencies
    frontend.cpp cscopefrontend.cpp ctagsfrontend.cpp dotfrontend.cpp
    makefrontend.cpp configfrontend.cpp cscopeprogress.cpp
    # Project & scanning port: KF6 KConfig project files, signal-based scanner
    projectbase.cpp project.cpp projectmanager.cpp dirscanner.cpp
    # Designer forms port: replacement widgets and dialogs on Ui:: classes
    historycombo.cpp urlrequester.cpp
    cscopemsgdlg.cpp newprojectdlg.cpp scanprogressdlg.cpp searchresultsdlg.cpp
    welcomedlg.cpp
    # Item views port: Qt 6 item views, settings passed in (no Config())
    searchlist.cpp
    queryview.cpp queryresultsmenu.cpp queryviewdriver.cpp queryviewdlg.cpp
    bookmarksdlg.cpp
    querypagebase.cpp querypage.cpp historyview.cpp historypage.cpp
    treewidget.cpp makedlg.cpp
    filelist.cpp fileview.cpp projectfilesdlg.cpp
    ctagslist.cpp symboldlg.cpp
    # Call graph port: QGraphicsView graph, settings passed in (no Config())
    graphnode.cpp graphedge.cpp graphwidget.cpp progressdlg.cpp
    calltreedlg.cpp calltreemanager.cpp graphprefdlg.cpp
    # Editor integration port: KTextEditor 6 documents and views, settings passed in
    tabwidget.cpp editormanager.cpp symbolcompletion.cpp editorpage.cpp
    editortabs.cpp
    # Configuration & preferences port: KF6 KConfig settings, Qt 6 dialog
    kde3config.cpp
    kscopeconfig.cpp
    preferencesdlg.cpp prefcolor.cpp preffont.cpp preffrontend.cpp prefopt.cpp
    # Main window & actions port: KF6 XMLGUI main window, Qt 6 docks and actions
    kscopepixmaps.cpp
    querywidget.cpp
    kscopeactions.cpp
    kscope.cpp)

foreach(_src IN LISTS KSCOPE_PORTED_SRCS)
    if(NOT _src IN_LIST _listed)
        message(FATAL_ERROR "kscope: ported source ${_src} is not in any module list")
    endif()
endforeach()
list(LENGTH KSCOPE_PORTED_SRCS _n_ported_srcs)
message(STATUS "kscope: ${_n_ported_srcs} of ${_n_unique} sources ported (kscope_ported)")

# --- Generated parser for saved call-tree/graph files ---------------------------
BISON_TARGET(dotparse dotparse.ypp ${CMAKE_CURRENT_BINARY_DIR}/dotparse.cpp
             DEFINES_FILE ${CMAKE_CURRENT_BINARY_DIR}/dotparse.h)
FLEX_TARGET(dotscan dotscan.lpp ${CMAKE_CURRENT_BINARY_DIR}/dotscan.cpp)
ADD_FLEX_BISON_DEPENDENCY(dotscan dotparse)

# --- Designer forms ---------------------------------------------------------------
# Designer forms (Qt 6 format, converted from 1.6.2 by tools/forms/). Every form is
# generated in the default build; ki18n_wrap_ui makes uic use tr2i18n (gettext).
set(KSCOPE_UI_FORMS
    autocompletionlayout.ui bookmarkslayout.ui calltreelayout.ui cscopemsglayout.ui
    fileviewlayout.ui graphpreflayout.ui makelayout.ui newprojectlayout.ui
    openprojectlayout.ui prefcolorlayout.ui preffontlayout.ui preffrontendlayout.ui
    prefoptlayout.ui projectfileslayout.ui queryviewlayout.ui querywidgetlayout.ui
    scanprogresslayout.ui searchresultslayout.ui symbollayout.ui welcomelayout.ui)
ki18n_wrap_ui(kscope_UI_HDRS ${KSCOPE_UI_FORMS})
# Qt resources: the XMLGUI file (found by KXmlGui at :/kxmlgui5/kscope/) and the
# application's own pictures (:/kscope/pics/), so the GUI works uninstalled.
set(KSCOPE_RESOURCES kscope.qrc)
list(LENGTH KSCOPE_UI_FORMS _n_forms)
message(STATUS "kscope: ${_n_forms} Designer forms")

# --- Application target -------------------------------------------------------------
add_executable(kscope
    ${kscope_SRCS}
    ${BISON_dotparse_OUTPUTS}
    ${FLEX_dotscan_OUTPUTS}
    ${kscope_UI_HDRS})
set_target_properties(kscope PROPERTIES AUTOMOC ON AUTOUIC OFF)
target_include_directories(kscope PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR} ${PROJECT_BINARY_DIR})
target_compile_definitions(kscope PRIVATE HAVE_CONFIG_H)
# Direct dependencies: the ADR-0001 allow-list only.
target_link_libraries(kscope PRIVATE
    Qt6::Widgets
    KF6::TextEditor
    KF6::ConfigCore
    KF6::I18n
    KF6::XmlGui
    KF6::CoreAddons)

if(NOT KSCOPE_BUILD_APP)
    set_target_properties(kscope PROPERTIES EXCLUDE_FROM_ALL TRUE)
    message(STATUS "kscope: kscope target excluded from ALL (KSCOPE_BUILD_APP=OFF)")
endif()

# Runs flex, bison and moc in the default build without compiling the application.
add_custom_target(kscope_generators ALL
    DEPENDS ${BISON_dotparse_OUTPUTS} ${FLEX_dotscan_OUTPUTS})
add_dependencies(kscope_generators kscope_autogen)

# Ported sources, compiled in the default build (see KSCOPE_PORTED_SRCS above).
if(KSCOPE_PORTED_SRCS)
    # The generated parser for saved call-tree files is part of the ported code.
    add_library(kscope_ported OBJECT ${KSCOPE_PORTED_SRCS} ${BISON_dotparse_OUTPUTS}
        ${FLEX_dotscan_OUTPUTS} ${kscope_UI_HDRS} ${KSCOPE_RESOURCES})
    set_target_properties(kscope_ported PROPERTIES AUTOMOC ON AUTOUIC OFF AUTORCC ON)
    target_include_directories(kscope_ported PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR} ${PROJECT_BINARY_DIR})
    target_compile_definitions(kscope_ported PUBLIC HAVE_CONFIG_H)
    # Same direct dependencies as the kscope target (ADR-0001 allow-list).
    target_link_libraries(kscope_ported PUBLIC
        Qt6::Widgets
        KF6::TextEditor
        KF6::ConfigCore
        KF6::I18n
        KF6::XmlGui
        KF6::CoreAddons)
endif()

# --- Installation -------------------------------------------------------------------
if(KSCOPE_BUILD_APP)
    install(TARGETS kscope ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
endif()

install(FILES kscopeui.rc DESTINATION ${KDE_INSTALL_KXMLGUIDIR}/kscope)
install(PROGRAMS kscope_config DESTINATION ${KDE_INSTALL_DATADIR}/kscope)
install(FILES
    file_ro.png file_rw.png file_save.png query_locked.png query_unlocked.png
    tab_list.png call_graph.png called_tree.png calling_tree.png bookmark.png
    DESTINATION ${KDE_INSTALL_DATADIR}/kscope/pics)
install(FILES kscope.desktop DESTINATION ${KDE_INSTALL_APPDIR})
# KDE 3 named these hi16-app-kscope.png etc.; ECM only accepts freedesktop groups
# ("apps"). The locolor lo16/lo32 icons are obsolete and not installed.
ecm_install_icons(ICONS 16-apps-kscope.png 32-apps-kscope.png
                  DESTINATION ${KDE_INSTALL_ICONDIR})
