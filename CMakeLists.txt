cmake_minimum_required(VERSION 3.25)
project(IsletsUltrawideFix C CXX ASM_MASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/W4> $<$<COMPILE_LANGUAGE:CXX>:/permissive-> $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS)

enable_testing()

# Core logic shared by the DLL and the tests.
# Steam ships Islets as 32-bit, Epic as 64-bit: the same sources build for either.
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
  set(IUF_HDE third_party/minhook/src/hde/hde64.c)
  set(IUF_STUBS src/proxy/stubs.asm)
else()
  set(IUF_HDE third_party/minhook/src/hde/hde32.c)
  set(IUF_STUBS src/proxy/stubs32.asm)
endif()

add_library(minhook STATIC third_party/minhook/src/buffer.c third_party/minhook/src/hook.c
  third_party/minhook/src/trampoline.c ${IUF_HDE})
set_target_properties(minhook PROPERTIES LINKER_LANGUAGE C)
target_include_directories(minhook PUBLIC third_party/minhook/include)

add_library(islets_core STATIC src/core/pe_image.cpp src/core/yyc_scripts.cpp src/core/diag.cpp
  src/core/builtins.cpp src/core/rvalue.cpp src/core/log.cpp src/core/config.cpp src/core/paths.cpp src/hooks/trace.cpp src/hooks/targets.cpp src/hooks/gate.cpp src/fix/display.cpp src/core/inline_draw.cpp src/core/ini_watch.cpp)
target_include_directories(islets_core PUBLIC src)
target_link_libraries(islets_core PUBLIC minhook)

# The shipped proxy: version.dll
add_library(version SHARED src/dllmain.cpp src/proxy/proxy.cpp ${IUF_STUBS} src/proxy/version.def src/version.rc)
target_include_directories(version PRIVATE src)
target_link_libraries(version PRIVATE islets_core)
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
  set_source_files_properties(${IUF_STUBS} PROPERTIES COMPILE_OPTIONS "/I${CMAKE_SOURCE_DIR}/src/proxy")
else()
  set_source_files_properties(${IUF_STUBS} PROPERTIES COMPILE_OPTIONS "/I${CMAKE_SOURCE_DIR}/src/proxy;/safeseh")
endif()


# Tests: one executable, one CTest entry per test file (filter by name substring).
set(TEST_SOURCES tests/test_main.cpp tests/test_smoke.cpp tests/test_proxy.cpp tests/test_pe.cpp tests/test_yyc.cpp tests/test_diag.cpp
    tests/test_builtins.cpp tests/test_rvalue.cpp tests/test_log.cpp tests/test_config.cpp tests/test_trace.cpp tests/test_targets.cpp tests/test_worker.cpp tests/test_paths.cpp tests/test_gate.cpp tests/test_display.cpp tests/test_inline_draw.cpp tests/test_ini_watch.cpp)
add_executable(core_tests ${TEST_SOURCES})
foreach(src ${TEST_SOURCES})
  get_filename_component(n ${src} NAME_WE)
  if(NOT n STREQUAL "test_main")
    string(REPLACE "test_" "" filt ${n})
    add_test(NAME ${filt} COMMAND core_tests ${filt})
  endif()
endforeach()
target_link_libraries(core_tests PRIVATE islets_core psapi)
add_dependencies(core_tests version)
