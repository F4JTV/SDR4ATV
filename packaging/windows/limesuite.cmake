# LimeSuite.dll for the Windows package, run by build_windows.bat in the
# command prompt of Visual Studio:
#
#   cmake -DOUT=<folder> [-DDLL=<LimeSuite.dll>] -P packaging/windows/limesuite.cmake
#
# DLL: a LimeSuite.dll that exists already, copied as it is. Without it, that of
# the LimeSuite 23.11 sources, compiled here: it drives the LimeSDR Mini and Mini
# 2.0. The LimeSDR-USB also needs the FX3 SDK of Cypress (now Infineon), which is
# not free software; LimeSuite is built with it when it is installed
# (FX3_INSTALL_PATH).
#
# LimeSuite: Lime Microsystems, Apache-2.0. The DLL contains the FTD3XX library of
# FTDI, which comes with the sources, and the CyAPI library of the SDK.
cmake_minimum_required(VERSION 3.21)

set(VERSION 23.11.0)
set(SHA256 fd8a448b92bc5ee4012f0ba58785f3c7e0a4d342b24e26275318802dfe00eb33)

get_filename_component(OUT "${OUT}" ABSOLUTE)
file(MAKE_DIRECTORY "${OUT}")
set(RESULT "${OUT}/LimeSuite.dll")

if(DLL)
    file(TO_CMAKE_PATH "${DLL}" DLL)
    if(NOT EXISTS "${DLL}")
        message(FATAL_ERROR "${DLL} does not exist")
    endif()
    file(COPY_FILE "${DLL}" "${RESULT}")
    message(STATUS "LimeSuite: ${DLL}")
    return()
endif()

# What was built before, unless the SDK was installed or removed since
if(DEFINED ENV{FX3_INSTALL_PATH} AND EXISTS "$ENV{FX3_INSTALL_PATH}")
    set(BUILT "${VERSION} with the FX3 SDK")
else()
    set(BUILT "${VERSION}")
endif()
if(EXISTS "${RESULT}" AND EXISTS "${OUT}/built.txt")
    file(READ "${OUT}/built.txt" BEFORE)
    if(BEFORE STREQUAL BUILT)
        message(STATUS "LimeSuite ${BUILT}: already built")
        return()
    endif()
endif()

set(ARCHIVE "${OUT}/LimeSuite-${VERSION}.tar.gz")
file(DOWNLOAD "https://github.com/myriadrf/LimeSuite/archive/refs/tags/v${VERSION}.tar.gz" "${ARCHIVE}"
    EXPECTED_HASH SHA256=${SHA256} STATUS state)
list(GET state 0 code)
if(code)
    message(FATAL_ERROR "LimeSuite could not be downloaded: ${state}")
endif()
file(REMOVE_RECURSE "${OUT}/LimeSuite-${VERSION}" "${OUT}/build")
file(ARCHIVE_EXTRACT INPUT "${ARCHIVE}" DESTINATION "${OUT}")

execute_process(COMMAND "${CMAKE_COMMAND}" -S "${OUT}/LimeSuite-${VERSION}" -B "${OUT}/build" -G Ninja
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DBUILD_SHARED_LIBS=ON -DLIME_SUITE_EXTVER=sdr4atv
    -DENABLE_GUI=OFF -DENABLE_DESKTOP=OFF -DENABLE_LIME_UTIL=OFF -DENABLE_QUICKTEST=OFF -DENABLE_EXAMPLES=OFF
    -DENABLE_SOAPY_LMS7=OFF -DENABLE_OCTAVE=OFF -DENABLE_LIMERFE=OFF -DENABLE_HEADERS=OFF -DENABLE_PCIE_XILLYBUS=OFF
    -DENABLE_SPI=OFF -DENABLE_EVB7COM=OFF -DENABLE_REMOTE=OFF ${EXTRA}
    RESULT_VARIABLE code)
if(NOT code)
    execute_process(COMMAND "${CMAKE_COMMAND}" --build "${OUT}/build" --target LimeSuite --parallel RESULT_VARIABLE code)
endif()
if(code)
    message(FATAL_ERROR "LimeSuite could not be built")
endif()
file(GLOB_RECURSE made "${OUT}/build/*LimeSuite.dll")
if(NOT made)
    message(FATAL_ERROR "LimeSuite.dll was not made")
endif()
list(GET made 0 made)
file(COPY_FILE "${made}" "${RESULT}")
file(WRITE "${OUT}/built.txt" "${BUILT}")
file(REMOVE_RECURSE "${OUT}/LimeSuite-${VERSION}" "${OUT}/build")
file(REMOVE "${ARCHIVE}")
message(STATUS "LimeSuite ${BUILT}")
