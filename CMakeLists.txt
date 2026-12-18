cmake_minimum_required(VERSION 3.20)
project(data-pipelines LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(${PROJECT_NAME} bin/main.cpp)
target_include_directories(${PROJECT_NAME} PRIVATE lib)

option(BUILD_TESTING "Build unit tests" OFF)
if(BUILD_TESTING)
    enable_testing()
    find_package(GTest CONFIG REQUIRED)
    add_executable(unit_tests
        tests/complex_pipeline_ut.cpp
        tests/lazy_ut.cpp
        tests/dir_ut.cpp
        tests/join_result_ut.cpp
        tests/kv_ut.cpp
        tests/open_files_ut.cpp
        tests/out_ut.cpp
    )
    target_include_directories(unit_tests PRIVATE lib)
    target_link_libraries(unit_tests PRIVATE GTest::gtest_main GTest::gmock)
    add_test(NAME unit_tests COMMAND unit_tests)
endif()
