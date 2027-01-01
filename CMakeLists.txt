cmake_minimum_required(VERSION 3.20)
# Two builds: Release is optimized, Debug is not at all (/Od, MSVC's -O0)
set(CMAKE_CONFIGURATION_TYPES "Release;Debug" CACHE STRING "Builds" FORCE)
project(nucleardawn_pc C CXX ASM_MASM)
# What the launcher shows. A release on GitHub with another tag is an update to it
# ("Beta 2" is the tag beta-2, "Beta (hotfix 1)" is beta-hotfix-1): change this for each one.
set(PORT_VERSION "Alpha 1")

# The port is 32-bit: the game code stores pointers in s32/u32 fields.
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "Configure a 32-bit build: cmake -A Win32 (Visual Studio) or an x86 toolchain")
endif()
if(NOT MSVC)
    message(FATAL_ERROR "Only MSVC is set up for now")
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(DECOMP ${CMAKE_SOURCE_DIR}/decomp)
set(PORT ${CMAKE_SOURCE_DIR}/port)
if(NOT EXISTS ${DECOMP}/src/main)
    message(FATAL_ERROR "The decompilation is missing: run git submodule update --init")
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

foreach(lang C CXX)
    set(CMAKE_${lang}_FLAGS_RELEASE "/O2 /Ob2 /DNDEBUG")
    # without /RTC1, whose checks stop at things the game's code does on purpose
    set(CMAKE_${lang}_FLAGS_DEBUG "/Od /Ob0")
endforeach()
set(CMAKE_ASM_MASM_FLAGS_RELEASE "")
set(CMAKE_EXE_LINKER_FLAGS_RELEASE "")
set(CMAKE_SHARED_LINKER_FLAGS_RELEASE "")
set(CMAKE_EXE_LINKER_FLAGS_DEBUG "")
set(CMAKE_SHARED_LINKER_FLAGS_DEBUG "")
# the ordinary C runtime in both: the debugging one is only on machines with Visual Studio
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDLL)

# For finding reads and writes past the ends of the game's arrays: many were
# harmless with the PS1's memory layout. Configure with -DGAME_ASAN=ON.
option(GAME_ASAN "Build the game's code with AddressSanitizer" OFF)

add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/utf-8> $<$<COMPILE_LANGUAGE:C,CXX>:/Oy->)
# /Z7: the compilers do not wait for each other to write a .pdb of their own
# .pdb and .map files: not in Release, but AddressSanitizer's reports need them
set(SYMBOLS $<OR:$<CONFIG:Debug>,$<BOOL:${GAME_ASAN}>>)
add_compile_options($<$<AND:${SYMBOLS},$<COMPILE_LANGUAGE:C,CXX>>:/Z7>)
add_link_options($<${SYMBOLS}:/DEBUG> $<${SYMBOLS}:/MAP>)
# pointers below 2 GB: the game compares them as signed numbers in places
add_link_options(/INCREMENTAL:NO /OPT:REF /OPT:NOICF /LARGEADDRESSAWARE:NO)
add_compile_definitions(_CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_DEPRECATE)

# ---- psx.dll: the native PsyQ replacement and platform layer -------------
# Only spu.c (behind spu.h) and the frame layer of card.c are emulation.
add_library(psx SHARED
    ${PORT}/src/psx/platform.c
    ${PORT}/src/psx/libapi.c
    ${PORT}/src/psx/libetc.c
    ${PORT}/src/psx/libgpu.c
    ${PORT}/src/psx/render.c
    ${PORT}/src/psx/render_soft.c
    ${PORT}/src/psx/render_d3d11.c
    ${PORT}/src/psx/trace.c
    ${PORT}/src/psx/shot.c
    ${PORT}/src/psx/nullread.c
    ${PORT}/src/psx/vsync.c
    ${PORT}/src/psx/gte.c
    ${PORT}/src/psx/exact.c
    ${PORT}/src/psx/tween.c
    ${PORT}/src/psx/move.c
    ${PORT}/src/psx/behind.c
    ${PORT}/src/psx/libgte.c
    ${PORT}/src/psx/cd.c
    ${PORT}/src/psx/libds.c
    ${PORT}/src/psx/disc.c
    ${PORT}/src/psx/mdec.c
    ${PORT}/src/psx/pad.c
    ${PORT}/src/psx/binds.c
    ${PORT}/src/psx/spu.c
    ${PORT}/src/psx/spu_regs.c
    ${PORT}/src/psx/audio_out.c
    ${PORT}/src/psx/card.c
    ${PORT}/src/psx/libmcrd.c
    ${PORT}/src/psx/libc.c
)
target_compile_options(psx PRIVATE /W3 $<$<CONFIG:Release>:/GS->)
target_include_directories(psx PUBLIC ${PORT}/include)
target_compile_definitions(psx PRIVATE PSX_BUILDING_DLL PSX_BUILD="$<CONFIG>")
target_link_libraries(psx PRIVATE user32 gdi32 winmm xinput dbghelp d3d11 dxgi d3dcompiler dxguid psapi ole32 windowscodecs)

# ---- nucleardawn.exe: the game ------------------------------------------------
# The decomp's sources as they are: PLATFORM_PC selects the PC paths,
# NON_MATCHING the C++ for the functions whose match is not perfect yet.
# A library for each binary of the PS1: their files share names, which MSBuild would compile one by one.
set(PARTS main)
foreach(i RANGE 0 29)
    if(i LESS 10)
        set(i 0${i})
    endif()
    list(APPEND PARTS gl_${i})
endforeach()
set(GAME_OBJECTS)
foreach(binary IN LISTS PARTS)
    set(part game_${binary})
    file(GLOB sources CONFIGURE_DEPENDS ${DECOMP}/src/${binary}/*.cpp ${DECOMP}/src/${binary}/*.c)
    add_library(${part} OBJECT ${sources})
    list(APPEND GAME_OBJECTS $<TARGET_OBJECTS:${part}>)
    target_include_directories(${part} PRIVATE ${PORT}/include/game ${PORT}/include ${DECOMP}/include ${DECOMP}/src)
    target_compile_definitions(${part} PRIVATE PLATFORM_PC NON_MATCHING)
    target_compile_options(${part} PRIVATE
        /FI${PORT}/include/game/nd_pc.h /MP /GS- /GF- /Oi- /W3
        $<$<COMPILE_LANGUAGE:CXX>:/permissive> $<$<COMPILE_LANGUAGE:CXX>:/Zc:strictStrings-> $<$<COMPILE_LANGUAGE:CXX>:/Zc:implicitNoexcept->
 $<$<COMPILE_LANGUAGE:CXX>:/Zc:sizedDealloc-> $<$<COMPILE_LANGUAGE:CXX>:/Zc:threadSafeInit-> $<$<COMPILE_LANGUAGE:CXX>:/EHs-c-> $<$<COMPILE_LANGUAGE:CXX>:/GR->
        /we4700 /wd4716 /wd4715 /wd4068 /wd4244 /wd4311 /wd4312 /wd4302 /wd4018 /wd4146 /wd4101 /wd4102 /wd4305 /wd4309 /wd4838 /wd4554 /wd4390 /wd4291)
    set_target_properties(${part} PROPERTIES FOLDER game)
endforeach()
set_source_files_properties(${DECOMP}/src/main/main.cpp PROPERTIES COMPILE_DEFINITIONS main=game_main)


# link.py binds the objects as the PS1's linker did, by address, and writes the copies that are linked
set(LINKED ${CMAKE_BINARY_DIR}/linked/$<CONFIG>)
file(GENERATE OUTPUT ${CMAKE_BINARY_DIR}/linked/objects_$<CONFIG>.txt CONTENT "$<JOIN:${GAME_OBJECTS},\n>\n")
add_custom_target(bind
    COMMAND Python3::Interpreter ${PORT}/tools/link.py ${DECOMP} ${CMAKE_BINARY_DIR}/linked/objects_$<CONFIG>.txt ${LINKED}
    COMMAND ${CMAKE_ASM_MASM_COMPILER} /nologo /c /safeseh /Fo${LINKED}/calls.obj ${LINKED}/calls.asm
    COMMAND ${CMAKE_LINKER} /lib /nologo /out:${LINKED}/game.lib @${LINKED}/linked.rsp ${LINKED}/calls.obj
    VERBATIM)
foreach(binary IN LISTS PARTS)
    add_dependencies(bind game_${binary})
endforeach()

add_executable(nucleardawn WIN32 ${PORT}/src/game/main.cpp ${PORT}/src/game/nd_glue.cpp ${PORT}/src/game/wide.c ${PORT}/src/game/stable.c)
add_dependencies(nucleardawn bind)
target_include_directories(nucleardawn PRIVATE ${PORT}/include/game ${PORT}/include ${DECOMP}/include ${DECOMP}/src)
set_source_files_properties(${PORT}/src/game/nd_glue.cpp PROPERTIES
    COMPILE_OPTIONS "/FI${PORT}/include/game/nd_pc.h;/permissive;/GR-" COMPILE_DEFINITIONS "PLATFORM_PC;NON_MATCHING")
target_link_libraries(nucleardawn PRIVATE psx ${LINKED}/game.lib)
target_link_options(nucleardawn PRIVATE /WHOLEARCHIVE:${LINKED}/game.lib /SAFESEH:NO /BASE:0x400000 /DYNAMICBASE:NO /SECTION:.rdata,RW /INCREMENTAL:NO)
set_target_properties(nucleardawn PROPERTIES LINK_FLAGS "/ENTRY:mainCRTStartup")
option(RELEASE_SYMBOLS "Write a .pdb for the Release build too, to read the stacks that it logs" OFF)
if(RELEASE_SYMBOLS)
    target_link_options(nucleardawn PRIVATE $<$<CONFIG:Release>:/DEBUG> $<$<CONFIG:Release>:/OPT:REF>)
endif()
set_target_properties(psx nucleardawn PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT nucleardawn)

# picks the video settings and the disc image, and starts the game
add_executable(launcher WIN32 ${PORT}/src/launcher/main.c ${PORT}/src/launcher/controls.c
    ${PORT}/src/launcher/update.c ${PORT}/src/psx/binds.c ${PORT}/src/psx/disc.c)
target_link_libraries(launcher PRIVATE comctl32 comdlg32 gdi32 shell32 user32 winhttp xinput)
target_compile_definitions(launcher PRIVATE _CRT_SECURE_NO_WARNINGS PORT_VERSION="${PORT_VERSION}"
    PORT_BUILD="$<CONFIG>")
set_target_properties(launcher PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# where the player puts the disc image (disc.c)
add_custom_command(TARGET launcher POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:launcher>/disk)

if(GAME_ASAN)
    foreach(binary IN LISTS PARTS)
        target_compile_options(game_${binary} PRIVATE /fsanitize=address /fsanitize-recover=address)
    endforeach()
    target_link_options(nucleardawn PRIVATE /WHOLEARCHIVE:clang_rt.asan_dynamic_runtime_thunk-i386.lib)
    target_link_libraries(nucleardawn PRIVATE clang_rt.asan_dynamic-i386.lib)
endif()

# the .pdb is looked for next to the program, not where it was built
foreach(program psx nucleardawn launcher)
    target_link_options(${program} PRIVATE $<${SYMBOLS}:/PDBALTPATH:${program}.pdb>)
endforeach()
