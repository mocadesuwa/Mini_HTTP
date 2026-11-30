# 已纳入构建的手动示例共用命名规则，生成的程序可单独运行。
foreach(example IN ITEMS thread_pool eventfd post)
    add_executable(${example}_demo ${example}.cpp)
    target_link_libraries(${example}_demo PRIVATE mini_http)
endforeach()
