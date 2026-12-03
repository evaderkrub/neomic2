cmake_minimum_required(VERSION 3.24)
cmake_policy(SET CMP0091 NEW)
if(CMAKE_HOST_WIN32)
  if(NOT CMAKE_TOOLCHAIN_FILE)
    find_file(CMAKE_TOOLCHAIN_FILE vcpkg.cmake
      HINTS "$ENV{VCPKG_ROOT}/scripts/buildsystems" "$ENV{VSINSTALLDIR}/VC/vcpkg/scripts/buildsystems" REQUIRED)
  endif()
  set(VCPKG_TARGET_TRIPLET "x64-windows-static" CACHE STRING "Static Windows codecs")
endif()
# Renaming the app: change the project name and APP_DISPLAY_NAME here; every
# window title, log line and staged folder follows from these two values.
project(neomic2 VERSION 0.1.0 LANGUAGES C CXX)
if(APPLE)
  # Enable these at the top level before SDL configures its Cocoa sources.
  enable_language(OBJC OBJCXX)
endif()
set(APP_DISPLAY_NAME "MIC 2 Studio")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_OBJCXX_STANDARD 20)
set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
set(CMAKE_OBJCXX_EXTENSIONS OFF)
# Static CRT: the staged folder must run on a machine with no redistributable installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
  message(FATAL_ERROR "Use an out-of-source build directory (see README.md)")
endif()

include(FetchContent)
include(CTest)
set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  # PipeWire desktops expose PulseAudio too. Its source properties let us pair
  # SDL's recording endpoint with the exact ALSA card under the pendant hub.
  set(SDL_PIPEWIRE OFF CACHE BOOL "" FORCE)
endif()
# Pinned to exact commits (SDL 3.2.28, Dear ImGui 1.92.x docking, matching test
# engine) that are known to build together; a moving branch would let an
# upstream change break a build nobody touched.
FetchContent_Declare(SDL3 URL https://github.com/libsdl-org/SDL/archive/7f3ae3d57459e59943a4ecfefc8f6277ec6bf540.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(imgui URL https://github.com/ocornut/imgui/archive/9acdfbf46810c0c74ab281ce04122c4149ae8bd1.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(SDL3 imgui)

# One generated header carries the names to C++ and the resource compiler alike.
configure_file(src/app_info.h.in "${CMAKE_BINARY_DIR}/generated/app_info.h" @ONLY)

function(app_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
    target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
  target_include_directories(${target} PRIVATE "${CMAKE_BINARY_DIR}/generated")
endfunction()

# Application state has no window or ImGui dependency, so console tests link it alone.
add_library(app_core STATIC src/app/state.cpp src/app/capture.cpp)
target_include_directories(app_core PUBLIC src)
app_warnings(app_core)

set(IMGUI_SOURCES ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp
  ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp)
# Built twice: once plain for the app, once with the test-engine hooks for the
# UI test binary, so the shipped executable carries no test code.
function(make_imgui target)
  add_library(${target} STATIC ${IMGUI_SOURCES})
  target_include_directories(${target} PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends ${imgui_SOURCE_DIR}/misc/cpp)
  target_link_libraries(${target} PUBLIC SDL3::SDL3-static)
endfunction()
make_imgui(app_imgui)

set(DESKTOP_SOURCES src/main.cpp src/platform/desktop.cpp src/platform/playback.cpp src/ui/workspace.cpp src/ui/instruments.cpp src/ui/theme.cpp)
add_library(mic_device STATIC src/platform/pendant.cpp src/platform/recordings.cpp)
target_link_libraries(mic_device PUBLIC app_core SDL3::SDL3-static)
app_warnings(mic_device)
if(WIN32)
  list(APPEND DESKTOP_SOURCES src/platform/host_windows.cpp)
  FetchContent_Declare(ftdi URL https://static.crates.io/crates/libftd2xx-ffi/libftd2xx-ffi-0.8.7.crate
    URL_HASH SHA256=ebd82d23ae0cbbf0fb65ad0310b474e45ddfdece8aa03a34130c59c04333c701 DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(ftdi)
  target_sources(mic_device PRIVATE src/platform/pendant_windows.cpp)
  find_package(SndFile CONFIG REQUIRED)
  target_link_libraries(mic_device PRIVATE SndFile::sndfile)
  target_compile_definitions(mic_device PRIVATE FTD2XX_STATIC)
  target_include_directories(mic_device SYSTEM PRIVATE "${ftdi_SOURCE_DIR}/vendor/windows")
  target_link_libraries(mic_device PRIVATE
    "${ftdi_SOURCE_DIR}/vendor/windows/Static/amd64/ftd2xx.lib" setupapi cfgmgr32 shell32)
  set(HOST_LIBRARIES dwmapi mic_device)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SNDFILE REQUIRED IMPORTED_TARGET sndfile>=1.1)
  pkg_check_modules(FTDI REQUIRED IMPORTED_TARGET libftdi1>=1.5)
  pkg_check_modules(PULSE REQUIRED IMPORTED_TARGET libpulse)
  pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)
  target_sources(mic_device PRIVATE src/platform/pendant_linux.cpp src/platform/pendant_posix.cpp src/platform/linux_devices.cpp)
  target_link_libraries(mic_device PRIVATE PkgConfig::SNDFILE PkgConfig::FTDI PkgConfig::PULSE PkgConfig::ALSA)
  list(APPEND DESKTOP_SOURCES src/platform/host_linux.cpp)
  set(HOST_LIBRARIES mic_device)
elseif(APPLE)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SNDFILE REQUIRED IMPORTED_TARGET sndfile>=1.1)
  pkg_check_modules(FTDI REQUIRED IMPORTED_TARGET libftdi1>=1.5)
  target_sources(mic_device PRIVATE src/platform/pendant_macos.cpp src/platform/pendant_posix.cpp src/platform/macos_permissions.mm)
  target_link_libraries(mic_device PRIVATE PkgConfig::SNDFILE PkgConfig::FTDI
    "-framework IOKit" "-framework CoreFoundation" "-framework CoreAudio" "-framework AVFoundation")
  list(APPEND DESKTOP_SOURCES src/platform/host_macos.mm)
  set(HOST_LIBRARIES mic_device "-framework Cocoa")
else()
  message(FATAL_ERROR "Supported hosts are Windows, Linux and macOS.")
endif()

set(STAGE_DIR "${CMAKE_BINARY_DIR}/portable/${PROJECT_NAME}")
configure_file(docs/screenshot.png "${STAGE_DIR}/docs/screenshot.png" COPYONLY)
configure_file(LICENSE "${STAGE_DIR}/LICENSE" COPYONLY)
if(WIN32)
  set_source_files_properties(src/platform/app.rc PROPERTIES
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/app.ico")
  set(APP_RESOURCES src/platform/app.rc)
endif()
add_executable(${PROJECT_NAME} WIN32 ${DESKTOP_SOURCES} ${APP_RESOURCES})
target_link_libraries(${PROJECT_NAME} PRIVATE app_core app_imgui ${HOST_LIBRARIES})
target_include_directories(${PROJECT_NAME} PRIVATE assets/icons)
app_warnings(${PROJECT_NAME})
# Stage the executable and assets together. Linux uses system codec/USB libraries.
set_target_properties(${PROJECT_NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${STAGE_DIR}")
if(APPLE)
  set_target_properties(${PROJECT_NAME} PROPERTIES MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_BUNDLE_NAME "${APP_DISPLAY_NAME}"
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/src/platform/Info.plist.in")
  # Use the display name for the Finder bundle and its executable.
  set_target_properties(${PROJECT_NAME} PROPERTIES OUTPUT_NAME "${APP_DISPLAY_NAME}")
endif()
if(WIN32)
  foreach(codec IN ITEMS libsndfile libogg libvorbis mp3lame mpg123 opus libflac)
    configure_file("${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/share/${codec}/copyright"
      "${STAGE_DIR}/assets/licenses/${codec}.txt" COPYONLY)
  endforeach()
endif()
set(APP_ASSET_DIR "$<TARGET_FILE_DIR:${PROJECT_NAME}>")
if(APPLE)
  set(APP_ASSET_DIR "$<TARGET_BUNDLE_CONTENT_DIR:${PROJECT_NAME}>/Resources")
endif()
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/fonts" "${APP_ASSET_DIR}/assets/fonts"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/licenses" "${APP_ASSET_DIR}/assets/licenses"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/README.md" "${APP_ASSET_DIR}/README.md")
if(APPLE)
  add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND codesign --force --sign - "$<TARGET_BUNDLE_DIR:${PROJECT_NAME}>")
endif()

if(BUILD_TESTING)
  add_executable(hardware_check tests/hardware_check.cpp)
  target_link_libraries(hardware_check PRIVATE mic_device)
  app_warnings(hardware_check)
  if(APPLE)
    set(MACOSX_BUNDLE_EXECUTABLE_NAME hardware_check)
    configure_file(src/platform/Info.plist.in "${CMAKE_BINARY_DIR}/generated/hardware-Info.plist" @ONLY)
    unset(MACOSX_BUNDLE_EXECUTABLE_NAME)
    target_link_options(hardware_check PRIVATE "LINKER:-sectcreate,__TEXT,__info_plist,${CMAKE_BINARY_DIR}/generated/hardware-Info.plist")
    add_executable(macos_platform_tests tests/macos_platform_tests.cpp)
    target_link_libraries(macos_platform_tests PRIVATE mic_device)
    app_warnings(macos_platform_tests)
    add_test(NAME macos_platform COMMAND macos_platform_tests)
  endif()
  add_executable(model_tests tests/model_tests.cpp)
  target_link_libraries(model_tests PRIVATE app_core)
  app_warnings(model_tests)
  add_test(NAME model COMMAND model_tests)
  find_package(Threads REQUIRED)
  add_executable(recording_tests tests/recording_tests.cpp)
  target_link_libraries(recording_tests PRIVATE mic_device Threads::Threads)
  app_warnings(recording_tests)
  add_test(NAME recordings COMMAND recording_tests)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(linux_platform_tests tests/linux_platform_tests.cpp)
    target_link_libraries(linux_platform_tests PRIVATE mic_device)
    app_warnings(linux_platform_tests)
    add_test(NAME linux_platform COMMAND linux_platform_tests)
  endif()

  # The staged app must start and render from its own folder.
  add_test(NAME smoke COMMAND ${PROJECT_NAME} --smoke)
  set_tests_properties(smoke PROPERTIES TIMEOUT 60 WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")

  FetchContent_Declare(imgui_test_engine URL https://github.com/ocornut/imgui_test_engine/archive/fdc1cb0930fa9bc2bef1d884bf2c10b570d29170.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(imgui_test_engine)
  make_imgui(app_imgui_testing)
  target_compile_definitions(app_imgui_testing PUBLIC IMGUI_ENABLE_TEST_ENGINE IMGUI_TEST_ENGINE_ENABLE_COROUTINE_STDTHREAD_IMPL=1 IMGUI_TEST_ENGINE_ENABLE_CAPTURE=0)
  file(GLOB ENGINE_SOURCES CONFIGURE_DEPENDS "${imgui_test_engine_SOURCE_DIR}/imgui_test_engine/*.cpp")
  add_library(app_test_engine STATIC ${ENGINE_SOURCES})
  target_include_directories(app_test_engine PUBLIC ${imgui_test_engine_SOURCE_DIR})
  target_link_libraries(app_test_engine PUBLIC app_imgui_testing)
  target_compile_definitions(app_test_engine PRIVATE _CRT_SECURE_NO_WARNINGS)

  # The end-to-end binary is the real application with the test engine linked in.
  add_executable(ui_tests ${DESKTOP_SOURCES} tests/ui_tests.cpp)
  target_compile_definitions(ui_tests PRIVATE TPL_TESTING SDL_MAIN_HANDLED)
  target_include_directories(ui_tests PRIVATE assets/icons)
  target_link_libraries(ui_tests PRIVATE app_core app_test_engine ${HOST_LIBRARIES})
  app_warnings(ui_tests)
  set_target_properties(ui_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
  add_custom_command(TARGET ui_tests POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/fonts" "$<TARGET_FILE_DIR:ui_tests>/assets/fonts")
  add_test(NAME ui_end_to_end COMMAND ui_tests)
  # Run from a directory other than the executable's so asset lookup is
  # proven independent of the working directory.
  set_tests_properties(ui_end_to_end PROPERTIES TIMEOUT 180 RUN_SERIAL TRUE WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()
