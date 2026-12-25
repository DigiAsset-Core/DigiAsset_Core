# Finds the libraries shared by the daemon, the GUI and the tests, once, from the top level.
# Defines:
#   digiasset_rpc_deps    what the RPC client needs: curl, openssl, jsoncpp, libjson-rpc-cpp
#   digiasset_core_deps   the above plus what only the daemon needs
#
# Do not look these up again in subdirectories: some jsoncpp packages fail if loaded twice.

include("${CMAKE_CURRENT_LIST_DIR}/JsoncppHeaders.cmake")

find_package(CURL REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)

add_library(digiasset_rpc_deps INTERFACE)
target_link_libraries(digiasset_rpc_deps INTERFACE
        CURL::libcurl OpenSSL::SSL OpenSSL::Crypto Threads::Threads)

# jsoncpp: its own cmake config if there is one, otherwise pkg-config
find_package(jsoncpp CONFIG QUIET)
if(TARGET jsoncpp_lib)
    target_link_libraries(digiasset_rpc_deps INTERFACE jsoncpp_lib)
elseif(TARGET jsoncpp_static)
    target_link_libraries(digiasset_rpc_deps INTERFACE jsoncpp_static)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(JSONCPP REQUIRED IMPORTED_TARGET jsoncpp)
    target_link_libraries(digiasset_rpc_deps INTERFACE PkgConfig::JSONCPP)
endif()

# libjson-rpc-cpp: the config from packaging/vcpkg-ports if that is what is installed.
# Distribution packages have none, or (Homebrew) one that cannot be loaded because it asks for
# a FindMHD module it does not ship, so for those the libraries are located directly.
find_package(libjson-rpc-cpp CONFIG QUIET)
if(TARGET libjson-rpc-cpp::jsonrpccpp-client)
    target_link_libraries(digiasset_rpc_deps INTERFACE libjson-rpc-cpp::jsonrpccpp-client)
else()
    find_path(JSONRPCCPP_INCLUDE_DIR jsonrpccpp/client.h REQUIRED)
    find_library(JSONRPCCPP_CLIENT_LIBRARY jsonrpccpp-client REQUIRED)
    find_library(JSONRPCCPP_COMMON_LIBRARY jsonrpccpp-common REQUIRED)
    target_include_directories(digiasset_rpc_deps INTERFACE "${JSONRPCCPP_INCLUDE_DIR}")
    target_link_libraries(digiasset_rpc_deps INTERFACE
            "${JSONRPCCPP_CLIENT_LIBRARY}" "${JSONRPCCPP_COMMON_LIBRARY}")
endif()

if(WIN32)
    target_link_libraries(digiasset_rpc_deps INTERFACE ws2_32)
endif()

# gcc and clang accept designated initializers in every standard, MSVC only from C++20
if(MSVC)
    target_compile_features(digiasset_rpc_deps INTERFACE cxx_std_20)
endif()

add_library(digiasset_core_deps INTERFACE)
target_link_libraries(digiasset_core_deps INTERFACE digiasset_rpc_deps)

find_package(SQLite3 REQUIRED)
target_link_libraries(digiasset_core_deps INTERFACE SQLite::SQLite3)

# Boost.Asio is header only, but the headers still have to be found
find_path(BOOST_ASIO_INCLUDE_DIR boost/asio.hpp REQUIRED)
target_include_directories(digiasset_core_deps INTERFACE "${BOOST_ASIO_INCLUDE_DIR}")

if(WIN32)
    target_link_libraries(digiasset_core_deps INTERFACE mswsock bcrypt)
endif()
