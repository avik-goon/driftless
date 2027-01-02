cmake_minimum_required(VERSION 3.20)
project(driftless_windows LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT WIN32)
    message(FATAL_ERROR "windows/CMakeLists.txt is for Windows builds only.")
endif()

include(FetchContent)

# Reuse official Xiph Opus v1.5.2 (same version as Linux & Android)
set(OPUS_BUILD_SHARED_LIBRARY OFF CACHE BOOL "" FORCE)
set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    opus
    GIT_REPOSITORY https://github.com/xiph/opus.git
    GIT_TAG v1.5.2
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(opus)

# ----------------------------------------------------------------------------
# 1. Core headless WASAPI + Winsock2 + Opus engine (driftless-pc.exe)
# ----------------------------------------------------------------------------
add_executable(driftless-pc
    src/main_win.cpp
    src/wasapi_capture.cpp
    src/wasapi_mic.cpp
    src/net_sender_win.cpp
    ../pc/src/opus_codec.cpp
    packaging/driftless.rc
)

target_include_directories(driftless-pc PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../common
    ${CMAKE_CURRENT_SOURCE_DIR}/../pc/include
)

target_compile_definitions(driftless-pc PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
)

if(MSVC)
    target_compile_options(driftless-pc PRIVATE /O2 /W4 /utf-8 /EHsc)
else()
    target_compile_options(driftless-pc PRIVATE -O3 -Wall -Wextra)
endif()

target_link_libraries(driftless-pc PRIVATE
    opus
    ws2_32
    iphlpapi
    ole32
    avrt
    winmm
    uuid
    shell32
)

# ----------------------------------------------------------------------------
# 2. Optional Native Win32 + WebView2 Floating Mascot Shell (driftless-win.exe)
# ----------------------------------------------------------------------------
option(DRIFTLESS_BUILD_SHELL "Build frameless WebView2 desktop shell (driftless-win.exe)" ON)

if(DRIFTLESS_BUILD_SHELL)
    set(WEBVIEW2_VERSION "1.0.2903.40")
    FetchContent_Declare(
        webview2_sdk
        URL "https://www.nuget.org/api/v2/package/Microsoft.Web.WebView2/${WEBVIEW2_VERSION}"
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(webview2_sdk)

    set(WV2_INCLUDE "${webview2_sdk_SOURCE_DIR}/build/native/include")
    set(WV2_LIB "${webview2_sdk_SOURCE_DIR}/build/native/x64/WebView2LoaderStatic.lib")

    if(EXISTS "${WV2_INCLUDE}/WebView2.h" AND EXISTS "${WV2_LIB}")
        add_executable(driftless-win WIN32
            shell/main_shell.cpp
            packaging/driftless.rc
        )
        target_include_directories(driftless-win PRIVATE
            ${WV2_INCLUDE}
            ${CMAKE_CURRENT_SOURCE_DIR}/../common
        )
        target_compile_definitions(driftless-win PRIVATE
            UNICODE
            _UNICODE
            WIN32_LEAN_AND_MEAN
            NOMINMAX
        )
        if(MSVC)
            target_compile_options(driftless-win PRIVATE /O2 /W4 /utf-8 /EHsc)
        endif()
        target_link_libraries(driftless-win PRIVATE
            "${WV2_LIB}"
            dwmapi
            shell32
            ole32
            shlwapi
            user32
            gdi32
        )
        # Copy UI assets alongside driftless-win.exe
        add_custom_command(TARGET driftless-win POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_CURRENT_SOURCE_DIR}/ui"
                "$<TARGET_FILE_DIR:driftless-win>/ui"
            COMMENT "Copying floating mascot UI assets to output directory"
        )
    else()
        message(WARNING "WebView2 SDK files not found; skipping driftless-win.exe shell target.")
    endif()
endif()
