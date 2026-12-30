# libhydrasdr (MIT and BSD-3-Clause), see README.SDR4ATV. No C_STANDARD: with
# /std:c11 it would look for atomics that Visual Studio does not offer by default.
file(GLOB HYDRASDR_SOURCES CONFIGURE_DEPENDS src/*.c)
add_library(hydrasdr_bundled STATIC ${HYDRASDR_SOURCES})
target_include_directories(hydrasdr_bundled PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_include_directories(hydrasdr_bundled PRIVATE ${LIBUSB_INCLUDE_DIR})
target_compile_definitions(hydrasdr_bundled PUBLIC HYDRASDR_STATIC)
target_link_libraries(hydrasdr_bundled PUBLIC ${LIBUSB_LIBRARY} ${SDR4ATV_PTHREADS})
if(MSVC)
    # struct timeval, which WIN32_LEAN_AND_MEAN leaves out of windows.h
    target_compile_options(hydrasdr_bundled PRIVATE /FIwinsock2.h /w /fp:fast)
else()
    # the options of the original for its filters
    target_compile_options(hydrasdr_bundled PRIVATE -w -O3 -funroll-loops
        -fno-math-errno -fno-trapping-math -fno-signed-zeros)
endif()
set_target_properties(hydrasdr_bundled PROPERTIES POSITION_INDEPENDENT_CODE ON)
