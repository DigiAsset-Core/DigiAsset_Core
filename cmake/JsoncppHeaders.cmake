# The sources include <jsoncpp/json/...>, which is where Debian and Ubuntu put the jsoncpp
# headers.  vcpkg and Homebrew put them directly in <json/...>.  Where only the second form
# exists, generate headers that forward the first to it.
find_path(JSONCPP_NESTED_HEADERS jsoncpp/json/value.h)
if(NOT JSONCPP_NESTED_HEADERS)
    message(STATUS "jsoncpp headers are not under jsoncpp/, generating forwarding headers")
    foreach(HEADER json reader value writer)
        file(CONFIGURE
                OUTPUT "${CMAKE_BINARY_DIR}/compat/jsoncpp/json/${HEADER}.h"
                CONTENT "#pragma once\n#include <json/${HEADER}.h>\n")
    endforeach()
    include_directories("${CMAKE_BINARY_DIR}/compat")
endif()
