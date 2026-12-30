# libairspy (BSD-3-Clause and MIT), see README.SDR4ATV
add_library(airspy_bundled STATIC src/airspy.c src/iqconverter_float.c src/iqconverter_int16.c)
target_include_directories(airspy_bundled PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_include_directories(airspy_bundled PRIVATE ${LIBUSB_INCLUDE_DIR})
target_compile_definitions(airspy_bundled PUBLIC AIRSPY_STATIC)
# libhydrasdr has functions of the same names
foreach(type float int16)
    foreach(name create free reset process)
        target_compile_definitions(airspy_bundled PRIVATE
            iqconverter_${type}_${name}=airspy_iqconverter_${type}_${name})
    endforeach()
endforeach()
target_link_libraries(airspy_bundled PUBLIC ${LIBUSB_LIBRARY} ${SDR4ATV_PTHREADS})
if(MSVC)
    # struct timeval, which WIN32_LEAN_AND_MEAN leaves out of windows.h
    target_compile_options(airspy_bundled PRIVATE /FIwinsock2.h /w)
else()
    target_compile_options(airspy_bundled PRIVATE -w -O3)
endif()
set_target_properties(airspy_bundled PROPERTIES POSITION_INDEPENDENT_CODE ON)
