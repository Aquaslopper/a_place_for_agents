cmake_minimum_required(VERSION 3.16)
project(APlaceForAgents VERSION 0.2.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)


find_package(Threads REQUIRED)



# ---------------------------------------------------------------- web
# raylib 5.5's CMake does not detect Emscripten by itself: without an explicit
# PLATFORM it configures the desktop build (GLFW + X11) even under emcmake.
# Select Web here, before raylib is fetched, so its own CMake picks
# PLATFORM_WEB and GRAPHICS_API_OPENGL_ES2.
if(EMSCRIPTEN AND NOT PLATFORM)
    set(PLATFORM "Web" CACHE STRING "raylib target platform" FORCE)
    message(STATUS "Emscripten toolchain: building raylib with PLATFORM=Web")
endif()
# raylib's Web default is OPENGL_ES2, i.e. a WebGL 1 context. WebGL 1 is not
# guaranteed: a browser that only exposes WebGL 2 fails glfwCreateWindow, and
# every texture call after it dereferences a dead context. Build for ES3, which
# raylib turns into -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2.
if(EMSCRIPTEN AND NOT GRAPHICS)
    set(GRAPHICS "GRAPHICS_API_OPENGL_ES3" CACHE STRING "raylib graphics API" FORCE)
    message(STATUS "Emscripten toolchain: building raylib with GRAPHICS_API_OPENGL_ES3 (WebGL 2)")
endif()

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


# ---------------------------------------------------------------- web packaging
# raylib is now configured for PLATFORM_WEB (above) and links -sUSE_GLFW=3
# itself; everything below is only about what the download contains.
set(APFA_WEB_ASSETS "${CMAKE_BINARY_DIR}/web-assets" CACHE PATH
    "Staging tree; --preload-file mounts it at /assets inside the browser FS")
# Audio weight is the whole download: the 13 drift_*.wav cues are ~16 MB of the
# ~20 MB bundle. wav = best quality (default), ogg = the in-tree fallback set,
# none = silent ~4 MB build (useful for a quick look at the port).
set(APFA_WEB_AUDIO "wav" CACHE STRING "Audio to ship in the web bundle: wav|ogg|none")
# Every audio file the game asks for, exactly as named by src/music.cpp and
# the LoadSound() calls in src/core.cpp. Anything not listed (the reference
# art, assets/source, the unused music fallbacks) never reaches the download.
set(APFA_WEB_MUSIC battle boss chapel dunes fen field gameover hearth pass title victory village wood)
set(APFA_WEB_SFX cancel coin confirm cursor door encounter flee heal hit levelup potion spell sword)

add_executable(aplaceforagents WIN32
    src/main.cpp
    src/music.cpp
    src/core.cpp
    src/canon.cpp
    src/overworld_gen.cpp
    src/town_gen.cpp
    src/town.cpp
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
    src/combat_math.cpp
    src/dungeon.cpp
    src/dungeon_combat.cpp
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

if(EMSCRIPTEN)
    # Stage only what the game reads at runtime, under --preload-file's root.
    set(_web_audio_copies "")
    if(APFA_WEB_AUDIO STREQUAL "wav")
        foreach(_m ${APFA_WEB_MUSIC})
            list(APPEND _web_audio_copies "${CMAKE_CURRENT_SOURCE_DIR}/assets/audio/drift_${_m}.wav")
        endforeach()
    elseif(APFA_WEB_AUDIO STREQUAL "ogg")
        foreach(_m ${APFA_WEB_MUSIC})
            list(APPEND _web_audio_copies "${CMAKE_CURRENT_SOURCE_DIR}/assets/audio/${_m}.ogg")
        endforeach()
    endif()
    foreach(_s ${APFA_WEB_SFX})
        list(APPEND _web_audio_copies "${CMAKE_CURRENT_SOURCE_DIR}/assets/audio/${_s}.ogg")
    endforeach()

    add_custom_target(apfa_web_assets
        COMMAND ${CMAKE_COMMAND} -E remove_directory "${APFA_WEB_ASSETS}"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_CURRENT_SOURCE_DIR}/assets" "${APFA_WEB_ASSETS}"
        COMMAND ${CMAKE_COMMAND} -E remove_directory "${APFA_WEB_ASSETS}/source"
        COMMAND ${CMAKE_COMMAND} -E remove_directory "${APFA_WEB_ASSETS}/audio"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${APFA_WEB_ASSETS}/audio"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_web_audio_copies}
                "${APFA_WEB_ASSETS}/audio"
        COMMAND ${CMAKE_COMMAND} -E remove_directory "${APFA_WEB_ASSETS}/shaders"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_CURRENT_SOURCE_DIR}/web/shaders" "${APFA_WEB_ASSETS}/shaders"
        COMMAND ${CMAKE_COMMAND} -E copy
                "${CMAKE_CURRENT_SOURCE_DIR}/web/shaders/STAGED.txt"
                "${APFA_WEB_ASSETS}/shaders/STAGED.txt"
        COMMENT "Staging web assets (art + drift score + SFX; GLSL ES 3.00 shader)"
    )
    add_dependencies(aplaceforagents apfa_web_assets)

    set_target_properties(aplaceforagents PROPERTIES SUFFIX ".html")
    target_link_options(aplaceforagents PRIVATE
        -sASYNCIFY
        -sFORCE_FILESYSTEM=1
        -sALLOW_MEMORY_GROWTH=1
        -sINITIAL_MEMORY=67108864
        -sSTACK_SIZE=8388608
        -sEXPORTED_FUNCTIONS=['_main','_apfaRefreshSaveExists']
        -sEXPORTED_RUNTIME_METHODS=['FS']
        -lidbfs.js
        -sENVIRONMENT=web
        --preload-file "${APFA_WEB_ASSETS}@assets"
        --shell-file "${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html"
    )
endif()

# copy runtime assets next to the binary so the exe is self-contained
if(NOT EMSCRIPTEN)
add_custom_command(TARGET aplaceforagents POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/assets
        $<TARGET_FILE_DIR:aplaceforagents>/assets
)
endif()

