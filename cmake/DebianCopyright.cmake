# Run by CPack before it makes the deb: copies the installed LICENSE to the name that
# Debian expects (see Packaging.cmake).
file(GLOB_RECURSE _licences "${CPACK_TEMPORARY_DIRECTORY}/*/share/doc/kscope2/LICENSE")
list(LENGTH _licences _count)
if(NOT _count EQUAL 1)
    message(FATAL_ERROR "kscope2: expected one LICENSE below ${CPACK_TEMPORARY_DIRECTORY}, "
                        "found ${_count}")
endif()
get_filename_component(_dir "${_licences}" DIRECTORY)
configure_file("${_licences}" "${_dir}/copyright" COPYONLY)
message(STATUS "kscope2: added ${_dir}/copyright")
