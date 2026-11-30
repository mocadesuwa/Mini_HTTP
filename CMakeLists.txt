cmake_minimum_required(VERSION 3.20)
project(mini_http
    VERSION 0.1.0
    LANGUAGES CXX
)

include(cmake/ProjectSettings.cmake)

# CTest 提供 BUILD_TESTING 开关，默认将自动测试纳入构建。
include(CTest)

# 先定义核心库，再配置依赖它的程序、示例和测试。
add_subdirectory(libs/mini_http)
add_subdirectory(apps/mini_http_server)
add_subdirectory(examples)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
