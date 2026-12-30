# Television receivers: SatDemodulator (DVB-S, S2) and TerrestrialDemodulator
# (DVB-T, T2) on top of the receivers of OnAir (src/third_party/onair,
# GPL-3.0-or-later with attribution terms); AnalogueDemodulator (FM and AM, PAL).
#
# Included by the main CMakeLists.txt or, with Visual Studio, configured on its
# own with clang-cl: see the main CMakeLists.txt.
cmake_minimum_required(VERSION 3.20)
project(sdr4atv_demod LANGUAGES CXX)

find_package(Threads REQUIRED)
set(ONAIR ${CMAKE_CURRENT_SOURCE_DIR}/../third_party/onair)
file(GLOB_RECURSE ONAIR_SOURCES CONFIGURE_DEPENDS ${ONAIR}/core/src/*.cpp)

add_library(sdr4atv_demod STATIC Demodulator.h Demodulator.cpp SatDemodulator.cpp
    TerrestrialDemodulator.cpp ChannelFinder.h ChannelFinder.cpp
    AnalogueDemodulator.cpp AnalogueDsp.h AnalogueSound.h AnalogueSound.cpp
    PalDecoder.h PalDecoder.cpp ${ONAIR_SOURCES})
target_include_directories(sdr4atv_demod PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE ${ONAIR}/core/include ${ONAIR}/core/src)
target_link_libraries(sdr4atv_demod PUBLIC Threads::Threads)
set_target_properties(sdr4atv_demod PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON POSITION_INDEPENDENT_CODE ON
    AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

if(MSVC)
    target_compile_definitions(sdr4atv_demod PRIVATE _USE_MATH_DEFINES NOMINMAX WIN32_LEAN_AND_MEAN
        _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS)
    target_compile_options(sdr4atv_demod PRIVATE /utf-8 /O2 /w /FI${CMAKE_CURRENT_SOURCE_DIR}/clang_cl.h)
else()
    target_compile_options(sdr4atv_demod PRIVATE -O3 -w)
    if(WIN32)
        target_compile_definitions(sdr4atv_demod PRIVATE _USE_MATH_DEFINES)
    endif()
endif()
