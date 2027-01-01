cmake_minimum_required(VERSION 3.16)
project(CubeWorldExpanded LANGUAGES C CXX)

# Cube World alpha is a 32-bit game: everything here must be built for x86 (Win32).
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Compile em 32 bits. Visual Studio: cmake -A Win32. MinGW: use i686-w64-mingw32 (veja build.sh).")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(TP ${CMAKE_SOURCE_DIR}/third_party)

if(MSVC)
    add_compile_options(/utf-8 /W3)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS UNICODE _UNICODE)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # no VC++ redist needed
else()
    add_compile_options(-Wall -Wno-unknown-pragmas -Wno-cast-function-type -Wno-missing-field-initializers)
    add_compile_definitions(UNICODE _UNICODE)
    set(STATIC_FLAGS -static -static-libgcc -static-libstdc++ -s)
endif()

# ------------------------------------------------------------------ loader (dinput8.dll)
add_library(cwe_loader SHARED
    loader/src/dllmain.cpp
    loader/src/config.cpp
    loader/src/window.cpp
    loader/src/d3d9_hooks.cpp
    loader/src/dinput_hooks.cpp
    loader/src/controller.cpp
    loader/src/overlay.cpp
    loader/src/screenshot.cpp
    loader/src/backup.cpp
    loader/src/crash.cpp
    loader/src/files.cpp
    loader/src/translate.cpp
    loader/src/gameoptions.cpp
    loader/src/ui_hooks.cpp
    loader/src/gameplay.cpp
    loader/src/movement.cpp
    loader/src/worldmap.cpp
    loader/src/difficulty.cpp
    loader/src/glider.cpp
    loader/src/view.cpp
    loader/src/fastgen.cpp
    loader/src/perf.cpp
    loader/src/races.cpp
    loader/src/cutaway.cpp
    loader/src/shadows.cpp
    loader/src/sound.cpp
    loader/src/bag.cpp
    loader/src/mirror.cpp
    loader/src/team.cpp
    loader/src/bossfight.cpp
    loader/src/pets.cpp
    loader/src/proficiency.cpp
    loader/src/campfire.cpp
    loader/src/modsui.cpp
    loader/src/events.cpp
    loader/src/dungeon.cpp
    loader/src/quests.cpp
    loader/src/allies.cpp
    loader/src/abilities.cpp
    loader/src/strategy.cpp
    loader/src/background.cpp
    loader/src/trainer.cpp
    loader/src/cubes.cpp
    loader/src/gamestyle.cpp
    loader/src/worldgen.cpp
    loader/dinput8.def
    ${TP}/imgui/imgui.cpp
    ${TP}/imgui/imgui_draw.cpp
    ${TP}/imgui/imgui_tables.cpp
    ${TP}/imgui/imgui_widgets.cpp
    ${TP}/imgui/backends/imgui_impl_dx9.cpp
    ${TP}/imgui/backends/imgui_impl_win32.cpp
)
set_target_properties(cwe_loader PROPERTIES OUTPUT_NAME dinput8 PREFIX "")
target_include_directories(cwe_loader PRIVATE ${TP}/imgui ${TP}/stb)
target_compile_definitions(cwe_loader PRIVATE IMGUI_DISABLE_OBSOLETE_FUNCTIONS ImDrawIdx=unsigned)
target_link_libraries(cwe_loader PRIVATE user32 gdi32 shell32 imm32 dwmapi winmm)
if(NOT MSVC)
    # Floating point exactly as the game does it (Visual Studio already uses SSE2).
    set_source_files_properties(loader/src/fastgen.cpp PROPERTIES COMPILE_OPTIONS "-msse2;-mfpmath=sse")
    target_link_options(cwe_loader PRIVATE ${STATIC_FLAGS} -Wl,--enable-stdcall-fixup)
endif()

# ------------------------------------------------------------------ installer (cwe-install.exe)
add_library(sqlite3 STATIC ${TP}/sqlite/sqlite3.c)
target_compile_definitions(sqlite3 PRIVATE SQLITE_OMIT_LOAD_EXTENSION SQLITE_THREADSAFE=0)
if(NOT MSVC)
    target_compile_options(sqlite3 PRIVATE -w)
endif()

add_executable(cwe_install
    installer/src/main.cpp
    installer/src/cwdb.cpp
    installer/src/util.cpp
)
set_target_properties(cwe_install PROPERTIES OUTPUT_NAME cwe-install)
target_include_directories(cwe_install PRIVATE ${TP}/sqlite)
target_link_libraries(cwe_install PRIVATE sqlite3 advapi32 shell32 ole32 uuid)
if(NOT MSVC)
    target_link_options(cwe_install PRIVATE ${STATIC_FLAGS} -municode)
endif()
