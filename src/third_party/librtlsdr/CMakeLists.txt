# librtlsdr (GPL-2.0-or-later), see README.SDR4ATV
add_library(rtlsdr_bundled STATIC
    src/librtlsdr.c src/tuner_e4k.c src/tuner_fc0012.c src/tuner_fc0013.c
    src/tuner_fc2580.c src/tuner_r82xx.c)
target_include_directories(rtlsdr_bundled PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_include_directories(rtlsdr_bundled PRIVATE ${LIBUSB_INCLUDE_DIR})
target_compile_definitions(rtlsdr_bundled PUBLIC rtlsdr_STATIC)
if(NOT WIN32)
    target_compile_definitions(rtlsdr_bundled PRIVATE DETACH_KERNEL_DRIVER)
endif()
target_link_libraries(rtlsdr_bundled PUBLIC ${LIBUSB_LIBRARY})
if(MSVC)
    target_compile_options(rtlsdr_bundled PRIVATE /w)
else()
    target_compile_options(rtlsdr_bundled PRIVATE -w)
endif()
set_target_properties(rtlsdr_bundled PROPERTIES POSITION_INDEPENDENT_CODE ON)
