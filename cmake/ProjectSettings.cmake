# 生成编译命令数据库，供 clangd 等工具读取各源文件的真实编译参数。
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# 拆分子目录后仍将程序和库输出到构建根目录。
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

# 告警只应用于指定目标，避免通过核心库传播给使用方。
function(mini_http_enable_warnings target)
    if(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()
