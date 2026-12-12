cmake_minimum_required(VERSION 3.21)
project(VirtuRun VERSION 0.1 LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Quick Network)
find_package(PkgConfig REQUIRED)

# The commit this program is built from (shown in Settings; "Check for updates" compares it with GitHub).
find_package(Git QUIET)
set(VIRTURUN_COMMIT "unknown")
if(Git_FOUND AND EXISTS "${CMAKE_SOURCE_DIR}/.git")
    execute_process(COMMAND ${GIT_EXECUTABLE} rev-parse HEAD
                    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
                    OUTPUT_VARIABLE VIRTURUN_COMMIT_OUT
                    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(VIRTURUN_COMMIT_OUT)
        set(VIRTURUN_COMMIT "${VIRTURUN_COMMIT_OUT}")
    endif()
    # A new commit makes CMake run again, so the built-in commit stays right.
    if(EXISTS "${CMAKE_SOURCE_DIR}/.git/logs/HEAD")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/.git/logs/HEAD")
    endif()
endif()
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET libavcodec libavutil libswscale)
qt_standard_project_setup(REQUIRES 6.5)
qt_policy(SET QTP0004 NEW)

qt_add_executable(virturun
    src/main.cpp
    src/AdbChecker.cpp
    src/AdbChecker.h
    src/AdbClient.cpp
    src/AdbClient.h
    src/AppLister.cpp
    src/AppLister.h
    src/AppSettings.cpp
    src/AppSettings.h
    src/ControlMessages.h
    src/DeviceManager.cpp
    src/DisplayMover.cpp
    src/DisplayMover.h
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
    src/Updater.cpp
    src/Updater.h
)

qt_add_qml_module(virturun
    URI VirtuRun
    VERSION 1.0
    QML_FILES qml/Main.qml qml/IconButton.qml
)

# The scrcpy server (Apache-2.0, see NOTICE) is pushed to the phone at session start.
# Its version must match ScrcpyConnection::kServerVersion.
qt_add_resources(virturun scrcpy_server
    PREFIX /scrcpy
    BASE resources
    OPTIONS -no-compress
    FILES resources/scrcpy-server
)

# The icon is built in too, for the tray and window when VirtuRun runs from the build folder.
qt_add_resources(virturun app_icon
    PREFIX /icons
    BASE resources/icons
    FILES resources/icons/virturun-256.png
)

target_link_libraries(virturun PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Quick Qt6::Network
    PkgConfig::FFMPEG
)

target_include_directories(virturun PRIVATE src)
target_compile_definitions(virturun PRIVATE VIRTURUN_COMMIT="${VIRTURUN_COMMIT}")

# "cmake --install build" (add --prefix ~/.local for a per-user install)
include(GNUInstallDirs)
install(TARGETS virturun RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/virturun.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES resources/icons/virturun.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES resources/icons/virturun-256.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps
        RENAME virturun.png)
install(FILES LICENSE NOTICE DESTINATION ${CMAKE_INSTALL_DOCDIR})
