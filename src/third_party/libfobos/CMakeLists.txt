# libfobos (LGPL-2.1), see README.SDR4ATV
add_library(fobos_bundled STATIC src/fobos.c)
target_include_directories(fobos_bundled PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_include_directories(fobos_bundled PRIVATE ${LIBUSB_INCLUDE_DIR})
target_compile_definitions(fobos_bundled PUBLIC FOBOS_STATIC)
target_link_libraries(fobos_bundled PUBLIC ${LIBUSB_LIBRARY})
if(MSVC)
    # struct timeval, which WIN32_LEAN_AND_MEAN leaves out of windows.h
    target_compile_options(fobos_bundled PRIVATE /FIwinsock2.h /w)
else()
    target_link_libraries(fobos_bundled PUBLIC m)
    target_compile_options(fobos_bundled PRIVATE -w -O3)
endif()
set_target_properties(fobos_bundled PROPERTIES POSITION_INDEPENDENT_CODE ON C_STANDARD 99)
