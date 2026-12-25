# vcpkg has no port of libjson-rpc-cpp, so this repository carries one.
#
# Upstream's own CMakeLists.txt does not configure with CMake 4 and does not build with MSVC
# (unistd.h).  DigiAsset Core only uses the common and HTTP client parts, neither of which has
# those problems, so they are built with the small CMakeLists.txt next to this file.
vcpkg_check_linkage(ONLY_STATIC_LIBRARY)

vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO cinemast/libjson-rpc-cpp
    REF "v${VERSION}"
    SHA512 51ad17b438d2165def8bb3ca00a706de33cb61a78416834903127c2e005e8deb686c7de62055b9119bdcbf7d4ed2a38360eb62067899c5e58c0538d6e70091de
    HEAD_REF master
)

file(COPY "${CMAKE_CURRENT_LIST_DIR}/CMakeLists.txt" DESTINATION "${SOURCE_PATH}")
file(COPY "${CMAKE_CURRENT_LIST_DIR}/libjson-rpc-cppConfig.cmake" DESTINATION "${SOURCE_PATH}")

vcpkg_cmake_configure(SOURCE_PATH "${SOURCE_PATH}")
vcpkg_cmake_install()
vcpkg_cmake_config_fixup()
vcpkg_copy_pdbs()

file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include" "${CURRENT_PACKAGES_DIR}/debug/share")

vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE.txt")
