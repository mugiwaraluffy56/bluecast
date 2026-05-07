cmake_minimum_required(VERSION 3.18)
project(bluecast VERSION 0.1.0 LANGUAGES C OBJC)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ── Options ───────────────────────────────────────────────────────────────────
option(BC_ENABLE_PIPEWIRE  "PipeWire audio backend (Linux)"   ON)
option(BC_ENABLE_ALSA      "ALSA audio backend (Linux)"       ON)
option(BC_ENABLE_DAEMON    "Build bluecasted daemon"          ON)
option(BC_ENABLE_BENCH     "Build benchmarks"                 ON)
option(BC_ENABLE_FUZZ      "Build libFuzzer targets"          OFF)
option(BC_SANITIZE_ADDR    "AddressSanitizer"                 OFF)
option(BC_SANITIZE_THREAD  "ThreadSanitizer (mutually exclusive with ADDR)" OFF)

# ── Compiler flags ────────────────────────────────────────────────────────────
add_compile_options(
    -Wall -Wextra -Wshadow -Wformat=2 -Wconversion
    -fstack-protector-strong
)
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_compile_options(-g3 -O0)
elseif(CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
    add_compile_options(-g -O2)
elseif(CMAKE_BUILD_TYPE STREQUAL "Release")
    add_compile_options(-O3)
    add_compile_definitions(NDEBUG)
endif()
if(BC_SANITIZE_ADDR)
    add_compile_options(-fsanitize=address,undefined)
    add_link_options(-fsanitize=address,undefined)
endif()
if(BC_SANITIZE_THREAD)
    add_compile_options(-fsanitize=thread)
    add_link_options(-fsanitize=thread)
endif()

# ── Platform detection ────────────────────────────────────────────────────────
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(BC_LINUX TRUE)
    add_compile_definitions(BC_PLATFORM_LINUX)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(BC_DARWIN TRUE)
    add_compile_definitions(BC_PLATFORM_DARWIN)
else()
    message(FATAL_ERROR "Unsupported platform: ${CMAKE_SYSTEM_NAME}")
endif()

# ── Packages ──────────────────────────────────────────────────────────────────
find_package(PkgConfig REQUIRED)

if(BC_LINUX)
    pkg_check_modules(DBUS     REQUIRED       dbus-1)
    pkg_check_modules(LIBSBC   QUIET          sbc)
    pkg_check_modules(LIBBLUETOOTH QUIET      bluez)
    if(BC_ENABLE_ALSA)
        pkg_check_modules(ALSA REQUIRED alsa)
    endif()
    if(BC_ENABLE_PIPEWIRE)
        pkg_check_modules(PIPEWIRE QUIET libpipewire-0.3)
        pkg_check_modules(SPA      QUIET libspa-0.2)
    endif()
endif()

find_library(MATH_LIB m)

# ── Include dirs ──────────────────────────────────────────────────────────────
include_directories(include)

# ─────────────────────────────────────────────────────────────────────────────
# Sub-library: lib
# ─────────────────────────────────────────────────────────────────────────────
add_library(bc_lib STATIC
    lib/ds/ring.c
    lib/ds/list.c
    lib/ds/hash.c
    lib/log/log.c
    lib/mem/pool.c
    lib/thread/thread.c
    lib/timer/timer.c
)
target_include_directories(bc_lib PUBLIC include)
target_link_libraries(bc_lib pthread ${MATH_LIB})

# ─────────────────────────────────────────────────────────────────────────────
# Sub-library: bt
# ─────────────────────────────────────────────────────────────────────────────
set(BT_SOURCES
    bt/core/conn.c
    bt/core/device.c
    bt/core/err.c
    bt/core/adapter.c
    bt/core/scan.c
    bt/gap/gap.c
    bt/transport/l2cap.c
    bt/profiles/a2dp/a2dp.c
    bt/profiles/avrcp/avrcp.c
    bt/profiles/hfp/hfp.c
)

if(BC_LINUX)
    list(APPEND BT_SOURCES
        arch/linux/bt/bluez.c
        arch/linux/io/epoll.c
    )
elseif(BC_DARWIN)
    list(APPEND BT_SOURCES
        arch/darwin/bt/corebluetooth.m
    )
endif()

add_library(bc_bt STATIC ${BT_SOURCES})
target_include_directories(bc_bt PUBLIC include)
target_link_libraries(bc_bt bc_lib)

if(BC_LINUX)
    target_compile_options(bc_bt PRIVATE ${DBUS_CFLAGS_OTHER})
    target_include_directories(bc_bt PRIVATE ${DBUS_INCLUDE_DIRS})
    target_link_libraries(bc_bt ${DBUS_LIBRARIES})
    if(LIBBLUETOOTH_FOUND)
        target_link_libraries(bc_bt ${LIBBLUETOOTH_LIBRARIES})
    endif()
elseif(BC_DARWIN)
    target_link_libraries(bc_bt
        "-framework IOBluetooth"
        "-framework Foundation"
    )
endif()

# ─────────────────────────────────────────────────────────────────────────────
# Sub-library: audio
# ─────────────────────────────────────────────────────────────────────────────
set(AUDIO_SOURCES
    audio/core/format.c
    audio/pipeline/pipeline.c
    audio/codec/sbc/sbc.c
    audio/resampler/resampler.c
    audio/mixer/mixer.c
    audio/effects/eq.c
)

if(BC_LINUX)
    if(BC_ENABLE_ALSA AND ALSA_FOUND)
        list(APPEND AUDIO_SOURCES arch/linux/audio/alsa.c)
    endif()
    if(BC_ENABLE_PIPEWIRE AND PIPEWIRE_FOUND)
        list(APPEND AUDIO_SOURCES arch/linux/audio/pipewire.c)
    endif()
elseif(BC_DARWIN)
    list(APPEND AUDIO_SOURCES arch/darwin/audio/coreaudio.c)
endif()

add_library(bc_audio STATIC ${AUDIO_SOURCES})
target_include_directories(bc_audio PUBLIC include PRIVATE audio/pipeline)
target_link_libraries(bc_audio bc_lib ${MATH_LIB})

if(BC_LINUX AND LIBSBC_FOUND)
    target_compile_definitions(bc_audio PRIVATE HAVE_LIBSBC)
    target_include_directories(bc_audio PRIVATE ${LIBSBC_INCLUDE_DIRS})
    target_link_libraries(bc_audio ${LIBSBC_LIBRARIES})
endif()
if(BC_LINUX AND BC_ENABLE_ALSA AND ALSA_FOUND)
    target_link_libraries(bc_audio ${ALSA_LIBRARIES})
endif()
if(BC_LINUX AND BC_ENABLE_PIPEWIRE AND PIPEWIRE_FOUND)
    target_compile_definitions(bc_audio PRIVATE HAVE_PIPEWIRE)
    target_link_libraries(bc_audio ${PIPEWIRE_LIBRARIES})
endif()
if(BC_DARWIN)
    target_link_libraries(bc_audio
        "-framework AudioUnit"
        "-framework AudioToolbox"
        "-framework CoreAudio"
    )
endif()

# ─────────────────────────────────────────────────────────────────────────────
# Sub-library: net
# ─────────────────────────────────────────────────────────────────────────────
add_library(bc_net STATIC net/rtp/rtp.c)
target_include_directories(bc_net PUBLIC include)
target_link_libraries(bc_net bc_lib)

# ─────────────────────────────────────────────────────────────────────────────
# Sub-library: ipc
# ─────────────────────────────────────────────────────────────────────────────
add_library(bc_ipc STATIC ipc/socket/unix_socket.c)
target_include_directories(bc_ipc PUBLIC include)
target_link_libraries(bc_ipc bc_lib)

# ─────────────────────────────────────────────────────────────────────────────
# Sub-library: config
# ─────────────────────────────────────────────────────────────────────────────
add_library(bc_config STATIC config/config.c)
target_include_directories(bc_config PUBLIC include)
target_link_libraries(bc_config bc_lib)

# ─────────────────────────────────────────────────────────────────────────────
# Umbrella: bluecast (links all sub-libs)
# ─────────────────────────────────────────────────────────────────────────────
add_library(bluecast STATIC
    bt/core/err.c
    bt/core/bluecast.c
)
target_link_libraries(bluecast
    bc_bt bc_audio bc_net bc_ipc bc_config bc_lib
)

# ─────────────────────────────────────────────────────────────────────────────
# Executables
# ─────────────────────────────────────────────────────────────────────────────
add_executable(bcctl cli/bcctl/main.c)
target_link_libraries(bcctl bluecast)

add_executable(bcscan cli/bcscan/main.c)
target_link_libraries(bcscan bluecast)

if(BC_ENABLE_DAEMON)
    add_executable(bluecasted daemon/main.c)
    target_link_libraries(bluecasted bluecast)
endif()

# ─────────────────────────────────────────────────────────────────────────────
# Tests
# ─────────────────────────────────────────────────────────────────────────────
enable_testing()

file(GLOB UNIT_TESTS tests/unit/test_*.c)
foreach(test_src ${UNIT_TESTS})
    get_filename_component(test_name ${test_src} NAME_WE)
    add_executable(${test_name} ${test_src})
    target_include_directories(${test_name} PRIVATE third_party/minunit)
    target_link_libraries(${test_name} bluecast)
    add_test(NAME ${test_name} COMMAND ${test_name})
endforeach()

file(GLOB INTEGRATION_TESTS tests/integration/test_*.c)
foreach(test_src ${INTEGRATION_TESTS})
    get_filename_component(test_name ${test_src} NAME_WE)
    add_executable(${test_name} ${test_src})
    target_link_libraries(${test_name} bluecast)
    add_test(NAME ${test_name} COMMAND ${test_name})
    set_tests_properties(${test_name} PROPERTIES LABELS "integration")
endforeach()

if(BC_ENABLE_FUZZ)
    add_executable(fuzz_codec tests/fuzz/fuzz_codec.c)
    target_compile_options(fuzz_codec PRIVATE -fsanitize=fuzzer)
    target_link_libraries(fuzz_codec bluecast -fsanitize=fuzzer)
endif()

# ─────────────────────────────────────────────────────────────────────────────
# Benchmarks
# ─────────────────────────────────────────────────────────────────────────────
if(BC_ENABLE_BENCH)
    foreach(bench bench_codec bench_ring)
        add_executable(${bench} bench/${bench}.c)
        target_link_libraries(${bench} bluecast ${MATH_LIB})
    endforeach()
endif()

# ─────────────────────────────────────────────────────────────────────────────
# Install
# ─────────────────────────────────────────────────────────────────────────────
install(TARGETS bcctl bcscan DESTINATION bin)
if(BC_ENABLE_DAEMON)
    install(TARGETS bluecasted DESTINATION sbin)
endif()
install(DIRECTORY include/bluecast DESTINATION include)

# ─────────────────────────────────────────────────────────────────────────────
# Summary
# ─────────────────────────────────────────────────────────────────────────────
message(STATUS "")
message(STATUS "bluecast ${PROJECT_VERSION}  (${CMAKE_BUILD_TYPE})")
message(STATUS "  Platform   : ${CMAKE_SYSTEM_NAME}")
if(BC_LINUX)
    message(STATUS "  ALSA       : ${ALSA_FOUND}")
    message(STATUS "  PipeWire   : ${PIPEWIRE_FOUND}")
    message(STATUS "  libsbc     : ${LIBSBC_FOUND}")
    message(STATUS "  libbluez   : ${LIBBLUETOOTH_FOUND}")
endif()
message(STATUS "  Daemon     : ${BC_ENABLE_DAEMON}")
message(STATUS "  Bench      : ${BC_ENABLE_BENCH}")
message(STATUS "  Fuzz       : ${BC_ENABLE_FUZZ}")
message(STATUS "  ASAN       : ${BC_SANITIZE_ADDR}")
message(STATUS "  TSAN       : ${BC_SANITIZE_THREAD}")
message(STATUS "")
