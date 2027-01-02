# 'Google_test' is the subproject name
project(Google_tests)

# 'lib' is the folder with Google Test sources
add_subdirectory(lib/googletest)
include_directories(${gtest_SOURCE_DIR}/include ${gtest_SOURCE_DIR})

set(CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/cmake)
set(CMAKE_CXX_STANDARD 14)

# Ensure testFiles directory exists (not tracked by git, needed by tests at runtime)
file(MAKE_DIRECTORY ${CMAKE_SOURCE_DIR}/tests/testFiles)  # googletest 1.14+ requires C++14 minimum; C++17 breaks system libjsonrpccpp headers

set(TESTS
        AppMainTest.cpp
        BitIO.cpp
        DigiByteDomainTest.cpp
        LocalPoolTest.cpp
        DatabaseChain.cpp
        DigiByteCore.cpp
        IPFS.cpp
        Base58Tests.cpp
        DigiAssetTest.cpp
        DigiAssetRulesTest.cpp
        AssetWalletRulesTest.cpp
        AssetWalletSendTest.cpp
        DigiAssetTransactionTest.cpp
        DigiByteTransactionBuilderTest.cpp
        DigiAssetRulesEncodeTest.cpp
        PermanentStoragePoolTest.cpp
        PermanentStoragePoolListTest.cpp
        ConfigTest.cpp
        EventBroadcasterTest.cpp
        KYCTest.cpp
        BlobTest.cpp
        UtilsTest.cpp
        SHA256Test.cpp
        DigiAssetTypesTest.cpp
        UniqueTaskQueueTest.cpp
        ThreadedTest.cpp
        LogTest.cpp
        InstanceLockTest.cpp
        RPC_ResponseTest.cpp
        RPC_CacheTest.cpp
        RPC_ServerTest.cpp
        DigiByteExceptionTest.cpp
        Database_StatementTest.cpp
        DatabaseTest.cpp
        ChainAnalyzerTest.cpp
        RPC_MethodListTest.cpp
        RpcCoreAdminBlockTest.cpp
        CurlHandlerTest.cpp
        PermanentStoragePoolMetaProcessorTest.cpp
        MalformedChainDataTest.cpp
        StallingTransactionTest.cpp
        AssetSafetyRulesTest.cpp
        AssetWalletAmountTest.cpp
        RangeOverflowReplayTest.cpp
        ReorgRecoveryTest.cpp
        TestHelpers.cpp TestHelpers.h RPCMethods.cpp RPCMethods.h)

#load RPC tests
file(GLOB RPC_METHOD_TEST_SOURCES RPC_Methods/*.cpp)
foreach(SOURCE_FILE ${RPC_METHOD_TEST_SOURCES})
    list(APPEND TESTS ${SOURCE_FILE})
endforeach()

# 'Google_Tests_run' is the target name
# 'test1.cpp tests2.cpp' are source files with tests
add_executable(Google_Tests_run ${TESTS})   #digibyteapi
if(MSVC)
    #the string tests hold UTF-8, which MSVC otherwise reads in the system code page
    target_compile_options(Google_Tests_run PRIVATE /utf-8 /Zc:char8_t-)
endif()
target_link_libraries(Google_Tests_run digiasset_core_lib gtest gtest_main)
