cmake_minimum_required(VERSION 3.21)
project(digiasset_core-cli)

set(CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/cmake/modules)
set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_SOURCE_DIR}/cmake/")
set(CMAKE_CXX_STANDARD 11)
FIND_PACKAGE(JSONCPP REQUIRED)
FIND_PACKAGE(JSONRPCCPP REQUIRED)
find_package(CURL REQUIRED)

add_library(llibcurl STATIC IMPORTED)


set(HEADER_FILES
        ../src/Config.h
        ../src/DigiByteCore.cpp
        ../src/utils.cpp
        ../src/Log.h
        )

#DigiByteCore.cpp says which wallet it picked, and complains when core has more than one loaded and
#the config does not say which to use, so it needs Log.cpp.  Log.cpp has no dependencies of its own
set(SOURCE_FILES
        ../src/Config.cpp
        ../src/DigiByteCore.cpp
        ../src/Log.cpp
        )

add_executable(digiasset_core-cli main.cpp ${SOURCE_FILES} ${HEADER_FILES})

find_package(PkgConfig REQUIRED)
pkg_check_modules(JSONCPP REQUIRED jsoncpp)
target_include_directories(digiasset_core-cli PRIVATE ${JSONCPP_INCLUDE_DIRS})
#Order matters when these are static libraries: each one has to come before the ones it uses
target_link_libraries(digiasset_core-cli PRIVATE
        jsonrpccpp-client
        jsonrpccpp-common
        ${JSONCPP_LIBRARIES}
        CURL::libcurl
        ssl
        pthread
        )


install(TARGETS digiasset_core-cli DESTINATION bin)