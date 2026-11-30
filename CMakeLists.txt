cmake_minimum_required(VERSION 3.16)
project(APlaceForAgents VERSION 0.2.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# overworld_gen.cpp builds continents on a worker thread (W-01 prefetch).
find_package(Threads REQUIRED)

option(APFA_BUILD_TESTS "Build headless world & town verification suites" ON)

# ---------------------------------------------------------------- raylib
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
    src/map.cpp
    src/core.cpp
    src/overworld_gen.cpp
    src/town_gen.cpp
    src/town.cpp
    src/world.cpp
    src/field.cpp
    src/regions.cpp
    src/atlas.cpp
    src/cinema.cpp
    src/pieces.cpp
    src/sail.cpp
    src/overworld.cpp
    src/render.cpp
    src/dialog.cpp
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

# ---------------------------------------------------------------- headless verifiers
if (APFA_BUILD_TESTS)
    include(CTest)

    add_executable(verify_lufia_world
        tools/verify_lufia_world.cpp
        src/overworld_gen.cpp
        src/town_gen.cpp
    )
    target_include_directories(verify_lufia_world PRIVATE src)
    target_link_libraries(verify_lufia_world PRIVATE Threads::Threads)
    if (MSVC)
        target_compile_options(verify_lufia_world PRIVATE /W3 /utf-8)
    else()
        target_compile_options(verify_lufia_world PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME verify_lufia_world COMMAND verify_lufia_world)

    add_executable(bench_world_gen
        tools/bench_world_gen.cpp
        src/overworld_gen.cpp
    )
    target_include_directories(bench_world_gen PRIVATE src)
    target_link_libraries(bench_world_gen PRIVATE Threads::Threads)
    if (MSVC)
        target_compile_options(bench_world_gen PRIVATE /W3 /utf-8)
    else()
        target_compile_options(bench_world_gen PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME bench_world_gen COMMAND bench_world_gen)

    add_executable(verify_save_ids
        tools/verify_save_ids.cpp
    )
    target_include_directories(verify_save_ids PRIVATE src)
    if (MSVC)
        target_compile_options(verify_save_ids PRIVATE /W3 /utf-8)
    else()
        target_compile_options(verify_save_ids PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME verify_save_ids COMMAND verify_save_ids)

    add_executable(verify_world
        tools/verify_world.cpp
        src/map.cpp
    )
    target_include_directories(verify_world PRIVATE src)
    if (MSVC)
        target_compile_options(verify_world PRIVATE /W3 /utf-8)
    else()
        target_compile_options(verify_world PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME verify_world COMMAND verify_world --seeds 6 --radius 2 --outward 60)
endif()
