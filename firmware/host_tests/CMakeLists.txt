cmake_minimum_required(VERSION 3.16)
project(truck_host_tests CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../components/logic ${CMAKE_BINARY_DIR}/logic)

file(GLOB TEST_SRCS CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/test_*.cpp)
add_executable(host_tests ${TEST_SRCS})
target_link_libraries(host_tests PRIVATE logic GTest::gtest_main)

enable_testing()
include(GoogleTest)
gtest_discover_tests(host_tests)
