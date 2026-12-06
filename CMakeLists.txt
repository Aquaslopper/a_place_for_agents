cmake_minimum_required(VERSION 3.16)
project(APlaceForAgents VERSION 0.2.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)


find_package(Threads REQUIRED)



# ---------------------------------------------------------------- raylib
# On Linux, raylib's bundled GLFW needs X11/GL dev headers at build time.
# Fail early with the exact remedy (same apt line as CI) instead of a
# cryptic GLFW error deep in the build — and never "fix" this by
# downloading X11/raylib bundles from third-party sites; raylib itself
# is fetched from GitHub by FetchContent below. See AGENTS.md.
if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_path(APFA_X11_INCLUDE_DIR X11/Xlib.h)
    if (NOT APFA_X11_INCLUDE_DIR)
        message(FATAL_ERROR
            "Linux build needs X11/GL development headers, which were not found.\n"
            "Install them with:\n"
            "  sudo apt-get install -y libgl1-mesa-dev libx11-dev libxrandr-dev "
            "libxinerama-dev libxcursor-dev libxi-dev libasound2-dev libudev-dev\n"
            "(see .github/workflows/build.yml). In a restricted sandbox without "
            "apt access, verify with a syntax-only compile instead of linking "
            "— see AGENTS.md.")
    endif()
endif()

include(FetchContent)
FetchContent_Declare(
    raylib
    URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz
    URL_HASH SHA256=aea98ecf5bc5c5e0b789a76de0083a21a70457050ea4cc2aec7566935f5e258e
)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(raylib)


add_executable(aplaceforagents WIN32
    src/main.cpp
    src/music.cpp
    src/core.cpp
    src/overworld_gen.cpp
    src/town_gen.cpp
    src/town.cpp
    src/town3d.cpp
    src/world.cpp
    src/field.cpp
    src/atlas.cpp
    src/cinema.cpp
    src/overworld.cpp
    src/render.cpp
    src/dialog.cpp
    src/party_create.cpp
    src/room.cpp
    src/battle.cpp
    src/dungeon.cpp
)
target_include_directories(aplaceforagents PRIVATE src)
target_link_libraries(aplaceforagents PRIVATE raylib Threads::Threads)

if (MSVC)
    target_compile_options(aplaceforagents PRIVATE /W3 /utf-8)
    # getenv() is used for optional env overrides; silence the C4996 noise.
    target_compile_definitions(aplaceforagents PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(aplaceforagents PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

set_target_properties(aplaceforagents PROPERTIES OUTPUT_NAME "APlaceForAgents")

# copy runtime assets next to the binary so the exe is self-contained
add_custom_command(TARGET aplaceforagents POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/assets
        $<TARGET_FILE_DIR:aplaceforagents>/assets
)

