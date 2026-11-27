cmake_minimum_required(VERSION 3.16)
project(StealMyBrainrot VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Ensure SFML 2.6.2 configures cleanly on CMake 4.x as well as CMake 3.x
if(NOT DEFINED CMAKE_POLICY_VERSION_MINIMUM)
    set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
endif()

# Static SFML build makes the executable portable across machines without missing SFML DLLs
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(SFML_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SFML_BUILD_DOC OFF CACHE BOOL "" FORCE)
set(SFML_BUILD_NETWORK ON CACHE BOOL "" FORCE)

include(FetchContent)
FetchContent_Declare(
    SFML
    GIT_REPOSITORY https://github.com/SFML/SFML.git
    GIT_TAG 2.6.2
    GIT_SHALLOW ON
)
FetchContent_MakeAvailable(SFML)

add_executable(StealMyBrainrot
    src/main.cpp
    src/game.cpp
    src/player.cpp
    src/ai.cpp
    src/creature.cpp
    src/stealing.cpp
    src/economy.cpp
    src/events.cpp
    src/render.cpp
    src/textures.cpp
    src/audio.cpp
    src/save.cpp
    src/network.cpp
)

target_include_directories(StealMyBrainrot PRIVATE src)

target_link_libraries(StealMyBrainrot PRIVATE
    sfml-graphics
    sfml-window
    sfml-system
    sfml-audio
    sfml-network
)

if(MSVC)
    target_compile_options(StealMyBrainrot PRIVATE /W3 /permissive-)
else()
    target_compile_options(StealMyBrainrot PRIVATE -Wall -Wextra)
endif()

# Copy assets next to the built executable
add_custom_command(TARGET StealMyBrainrot POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:StealMyBrainrot>/assets"
    COMMENT "Copying game assets to output directory"
)

# Copy OpenAL runtime DLL on Windows (required by sfml-audio)
if(WIN32)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(OPENAL_DLL "${sfml_SOURCE_DIR}/extlibs/bin/x64/openal32.dll")
    else()
        set(OPENAL_DLL "${sfml_SOURCE_DIR}/extlibs/bin/x86/openal32.dll")
    endif()
    if(EXISTS "${OPENAL_DLL}")
        add_custom_command(TARGET StealMyBrainrot POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${OPENAL_DLL}"
                "$<TARGET_FILE_DIR:StealMyBrainrot>/openal32.dll"
            COMMENT "Copying openal32.dll for sfml-audio"
        )
    endif()
endif()
