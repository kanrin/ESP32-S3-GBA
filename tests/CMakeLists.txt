cmake_minimum_required(VERSION 3.16)
project(gba_smoke LANGUAGES C CXX ASM)

enable_testing()
add_subdirectory(../components/gpsp ${CMAKE_CURRENT_BINARY_DIR}/gpsp)
add_executable(gba_smoke gba_smoke.c ../src/save_file.c)
target_link_libraries(gba_smoke PRIVATE gpsp)
target_compile_definitions(gba_smoke PRIVATE GBA_TEST_SD_ROOT="${CMAKE_CURRENT_BINARY_DIR}/sdcard")
add_test(NAME gba_smoke COMMAND gba_smoke)

add_executable(gb_smoke gb_smoke.c ../src/save_file.c)
target_link_libraries(gb_smoke PRIVATE gpsp)
target_compile_definitions(gb_smoke PRIVATE GB_TEST_SD_ROOT="${CMAKE_CURRENT_BINARY_DIR}/gb-sdcard")
add_test(NAME gb_smoke COMMAND gb_smoke)
