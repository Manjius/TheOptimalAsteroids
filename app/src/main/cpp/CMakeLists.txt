cmake_minimum_required(VERSION 3.22.1)

project(MobileGameSkeleton LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(native_app_glue STATIC
    "${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c"
)

target_include_directories(native_app_glue PUBLIC
    "${ANDROID_NDK}/sources/android/native_app_glue"
)

add_library(mobilegame SHARED
    platform/AndroidApp.cpp
    render/BitScreenRenderer.cpp
    world/World.cpp
    game/BitScreen.cpp
    game/Game.cpp
)

target_include_directories(mobilegame PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_compile_definitions(mobilegame PRIVATE
    GL_GLEXT_PROTOTYPES
)

target_link_options(mobilegame PRIVATE
    "-Wl,-u,ANativeActivity_onCreate"
)

target_link_libraries(mobilegame PRIVATE
    native_app_glue
    android
    EGL
    GLESv3
    log
)
