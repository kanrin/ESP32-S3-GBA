set(core core)
set(retro_common ${core}/libretro/libretro-common)

set(gpsp_sources
        ${core}/bios_data.S ${core}/cpu.cc ${core}/video.cc
        ${core}/main.c ${core}/gba_memory.c ${core}/savestate.c
        ${core}/input.c ${core}/sound.c ${core}/cheats.c ${core}/serial.c
        ${core}/gbp.c ${core}/rfu.c ${core}/serial_proto.c ${core}/gba_cc_lut.c
        ${core}/libretro/libretro.c
        ${retro_common}/compat/compat_posix_string.c ${retro_common}/compat/compat_strl.c
        ${retro_common}/compat/fopen_utf8.c ${retro_common}/encodings/encoding_utf.c
        ${retro_common}/file/file_path.c ${retro_common}/file/file_path_io.c
        ${retro_common}/streams/file_stream.c ${retro_common}/string/stdstring.c
        ${retro_common}/time/rtime.c ${retro_common}/vfs/vfs_implementation.c
)

if(COMMAND idf_component_register)
    idf_component_register(
        SRCS ${gpsp_sources}
        INCLUDE_DIRS ${retro_common}/include
        PRIV_INCLUDE_DIRS ${core} ${core}/libretro
        PRIV_REQUIRES esp_common heap
    )
else()
    add_library(gpsp STATIC ${gpsp_sources})
    target_include_directories(gpsp PUBLIC ${retro_common}/include PRIVATE ${core} ${core}/libretro)
    set(COMPONENT_LIB gpsp)
endif()

target_compile_definitions(${COMPONENT_LIB} PRIVATE
    HAVE_STRINGS_H HAVE_STDINT_H HAVE_INTTYPES_H __LIBRETRO__ INLINE=inline ROM_BUFFER_SIZE=4
)
target_compile_options(${COMPONENT_LIB} PRIVATE
    $<$<COMPILE_LANGUAGE:C,CXX>:-O3;-fno-strict-aliasing>
    $<$<COMPILE_LANGUAGE:ASM>:-Wa,-I${CMAKE_CURRENT_SOURCE_DIR}/${core}>
)
set_property(SOURCE ${core}/bios_data.S APPEND PROPERTY OBJECT_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/${core}/bios/open_gba_bios.bin")
