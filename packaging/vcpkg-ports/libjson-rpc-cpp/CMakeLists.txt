cmake_minimum_required(VERSION 3.21)
project(libjson-rpc-cpp VERSION 1.4.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

find_package(CURL REQUIRED)
find_package(jsoncpp CONFIG REQUIRED)

# headers upstream generates at configure time
set(MAJOR_VERSION ${PROJECT_VERSION_MAJOR})
set(MINOR_VERSION ${PROJECT_VERSION_MINOR})
set(PATCH_VERSION ${PROJECT_VERSION_PATCH})
set(JSONCPP_INCLUDE_PREFIX json)
set(GEN "${CMAKE_BINARY_DIR}/gen")
configure_file(src/jsonrpccpp/version.h.in "${GEN}/jsonrpccpp/version.h" @ONLY)
configure_file(src/jsonrpccpp/common/jsonparser.h.in "${GEN}/jsonrpccpp/common/jsonparser.h" @ONLY)

# streamreader/streamwriter serve only the socket connectors, which are not built
file(GLOB COMMON_SOURCES src/jsonrpccpp/common/*.cpp)
list(FILTER COMMON_SOURCES EXCLUDE REGEX "/stream(reader|writer)\\.cpp$")
file(GLOB CLIENT_SOURCES src/jsonrpccpp/client/*.cpp)

add_library(jsonrpccpp-common STATIC ${COMMON_SOURCES})
target_link_libraries(jsonrpccpp-common PUBLIC jsoncpp_lib)

add_library(jsonrpccpp-client STATIC ${CLIENT_SOURCES} src/jsonrpccpp/client/connectors/httpclient.cpp)
target_link_libraries(jsonrpccpp-client PUBLIC jsonrpccpp-common CURL::libcurl)

foreach(LIB jsonrpccpp-common jsonrpccpp-client)
    target_include_directories(${LIB} PUBLIC
            "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>"
            "$<BUILD_INTERFACE:${GEN}>"
            "$<BUILD_INTERFACE:${GEN}/jsonrpccpp/common>"
            "$<INSTALL_INTERFACE:include>")
endforeach()

# The server headers are installed because jsonrpccpp/server.h is included for its types.
# server/connectors is left out: nothing here implements them.
install(DIRECTORY src/jsonrpccpp "${GEN}/jsonrpccpp" DESTINATION include
        FILES_MATCHING PATTERN "*.h"
        PATTERN "connectors" EXCLUDE
        PATTERN "stream*.h" EXCLUDE)
install(FILES src/jsonrpccpp/client/connectors/httpclient.h
        DESTINATION include/jsonrpccpp/client/connectors)
install(TARGETS jsonrpccpp-common jsonrpccpp-client EXPORT libjson-rpc-cppTargets ARCHIVE DESTINATION lib)
install(EXPORT libjson-rpc-cppTargets NAMESPACE libjson-rpc-cpp:: DESTINATION share/libjson-rpc-cpp)
install(FILES libjson-rpc-cppConfig.cmake DESTINATION share/libjson-rpc-cpp)
