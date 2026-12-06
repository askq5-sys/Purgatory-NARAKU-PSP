cmake_minimum_required(VERSION 3.10)

project(naraku_psp C)

option(NARAKU_COMPRESSED_ASSETS "Read DEFLATE-compressed texture/audio assets" OFF)
option(NARAKU_BOOT_DIAGNOSTICS "Show and log PSP startup checkpoints" OFF)
option(NARAKU_PERF_HUD "Show FPS, frame work time and heap use on screen" OFF)
option(NARAKU_SWIZZLE_TEXTURES "Store large textures in the GE block layout" OFF)
option(NARAKU_HALF_TILES "Keep map tile atlases at the 24-pixel size they are drawn at" OFF)
option(NARAKU_PALETTE_FOG "Keep the fog overlay as an 8-bit palette texture" OFF)
option(NARAKU_HUD_HIDDEN "Measure as the perf HUD does but draw nothing on screen" OFF)
option(NARAKU_DIAG_LOG "Write a diagnostic log to the memory stick (turns on the perf HUD)" OFF)
set(NARAKU_GAME_DIR "NARAKU" CACHE STRING "Folder name under ms0:/PSP/GAME/")

add_executable(${PROJECT_NAME}
    main.c
)

target_compile_options(${PROJECT_NAME} PRIVATE
    -O2
    -Wall
    -Wextra
)

if(NARAKU_BOOT_DIAGNOSTICS)
    target_compile_definitions(${PROJECT_NAME} PRIVATE NARAKU_BOOT_DIAGNOSTICS=1)
endif()
target_compile_definitions(${PROJECT_NAME} PRIVATE NARAKU_GAME_DIR=\"${NARAKU_GAME_DIR}\")

target_link_libraries(${PROJECT_NAME}
    pspdebug pspgu pspge pspdisplay pspctrl pspaudio psppower
)

if(NARAKU_SWIZZLE_TEXTURES)
    target_compile_definitions(${PROJECT_NAME} PRIVATE NARAKU_SWIZZLE_TEXTURES=1)
endif()

if(NARAKU_PERF_HUD OR NARAKU_DIAG_LOG)
    target_compile_definitions(${PROJECT_NAME} PRIVATE NARAKU_PERF_HUD=1)
endif()

if(NARAKU_HALF_TILES)
    target_compile_definitions(${PROJECT_NAME} PRIVATE NARAKU_HALF_TILES=1)
endif()

if(NARAKU_PALETTE_FOG)
    target_compile_definitions(${PROJECT_NAME} PRIVATE NARAKU_PALETTE_FOG=1)
endif()

option(NARAKU_DEBUG_DEFAULT_ON "Debug mode (log, perf HUD, screenshots) on until Options turns it off" OFF)
if(NARAKU_DEBUG_DEFAULT_ON)
    target_compile_definitions(${PROJECT_NAME} PRIVATE NARAKU_DEBUG_DEFAULT_ON=1)
endif()

if(NARAKU_HUD_HIDDEN)
    target_compile_definitions(${PROJECT_NAME} PRIVATE NARAKU_HUD_HIDDEN=1)
endif()

if(NARAKU_DIAG_LOG)
    execute_process(COMMAND git describe --always --dirty
                    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
                    OUTPUT_VARIABLE NARAKU_BUILD_ID OUTPUT_STRIP_TRAILING_WHITESPACE
                    ERROR_QUIET)
    target_compile_definitions(${PROJECT_NAME} PRIVATE NARAKU_DIAG_LOG=1
                               NARAKU_BUILD_ID=\"${NARAKU_BUILD_ID}\")
endif()

if(NARAKU_COMPRESSED_ASSETS)
    target_compile_definitions(${PROJECT_NAME} PRIVATE NARAKU_COMPRESSED_ASSETS=1)
    target_link_libraries(${PROJECT_NAME} z)
endif()

set(NARAKU_XMB_ARGS)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/xmb/ICON0.PNG")
    list(APPEND NARAKU_XMB_ARGS ICON_PATH "${CMAKE_CURRENT_SOURCE_DIR}/xmb/ICON0.PNG")
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/xmb/PIC1.PNG")
    list(APPEND NARAKU_XMB_ARGS BACKGROUND_PATH "${CMAKE_CURRENT_SOURCE_DIR}/xmb/PIC1.PNG")
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/xmb/SND0.AT3")
    list(APPEND NARAKU_XMB_ARGS MUSIC_PATH "${CMAKE_CURRENT_SOURCE_DIR}/xmb/SND0.AT3")
endif()

create_pbp_file(
    TARGET ${PROJECT_NAME}
    TITLE "NARAKU PSP"
    VERSION 01.78
    ${NARAKU_XMB_ARGS}
)
