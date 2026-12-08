cmake_minimum_required(VERSION 3.21)
project(scrcpy-spike LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Widgets Quick Qml)
find_package(PkgConfig REQUIRED)
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET libavcodec libavutil libswscale)

add_executable(scrcpy-spike main.cpp)
target_link_libraries(scrcpy-spike PRIVATE Qt6::Core Qt6::Network)

add_executable(scrcpy-viewer viewer.cpp)
target_link_libraries(scrcpy-viewer PRIVATE Qt6::Core Qt6::Network Qt6::Widgets PkgConfig::FFMPEG)

# ScrcpyConnection from src/, tested without any UI.
add_executable(scrcpy-conn-test
    conn_test.cpp
    ../src/ScrcpyConnection.cpp
    ../src/ScrcpyConnection.h
    ../src/H264Decoder.cpp
    ../src/H264Decoder.h
    ../src/ControlMessages.h
)
target_include_directories(scrcpy-conn-test PRIVATE ../src)
target_link_libraries(scrcpy-conn-test PRIVATE Qt6::Core Qt6::Gui Qt6::Network PkgConfig::FFMPEG)

# ScrcpyConnection + VideoItem in a QML window.
add_executable(scrcpy-video-test
    video_test.cpp
    ../src/ScrcpyConnection.cpp
    ../src/ScrcpyConnection.h
    ../src/H264Decoder.cpp
    ../src/H264Decoder.h
    ../src/ControlMessages.h
    ../src/VideoItem.cpp
    ../src/VideoItem.h
)
target_include_directories(scrcpy-video-test PRIVATE ../src)
target_link_libraries(scrcpy-video-test PRIVATE Qt6::Core Qt6::Gui Qt6::Network Qt6::Quick Qt6::Qml PkgConfig::FFMPEG)
