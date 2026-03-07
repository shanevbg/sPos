cmake_minimum_required(VERSION 3.20)
project(sPos VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /utf-8 /permissive- /MP)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_definitions(
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _CRT_SECURE_NO_WARNINGS
    )
endif()

set(SPOS_SOURCES
    src/main.cpp
    src/App.cpp
    src/TrayIcon.cpp
    src/Log.cpp
    src/WindowEnumerator.cpp
    src/WindowState.cpp
    src/MonitorInfo.cpp
    src/Json.cpp
    src/ProfileManager.cpp
    src/WindowArranger.cpp
    src/MainWindow.cpp
    src/SettingsManager.cpp
    src/HotkeyManager.cpp
    src/PersistentPositioner.cpp
    src/AppLauncher.cpp
    src/LaunchStatusDialog.cpp
)

set(SPOS_HEADERS
    include/spos/Constants.h
    include/spos/Log.h
    include/spos/App.h
    include/spos/TrayIcon.h
    include/spos/WindowEnumerator.h
    include/spos/WindowState.h
    include/spos/MonitorInfo.h
    include/spos/Json.h
    include/spos/ProfileManager.h
    include/spos/WindowArranger.h
    include/spos/MainWindow.h
    include/spos/SettingsManager.h
    include/spos/HotkeyManager.h
    include/spos/PersistentPositioner.h
    include/spos/AppLauncher.h
    include/spos/LaunchStatusDialog.h
)

add_executable(sPos WIN32
    ${SPOS_SOURCES}
    ${SPOS_HEADERS}
    resources/spos.rc
)

target_include_directories(sPos PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/third_party
)

target_link_libraries(sPos PRIVATE
    dwmapi
    shcore
    comctl32
    shell32
    shlwapi
    uxtheme
)

set_target_properties(sPos PROPERTIES
    WIN32_EXECUTABLE TRUE
    VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
)
