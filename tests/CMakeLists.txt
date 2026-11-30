# 单元测试遵循 unit/<名称>_test.cpp 的约定，CTest 中使用简短的名称。
foreach(name IN ITEMS
    http_parser http_response http_handler http_request
    connection event_loop path_root path_resolve shutdown_signal logger config
)
    add_executable(test_${name} unit/${name}_test.cpp)
    target_link_libraries(test_${name} PRIVATE mini_http)
    mini_http_enable_warnings(test_${name})

    # 测试通过相对路径创建样例文件，将其放在当前构建树中。
    add_test(NAME ${name} COMMAND test_${name} WORKING_DIRECTORY "${PROJECT_BINARY_DIR}")
endforeach()

# 涉及事件等待的测试设置超时，避免回归时阻塞整个测试任务。
set_tests_properties(event_loop shutdown_signal PROPERTIES TIMEOUT 5)

# 下载测试需要 Python 启动真实服务器，路径由生成器按构建配置解析。
find_package(Python3 QUIET COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME file_download
        COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/integration/file_download_test.py"
            "$<TARGET_FILE:mini_http_server>"
    )
    set_tests_properties(file_download PROPERTIES TIMEOUT 30)
endif()
