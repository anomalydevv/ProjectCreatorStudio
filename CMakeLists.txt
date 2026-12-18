cmake_minimum_required(VERSION 3.20)
project(ProjectCreator VERSION 1.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# raylib 5.5 (and its bundled GLFW) still declare CMake 3.x policies. This
# compatibility switch lets them configure cleanly with CMake 4.x as well.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "" FORCE)

include(FetchContent)

set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    raylib
    URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz
    URL_HASH SHA256=AEA98ECF5BC5C5E0B789A76DE0083A21A70457050EA4CC2AEC7566935F5E258E
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(raylib)

add_executable(ProjectCreator WIN32
    src/main.c
    src/app.c
    src/ui.c
    src/store.c
    src/platform_win.c
)

if(WIN32)
    enable_language(RC)
    target_sources(ProjectCreator PRIVATE src/app.rc)
endif()

target_include_directories(ProjectCreator PRIVATE src)
target_link_libraries(ProjectCreator PRIVATE raylib ole32 uuid shell32)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(ProjectCreator PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(MINGW)
    # Produce a standalone .exe that does not need MinGW runtime DLLs on PATH.
    target_link_options(ProjectCreator PRIVATE -static)
endif()

# Fonts and the app icon live next to the executable so it can be launched
# from any working directory (double-click, shortcut, terminal, ...).
add_custom_command(TARGET ProjectCreator POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:ProjectCreator>/assets"
    COMMENT "Copying assets next to ProjectCreator"
)
