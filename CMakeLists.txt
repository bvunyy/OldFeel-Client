cmake_minimum_required(VERSION 3.20)
project(OldFeel LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Static C/C++ runtime (/MT): players need no Visual C++ Redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(MSVC)
    add_compile_options(/utf-8)   # sources are UTF-8 (degree signs in the client UI)
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Minecraft Bedrock is 64-bit: configure with -A x64")
endif()

# MinHook: function hooking library (downloaded from GitHub at configure time)
include(FetchContent)
FetchContent_Declare(minhook
    GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
    GIT_TAG        v1.3.3)
FetchContent_MakeAvailable(minhook)

# v1.3.3 ships no CMakeLists, so build its sources as our own static library
set(MH ${minhook_SOURCE_DIR})
add_library(minhook STATIC
    ${MH}/src/buffer.c
    ${MH}/src/hook.c
    ${MH}/src/trampoline.c
    ${MH}/src/hde/hde32.c
    ${MH}/src/hde/hde64.c)
target_include_directories(minhook PUBLIC ${MH}/include)

# The mod itself
add_library(OldFeel SHARED
    src/dllmain.cpp
    src/config.cpp
    src/log.cpp
    src/sigscan.cpp
    src/rotation.cpp
    src/hurttilt.cpp
    src/overlay.cpp
    src/perf.cpp
    src/framelimit.cpp
    src/display.cpp
    src/pcwatch.cpp
    src/frametimer.cpp
    src/zonehooks.cpp
    src/effects.cpp
    src/netwatch.cpp shared/netcheck.cpp shared/steadywifi.cpp
    src/profsig.cpp
    src/hooks/hurtcam.cpp src/hooks/shaderswap.cpp src/hooks/vsync.cpp src/hooks/cull.cpp)
target_include_directories(OldFeel PRIVATE src)
target_link_libraries(OldFeel PRIVATE minhook dxgi d3d11 gdiplus)
target_compile_definitions(OldFeel PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)

# Console launcher (fallback): waits for the game and injects the DLL
add_executable(OldFeelLauncher launcher/main.cpp shared/inject.cpp)
target_compile_definitions(OldFeelLauncher PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)

# The client app: visuals (packs), hurt camera settings, Play / Inject
# The client carries OldFeel.dll and the packs inside itself and unpacks whatever is missing next
# to the exe on start, so a player only needs OldFeelClient.exe.
add_executable(bundle tools/bundle.cpp)
set(EMBED_DIR ${CMAKE_BINARY_DIR}/embed)
file(GLOB_RECURSE CLIENT_PACK_FILES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/client_packs/*)
add_custom_command(OUTPUT ${EMBED_DIR}/packs.bin
    COMMAND ${CMAKE_COMMAND} -E make_directory ${EMBED_DIR}
    COMMAND $<TARGET_FILE:bundle> ${EMBED_DIR}/packs.bin ${CMAKE_SOURCE_DIR}/client_packs
    DEPENDS bundle ${CLIENT_PACK_FILES}
    COMMENT "Bundling the client's packs")
add_custom_command(OUTPUT ${EMBED_DIR}/OldFeel.dll
    COMMAND ${CMAKE_COMMAND} -E make_directory ${EMBED_DIR}
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:OldFeel> ${EMBED_DIR}/OldFeel.dll
    DEPENDS OldFeel $<TARGET_FILE:OldFeel>
    COMMENT "Copying OldFeel.dll for embedding")
# ESTN kit: OldFeel's own compiled shaders (tools/build_estn.py); the client patches each player's game files with it
add_custom_command(OUTPUT ${EMBED_DIR}/estn.kit
    COMMAND ${CMAKE_COMMAND} -E make_directory ${EMBED_DIR}
    COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/shaders/kit/estn.kit ${EMBED_DIR}/estn.kit
    DEPENDS ${CMAKE_SOURCE_DIR}/shaders/kit/estn.kit
    COMMENT "Copying the ESTN shader kit for embedding")
add_custom_command(OUTPUT ${EMBED_DIR}/sky.kit
    COMMAND ${CMAKE_COMMAND} -E make_directory ${EMBED_DIR}
    COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/shaders/kit/sky.kit ${EMBED_DIR}/sky.kit
    DEPENDS ${CMAKE_SOURCE_DIR}/shaders/kit/sky.kit
    COMMENT "Copying the sky shader kit for embedding")
add_custom_target(embed_files DEPENDS ${EMBED_DIR}/packs.bin ${EMBED_DIR}/OldFeel.dll ${EMBED_DIR}/estn.kit ${EMBED_DIR}/sky.kit)
configure_file(client/embedded.rc.in ${EMBED_DIR}/embedded.rc @ONLY)
set_source_files_properties(${EMBED_DIR}/embedded.rc PROPERTIES OBJECT_DEPENDS "${EMBED_DIR}/packs.bin;${EMBED_DIR}/OldFeel.dll;${EMBED_DIR}/estn.kit;${EMBED_DIR}/sky.kit")

add_executable(OldFeelClient WIN32 client/main.cpp client/ui.cpp client/winperf.cpp client/pccheck.cpp client/lowend.cpp client/netreport.cpp client/ini.cpp client/packs.cpp client/skyfix.cpp client/embedded.cpp
    client/estn.cpp client/storeupdates.cpp shared/inject.cpp shared/netcheck.cpp shared/steadywifi.cpp ${EMBED_DIR}/embedded.rc)
target_compile_definitions(OldFeelClient PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_include_directories(OldFeelClient PRIVATE ${CMAKE_SOURCE_DIR}/client)
target_link_libraries(OldFeelClient PRIVATE comctl32 shell32 ole32 windowscodecs d2d1 dwrite dwmapi comdlg32 d3d11 dxgi)

add_dependencies(OldFeelClient embed_files)

# Test for the client's pack logic (run against a fake Users folder, see test/packs_test.cpp)
add_executable(packs_test test/packs_test.cpp client/packs.cpp client/skyfix.cpp)
target_compile_definitions(packs_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_link_libraries(packs_test PRIVATE shell32 ole32 windowscodecs)

# The client's packs go next to it (refreshed every build; they're not user-edited)
add_custom_command(TARGET OldFeelClient POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E remove_directory $<TARGET_FILE_DIR:OldFeelClient>/packs
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/client_packs $<TARGET_FILE_DIR:OldFeelClient>/packs)

# Put the default config.ini next to the built DLL, but only if there isn't one yet:
# the one in build/Release is the one you tune, and a rebuild must not overwrite it.
add_custom_command(TARGET OldFeel POST_BUILD
    COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_SOURCE_DIR}/config.ini -DDST=$<TARGET_FILE_DIR:OldFeel>/config.ini
        -P ${CMAKE_SOURCE_DIR}/cmake/copy_if_missing.cmake)

# Sky fix checks: face layout from real packs, and re-projection (see test/sky_test.cpp)
add_executable(sky_test test/sky_test.cpp client/skyfix.cpp)
target_compile_definitions(sky_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_link_libraries(sky_test PRIVATE ole32 windowscodecs)


# Store auto-update switch test (uses HKCU\Software\OldFeelTest, never the real policy)
add_executable(store_test test/store_test.cpp client/storeupdates.cpp)
target_compile_definitions(store_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_link_libraries(store_test PRIVATE shell32 advapi32)

# finder for game functions by profiler zone (used by the entity culling hook)
add_executable(profsig_test test/profsig_test.cpp src/profsig.cpp)

# rules behind the FPS cap, the watcher and the PC check (made-up readings and files)
add_executable(pcperf_test test/pcperf_test.cpp client/lowend.cpp client/pccheck.cpp client/packs.cpp client/skyfix.cpp client/winperf.cpp)
target_compile_definitions(pcperf_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_link_libraries(pcperf_test PRIVATE shell32 ole32 windowscodecs d3d11 dxgi)

# the connection check's judging and wording, and Steady Wi-Fi's restore file
add_executable(net_test test/net_test.cpp client/netreport.cpp shared/netcheck.cpp shared/steadywifi.cpp)
target_compile_definitions(net_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)

# the frame timer's bookkeeping, pass-through hooks and summary; with the game's exe also its function list
add_executable(frametimer_test test/frametimer_test.cpp src/profsig.cpp)
target_compile_definitions(frametimer_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(frametimer_test PRIVATE minhook)

# the hurt camera against a simulated match, long-session situations included
add_executable(hurttilt_test test/hurttilt_test.cpp src/hurttilt.cpp src/rotation.cpp)
target_compile_definitions(hurttilt_test PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
