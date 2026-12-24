# KScope: CMake + ECM build. Instructions and design notes: docs/building.md.
cmake_minimum_required(VERSION 3.16)

project(kscope2 VERSION 2.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# --- ECM ---------------------------------------------------------------------
# ECM provides KDEInstallDirs, ecm_install_icons() and FindKF6.cmake (needed by
# find_package(KF6 COMPONENTS ...)).
#
# Deliberately NOT included: KDECompilerSettings (and KDECMakeSettings, which pulls it
# in). It defines QT_NO_KEYWORDS, and KScope's headers use the bare Qt keywords
# signals/slots/emit (docs/building.md). Renaming them to Q_SIGNALS/Q_SLOTS/
# Q_EMIT can be a later, separate change.
find_package(ECM 6.0 REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
include(KDEInstallDirs)
include(ECMInstallIcons)

# --- Dependencies ------------------------------------------------------------
find_package(Qt6 6.6 REQUIRED COMPONENTS Core Widgets Svg)  # 6.6: QRegularExpression::NonPathWildcardConversion
find_package(KF6 REQUIRED COMPONENTS TextEditor Config I18n XmlGui CoreAddons)

# --- Options -------------------------------------------------------------------
option(KSCOPE_BUILD_APP "Build the kscope2 executable in the default target" ON)

configure_file(config.h.cmake ${PROJECT_BINARY_DIR}/config.h)

message(STATUS "kscope2: version ${PROJECT_VERSION}")
message(STATUS "kscope2: Qt ${Qt6_VERSION}, KF6 TextEditor ${KF6TextEditor_VERSION}, "
               "ECM ${ECM_VERSION}")
message(STATUS "kscope2: KSCOPE_BUILD_APP=${KSCOPE_BUILD_APP}")

add_subdirectory(src)

# Translations: compiles po/<lang>/kscope2.po into <build>/locale/<lang>/LC_MESSAGES/
# kscope2.mo and installs it under KDE_INSTALL_LOCALEDIR. Update the catalogues with
# tools/i18n/messages.sh (see docs/packaging.md).
ki18n_install(po)

# The handbook (Markdown + screenshots), shown by Help > KScope2 Handbook.
# It is not in share/doc, as the program needs it (Debian policy 12.3); a link leads there.
install(DIRECTORY doc/en/ DESTINATION ${KDE_INSTALL_DATADIR}/kscope2/handbook
        FILES_MATCHING PATTERN "*.md" PATTERN "*.png")
# The link is not named "handbook": the packages of 2.0.0 have a directory of that name,
# and neither rpm nor dpkg replaces a directory by a link.
file(CREATE_LINK ../../kscope2/handbook ${PROJECT_BINARY_DIR}/manual SYMBOLIC)
install(FILES ${PROJECT_BINARY_DIR}/manual
        DESTINATION ${KDE_INSTALL_DATAROOTDIR}/doc/kscope2)

install(FILES doc/man/kscope2.1 DESTINATION ${KDE_INSTALL_MANDIR}/man1)

# The licences of the program (BSD) and of the handbook (GNU FDL), and the authors.
install(FILES LICENSE LICENSE.FDL AUTHORS
        DESTINATION ${KDE_INSTALL_DATAROOTDIR}/doc/kscope2)

# --- Tests ---------------------------------------------------------------------
include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

# --- Packages --------------------------------------------------------------------
# deb or rpm, depending on the system; run "cpack" in the build directory.
include(cmake/Packaging.cmake)
