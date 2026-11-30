# 程序入口通过核心库获取启动接口、头文件路径和编译标准。
add_executable(mini_http_server main.cpp)
target_link_libraries(mini_http_server PRIVATE mini_http)
