cmake_minimum_required(VERSION 3.21)
project(VirtuRun VERSION 0.1 LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Quick Network)
find_package(PkgConfig REQUIRED)
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET libavcodec libavutil libswscale)
qt_standard_project_setup(REQUIRES 6.5)
qt_policy(SET QTP0004 NEW)

qt_add_executable(virturun
    src/main.cpp
    src/AdbClient.cpp
    src/AdbClient.h
    src/AppSettings.cpp
    src/AppSettings.h
    src/ControlMessages.h
    src/DeviceManager.cpp
    src/DeviceManager.h
    src/H264Decoder.cpp
    src/H264Decoder.h
    src/LaunchPolicy.cpp
    src/LaunchPolicy.h
    src/LaunchWatcher.cpp
    src/LaunchWatcher.h
    src/ScrcpyConnection.cpp
    src/ScrcpyConnection.h
    src/ScrcpyManager.cpp
    src/ScrcpyManager.h
    src/SessionControls.cpp
    src/SessionControls.h
    src/TrayController.cpp
    src/TrayController.h
    src/VideoItem.cpp
    src/VideoItem.h
    src/Uninstaller.cpp
    src/Uninstaller.h
)

qt_add_qml_module(virturun
    URI VirtuRun
    VERSION 1.0
    QML_FILES qml/Main.qml
)

target_link_libraries(virturun PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Quick Qt6::Network
    PkgConfig::FFMPEG
)

target_include_directories(virturun PRIVATE src)
