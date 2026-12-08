cmake_minimum_required(VERSION 3.21)
project(scrcpy-spike LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Network Widgets)
find_package(PkgConfig REQUIRED)
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET libavcodec libavutil libswscale)

add_executable(scrcpy-spike main.cpp)
target_link_libraries(scrcpy-spike PRIVATE Qt6::Core Qt6::Network)

add_executable(scrcpy-viewer viewer.cpp)
target_link_libraries(scrcpy-viewer PRIVATE Qt6::Core Qt6::Network Qt6::Widgets PkgConfig::FFMPEG)
