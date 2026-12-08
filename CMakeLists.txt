cmake_minimum_required(VERSION 3.20)
project(BinarySearchTreeLab LANGUAGES CXX)

include(CTest)

add_library(tree INTERFACE)
target_include_directories(tree INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(tree INTERFACE cxx_std_20)

if(MSVC)
    target_compile_options(tree INTERFACE /W4 /utf-8)
else()
    target_compile_options(tree INTERFACE -Wall -Wextra -Wpedantic)
endif()

add_executable(tree_cli src/main.cpp)
target_link_libraries(tree_cli PRIVATE tree)

add_executable(tree_benchmark benchmarks/tree_benchmark.cpp)
target_link_libraries(tree_benchmark PRIVATE tree)
target_compile_definitions(tree_benchmark PRIVATE LAB_BENCHMARK_BUILD_TYPE="$<CONFIG>")

if(BUILD_TESTING)
    foreach(suite IN ITEMS
        BinarySearchTree
        TreeTraversal
        TreeAlgorithms
        TreeSubtree
        TreeOwnership
        TreeSerialization
        TreeValueTypes
    )
        add_executable(${suite}Tests tests/${suite}Tests.cpp)
        target_link_libraries(${suite}Tests PRIVATE tree)
        add_test(NAME ${suite} COMMAND ${suite}Tests)
    endforeach()

    add_test(NAME Console
        COMMAND "${CMAKE_COMMAND}" "-DCLI=$<TARGET_FILE:tree_cli>" -P
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/CliSmokeTests.cmake")
endif()
