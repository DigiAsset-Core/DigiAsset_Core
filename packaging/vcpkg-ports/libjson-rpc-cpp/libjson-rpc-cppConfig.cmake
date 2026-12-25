include(CMakeFindDependencyMacro)
find_dependency(CURL)
if(NOT TARGET jsoncpp_lib)   # some versions of its config cannot be loaded twice
    find_dependency(jsoncpp CONFIG)
endif()
include("${CMAKE_CURRENT_LIST_DIR}/libjson-rpc-cppTargets.cmake")
