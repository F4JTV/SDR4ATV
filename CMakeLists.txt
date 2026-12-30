cmake_minimum_required(VERSION 3.18)

project(SDR4ATV VERSION 0.9.0 LANGUAGES C CXX)

if(NOT MSVC)
    set(CMAKE_C_STANDARD 17) # GCC 15 takes C23, where the bundled libraries cannot define bool
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

# --- Options ------------------------------------------------------------------
if(WIN32 OR ANDROID)
    set(SDR4ATV_BUNDLED_HACKRF_DEFAULT ON)
else()
    set(SDR4ATV_BUNDLED_HACKRF_DEFAULT OFF)
endif()
option(SDR4ATV_BUNDLED_HACKRF
       "Build the bundled libhackrf (src/third_party/libhackrf) instead of the system one"
       ${SDR4ATV_BUNDLED_HACKRF_DEFAULT})
option(SDR4ATV_QT_CAPTURE
       "Capture the camera and the microphone with Qt Multimedia instead of FFmpeg devices"
       ${ANDROID})
set(SDR4ATV_DEPS_DIR "" CACHE PATH
    "Folder with prebuilt FFmpeg, libusb and FFTW (include/ and lib/): Android, manual builds")

# --- Compiler settings --------------------------------------------------------
if(MSVC)
    add_compile_options(/utf-8 /permissive- /Zc:__cplusplus /bigobj)
    add_compile_definitions(_USE_MATH_DEFINES NOMINMAX WIN32_LEAN_AND_MEAN
        _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS _CRT_DECLARE_NONSTDC_NAMES=1)
    set(SDR4ATV_OPT_FLAGS /O2)
    set(SDR4ATV_NO_WARNINGS /w)
else()
    if(WIN32)
        add_compile_definitions(_USE_MATH_DEFINES)
    endif()
    set(SDR4ATV_OPT_FLAGS -O3)
    set(SDR4ATV_NO_WARNINGS -w)
endif()

# --- Qt -------------------------------------------------------------------------
set(SDR4ATV_QT_COMPONENTS Core Gui Qml Quick QuickControls2 LinguistTools)
if(SDR4ATV_QT_CAPTURE)
    list(APPEND SDR4ATV_QT_COMPONENTS Multimedia)
endif()
find_package(Qt6 6.4 REQUIRED COMPONENTS ${SDR4ATV_QT_COMPONENTS})
if(ANDROID AND Qt6_VERSION VERSION_LESS 6.8)
    message(FATAL_ERROR "The Android build needs Qt 6.8 or later (found ${Qt6_VERSION})")
endif()
find_package(Threads REQUIRED)
if(COMMAND qt_standard_project_setup)
    qt_standard_project_setup()
else()
    set(CMAKE_AUTOMOC ON)
endif()

# --- FFmpeg and FFTW ------------------------------------------------------------
#  Linux:   pkg-config (distribution packages)
#  Windows: vcpkg (vcpkg.json manifest, see build_windows.bat)
#  Android: SDR4ATV_DEPS_DIR (built by packaging/android/build_deps.sh)
add_library(sdr4atv_ffmpeg INTERFACE)
add_library(sdr4atv_fftw INTERFACE)
set(SDR4ATV_HAVE_FFTW OFF)
set(SDR4ATV_FFMPEG_LIBS avformat avcodec avdevice avutil swscale swresample)
if(SDR4ATV_DEPS_DIR)
    target_include_directories(sdr4atv_ffmpeg INTERFACE ${SDR4ATV_DEPS_DIR}/include)
    foreach(lib ${SDR4ATV_FFMPEG_LIBS})
        find_library(SDR4ATV_LIB_${lib} NAMES ${lib}_tvf ${lib} PATHS ${SDR4ATV_DEPS_DIR}/lib
                     NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
        target_link_libraries(sdr4atv_ffmpeg INTERFACE ${SDR4ATV_LIB_${lib}})
    endforeach()
    find_library(SDR4ATV_LIB_fftw3f NAMES fftw3f PATHS ${SDR4ATV_DEPS_DIR}/lib
                 NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
    if(SDR4ATV_LIB_fftw3f)
        target_include_directories(sdr4atv_fftw INTERFACE ${SDR4ATV_DEPS_DIR}/include)
        target_link_libraries(sdr4atv_fftw INTERFACE ${SDR4ATV_LIB_fftw3f})
        set(SDR4ATV_HAVE_FFTW ON)
    endif()
elseif(MSVC)
    # Not find_package(FFMPEG): Windows file names ignore case, so CMake would
    # load Qt's own FindFFmpeg.cmake instead of vcpkg's FindFFMPEG.cmake, and
    # Qt's only returns avcodec, avformat and avutil.
    find_path(SDR4ATV_FFMPEG_INCLUDE_DIR libavdevice/avdevice.h REQUIRED)
    target_include_directories(sdr4atv_ffmpeg INTERFACE ${SDR4ATV_FFMPEG_INCLUDE_DIR})
    foreach(lib ${SDR4ATV_FFMPEG_LIBS})
        find_library(SDR4ATV_LIB_${lib} NAMES ${lib} REQUIRED)
        target_link_libraries(sdr4atv_ffmpeg INTERFACE ${SDR4ATV_LIB_${lib}})
    endforeach()
    find_package(FFTW3f CONFIG QUIET)
    if(TARGET FFTW3::fftw3f)
        target_link_libraries(sdr4atv_fftw INTERFACE FFTW3::fftw3f)
        set(SDR4ATV_HAVE_FFTW ON)
    endif()
else()
    find_package(PkgConfig REQUIRED)
    # FFmpeg 5.1 or later (new channel layout API): Ubuntu 24.04, Debian 12.
    # Ubuntu 22.04 (FFmpeg 4.4): use the AppImage (make_appimage.sh).
    pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET
        libavformat>=59.27 libavcodec>=59.37 libavdevice>=59.7 libavutil>=57.28
        libswscale>=6.7 libswresample>=4.7)
    target_link_libraries(sdr4atv_ffmpeg INTERFACE PkgConfig::FFMPEG)
    pkg_check_modules(FFTW3F IMPORTED_TARGET fftw3f)
    if(FFTW3F_FOUND)
        target_link_libraries(sdr4atv_fftw INTERFACE PkgConfig::FFTW3F)
        set(SDR4ATV_HAVE_FFTW ON)
    endif()
endif()
if(SDR4ATV_HAVE_FFTW)
    message(STATUS "FFT backend: FFTW3 (single precision)")
else()
    message(WARNING "fftw3f not found: using the slower built-in FFT")
endif()

# --- libusb (Pluto, and libhackrf when it is built here) and libhackrf ----------
if(SDR4ATV_DEPS_DIR)
    find_path(LIBUSB_INCLUDE_DIR libusb.h PATHS ${SDR4ATV_DEPS_DIR}/include
              PATH_SUFFIXES libusb-1.0 NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
    find_library(LIBUSB_LIBRARY NAMES usb-1.0 libusb-1.0 PATHS ${SDR4ATV_DEPS_DIR}/lib
                 NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
else()
    find_path(LIBUSB_INCLUDE_DIR libusb.h PATH_SUFFIXES libusb-1.0)
    find_library(LIBUSB_LIBRARY NAMES usb-1.0 libusb-1.0)
    if(NOT LIBUSB_INCLUDE_DIR OR NOT LIBUSB_LIBRARY)
        message(FATAL_ERROR "libusb 1.0 not found (Ubuntu, Debian: libusb-1.0-0-dev, or run ./build.sh --install-deps)")
    endif()
endif()
if(MSVC)
    find_package(PThreads4W REQUIRED) # vcpkg "pthreads"
    set(SDR4ATV_PTHREADS PThreads4W::PThreads4W)
else()
    set(SDR4ATV_PTHREADS Threads::Threads)
endif()
if(SDR4ATV_BUNDLED_HACKRF)
    add_subdirectory(src/third_party/libhackrf)
    set(SDR4ATV_HACKRF hackrf_bundled)
else()
    # system libhackrf, located directly (its .pc file may point to libusb
    # headers that are not installed, and only hackrf.h is needed here)
    find_path(HACKRF_INCLUDE_DIR libhackrf/hackrf.h REQUIRED)
    find_library(HACKRF_LIBRARY NAMES hackrf REQUIRED)
    add_library(sdr4atv_hackrf INTERFACE)
    target_include_directories(sdr4atv_hackrf INTERFACE ${HACKRF_INCLUDE_DIR})
    target_link_libraries(sdr4atv_hackrf INTERFACE ${HACKRF_LIBRARY})
    set(SDR4ATV_HACKRF sdr4atv_hackrf)
endif()

# RTL-SDR (also the Blog V4), Airspy R2 and Mini, HydraSDR RFOne, Fobos SDR, sound output:
# always the bundled ones
add_subdirectory(src/third_party/librtlsdr)
add_subdirectory(src/third_party/libairspy)
add_subdirectory(src/third_party/libhydrasdr)
add_subdirectory(src/third_party/libfobos)
add_subdirectory(src/third_party/miniaudio)

# --- DSP: gr-dtv transmitter blocks + SDR4ATV modulator drivers --------------
add_subdirectory(src/third_party/gr-dtv)
add_subdirectory(src/third_party/hacktv)
# --- Digital television receivers (OnAir) --------------------------------------
if(MSVC AND NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    # They need Clang: clang-cl, an optional component of Visual Studio ("C++
    # Clang Compiler for Windows"), or the LLVM of https://releases.llvm.org
    file(TO_CMAKE_PATH "$ENV{VCINSTALLDIR}" SDR4ATV_VC)
    file(TO_CMAKE_PATH "$ENV{ProgramFiles}" SDR4ATV_PROGRAMS)
    find_program(SDR4ATV_CLANG_CL clang-cl
        HINTS "${SDR4ATV_VC}/Tools/Llvm/x64/bin" "${SDR4ATV_PROGRAMS}/LLVM/bin")
    if(NOT SDR4ATV_CLANG_CL)
        message(FATAL_ERROR "clang-cl not found. Add the component \"C++ Clang Compiler for Windows\" "
            "with the Visual Studio Installer, or install LLVM, then delete this build folder and start again.")
    endif()
    message(STATUS "Receivers compiled with ${SDR4ATV_CLANG_CL}")
    include(ExternalProject)
    set(SDR4ATV_DEMOD_LIB ${CMAKE_BINARY_DIR}/demod/sdr4atv_demod.lib)
    ExternalProject_Add(sdr4atv_demod_build
        SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/demod
        BINARY_DIR ${CMAKE_BINARY_DIR}/demod
        CMAKE_GENERATOR Ninja
        CMAKE_ARGS -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=${SDR4ATV_CLANG_CL}
            -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL
        BUILD_ALWAYS ON
        # -k 0: all the errors at once, as build_windows.bat asks for the rest
        BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> -- -k 0
        INSTALL_COMMAND ""
        BUILD_BYPRODUCTS ${SDR4ATV_DEMOD_LIB})
    add_library(sdr4atv_demod STATIC IMPORTED GLOBAL)
    set_target_properties(sdr4atv_demod PROPERTIES IMPORTED_LOCATION ${SDR4ATV_DEMOD_LIB}
        INTERFACE_INCLUDE_DIRECTORIES ${CMAKE_CURRENT_SOURCE_DIR}/src/demod)
    add_dependencies(sdr4atv_demod sdr4atv_demod_build)
else()
    add_subdirectory(src/demod)
endif()

add_library(sdr4atv_dsp STATIC
    src/modulator/ModulatorConfig.cpp
    src/modulator/T2CellCounts.cpp
    src/modulator/Modulator.cpp
    src/modulator/DvbtModulator.cpp
    src/modulator/SlotPipe.cpp
    src/core/ThreadUtil.cpp
    src/modulator/DvbsModulator.cpp
    src/modulator/Dvbs2Modulator.cpp
    src/modulator/Dvbt2Modulator.cpp
    src/modulator/AnalogModulator.cpp
    src/modulator/TeletextPages.cpp
    src/teletext/TeletextPage.cpp
    src/teletext/TeletextCarousel.cpp
    src/teletext/TeletextDecoder.cpp
    src/teletext/AutomaticPages.cpp
    src/dsp/AnalogDecimator.cpp
    src/dsp/HalfbandInterpolator.cpp
    src/dsp/RrcInterpolator.cpp
    src/dsp/VsbFilter.cpp
)
target_link_libraries(sdr4atv_dsp PUBLIC grdtv_tx hacktv_core Threads::Threads)
target_compile_definitions(sdr4atv_dsp PRIVATE SDR4ATV_VERSION="${PROJECT_VERSION}")
target_compile_options(sdr4atv_dsp PRIVATE ${SDR4ATV_OPT_FLAGS})
set_target_properties(sdr4atv_dsp PROPERTIES AUTOMOC OFF)

# --- Offline modulator (TS file -> IQ file) ----------------------------------
if(NOT ANDROID)
    add_executable(sdr4atv-tsmod tools/tsmod.cpp)
    target_link_libraries(sdr4atv-tsmod PRIVATE sdr4atv_dsp)
    set_target_properties(sdr4atv-tsmod PROPERTIES AUTOMOC OFF)
endif()

# --- Windows: installs the WinUSB driver for the radios (see the file) --------
if(WIN32)
    add_executable(sdr4atv-drivers WIN32 src/tools/windows/sdr4atv-drivers.cpp src/third_party/libwdi/pki.c)
    target_include_directories(sdr4atv-drivers PRIVATE src/third_party/libwdi)
    target_compile_definitions(sdr4atv-drivers PRIVATE UNICODE _UNICODE)
    target_link_libraries(sdr4atv-drivers PRIVATE setupapi newdev advapi32 shell32 shlwapi psapi)
    set_target_properties(sdr4atv-drivers PROPERTIES AUTOMOC OFF)
    if(MSVC)
        set_source_files_properties(src/third_party/libwdi/pki.c PROPERTIES COMPILE_OPTIONS /w)
    endif()
endif()

# --- Application -------------------------------------------------------------
set(SDR4ATV_PLATFORM_SOURCES)
if(ANDROID)
    list(APPEND SDR4ATV_PLATFORM_SOURCES
        src/platform/AndroidPlatform.cpp src/platform/AndroidPlatform.h)
endif()
if(SDR4ATV_QT_CAPTURE)
    list(APPEND SDR4ATV_PLATFORM_SOURCES src/media/QtCapture.cpp src/media/QtCapture.h)
endif()
if(WIN32)
    set(SDR4ATV_ICO ${CMAKE_CURRENT_SOURCE_DIR}/assets/sdr4atv.ico)
    configure_file(packaging/windows/sdr4atv.rc.in ${CMAKE_CURRENT_BINARY_DIR}/sdr4atv.rc @ONLY)
    list(APPEND SDR4ATV_PLATFORM_SOURCES ${CMAKE_CURRENT_BINARY_DIR}/sdr4atv.rc)
endif()

qt_add_executable(sdr4atv
    src/main.cpp
    ${SDR4ATV_PLATFORM_SOURCES}
    src/app/AppController.cpp src/app/AppController.h
    src/app/AppPaths.cpp src/app/AppPaths.h
    src/app/SettingsStore.cpp src/app/SettingsStore.h
    src/app/SpectrumItem.cpp src/app/SpectrumItem.h
    src/app/TeletextEditor.cpp src/app/TeletextEditor.h
    src/app/TeletextCanvas.cpp src/app/TeletextCanvas.h
    src/app/TeletextView.cpp src/app/TeletextView.h
    src/app/TeletextReader.cpp src/app/TeletextReader.h
    src/app/Devices.cpp src/app/Devices.h
    src/app/BandPlan.h
    src/app/EngineText.cpp src/app/EngineText.h
    src/app/Language.cpp src/app/Language.h
    src/app/RxController.cpp src/app/RxController.h
    src/app/RxSpectrumItem.cpp src/app/RxSpectrumItem.h
    src/app/VideoItem.cpp src/app/VideoItem.h
    src/app/PreviewItem.cpp src/app/PreviewItem.h src/media/PreviewPicture.h
    src/core/FileIo.cpp src/core/FileIo.h
    src/core/TsFifo.cpp src/core/TsFifo.h
    src/core/AvFifo.cpp src/core/AvFifo.h
    src/core/TxEngine.cpp src/core/TxEngine.h
    src/media/SiTables.cpp src/media/SiTables.h
    src/media/FrameProviders.cpp src/media/FrameProviders.h
    src/media/LiveBuffer.cpp src/media/LiveBuffer.h
    src/media/MediaPipeline.cpp src/media/MediaPipeline.h
    src/media/TsFileInfo.cpp src/media/TsFileInfo.h
    src/media/DvbTeletext.cpp src/media/DvbTeletext.h
    src/media/MediaConfig.h src/media/FfmpegUtil.h
    src/rx/AnalogueEncoder.cpp src/rx/AnalogueEncoder.h
    src/rx/AudioOutput.cpp src/rx/AudioOutput.h
    src/demod/Demodulator.h src/radio/SampleRing.h
    src/rx/RxEngine.cpp src/rx/RxEngine.h
    src/rx/TsInspector.cpp src/rx/TsInspector.h
    src/rx/TsPlayer.cpp src/rx/TsPlayer.h
    src/rx/UdpOutput.cpp src/rx/UdpOutput.h
    src/radio/RadioSink.h src/radio/RadioSource.h src/radio/SampleConvert.h
    src/radio/IqFileSource.cpp src/radio/IqFileSource.h
    src/hackrf/HackRfCommon.cpp src/hackrf/HackRfCommon.h
    src/hackrf/HackRfSink.cpp src/hackrf/HackRfSink.h
    src/hackrf/HackRfSource.cpp src/hackrf/HackRfSource.h
    src/rtlsdr/RtlSdrSource.cpp src/rtlsdr/RtlSdrSource.h
    src/airspy/AirspySource.cpp src/airspy/AirspySource.h
    src/airspy/HydraSource.cpp src/airspy/HydraSource.h
    src/sdrplay/SdrplayApi.cpp src/sdrplay/SdrplayApi.h
    src/sdrplay/SdrplaySource.cpp src/sdrplay/SdrplaySource.h
    src/fobos/FobosSource.cpp src/fobos/FobosSource.h
    src/bladerf/BladeRfApi.cpp src/bladerf/BladeRfApi.h
    src/bladerf/BladeRfDevice.cpp src/bladerf/BladeRfDevice.h
    src/bladerf/BladeRfSink.cpp src/bladerf/BladeRfSink.h
    src/bladerf/BladeRfSource.cpp src/bladerf/BladeRfSource.h
    src/lime/LimeApi.cpp src/lime/LimeApi.h
    src/lime/LimeDevice.cpp src/lime/LimeDevice.h
    src/lime/LimeSink.cpp src/lime/LimeSink.h
    src/lime/LimeSource.cpp src/lime/LimeSource.h
    src/pluto/IioLink.cpp src/pluto/IioLink.h
    src/pluto/IioClient.cpp src/pluto/IioClient.h
    src/pluto/PlutoDevice.cpp src/pluto/PlutoDevice.h
    src/pluto/PlutoSink.cpp src/pluto/PlutoSink.h src/pluto/PlutoTarget.h
    src/pluto/PlutoSource.cpp src/pluto/PlutoSource.h
)

set(SDR4ATV_QML
    Main.qml DarkWindow.qml TransmitTab.qml ReceiveTab.qml SettingsTab.qml HeaderBar.qml HeaderSide.qml MainTabs.qml
    MobileLayout.qml MobileHeader.qml PresetMenu.qml StepButton.qml
    VideoCard.qml VideoScreen.qml VideoWindow.qml VideoPopup.qml TeletextOverlay.qml TeletextBar.qml
    RxSpectrumCard.qml RxTuningPanel.qml RxSignalPanel.qml RxServicePanel.qml
    RxGainControls.qml RxRadioPanel.qml TxRadioPanel.qml InterfacePanel.qml AboutPanel.qml LockLamp.qml Toast.qml
    DeviceCombo.qml Note.qml ValueRow.qml BandNote.qml
    FusionStyleDeployment.qml Theme.qml ErrorBanner.qml PanelColumn.qml Card.qml
    FormGrid.qml FormLabel.qml KeyRow.qml SettingCombo.qml SettingSwitch.qml SettingText.qml
    SettingNumber.qml SettingTabBar.qml FilePicker.qml
    SourcePanel.qml CameraSource.qml FileSource.qml TsSource.qml PatternSource.qml
    NetworkSource.qml PreviewCard.qml EncodingPanel.qml ServicePanel.qml
    ModulationPanel.qml DvbtParams.qml Dvbt2Params.qml DvbsParams.qml Dvbs2Params.qml
    SymbolRateField.qml AnalogParams.qml ModulationSummary.qml
    RfPanel.qml PlutoDevice.qml BladeRfDevices.qml GainControls.qml LevelRow.qml StatusPanel.qml Meter.qml
    TeletextPanel.qml TeletextWindow.qml TeletextScreen.qml TeletextTools.qml TeletextPageSettings.qml
    TeletextPageList.qml TeletextColours.qml TeletextKey.qml TeletextFiles.qml
)
set(SDR4ATV_QML_FILES)
foreach(f ${SDR4ATV_QML})
    set_source_files_properties(qml/${f} PROPERTIES QT_RESOURCE_ALIAS ${f})
    list(APPEND SDR4ATV_QML_FILES qml/${f})
endforeach()
set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(sdr4atv
    URI SDR4ATV
    VERSION 1.0
    RESOURCE_PREFIX /
    QML_FILES ${SDR4ATV_QML_FILES}
    RESOURCES assets/sdr4atv.svg assets/sdr4atv-256.png
)

# Phone / tablet control style (chosen at run time, see main.cpp)
qt_add_resources(sdr4atv "touchstyle" PREFIX "/" BASE style FILES
    style/SDR4ATVTouch/qmldir style/SDR4ATVTouch/Button.qml style/SDR4ATVTouch/CheckBox.qml
    style/SDR4ATVTouch/Chevron.qml style/SDR4ATVTouch/ComboBox.qml style/SDR4ATVTouch/Slider.qml
    style/SDR4ATVTouch/SpinBox.qml style/SDR4ATVTouch/TabBar.qml style/SDR4ATVTouch/TabButton.qml
    style/SDR4ATVTouch/TextField.qml style/SDR4ATVTouch/Tick.qml
)

# French texts; the English ones are in the source. After changing a text:
#   cmake --build build --target sdr4atv_lupdate
qt_add_translations(sdr4atv TS_FILES i18n/sdr4atv_fr.ts
    RESOURCE_PREFIX /i18n
    LUPDATE_OPTIONS -no-obsolete -locations none)

target_compile_definitions(sdr4atv PRIVATE SDR4ATV_VERSION="${PROJECT_VERSION}")
target_link_libraries(sdr4atv PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2
    sdr4atv_dsp sdr4atv_ffmpeg sdr4atv_demod rtlsdr_bundled airspy_bundled hydrasdr_bundled fobos_bundled miniaudio ${SDR4ATV_HACKRF} ${LIBUSB_LIBRARY}
    Threads::Threads ${CMAKE_DL_LIBS})
target_include_directories(sdr4atv PRIVATE ${LIBUSB_INCLUDE_DIR})
if(SDR4ATV_QT_CAPTURE)
    target_link_libraries(sdr4atv PRIVATE Qt6::Multimedia)
    target_compile_definitions(sdr4atv PRIVATE SDR4ATV_QT_CAPTURE=1)
endif()

if(WIN32)
    set_target_properties(sdr4atv PROPERTIES WIN32_EXECUTABLE TRUE)
    target_link_libraries(sdr4atv PRIVATE ws2_32) # network connection to the Pluto
endif()

if(ANDROID)
    set_target_properties(sdr4atv PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/packaging/android
        QT_ANDROID_PACKAGE_NAME org.sdr4atv.app
        QT_ANDROID_APP_NAME SDR4ATV
        QT_ANDROID_MIN_SDK_VERSION 28
        QT_ANDROID_VERSION_NAME ${PROJECT_VERSION}
        QT_ANDROID_VERSION_CODE 900)
    # FFmpeg, libusb and FFTW shared libraries are packaged into the APK
    file(GLOB SDR4ATV_ANDROID_EXTRA_LIBS ${SDR4ATV_DEPS_DIR}/lib/*.so)
    set_property(TARGET sdr4atv PROPERTY QT_ANDROID_EXTRA_LIBS ${SDR4ATV_ANDROID_EXTRA_LIBS})
    target_link_libraries(sdr4atv PRIVATE android log)
endif()

# Terms and authors of the receivers: they go with every copy of the program
set(SDR4ATV_ONAIR_NOTICES src/third_party/onair/LICENSE src/third_party/onair/ADDITIONAL-TERMS.md
    src/third_party/onair/CONTRIBUTORS.md src/third_party/onair/NOTICE.md)

if(ANDROID)
    return() # the APK is made by the Qt "apk" target (packaging/android/build_android.sh)
endif()
if(WIN32)
    # build_windows.bat then deploys Qt and the vcpkg DLLs next to sdr4atv.exe
    install(TARGETS sdr4atv sdr4atv-tsmod sdr4atv-drivers RUNTIME DESTINATION .)
    install(FILES LICENSE README.md DESTINATION .)
    install(FILES ${SDR4ATV_ONAIR_NOTICES} DESTINATION licenses/onair)
    return()
endif()

include(GNUInstallDirs)
install(TARGETS sdr4atv sdr4atv-tsmod RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ${SDR4ATV_ONAIR_NOTICES} DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/sdr4atv/onair)
install(FILES packaging/sdr4atv.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/org.sdr4atv.SDR4ATV.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
# USB access to the radios without being root
install(FILES packaging/60-sdr4atv.rules DESTINATION lib/udev/rules.d)
install(FILES assets/sdr4atv.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
foreach(size 48 64 128 256)
    install(FILES assets/sdr4atv-${size}.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps
        RENAME sdr4atv.png)
endforeach()
