# 显式列出实现文件，使新增或移除模块能在构建清单中看见。
add_library(mini_http
    src/server/server.cpp
    src/server/config.cpp
    src/server/shutdown_signal.cpp
    src/reactor/event_loop.cpp
    src/reactor/acceptor.cpp
    src/reactor/connection.cpp
    src/http/http_request.cpp
    src/http/http_parser.cpp
    src/http/http_response.cpp
    src/static_file/file_body.cpp
    src/static_file/http_handler.cpp
    src/runtime/thread_pool.cpp
    src/runtime/logger.cpp
)

# 头文件路径和 C++20 要求由链接 mini_http 的目标自动继承。
target_compile_features(mini_http PUBLIC cxx_std_20)
target_include_directories(mini_http
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

# 由 CMake 为线程池选择当前平台需要的线程链接参数。
find_package(Threads REQUIRED)
target_link_libraries(mini_http PUBLIC Threads::Threads)
mini_http_enable_warnings(mini_http)
