cmake_minimum_required(VERSION 3.20)
project(ProjectGauntletRecomp VERSION 0.1.1 LANGUAGES C CXX)

# Native PC recompilation of Thunder Force V (Sega Saturn, Japan T-1811G), built on the
# ProjectGauntlet decompilation in ../src.

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(FH_SDL2 "Build the host against the system SDL2 (handhelds whose firmware SDL2 drives the GPU)" OFF)
option(FH_SWITCH_VULKAN "Link Turbo Switch Vulkan (Mesa 26.2.3 NVK libvulkan.a) on Nintendo Switch" OFF)
set(FH_TURBO_VULKAN_DIR "" CACHE PATH "Path to extracted turbo-switch-vulkan package (lib/libvulkan.a, stubs/switch_elf_stubs.c)")
set(FH_VULKAN_HEADERS_DIR "" CACHE PATH "Path containing vulkan/vulkan.h headers for Nintendo Switch")
if(FH_SDL2)
  if(CMAKE_SYSTEM_NAME STREQUAL "NintendoSwitch")
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
    set(FH_SDL_TARGET PkgConfig::SDL2)
  else()
    find_package(SDL2 REQUIRED)
    set(FH_SDL_TARGET SDL2::SDL2)
  endif()
elseif(ANDROID)
  set(FH_SDL3_SRC "" CACHE PATH "Path to unpacked SDL3 source tree for Android builds")
  if(FH_SDL3_SRC AND EXISTS "${FH_SDL3_SRC}/CMakeLists.txt")
    set(SDL_SHARED ON CACHE BOOL "" FORCE)
    set(SDL_STATIC OFF CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    add_subdirectory("${FH_SDL3_SRC}" "${CMAKE_BINARY_DIR}/sdl3" EXCLUDE_FROM_ALL)
    set(FH_SDL_TARGET SDL3::SDL3-shared)
  else()
    include(FetchContent)
    set(SDL_SHARED ON CACHE BOOL "" FORCE)
    set(SDL_STATIC OFF CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(SDL3 URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.0/SDL3-3.4.0.tar.gz)
    FetchContent_MakeAvailable(SDL3)
    set(FH_SDL_TARGET SDL3::SDL3-shared)
  endif()
else()
  option(FH_FETCH_SDL "Download and build SDL3 if no system SDL3 is found" ON)
  find_package(SDL3 CONFIG QUIET)
  if(NOT SDL3_FOUND)
    if(NOT FH_FETCH_SDL)
      message(FATAL_ERROR "SDL3 not found (install it or configure with -DFH_FETCH_SDL=ON)")
    endif()
    include(FetchContent)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(SDL3 URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.0/SDL3-3.4.0.tar.gz)
    FetchContent_MakeAvailable(SDL3)
  endif()
  set(FH_SDL_TARGET SDL3::SDL3)
endif()

# Disc image access (.cue/.bin, .iso): the CD block HLE reads through this.
add_library(fhdisc STATIC src/disc/disc.c)
target_include_directories(fhdisc PUBLIC src/disc)
target_compile_options(fhdisc PRIVATE -Wall -Wextra)

# Musashi 68000 (MIT): runs the game's sound driver
add_library(musashi STATIC
  third_party/musashi/m68kcpu.c
  third_party/musashi/m68kops.c
  third_party/musashi/m68kdasm.c
  third_party/musashi/m68k_state.c
  third_party/musashi/softfloat/softfloat.c)
target_include_directories(musashi PUBLIC third_party/musashi)
target_compile_options(musashi PRIVATE -w)
target_link_libraries(musashi PUBLIC m)

# The Saturn machine: SH-2 interpreter, SCU, SMPC, CD block HLE, VDP1, VDP2, SCSP, BIOS HLE
add_library(fhmachine STATIC
  src/machine/sh2.c
  src/machine/saturn.c
  src/machine/bios.c
  src/machine/scu.c
  src/machine/scu_dsp.c
  src/machine/smpc.c
  src/machine/cdblock.c
  src/machine/vdp1.c
  src/machine/vdp1_raster.c
  src/machine/video_log.c
  src/machine/video_replay.c
  src/machine/vdp2.c
  src/machine/scsp.c
  src/machine/savestate.c)
find_package(Threads REQUIRED)
target_include_directories(fhmachine PUBLIC src/machine)
target_link_libraries(fhmachine PUBLIC fhdisc musashi Threads::Threads)
target_compile_options(fhmachine PRIVATE -Wall -Wextra)
if(ANDROID)
  target_compile_options(fhmachine PRIVATE -O3 -fomit-frame-pointer)
  target_compile_options(musashi PRIVATE -O3 -fomit-frame-pointer)
endif()

# Native code (phase 3): the boot program recompiled to C at build time from YOUR disc.
# Nothing derived from the game is committed; without FH_DISC everything is interpreted.
set(FH_DISC "" CACHE FILEPATH "Thunder Force V (Japan) .cue/.iso to recompile the boot program from")
if(FH_DISC)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  set(FH_GEN_DIR ${CMAKE_BINARY_DIR}/gen)
  set(FH_GEN_FILES ${FH_GEN_DIR}/native_table.c)
  foreach(i RANGE 0 31)
    if(i LESS 10)
      list(APPEND FH_GEN_FILES ${FH_GEN_DIR}/native_0${i}.c)
    else()
      list(APPEND FH_GEN_FILES ${FH_GEN_DIR}/native_${i}.c)
    endif()
  endforeach()
  set(FH_OVERLAY_ARGS
      --overlay TITLE.BIN@0x06020000
      --overlay GAME.BIN@0x06020000
      --overlay OPENING.BIN@0x06020000
      --overlay ENDING.BIN@0x06020000
      --overlay RANKING.BIN@0x06020000
      --overlay RVR01.BIN@0x060D3000
      --overlay RVR02.BIN@0x060D3000
      --overlay S00.BIN@0x060E6800
      --overlay S01.BIN@0x060E6800
      --overlay S02.BIN@0x060E6800
      --overlay S03.BIN@0x060E6800
      --overlay S04.BIN@0x060E6800
      --overlay S05.BIN@0x060E6800
      --overlay S06.BIN@0x060E6800
      --overlay S07.BIN@0x060E6800)
  add_custom_command(
    OUTPUT ${FH_GEN_FILES}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/sh2recomp.py
            --disc ${FH_DISC}
            --symbols ${CMAKE_CURRENT_SOURCE_DIR}/../config/symbols.txt
            --seeds ${CMAKE_CURRENT_SOURCE_DIR}/data/native_seeds_jp.txt
            --out ${FH_GEN_DIR} --files 32 ${FH_OVERLAY_ARGS}
    DEPENDS tools/sh2recomp.py data/native_seeds_jp.txt ${CMAKE_CURRENT_SOURCE_DIR}/../config/symbols.txt
            src/machine/sh2_ops.h
    COMMENT "Recompiling Thunder Force V boot program and overlays to C (sh2recomp)"
    VERBATIM)
  add_library(fhnative STATIC src/machine/native.c src/machine/decomp_bridge.c ${FH_GEN_FILES})
  set_source_files_properties(${FH_GEN_FILES} PROPERTIES COMPILE_OPTIONS "-w;-O2")
else()
  add_library(fhnative STATIC src/machine/native.c src/machine/decomp_bridge.c src/machine/native_none.c)
endif()
target_link_libraries(fhnative PUBLIC fhmachine)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "NintendoSwitch" AND NOT ANDROID)
  add_executable(fhrun tools/fhrun.c)
  target_link_libraries(fhrun PRIVATE fhnative)
endif()

# GPU renderer (phase 6 + Re:Frame PBR/RT/PT): VDP1 and VDP2 at N x on SDL_GPU compute shaders.
# The shaders are GLSL compiled to SPIR-V at build time and embedded in the executable.
# Enabled on desktop AND Android (Vulkan SPIR-V for Snapdragon Adreno / MediaTek Dimensity Mali/Immortalis).
set(FH_GPU OFF)
if(NOT FH_SDL2)
  set(FH_SHADER_HINTS)
  if(ANDROID AND DEFINED ANDROID_NDK)
    list(APPEND FH_SHADER_HINTS
      "${ANDROID_NDK}/shader-tools/linux-x86_64"
      "${ANDROID_NDK}/shader-tools/darwin-arm64"
      "${ANDROID_NDK}/shader-tools/darwin-x86_64"
      "${ANDROID_NDK}/shader-tools/windows-x86_64")
  endif()
  find_program(GLSLC glslc HINTS ${FH_SHADER_HINTS} NO_CMAKE_FIND_ROOT_PATH)
  find_program(GLSLANG glslangValidator NO_CMAKE_FIND_ROOT_PATH)
  if(NOT ANDROID)
    find_program(SPIRV_CROSS spirv-cross)
    find_package(Python3 COMPONENTS Interpreter)
  endif()
  if(GLSLC OR GLSLANG)
    set(FH_GPU ON)
    set(FH_SPV_DIR ${CMAKE_BINARY_DIR}/spv)
    set(FH_SPV_HEADERS)
    foreach(sh vdp1_prep vdp1_raster vdp1_erase vdp1_cpufb vdp2_compose xbr crt
               reframe_gbuffer reframe_trace reframe_denoise reframe_tonemap)
      set(src ${CMAKE_CURRENT_SOURCE_DIR}/src/gpu/shaders/${sh}.comp)
      if(GLSLC)
        set(FH_SPV_CMD ${GLSLC} -fshader-stage=compute --target-env=vulkan1.0 -O -I ${CMAKE_CURRENT_SOURCE_DIR}/src/gpu/shaders ${src} -o ${FH_SPV_DIR}/${sh}.spv)
      else()   # glslang (Ubuntu 22.04 has no glslc package): same SPIR-V target, without spirv-opt
        set(FH_SPV_CMD ${GLSLANG} -V -S comp --target-env vulkan1.0 -I${CMAKE_CURRENT_SOURCE_DIR}/src/gpu/shaders ${src} -o ${FH_SPV_DIR}/${sh}.spv)
      endif()
      add_custom_command(
        OUTPUT ${FH_SPV_DIR}/${sh}_spv.h
        COMMAND ${CMAKE_COMMAND} -E make_directory ${FH_SPV_DIR}
        COMMAND ${FH_SPV_CMD}
        COMMAND ${CMAKE_COMMAND} -DIN=${FH_SPV_DIR}/${sh}.spv -DOUT=${FH_SPV_DIR}/${sh}_spv.h -DNAME=${sh}_spv -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_spv.cmake
        DEPENDS ${src} ${CMAKE_CURRENT_SOURCE_DIR}/src/gpu/shaders/vdp1_common.glsl
                ${CMAKE_CURRENT_SOURCE_DIR}/src/gpu/shaders/reframe_common.glsl
                ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_spv.cmake
        COMMENT "Compiling shader ${sh}")
      list(APPEND FH_SPV_HEADERS ${FH_SPV_DIR}/${sh}_spv.h)
      if(SPIRV_CROSS AND NOT ANDROID)
        set(FH_MSL_FIX_CMD ${CMAKE_COMMAND} -E true)
        if(Python3_FOUND)
          set(FH_MSL_FIX_CMD ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/fix_msl_bindings.py ${src} ${FH_SPV_DIR}/${sh}.metal)
        endif()
        add_custom_command(
          OUTPUT ${FH_SPV_DIR}/${sh}_msl.h
          COMMAND ${SPIRV_CROSS} --msl --msl-version 20100 ${FH_SPV_DIR}/${sh}.spv --output ${FH_SPV_DIR}/${sh}.metal
          COMMAND ${FH_MSL_FIX_CMD}
          COMMAND ${CMAKE_COMMAND} -DIN=${FH_SPV_DIR}/${sh}.metal -DOUT=${FH_SPV_DIR}/${sh}_msl.h -DNAME=${sh}_msl -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_spv.cmake
          DEPENDS ${FH_SPV_DIR}/${sh}_spv.h ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_spv.cmake
                  ${CMAKE_CURRENT_SOURCE_DIR}/cmake/fix_msl_bindings.py
          COMMENT "Translating shader ${sh} to MSL (Metal)")
        list(APPEND FH_SPV_HEADERS ${FH_SPV_DIR}/${sh}_msl.h)
      endif()
    endforeach()
    add_library(fhgpu STATIC src/gpu/gpu_video.cpp src/gpu/reframe_scene.cpp ${FH_SPV_HEADERS})
    if(SPIRV_CROSS AND NOT ANDROID)
      target_compile_definitions(fhgpu PUBLIC FH_HAVE_MSL=1)
    endif()
    target_include_directories(fhgpu PUBLIC src/gpu src/host PRIVATE ${FH_SPV_DIR})
    target_link_libraries(fhgpu PUBLIC ${FH_SDL_TARGET} fhmachine fhtexpack)
    target_compile_options(fhgpu PRIVATE -Wall -Wextra)
    if(ANDROID)
      target_compile_options(fhgpu PRIVATE -O3 -fomit-frame-pointer)
    endif()
    if(NOT ANDROID)
      add_executable(fhgpu_check tools/fhgpu.cpp)
      target_link_libraries(fhgpu_check PRIVATE fhgpu fhnative)
      set_target_properties(fhgpu_check PROPERTIES OUTPUT_NAME fhgpu)
    endif()
  else()
    message(STATUS "glslc or glslangValidator not found: building without the GPU renderer")
  endif()
endif()

add_library(fhvideo STATIC src/video/test_card.c)
target_include_directories(fhvideo PUBLIC src/video)
target_compile_options(fhvideo PRIVATE -Wall -Wextra)

add_library(fhimage STATIC src/host/image.c)
target_include_directories(fhimage PUBLIC src/host third_party/stb)
target_compile_options(fhimage PRIVATE -w)

add_library(fhtexpack STATIC src/host/tex_pack.cpp)
target_include_directories(fhtexpack PUBLIC src/host src/machine)
target_link_libraries(fhtexpack PUBLIC fhimage)
target_compile_options(fhtexpack PRIVATE -Wall -Wextra)
if(ANDROID)
  target_compile_options(fhtexpack PRIVATE -O3 -fomit-frame-pointer)
endif()

set(PROJECTGAUNTLET_HOST_SOURCES
  src/host/main.cpp
  src/host/bezel.cpp
  src/host/menu.cpp
  src/host/audio_remaster.cpp
  src/host/cdda_player.cpp
  src/host/subtitles.cpp
  src/host/touch_pad.cpp)
if(ANDROID)
  add_library(projectgauntlet SHARED ${PROJECTGAUNTLET_HOST_SOURCES})
  set_target_properties(projectgauntlet PROPERTIES OUTPUT_NAME "main")
  target_link_libraries(projectgauntlet PRIVATE log android)
else()
  add_executable(projectgauntlet ${PROJECTGAUNTLET_HOST_SOURCES})
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "NintendoSwitch" AND FH_SWITCH_VULKAN)
  if(NOT FH_TURBO_VULKAN_DIR OR NOT EXISTS "${FH_TURBO_VULKAN_DIR}/lib/libvulkan.a")
    message(FATAL_ERROR "FH_SWITCH_VULKAN=ON requires FH_TURBO_VULKAN_DIR containing lib/libvulkan.a")
  endif()
  target_sources(projectgauntlet PRIVATE
    src/host/switch_vk.cpp
    "${FH_TURBO_VULKAN_DIR}/stubs/switch_elf_stubs.c")
  set_source_files_properties(src/host/switch_vk.cpp PROPERTIES COMPILE_OPTIONS "-Wno-missing-field-initializers")
  target_compile_definitions(projectgauntlet PRIVATE FH_SWITCH_VULKAN=1 VK_USE_PLATFORM_VI_NN=1)
  if(FH_VULKAN_HEADERS_DIR)
    target_include_directories(projectgauntlet PRIVATE "${FH_VULKAN_HEADERS_DIR}")
  endif()
  # Turbo Switch Vulkan MUST precede switch-sdl2 (which pulls in devkitPro's older libEGL.a)
  # so every Mesa 26.2.3 NVK symbol resolves from libvulkan.a first.
  target_link_options(projectgauntlet PRIVATE -Wl,--gc-sections -Wl,--allow-multiple-definition)
  target_link_libraries(projectgauntlet PRIVATE
    -Wl,--start-group
    "${FH_TURBO_VULKAN_DIR}/lib/libvulkan.a"
    expat zstd z nx stdc++ m
    -Wl,--end-group)
endif()
target_link_libraries(projectgauntlet PRIVATE ${FH_SDL_TARGET} fhnative fhdisc fhvideo fhimage fhtexpack)
target_compile_options(projectgauntlet PRIVATE -Wall -Wextra)
target_compile_definitions(projectgauntlet PRIVATE FH_VERSION="${PROJECT_VERSION}"
                                                   FH_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets")

# Optional FLAC / Ogg Vorbis decoders for CD-DA replacement tracks (WAV is always built-in).
if(NOT ANDROID)
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    pkg_check_modules(FH_FLAC QUIET IMPORTED_TARGET flac)
    if(FH_FLAC_FOUND)
      target_link_libraries(projectgauntlet PRIVATE PkgConfig::FH_FLAC)
      target_compile_definitions(projectgauntlet PRIVATE FH_HAVE_FLAC=1)
    endif()
    pkg_check_modules(FH_VORBISFILE QUIET IMPORTED_TARGET vorbisfile)
    if(FH_VORBISFILE_FOUND)
      target_link_libraries(projectgauntlet PRIVATE PkgConfig::FH_VORBISFILE)
      target_compile_definitions(projectgauntlet PRIVATE FH_HAVE_VORBIS=1)
    endif()
  endif()
endif()
if(FH_GPU)
  target_link_libraries(projectgauntlet PRIVATE fhgpu)
  target_compile_definitions(projectgauntlet PRIVATE FH_HAVE_GPU=1)
endif()
if(FH_SDL2)
  target_compile_definitions(projectgauntlet PRIVATE RG_SDL2=1)
  if(NOT CMAKE_SYSTEM_NAME STREQUAL "NintendoSwitch")
    target_link_libraries(projectgauntlet PRIVATE ${CMAKE_DL_LIBS})
  endif()
endif()
option(FH_PACKAGE "Packaged build: settings, states and disc/ in the user's data folder (or next to the executable with portable.txt)" OFF)
if(FH_PACKAGE)
  target_compile_definitions(projectgauntlet PRIVATE FH_PACKAGE=1)
endif()
option(FH_STATIC_CXX "Link libstdc++/libgcc statically (handheld builds made on an old glibc)" OFF)
if(FH_STATIC_CXX)
  target_link_options(projectgauntlet PRIVATE -static-libstdc++ -static-libgcc)
endif()
if(MINGW)
  target_link_options(projectgauntlet PRIVATE -static -static-libgcc -static-libstdc++)
endif()

# Ship the bezel next to the executable (on Android it lives in APK assets/bezel/).
if(NOT ANDROID)
  add_custom_command(TARGET projectgauntlet POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets/bezel $<TARGET_FILE_DIR:projectgauntlet>/assets/bezel)
endif()

if(NOT CMAKE_SYSTEM_NAME STREQUAL "NintendoSwitch" AND NOT ANDROID)
  add_executable(disc_info tests/disc_info.c)
  target_link_libraries(disc_info PRIVATE fhdisc)

  # What the bezel reads from work RAM, for fhrun RAM dumps (tests/spell_cast_test.py).
  add_executable(fhtelemetry tools/fhtelemetry.cpp)
  target_include_directories(fhtelemetry PRIVATE src/host)
endif()

enable_testing()
add_test(NAME no_disc_message COMMAND projectgauntlet)
set_tests_properties(no_disc_message PROPERTIES PASS_REGULAR_EXPRESSION "disc not found" WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
add_test(NAME bezel_preview COMMAND projectgauntlet --bezel-preview ${CMAKE_BINARY_DIR}/bezel_preview.bmp)
set_tests_properties(bezel_preview PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy")
if(FH_GPU AND NOT ANDROID)
  add_test(NAME reframe_gpu_demo COMMAND fhgpu --demo-scene --scale 2 --out ${CMAKE_BINARY_DIR}/reframe_demo)
  set_tests_properties(reframe_gpu_demo PROPERTIES PASS_REGULAR_EXPRESSION "bit-exact check: 0 diffs" SKIP_RETURN_CODE 77)
endif()
# With FH_TEST_DISC=/path/to/disc.cue the real disc is checked too.
if(DEFINED ENV{FH_TEST_DISC})
  add_test(NAME disc_check COMMAND projectgauntlet --check "$ENV{FH_TEST_DISC}")
  set_tests_properties(disc_check PROPERTIES PASS_REGULAR_EXPRESSION "crc32 381d7ece")
  # The game boots and reaches the title under the interpreter (phase 2).
  add_test(NAME boot_title COMMAND fhrun "$ENV{FH_TEST_DISC}" --frames 900 --press 300-310:start --out ${CMAKE_BINARY_DIR})
  set_tests_properties(boot_title PROPERTIES FAIL_REGULAR_EXPRESSION "illegal opcode|soft reset")
  # The whole window path: machine + bezel, headless.
  add_test(NAME app_headless COMMAND projectgauntlet "$ENV{FH_TEST_DISC}" --frames 300 --screenshot ${CMAKE_BINARY_DIR}/app_headless.bmp)
  set_tests_properties(app_headless PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy")
  # Spells on the real game: stages 8 and 12 started by the debug start, C casts, the game takes
  # the selected spell's MP and the bezel telemetry reports the cast (about 30 s).
  find_package(Python3 COMPONENTS Interpreter)
  if(Python3_FOUND)
    add_test(NAME spell_cast COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/spell_cast_test.py
             $<TARGET_FILE:fhrun> $<TARGET_FILE:fhtelemetry> "$ENV{FH_TEST_DISC}" ${CMAKE_BINARY_DIR}/spell_cast)
    set_tests_properties(spell_cast PROPERTIES PASS_REGULAR_EXPRESSION "PASS" TIMEOUT 600)
  endif()
  if(FH_GPU)
    # GPU renderer (phase 6): at 1x the GPU picture and VDP1 framebuffers equal the software
    # renderer's through the intro movie; at 4x the framebuffers equal the CPU replay of the
    # video log. Skipped (77) on machines without a Vulkan device.
    add_test(NAME gpu_check_1x COMMAND fhgpu "$ENV{FH_TEST_DISC}" --frames 1500 --check --check-every 5 --out ${CMAKE_BINARY_DIR})
    set_tests_properties(gpu_check_1x PROPERTIES PASS_REGULAR_EXPRESSION " 0 with differences" SKIP_RETURN_CODE 77)
    add_test(NAME gpu_check_4x COMMAND fhgpu "$ENV{FH_TEST_DISC}" --scale 4 --no-fmv-smooth --frames 1500 --check --check-every 25 --out ${CMAKE_BINARY_DIR})
    set_tests_properties(gpu_check_4x PROPERTIES PASS_REGULAR_EXPRESSION " 0 with differences" SKIP_RETURN_CODE 77)
  endif()
  if(FH_DISC)
    # Every recompiled block checked against the interpreter up to the title (phase 3).
    add_test(NAME native_verify COMMAND fhrun "$ENV{FH_TEST_DISC}" --frames 2700 --press 2300-2310:start --verify --out ${CMAKE_BINARY_DIR})
    set_tests_properties(native_verify PROPERTIES PASS_REGULAR_EXPRESSION "divergent 0")
    # Phase 7: a gameplay stretch (New Game, Tokyo Tower, walking into the next room) with
    # the stage overlay OL01 running native; about 7 minutes, label "long".
    add_test(NAME gameplay_verify COMMAND fhrun "$ENV{FH_TEST_DISC}" --frames 9001
             --inputs ${CMAKE_CURRENT_SOURCE_DIR}/tests/gameplay_inputs.txt --verify --out ${CMAKE_BINARY_DIR})
    set_tests_properties(gameplay_verify PROPERTIES LABELS long TIMEOUT 1800
                         PASS_REGULAR_EXPRESSION "[1-9][0-9]* in overlays; verified [0-9]+, unverifiable \\(MMIO\\) [0-9]+, divergent 0")
  endif()
  # With FH_TEST_BIOS=/path/to/saturn_bios.bin as well: the original BIOS boots the disc
  # (the game's own code then runs, so native blocks are taken), and under it every
  # recompiled block still matches the interpreter.
  if(DEFINED ENV{FH_TEST_BIOS} AND FH_DISC)
    add_test(NAME bios_boot COMMAND fhrun "$ENV{FH_TEST_DISC}" --bios "$ENV{FH_TEST_BIOS}" --frames 1500 --native --out ${CMAKE_BINARY_DIR})
    set_tests_properties(bios_boot PROPERTIES PASS_REGULAR_EXPRESSION "native: [1-9][0-9]* blocks" FAIL_REGULAR_EXPRESSION "illegal opcode")
    add_test(NAME bios_native_verify COMMAND fhrun "$ENV{FH_TEST_DISC}" --bios "$ENV{FH_TEST_BIOS}" --frames 1500 --verify --out ${CMAKE_BINARY_DIR})
    set_tests_properties(bios_native_verify PROPERTIES PASS_REGULAR_EXPRESSION "divergent 0")
    # the phase 7 gameplay stretch under the original BIOS (the slave SH-2 runs native too)
    add_test(NAME bios_gameplay_verify COMMAND fhrun "$ENV{FH_TEST_DISC}" --bios "$ENV{FH_TEST_BIOS}" --frames 9701
             --input-offset 700 --inputs ${CMAKE_CURRENT_SOURCE_DIR}/tests/gameplay_inputs.txt --verify --out ${CMAKE_BINARY_DIR})
    set_tests_properties(bios_gameplay_verify PROPERTIES LABELS long TIMEOUT 1800
                         PASS_REGULAR_EXPRESSION "slave 100.00% of its instructions.*[1-9][0-9]* in overlays; verified [0-9]+, unverifiable \\(MMIO\\) [0-9]+, divergent 0")
  endif()
endif()
