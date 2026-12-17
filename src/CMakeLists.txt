# KScope application sources.
#
# Sources are grouped by the logical modules of .ai-factory/ARCHITECTURE.md. All files
# stay in this flat directory; the grouping only drives source_group() and the
# completeness check below.
#
# Every source except main.cpp is compiled into the kscope_core object library, which
# the tests link; the kscope executable is main.cpp linked with kscope_core. Set
# -DKSCOPE_BUILD_APP=OFF to keep the executable out of the default build.

# --- Module source lists --------------------------------------------------------
set(kscope_app_SRCS
    main.cpp kscope.cpp kscopeactions.cpp kscopepixmaps.cpp tabwidget.cpp
    searchlist.cpp progressdlg.cpp
    historycombo.cpp urlrequester.cpp pathcompleter.cpp welcomedlg.cpp
    handbookdlg.cpp imageviewerdlg.cpp)
set(kscope_config_SRCS
    kscopeconfig.cpp preferencesdlg.cpp prefcolor.cpp preffont.cpp preffrontend.cpp
    prefopt.cpp)
set(kscope_frontends_SRCS
    frontend.cpp cscopefrontend.cpp ctagsfrontend.cpp dotfrontend.cpp makefrontend.cpp
    configfrontend.cpp encoder.cpp datafiles.cpp sessionfile.cpp)
set(kscope_project_SRCS
    projectbase.cpp project.cpp projectmanager.cpp dirscanner.cpp filelist.cpp
    fileview.cpp newprojectdlg.cpp openprojectdlg.cpp projectfilesdlg.cpp
    scanprogressdlg.cpp imagefile.cpp updatedirdlg.cpp)
set(kscope_query_SRCS
    queryviewdriver.cpp queryview.cpp querypagebase.cpp querypage.cpp historypage.cpp
    historyview.cpp querywidget.cpp queryresultsmenu.cpp queryviewdlg.cpp
    searchresultsdlg.cpp symboldlg.cpp cscopemsgdlg.cpp cscopeprogress.cpp)
set(kscope_calltree_SRCS
    calltreemanager.cpp calltreedlg.cpp treewidget.cpp graphwidget.cpp graphnode.cpp
    graphedge.cpp graphprefdlg.cpp)
set(kscope_editor_SRCS
    editormanager.cpp editortabs.cpp editorpage.cpp ctagslist.cpp symbolcompletion.cpp
    bookmarksdlg.cpp imagepage.cpp)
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

# --- Generated parser for saved call-tree/graph files ---------------------------
BISON_TARGET(dotparse dotparse.ypp ${CMAKE_CURRENT_BINARY_DIR}/dotparse.cpp
             DEFINES_FILE ${CMAKE_CURRENT_BINARY_DIR}/dotparse.h)
FLEX_TARGET(dotscan dotscan.lpp ${CMAKE_CURRENT_BINARY_DIR}/dotscan.cpp)
ADD_FLEX_BISON_DEPENDENCY(dotscan dotparse)

# --- Designer forms ---------------------------------------------------------------
# ki18n_wrap_ui makes uic use tr2i18n (gettext).
set(KSCOPE_UI_FORMS
    autocompletionlayout.ui bookmarkslayout.ui calltreelayout.ui cscopemsglayout.ui
    fileviewlayout.ui graphpreflayout.ui imageviewerlayout.ui makelayout.ui
    newprojectlayout.ui openprojectlayout.ui prefcolorlayout.ui preffontlayout.ui preffrontendlayout.ui
    prefoptlayout.ui projectfileslayout.ui queryviewlayout.ui querywidgetlayout.ui
    scanprogresslayout.ui searchresultslayout.ui symbollayout.ui updatedirlayout.ui
    welcomelayout.ui)
ki18n_wrap_ui(kscope_UI_HDRS ${KSCOPE_UI_FORMS})
# Qt resources: the XMLGUI file (found by KXmlGui at :/kxmlgui5/kscope/) and the
# application's own pictures (:/kscope/pics/), so the GUI works uninstalled.
set(KSCOPE_RESOURCES kscope.qrc)
list(LENGTH KSCOPE_UI_FORMS _n_forms)
message(STATUS "kscope: ${_n_forms} Designer forms")

# --- Program code without main() (kscope_core) --------------------------------------
# With the generated parser for saved call-tree files, the forms and the resources.
set(kscope_core_SRCS ${kscope_SRCS})
list(REMOVE_ITEM kscope_core_SRCS main.cpp)
add_library(kscope_core OBJECT ${kscope_core_SRCS} ${BISON_dotparse_OUTPUTS}
    ${FLEX_dotscan_OUTPUTS} ${kscope_UI_HDRS} ${KSCOPE_RESOURCES})
set_target_properties(kscope_core PROPERTIES AUTOMOC ON AUTOUIC OFF AUTORCC ON)
target_include_directories(kscope_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR} ${PROJECT_BINARY_DIR})
# TRANSLATION_DOMAIN: i18n() and the forms' tr2i18n() use the "kscope" catalogue, also
# in the tests (which do not call setApplicationDomain()).
target_compile_definitions(kscope_core PUBLIC HAVE_CONFIG_H TRANSLATION_DOMAIN="kscope")
# Direct dependencies: no others without a good reason (docs/building.md).
# ConfigGui: KConfig needs it to read and write colours and fonts.
target_link_libraries(kscope_core PUBLIC
    Qt6::Widgets
    KF6::TextEditor
    KF6::ConfigCore
    KF6::ConfigGui
    KF6::I18n
    KF6::XmlGui
    KF6::CoreAddons)

# --- Application target -------------------------------------------------------------
add_executable(kscope main.cpp)
set_target_properties(kscope PROPERTIES AUTOMOC ON AUTOUIC OFF)
target_include_directories(kscope PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR} ${PROJECT_BINARY_DIR})
target_compile_definitions(kscope PRIVATE HAVE_CONFIG_H)
target_link_libraries(kscope PRIVATE
    kscope_core
    Qt6::Widgets
    KF6::TextEditor
    KF6::ConfigCore
    KF6::ConfigGui
    KF6::I18n
    KF6::XmlGui
    KF6::CoreAddons)

# A program started from the build directory finds the kscope_config script and the
# handbook of the source tree in "share" next to it (src/datafiles.cpp).
set(_share ${CMAKE_CURRENT_BINARY_DIR}/share)
file(MAKE_DIRECTORY ${_share}/kscope ${_share}/doc/kscope)
file(CREATE_LINK ${CMAKE_CURRENT_SOURCE_DIR}/kscope_config
     ${_share}/kscope/kscope_config SYMBOLIC)
file(CREATE_LINK ${PROJECT_SOURCE_DIR}/doc/en ${_share}/doc/kscope/handbook SYMBOLIC)

if(NOT KSCOPE_BUILD_APP)
    set_target_properties(kscope PROPERTIES EXCLUDE_FROM_ALL TRUE)
    message(STATUS "kscope: kscope target excluded from ALL (KSCOPE_BUILD_APP=OFF)")
endif()

# --- Installation -------------------------------------------------------------------
if(KSCOPE_BUILD_APP)
    install(TARGETS kscope ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
endif()

# kscopeui.rc and the pictures are embedded (kscope.qrc) and not installed. The
# application icon is both embedded and installed (for the desktop entry).
install(PROGRAMS kscope_config DESTINATION ${KDE_INSTALL_DATADIR}/kscope)
install(FILES io.github.termim.kscope2.desktop DESTINATION ${KDE_INSTALL_APPDIR})
install(FILES io.github.termim.kscope2.metainfo.xml DESTINATION ${KDE_INSTALL_METAINFODIR})
# ECM only accepts freedesktop groups ("apps") in the file names.
ecm_install_icons(ICONS 16-apps-kscope.png 32-apps-kscope.png
                  DESTINATION ${KDE_INSTALL_ICONDIR})
