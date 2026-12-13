cmake_minimum_required(VERSION 3.20)
project(Win7NuxCenter LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Widgets DBus Concurrent)
add_executable(win7nux-center main.cpp widgets.cpp)
target_compile_features(win7nux-center PRIVATE cxx_std_17)
target_link_libraries(win7nux-center PRIVATE Qt6::Widgets Qt6::DBus Qt6::Concurrent)
install(TARGETS win7nux-center RUNTIME DESTINATION bin)
install(FILES win7nux-center.desktop DESTINATION share/applications)
