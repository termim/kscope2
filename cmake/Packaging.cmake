# Packages of KScope for the system that the build runs on, made with CPack:
#
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
#   cmake --build build
#   (cd build && cpack)
#
# The generator (deb or rpm) and the release suffix come from /etc/os-release. On a
# system that is not known here, no generator is preset and "cpack -G" chooses one.
# Included last by the top-level CMakeLists.txt; see docs/packaging.md.

# --- The system ----------------------------------------------------------------------
set(_os_id "")
set(_os_version "")
if(EXISTS /etc/os-release)
    file(STRINGS /etc/os-release _lines REGEX "^(ID|VERSION_ID)=")
    foreach(_line IN LISTS _lines)
        string(REGEX REPLACE "^[A-Z_]+=\"?([^\"]*)\"?$" "\\1" _value "${_line}")
        if(_line MATCHES "^ID=")
            set(_os_id "${_value}")
        else()
            set(_os_version "${_value}")
        endif()
    endforeach()
endif()

# --- All packages ----------------------------------------------------------------------
set(CPACK_PACKAGE_NAME kscope)
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_VENDOR "KScope")
set(CPACK_PACKAGE_CONTACT "Mikhail Terekhov <termim@gmail.com>")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/termim/kscope2")
# The texts of src/io.github.termim.kscope2.metainfo.xml
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Source-editing environment for large C projects")
set(CPACK_PACKAGE_DESCRIPTION
"KScope is a source-editing environment for C and C-style languages. It
combines the Kate editor component with Cscope, Ctags and Graphviz.")
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_STRIP_FILES ON)
# Whatever the umask of the build is
set(CPACK_INSTALL_DEFAULT_DIRECTORY_PERMISSIONS
    OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE
    WORLD_READ WORLD_EXECUTE)

# --- deb ------------------------------------------------------------------------------
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_SECTION devel)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
# The SVG plugin draws KScope's own pictures; the linked Svg library does not need it.
set(CPACK_DEBIAN_PACKAGE_DEPENDS "cscope, qt6-svg-plugins")
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS
    "universal-ctags | exuberant-ctags, graphviz, make, breeze-icon-theme")

# --- rpm ------------------------------------------------------------------------------
set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
set(CPACK_RPM_PACKAGE_LICENSE "BSD-2-Clause AND GFDL-1.1-or-later")
# With the SVG plugin, whose package has another name on each system (see below)
set(CPACK_RPM_PACKAGE_REQUIRES "cscope")
# Directories that belong to other packages
set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
    /usr/share/applications /usr/share/metainfo /usr/share/icons
    /usr/share/icons/hicolor /usr/share/locale)
foreach(_size 16x16 32x32)
    list(APPEND CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
         /usr/share/icons/hicolor/${_size} /usr/share/icons/hicolor/${_size}/apps)
endforeach()
file(GLOB _catalogues RELATIVE ${PROJECT_SOURCE_DIR}/po ${PROJECT_SOURCE_DIR}/po/*/kscope.po)
foreach(_catalogue IN LISTS _catalogues)
    get_filename_component(_lang ${_catalogue} DIRECTORY)
    list(APPEND CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
         /usr/share/locale/${_lang} /usr/share/locale/${_lang}/LC_MESSAGES)
endforeach()

# --- Generator and release of this system -------------------------------------------------
set(_rpm_recommends "")
if(_os_id STREQUAL "debian")
    set(CPACK_GENERATOR DEB)
    set(CPACK_DEBIAN_PACKAGE_RELEASE "1deb${_os_version}")
    set(_release ${CPACK_DEBIAN_PACKAGE_RELEASE})
elseif(_os_id STREQUAL "ubuntu")
    set(CPACK_GENERATOR DEB)
    set(CPACK_DEBIAN_PACKAGE_RELEASE "1ubuntu${_os_version}")
    set(_release ${CPACK_DEBIAN_PACKAGE_RELEASE})
elseif(_os_id STREQUAL "fedora")
    set(CPACK_GENERATOR RPM)
    set(CPACK_RPM_PACKAGE_RELEASE 1)
    set(CPACK_RPM_PACKAGE_RELEASE_DIST ON)
    set(_release "1.fc${_os_version}")
    string(APPEND CPACK_RPM_PACKAGE_REQUIRES ", qt6-qtsvg")
    set(_rpm_recommends ctags graphviz make breeze-icon-theme)
elseif(_os_id STREQUAL "opensuse-leap")
    # Leap defines no dist tag. Its packages ctags and universal-ctags have the same
    # file but declare no conflict, and gdb brings in ctags: accept either of them.
    string(REPLACE "." "" _leap "${_os_version}")
    set(CPACK_GENERATOR RPM)
    set(CPACK_RPM_PACKAGE_RELEASE "1.lp${_leap}")
    set(_release ${CPACK_RPM_PACKAGE_RELEASE})
    string(APPEND CPACK_RPM_PACKAGE_REQUIRES ", libQt6Svg6")
    set(_rpm_recommends "(universal-ctags or ctags)" graphviz make kf6-breeze-icons)
endif()

# CPack has no variable for "Recommends" of an rpm before CMake 4; these lines go into the
# header of the spec file.
if(_rpm_recommends)
    list(TRANSFORM _rpm_recommends PREPEND "Recommends: ")
    list(JOIN _rpm_recommends "\n" CPACK_RPM_SPEC_MORE_DEFINE)
endif()

if(CPACK_GENERATOR)
    if(CPACK_GENERATOR STREQUAL "DEB")
        # Debian wants the licence as "copyright"; only the deb has this file.
        set(CPACK_PRE_BUILD_SCRIPTS ${PROJECT_SOURCE_DIR}/cmake/DebianCopyright.cmake)
        set(_file "kscope_${PROJECT_VERSION}-${_release}_<arch>.deb")
    else()
        set(_file "kscope-${PROJECT_VERSION}-${_release}.${CMAKE_SYSTEM_PROCESSOR}.rpm")
    endif()
    message(STATUS "kscope: package ${_file} (generator ${CPACK_GENERATOR}, "
                   "release ${_release})")
else()
    message(STATUS "kscope: no package generator preset for the system \"${_os_id}\"")
endif()

include(CPack)
