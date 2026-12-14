# KScope: CMake + ECM build for the Qt 6 port.
#
# Target stack and its build-system consequences: docs/port/adr-0001-target-stack.md.
# Build instructions: docs/port/building.md.
cmake_minimum_required(VERSION 3.16)

# The version stays 1.6.2 until the release milestone bumps it.
project(kscope VERSION 1.6.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# --- ECM ---------------------------------------------------------------------
# ECM provides KDEInstallDirs, ecm_install_icons() and FindKF6.cmake (needed by
# find_package(KF6 COMPONENTS ...)).
#
# Deliberately NOT included: KDECompilerSettings (and KDECMakeSettings, which pulls it
# in). It defines QT_NO_KEYWORDS, and KScope's headers use the bare Qt keywords
# signals/slots/emit (ADR-0001, "Build system"). Renaming them to Q_SIGNALS/Q_SLOTS/
# Q_EMIT can be a later, separate change.
find_package(ECM 6.0 REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
include(KDEInstallDirs)
include(ECMInstallIcons)

# --- Dependencies (ADR-0001 allow-list) --------------------------------------
find_package(Qt6 6.6 REQUIRED COMPONENTS Core Widgets)  # 6.6: QRegularExpression::NonPathWildcardConversion
find_package(KF6 REQUIRED COMPONENTS TextEditor Config I18n XmlGui CoreAddons)
find_package(FLEX REQUIRED)
find_package(BISON REQUIRED)

# --- Options -------------------------------------------------------------------
option(KSCOPE_BUILD_APP "Build the kscope executable in the default target" ON)

configure_file(config.h.cmake ${PROJECT_BINARY_DIR}/config.h)

message(STATUS "kscope: version ${PROJECT_VERSION}")
message(STATUS "kscope: Qt ${Qt6_VERSION}, KF6 TextEditor ${KF6TextEditor_VERSION}, "
               "ECM ${ECM_VERSION}, flex ${FLEX_VERSION}, bison ${BISON_VERSION}")
message(STATUS "kscope: KSCOPE_BUILD_APP=${KSCOPE_BUILD_APP}")

add_subdirectory(src)

# Translations: compiles po/<lang>/kscope.po into <build>/locale/<lang>/LC_MESSAGES/
# kscope.mo and installs it under KDE_INSTALL_LOCALEDIR. Update the catalogues with
# tools/i18n/messages.sh (see docs/port/i18n-packaging.md).
ki18n_install(po)

# The handbook (Markdown + screenshots), shown by Help > KScope Handbook.
install(DIRECTORY doc/en/ DESTINATION ${KDE_INSTALL_DATAROOTDIR}/doc/kscope/handbook
        FILES_MATCHING PATTERN "*.md" PATTERN "*.png")

# --- Tests ---------------------------------------------------------------------
include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
