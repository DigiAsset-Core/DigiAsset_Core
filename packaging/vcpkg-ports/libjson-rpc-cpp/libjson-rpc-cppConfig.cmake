include(CMakeFindDependencyMacro)
find_dependency(CURL)
find_dependency(jsoncpp CONFIG)
include("${CMAKE_CURRENT_LIST_DIR}/libjson-rpc-cppTargets.cmake")
