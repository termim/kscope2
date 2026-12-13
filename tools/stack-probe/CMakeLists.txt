# Throwaway probe for the Qt 6 target stack decision (docs/port/adr-0001-target-stack.md).
# It is NOT the start of the real KScope CMake build.
#
#   tools/stack-probe/run-probe.sh      configure, build, self-test and measure
cmake_minimum_required(VERSION 3.16)
project(stack-probe LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# ECM is only located, to confirm it is available for the real build. Deliberately do
# NOT include(KDECompilerSettings): it defines QT_NO_KEYWORDS, and KScope's headers use
# the bare signals/slots/emit keywords.
find_package(ECM REQUIRED NO_MODULE)
message(STATUS "stack-probe: ECM ${ECM_VERSION} found at ${ECM_DIR}")
# find_package(KF6 COMPONENTS ...) is served by ECM's find-modules/FindKF6.cmake.
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

find_package(Qt6 REQUIRED COMPONENTS Core Widgets)
find_package(KF6 REQUIRED COMPONENTS TextEditor Config)
message(STATUS "stack-probe: Qt ${Qt6_VERSION}, KF6 TextEditor ${KF6TextEditor_VERSION}, "
               "KF6 Config ${KF6Config_VERSION}")

add_executable(stack-probe main.cpp)
# Direct dependencies only: everything else is pulled in transitively.
target_link_libraries(stack-probe PRIVATE Qt6::Widgets KF6::TextEditor KF6::ConfigCore)
