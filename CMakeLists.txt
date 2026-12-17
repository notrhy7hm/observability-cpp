cmake_minimum_required(VERSION 3.20)
project(observability LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(deps REQUIRED IMPORTED_TARGET libmicrohttpd jsoncpp libcurl uuid)

add_library(common STATIC src/common/http.cpp src/common/network.cpp)
target_include_directories(common PUBLIC src/common)
target_link_libraries(common PUBLIC PkgConfig::deps Threads::Threads)

add_library(custom_logger STATIC src/logging/logger.cpp)
target_include_directories(custom_logger PUBLIC src/logging)
target_link_libraries(custom_logger PUBLIC common)

add_library(service STATIC
    src/observability/service.cpp
    src/observability/metrics.cpp
    src/observability/azure.cpp
)
target_include_directories(service PUBLIC src/observability)
target_link_libraries(service PUBLIC custom_logger)

add_executable(observability src/observability/main.cpp)
target_link_libraries(observability PRIVATE service)

add_library(logging_demo STATIC examples/logging/demo.cpp)
target_include_directories(logging_demo PUBLIC examples/logging)
target_link_libraries(logging_demo PUBLIC custom_logger)

add_executable(logging_sample examples/logging/main.cpp)
target_link_libraries(logging_sample PRIVATE logging_demo)

add_executable(load_test tools/load_test.cpp)
target_link_libraries(load_test PRIVATE common)

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
